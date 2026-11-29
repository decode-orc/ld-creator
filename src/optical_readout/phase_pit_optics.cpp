/*
 * File:        phase_pit_optics.cpp
 * Module:      optical_readout
 * Purpose:     S11 phase-pit readout: scalar diffraction from phase pits
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/phase_pit_optics.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "ld_creator/dsp/gauss_legendre.h"
#include "ld_creator/dsp/hermitian_eigen.h"
#include "ld_creator/dsp/parallel_for.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/optical_readout/readout_transfer.h"

namespace ld_creator {

namespace {

// Quadrature of the cross-track profile: the floor and each wall.
constexpr std::size_t kFloorOrder = 32;
constexpr std::size_t kWallOrder = 16;
// The spectrum tables reach |g| ≤ 2 (the header's kPhasePitSpectrumPerUnit
// gives their spacing; Hermite error below 1e-10 for the profiles and
// offsets in range, unit tests).
constexpr double kSpectrumReach = 2.0;
// PhasePitPeriodicResponse: the samples of one period that find the
// extremes.
constexpr std::size_t kTrainSamples = 4096;
// Pupil points per pass of the bilinear accumulation; affects memory only.
constexpr std::size_t kPointsPerPass = 512;
// Pivoted Cholesky's relative tolerance for B: far below the modes kept.
constexpr double kCholeskyTolerance = 1e-12;
// Panel breaks of the periodic response (in units of NA/λ) closer than
// this are merged: such panels would only repeat a break that rounding
// split in two.
constexpr double kBreakMergeTolerance = 1e-12;

// The Gauss–Legendre rule of each order, built once (thread-safe static
// initialisation).
template <std::size_t Order>
const GaussLegendreRule& RuleOf() {
  static const GaussLegendreRule rule = MakeGaussLegendreRule(Order);
  return rule;
}

// The rule of a run-time order, built per call: O(n²), negligible beside
// the quadrature it serves.
GaussLegendreRule RuleFor(std::size_t order) {
  assert(order > 0);
  return MakeGaussLegendreRule(order);
}

ComplexValue Rotor(double radians) {
  const SinCosValue value = SinCosRadians(radians);
  return {.re = value.cos, .im = value.sin};
}

ComplexValue Scaled(double scale, ComplexValue value) { return scale * value; }

// ∫ over the unit disc of exp(−β·ρ²).
double PupilPower(double beta) {
  if (beta == 0.0) {
    return std::numbers::pi;
  }
  return std::numbers::pi * (-PortableExpm1(-beta)) / beta;
}

// A point of a pupil quadrature with its weight.
struct PupilPoint {
  double along = 0.0;
  double across = 0.0;
  double weight = 0.0;
};

// Points over the unit disc, cut along the track at `breaks` (ascending,
// from −1 to 1): each panel [a, b] with ξ = a + (b − a)(1 − cos θ)/2 at the
// Gauss–Legendre nodes of `panel` in θ ∈ (0, π), and `across` nodes on the
// chord.
std::vector<PupilPoint> PupilPoints(const std::vector<double>& breaks,
                                    const GaussLegendreRule& panel,
                                    const GaussLegendreRule& across) {
  std::vector<PupilPoint> points;
  points.reserve((breaks.size() - 1) * panel.nodes.size() *
                 across.nodes.size());
  for (std::size_t p = 0; p + 1 < breaks.size(); ++p) {
    const double a = breaks[p];
    const double b = breaks[p + 1];
    for (std::size_t i = 0; i < panel.nodes.size(); ++i) {
      const double theta_turns = 0.25 * (panel.nodes[i] + 1.0);
      const SinCosValue angle = SinCosTurns(theta_turns);
      const double along = a + ((b - a) * 0.5 * (1.0 - angle.cos));
      // dξ = (b − a)·sin θ/2 dθ, dθ = (π/2)·dt.
      const double along_weight =
          panel.weights[i] * (b - a) * 0.5 * angle.sin * 0.5 * std::numbers::pi;
      const double half_chord = std::sqrt(std::max(0.0, 1.0 - (along * along)));
      for (std::size_t j = 0; j < across.nodes.size(); ++j) {
        points.push_back(
            {.along = along,
             .across = half_chord * across.nodes[j],
             .weight = along_weight * half_chord * across.weights[j]});
      }
    }
  }
  return points;
}

}  // namespace

ComplexValue PitFloorContrast(double floor_phase_rad) {
  const ComplexValue rotor = Rotor(floor_phase_rad);
  return {.re = rotor.re - 1.0, .im = rotor.im};
}

ComplexValue PhaseWallContrast(const PitCrossSection& pit,
                               double depth_fraction) {
  return PitFloorContrast(pit.floor_phase_rad * depth_fraction) /
         PitFloorContrast(pit.floor_phase_rad);
}

ComplexValue PhasePitCrossTrackSpectrum(const PitCrossSection& pit,
                                        double across_per_m) {
  const double half_floor = 0.5 * (pit.width_m - pit.wall_run_m);
  const GaussLegendreRule& floor_rule = RuleOf<kFloorOrder>();
  // The floor: 2∫₀^a cos(2πνy) dy.
  double floor = 0.0;
  for (std::size_t i = 0; i < kFloorOrder; ++i) {
    const double y = half_floor * 0.5 * (floor_rule.nodes[i] + 1.0);
    floor += floor_rule.weights[i] * CosTurns(across_per_m * y);
  }
  ComplexValue sum{.re = floor * half_floor, .im = 0.0};
  if (pit.wall_run_m == 0.0) {
    return sum;
  }
  // Both walls: depth fraction f at y = a + s(1 − f).
  const GaussLegendreRule& wall_rule = RuleOf<kWallOrder>();
  ComplexValue walls;
  for (std::size_t i = 0; i < kWallOrder; ++i) {
    const double f = 0.5 * (wall_rule.nodes[i] + 1.0);
    const double y = half_floor + (pit.wall_run_m * (1.0 - f));
    walls = walls + ((wall_rule.weights[i] * CosTurns(across_per_m * y)) *
                     PhaseWallContrast(pit, f));
  }
  // 2 walls × Jacobian s/2.
  return sum + (pit.wall_run_m * walls);
}

ComplexValue PhasePitCrossTrackSlope(const PitCrossSection& pit,
                                     double across_per_m) {
  const double half_floor = 0.5 * (pit.width_m - pit.wall_run_m);
  const GaussLegendreRule& floor_rule = RuleOf<kFloorOrder>();
  // d/dν of 2∫₀^a cos(2πνy) dy = −2∫₀^a 2πy·sin(2πνy) dy.
  double floor = 0.0;
  for (std::size_t i = 0; i < kFloorOrder; ++i) {
    const double y = half_floor * 0.5 * (floor_rule.nodes[i] + 1.0);
    floor += floor_rule.weights[i] * y * SinTurns(across_per_m * y);
  }
  ComplexValue sum{.re = -kTwoPi * floor * half_floor, .im = 0.0};
  if (pit.wall_run_m == 0.0) {
    return sum;
  }
  const GaussLegendreRule& wall_rule = RuleOf<kWallOrder>();
  ComplexValue walls;
  for (std::size_t i = 0; i < kWallOrder; ++i) {
    const double f = 0.5 * (wall_rule.nodes[i] + 1.0);
    const double y = half_floor + (pit.wall_run_m * (1.0 - f));
    walls = walls + ((wall_rule.weights[i] * y * SinTurns(across_per_m * y)) *
                     PhaseWallContrast(pit, f));
  }
  return sum + ((-kTwoPi * pit.wall_run_m) * walls);
}

ComplexValue PhasePitWallTransfer(const PitCrossSection& pit,
                                  double along_per_m) {
  const double s = pit.wall_run_m;
  if (s == 0.0) {
    return {.re = 1.0, .im = 0.0};
  }
  const GaussLegendreRule& rule = RuleOf<kWallOrder>();
  ComplexValue sum;
  for (std::size_t i = 0; i < kWallOrder; ++i) {
    // u in (0, s/2].
    const double u = 0.25 * s * (rule.nodes[i] + 1.0);
    const ComplexValue rise = PhaseWallContrast(pit, (u / s) + 0.5);
    const ComplexValue fall = PhaseWallContrast(pit, 0.5 - (u / s));
    // e_a(u) = (e₊(u) − e₊(−u))/2, e₊(u) = r(u) − 1 for u > 0, r(u) below.
    const ComplexValue odd = 0.5 * ComplexValue{.re = rise.re - 1.0 - fall.re,
                                                .im = rise.im - fall.im};
    sum = sum + ((rule.weights[i] * SinTurns(along_per_m * u)) * odd);
  }
  // 2πν·2∫₀^{s/2}, Jacobian s/4.
  const double scale = kTwoPi * along_per_m * 2.0 * 0.25 * s;
  return ComplexValue{.re = 1.0, .im = 0.0} + (scale * sum);
}

PhasePitPupilField::PhasePitPupilField(const PhasePitOptics& optics,
                                       std::vector<double> track_offsets_m,
                                       const PhasePitFieldSettings& settings)
    : optics_(optics),
      offsets_m_(std::move(track_offsets_m)),
      unit_per_m_(optics.numerical_aperture / kReadoutWavelengthM),
      // S11 note: β = −ln(rim intensity).
      beta_(-PortableLog(optics.rim_intensity)),
      wave_number_(kTwoPi / kReadoutWavelengthM),
      contrast_(PitFloorContrast(optics.pit.floor_phase_rad)),
      incident_power_(PupilPower(beta_)),
      aberration_(optics.numerical_aperture, optics.aberration),
      chord_rule_(MakeGaussLegendreRule(settings.chord_order)),
      spectrum_per_unit_(settings.spectrum_per_unit) {
  assert(settings.chord_order > 0 && spectrum_per_unit_ > 0);
  const auto nodes =
      static_cast<std::size_t>(2.0 * kSpectrumReach * spectrum_per_unit_) + 1;
  for (const double offset : offsets_m_) {
    std::vector<ComplexValue> values(nodes);
    std::vector<ComplexValue> slopes(nodes);
    for (std::size_t i = 0; i < nodes; ++i) {
      const double g =
          -kSpectrumReach +
          (static_cast<double>(i) / static_cast<double>(spectrum_per_unit_));
      const double nu = g * unit_per_m_;
      // T(g) = u·Q(u g)·e^{−2πi·u g·y}, dT/dg = u²·(Q′ − 2πi·y·Q)·e.
      const SinCosValue turn = SinCosTurns(-nu * offset);
      const ComplexValue rotor{.re = turn.cos, .im = turn.sin};
      const ComplexValue q = PhasePitCrossTrackSpectrum(optics_.pit, nu);
      const ComplexValue dq = PhasePitCrossTrackSlope(optics_.pit, nu);
      values[i] = Scaled(unit_per_m_, q * rotor);
      const ComplexValue spin{.re = 0.0, .im = -kTwoPi * offset};
      slopes[i] = Scaled(unit_per_m_ * unit_per_m_, (dq + (spin * q)) * rotor);
    }
    spectrum_value_.push_back(std::move(values));
    spectrum_slope_.push_back(std::move(slopes));
  }
}

ComplexValue PhasePitPupilField::Spectrum(std::size_t track, double g) const {
  const std::vector<ComplexValue>& value = spectrum_value_[track];
  const std::vector<ComplexValue>& slope = spectrum_slope_[track];
  const double position = (g + kSpectrumReach) * spectrum_per_unit_;
  auto index = static_cast<std::size_t>(std::max(0.0, position));
  if (index + 1 >= value.size()) {
    index = value.size() - 2;
  }
  const double f = position - static_cast<double>(index);
  const double h = 1.0 - f;
  const double step = 1.0 / spectrum_per_unit_;
  const double h00 = (1.0 + 2.0 * f) * h * h;
  const double h10 = f * h * h;
  const double h01 = f * f * (3.0 - 2.0 * f);
  const double h11 = -f * f * h;
  return (h00 * value[index]) + (h01 * value[index + 1]) +
         (step * ((h10 * slope[index]) + (h11 * slope[index + 1])));
}

ComplexValue PhasePitPupilField::Pupil(double along, double across) const {
  const double rho_squared = (along * along) + (across * across);
  const double amplitude = PortableExp(-0.5 * beta_ * rho_squared);
  if (optics_.aberration.IsNone()) {
    return {.re = amplitude, .im = 0.0};
  }
  return amplitude * Rotor(wave_number_ * aberration_(along, across));
}

ComplexValue PhasePitPupilField::Incident(double along, double across) const {
  if ((along * along) + (across * across) > 1.0) {
    return {};
  }
  return Pupil(along, across);
}

void PhasePitPupilField::Diffracted(double xi_along, double xi_across,
                                    double along, ComplexValue* out) const {
  const std::size_t tracks = offsets_m_.size();
  for (std::size_t k = 0; k < tracks; ++k) {
    out[k] = {};
  }
  const double dx = xi_along - along;
  if (dx * dx >= 1.0) {
    return;
  }
  const double half_chord = std::sqrt(1.0 - (dx * dx));
  const GaussLegendreRule& rule = chord_rule_;
  for (std::size_t i = 0; i < rule.nodes.size(); ++i) {
    const double t = rule.nodes[i];
    // g = ξ_y + h·t; the pupil argument is (dx, ξ_y − g) = (dx, −h·t).
    const double g = xi_across + (half_chord * t);
    const ComplexValue pupil = Pupil(dx, -half_chord * t);
    const ComplexValue weighted = rule.weights[i] * pupil;
    for (std::size_t k = 0; k < tracks; ++k) {
      out[k] = out[k] + (weighted * Spectrum(k, g));
    }
  }
  for (std::size_t k = 0; k < tracks; ++k) {
    out[k] = half_chord * out[k];
  }
}

ComplexValue PhasePitPupilField::WallTransfer(double along) const {
  return PhasePitWallTransfer(optics_.pit, along * unit_per_m_);
}

double PhasePitTrainResponse::Fundamental() const {
  return harmonics.size() > 1 ? 2.0 * Magnitude(harmonics[1]) : 0.0;
}

PhasePitTrainResponse PhasePitPeriodicResponse(
    const PhasePitPupilField& field, double frequency_per_m,
    const PhasePitTrainSettings& settings) {
  const double nu = frequency_per_m / field.UnitPerM();
  assert(nu > 0.0);
  // Harmonics below the cut-off at 2 (the transfer is zero from there).
  const int top = static_cast<int>(std::ceil(2.0 / nu)) - 1;
  std::vector<double> breaks = {-1.0, 1.0};
  for (int m = -top; m <= top; ++m) {
    for (const double side : {-1.0, 1.0}) {
      const double b = (m * nu) + side;
      if (b > -1.0 && b < 1.0) {
        breaks.push_back(b);
      }
    }
  }
  std::sort(breaks.begin(), breaks.end());
  breaks.erase(std::unique(breaks.begin(), breaks.end(),
                           [](double a, double b) {
                             return b - a < kBreakMergeTolerance;
                           }),
               breaks.end());
  const std::vector<PupilPoint> points = PupilPoints(
      breaks, RuleFor(settings.panel_order), RuleFor(settings.across_order));

  // The 50 %-duty train p(x) = 1 on [0, L/2): a₀ = ½, a_m = (1 − e^{−iπm})/
  // (2πim), with the walls' S(mν) and the floor contrast c.
  const std::size_t count = (2 * static_cast<std::size_t>(top)) + 1;
  std::vector<ComplexValue> coefficient(count);
  for (std::size_t index = 0; index < count; ++index) {
    const int m = static_cast<int>(index) - top;
    ComplexValue a;
    if (m == 0) {
      a = {.re = 0.5, .im = 0.0};
    } else if (m % 2 != 0) {
      a = {.re = 0.0, .im = -1.0 / (std::numbers::pi * m)};
    }
    coefficient[index] = field.FloorContrast() * a * field.WallTransfer(m * nu);
  }
  const std::size_t tracks = field.TrackCount();
  std::vector<ComplexValue> diffracted(tracks);
  std::vector<ComplexValue> amplitude(count);
  std::vector<ComplexValue> harmonics(count);
  for (const PupilPoint& point : points) {
    for (std::size_t index = 0; index < count; ++index) {
      const int m = static_cast<int>(index) - top;
      ComplexValue sum;
      if (coefficient[index].re != 0.0 || coefficient[index].im != 0.0) {
        field.Diffracted(point.along, point.across, m * nu, diffracted.data());
        for (const ComplexValue& value : diffracted) {
          sum = sum + value;
        }
      }
      amplitude[index] = coefficient[index] * sum;
    }
    const auto centre = static_cast<std::size_t>(top);
    amplitude[centre] =
        amplitude[centre] + field.Incident(point.along, point.across);
    // I_n += w·Σ_m A_m·conj(A_{m−n}).
    for (std::size_t n = 0; n < count; ++n) {
      ComplexValue sum;
      for (std::size_t m = n; m < count; ++m) {
        sum = sum + (amplitude[m] * Conjugate(amplitude[m - n]));
      }
      harmonics[n] = harmonics[n] + (point.weight * sum);
    }
  }
  PhasePitTrainResponse response;
  const double norm = 1.0 / field.IncidentPower();
  for (ComplexValue& value : harmonics) {
    value = norm * value;
  }
  response.harmonics = harmonics;
  response.mean = harmonics[0].re;
  response.minimum = std::numeric_limits<double>::infinity();
  response.maximum = -std::numeric_limits<double>::infinity();
  for (std::size_t j = 0; j < kTrainSamples; ++j) {
    double level = harmonics[0].re;
    for (std::size_t n = 1; n < count; ++n) {
      const SinCosValue turn = SinCosTurns(static_cast<double>(n * j) /
                                           static_cast<double>(kTrainSamples));
      level +=
          2.0 * ((harmonics[n].re * turn.cos) - (harmonics[n].im * turn.sin));
    }
    response.minimum = std::min(response.minimum, level);
    response.maximum = std::max(response.maximum, level);
  }
  return response;
}

double PredictedPhasePitHfmi(double numerical_aperture, double rim_intensity,
                             const PitCrossSection& pit) {
  const PhasePitPupilField field({.numerical_aperture = numerical_aperture,
                                  .rim_intensity = rim_intensity,
                                  .pit = pit,
                                  .aberration = ReadoutAberration{}},
                                 {0.0});
  const PhasePitTrainResponse response =
      PhasePitPeriodicResponse(field, kHfmiReferenceFrequencyPerM);
  return response.maximum - response.minimum;
}

PhasePitSpectra BuildPhasePitSpectra(const PhasePitPupilField& field,
                                     unsigned int threads,
                                     const PhasePitSpectraSettings& settings) {
  assert(settings.grid_per_unit > 0 && settings.panel_splits > 0);
  const int grid = settings.grid_per_unit;
  const std::size_t frequencies = (4 * static_cast<std::size_t>(grid)) + 1;
  const std::size_t tracks = field.TrackCount();
  const std::size_t width = tracks * frequencies;
  const auto frequency = [grid](std::size_t m) {
    return static_cast<double>(static_cast<int>(m) - (2 * grid)) /
           static_cast<double>(grid);
  };

  // Every grid frequency is a break; split panels subdivide them evenly.
  const int cuts = grid * settings.panel_splits;
  std::vector<double> breaks;
  for (int l = -cuts; l <= cuts; ++l) {
    breaks.push_back(static_cast<double>(l) / static_cast<double>(cuts));
  }
  const std::vector<PupilPoint> points = PupilPoints(
      breaks, RuleFor(settings.panel_order), RuleFor(settings.across_order));
  std::vector<ComplexValue> walls(frequencies);
  for (std::size_t m = 0; m < frequencies; ++m) {
    walls[m] = field.WallTransfer(frequency(m));
  }

  PhasePitSpectra spectra;
  spectra.spacing_per_m = field.UnitPerM() / static_cast<double>(grid);
  spectra.contrast = field.FloorContrast();
  spectra.linear.assign(tracks, std::vector<ComplexValue>(frequencies));
  HermitianMatrix bilinear(width);

  std::vector<ComplexValue> rows(kPointsPerPass * width);
  for (std::size_t first = 0; first < points.size(); first += kPointsPerPass) {
    const std::size_t pass = std::min(kPointsPerPass, points.size() - first);
    // Each pupil point's row g_ξ[k·F + m] = S(f_m)·G_k(ξ, f_m).
    ParallelForInterleaved(threads, pass, [&](std::size_t, std::size_t p) {
      const PupilPoint& point = points[first + p];
      ComplexValue* row = rows.data() + (p * width);
      std::vector<ComplexValue> values(tracks);
      for (std::size_t m = 0; m < frequencies; ++m) {
        field.Diffracted(point.along, point.across, frequency(m),
                         values.data());
        for (std::size_t k = 0; k < tracks; ++k) {
          row[(k * frequencies) + m] = walls[m] * values[k];
        }
      }
    });
    for (std::size_t p = 0; p < pass; ++p) {
      const PupilPoint& point = points[first + p];
      const ComplexValue incident =
          point.weight * Conjugate(field.Incident(point.along, point.across));
      const ComplexValue* row = rows.data() + (p * width);
      for (std::size_t k = 0; k < tracks; ++k) {
        for (std::size_t m = 0; m < frequencies; ++m) {
          spectra.linear[k][m] =
              spectra.linear[k][m] + (incident * row[(k * frequencies) + m]);
        }
      }
    }
    // B_rc += Σ_ξ w·g_ξ[r]·conj(g_ξ[c]) for c ≥ r.
    ParallelForInterleaved(threads, width, [&](std::size_t, std::size_t r) {
      ComplexValue* out = &bilinear.At(r, 0);
      for (std::size_t p = 0; p < pass; ++p) {
        const ComplexValue* row = rows.data() + (p * width);
        const ComplexValue left = points[first + p].weight * row[r];
        for (std::size_t c = r; c < width; ++c) {
          out[c] = out[c] + (left * Conjugate(row[c]));
        }
      }
    });
  }
  const double norm = 1.0 / field.IncidentPower();
  for (std::vector<ComplexValue>& transfer : spectra.linear) {
    for (ComplexValue& value : transfer) {
      value = norm * value;
    }
  }
  for (std::size_t r = 0; r < width; ++r) {
    bilinear.At(r, r) = {.re = norm * bilinear.At(r, r).re, .im = 0.0};
    for (std::size_t c = r + 1; c < width; ++c) {
      bilinear.At(r, c) = norm * bilinear.At(r, c);
      bilinear.At(c, r) = Conjugate(bilinear.At(r, c));
    }
  }

  const std::vector<std::vector<ComplexValue>> factor =
      PivotedCholesky(bilinear, kCholeskyTolerance);
  const std::vector<std::vector<ComplexValue>> leading =
      LeadingFactors(factor, settings.mode_floor);
  double largest = 0.0;
  for (const std::vector<ComplexValue>& mode : leading) {
    double energy = 0.0;
    for (const ComplexValue& value : mode) {
      energy += (value.re * value.re) + (value.im * value.im);
    }
    spectra.eigenvalues.push_back(energy);
    largest = std::max(largest, energy);
  }
  for (const std::vector<ComplexValue>& mode : leading) {
    std::vector<std::vector<ComplexValue>> parts;
    std::vector<bool> kept;
    for (std::size_t k = 0; k < tracks; ++k) {
      std::vector<ComplexValue> part(
          mode.begin() + static_cast<std::ptrdiff_t>(k * frequencies),
          mode.begin() + static_cast<std::ptrdiff_t>((k + 1) * frequencies));
      double energy = 0.0;
      for (const ComplexValue& value : part) {
        energy += (value.re * value.re) + (value.im * value.im);
      }
      kept.push_back(energy >= settings.track_part_floor * largest);
      parts.push_back(std::move(part));
    }
    spectra.modes.push_back(std::move(parts));
    spectra.mode_on_track.push_back(std::move(kept));
  }
  return spectra;
}

}  // namespace ld_creator
