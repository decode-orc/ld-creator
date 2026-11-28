/*
 * File:        readout_optics.cpp
 * Module:      optical_readout
 * Purpose:     Focus, tilt and pit cross-section in the readout transfer
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/readout_optics.h"

#include <cmath>
#include <cstddef>
#include <numbers>

#include "ld_creator/dsp/gauss_legendre.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/optical_readout/readout_transfer.h"

namespace ld_creator {

namespace {

constexpr double kMetresPerUm = 1e-6;
constexpr double kMetresPerNm = 1e-9;
constexpr double kRadiansPerMrad = 1e-3;
constexpr double kDegreesPerTurn = 360.0;

// Quadrature of AberratedTransfer: along the shift (per half lens) and
// across it. The unit tests check both against doubled orders.
constexpr std::size_t kAlongOrder = 40;
constexpr std::size_t kAcrossOrder = 32;
// Cross-track integral of ReadoutTransferModel, in t with ν_y = Y(1 − t²).
constexpr std::size_t kCrossTrackOrder = 32;
// One wall of the pit profile.
constexpr std::size_t kWallOrder = 16;

// Step of the central difference that finds the aberration's gradient at
// the pupil centre. W is smooth there, so the O(h²) error is a shift of
// the spot by far less than a nanometre.
constexpr double kGradientStep = 1e-4;

const GaussLegendreRule& AlongRule() {
  static const GaussLegendreRule rule = MakeGaussLegendreRule(kAlongOrder);
  return rule;
}
const GaussLegendreRule& AcrossRule() {
  static const GaussLegendreRule rule = MakeGaussLegendreRule(kAcrossOrder);
  return rule;
}
const GaussLegendreRule& CrossTrackRule() {
  static const GaussLegendreRule rule = MakeGaussLegendreRule(kCrossTrackOrder);
  return rule;
}
const GaussLegendreRule& WallRule() {
  static const GaussLegendreRule rule = MakeGaussLegendreRule(kWallOrder);
  return rule;
}

// ∫ over the unit disc of exp(−β·ρ²).
double PupilPower(double beta) {
  if (beta == 0.0) {
    return std::numbers::pi;
  }
  return std::numbers::pi * (-PortableExpm1(-beta)) / beta;
}

// Optical path through the plate for a ray whose direction cosine with the
// plate normal is c: d·(n·cos ψ′ − cos ψ) with sin ψ = n·sin ψ′ (Snell),
// n·cos ψ′ = √(n² − 1 + c²).
double PlatePath(double c) {
  return kSubstrateThicknessM *
         (std::sqrt((kSubstrateIndex * kSubstrateIndex) - 1.0 + (c * c)) - c);
}

}  // namespace

ReadoutAberration ReadoutAberration::FromConfig(
    const PlaybackMechanicsConfig& config) {
  return {.focus_error_m = config.focus_error_um * kMetresPerUm,
          .radial_tilt_rad = config.radial_tilt_mrad * kRadiansPerMrad,
          .tangential_tilt_rad = config.tangential_tilt_mrad * kRadiansPerMrad};
}

PupilAberration::PupilAberration(double numerical_aperture,
                                 ReadoutAberration aberration)
    : numerical_aperture_(numerical_aperture), aberration_(aberration) {
  // The normal (tan t_tangential, tan t_radial, 1), normalised, with the
  // small-angle tan t ≈ t (relative difference 3e-5 at 10 mrad, which only
  // reparametrises the tilt).
  const double along = aberration.tangential_tilt_rad;
  const double across = aberration.radial_tilt_rad;
  const double norm = std::sqrt(1.0 + (along * along) + (across * across));
  normal_[0] = along / norm;
  normal_[1] = across / norm;
  normal_[2] = 1.0 / norm;
  piston_ = Raw(0.0, 0.0);
  gradient_along_ = (Raw(kGradientStep, 0.0) - Raw(-kGradientStep, 0.0)) /
                    (2.0 * kGradientStep);
  gradient_across_ = (Raw(0.0, kGradientStep) - Raw(0.0, -kGradientStep)) /
                     (2.0 * kGradientStep);
}

double PupilAberration::Raw(double along, double across) const {
  const double na = numerical_aperture_;
  const double sine_squared = na * na * ((along * along) + (across * across));
  double w = 0.0;
  if (aberration_.focus_error_m != 0.0) {
    // A plane displaced Δz inside the substrate: n·Δz·cos θ_s, less its
    // value on axis.
    w += aberration_.focus_error_m *
         (std::sqrt((kSubstrateIndex * kSubstrateIndex) - sine_squared) -
          kSubstrateIndex);
  }
  if (aberration_.radial_tilt_rad != 0.0 ||
      aberration_.tangential_tilt_rad != 0.0) {
    const double sx = na * along;
    const double sy = na * across;
    const double sz = std::sqrt(1.0 - sine_squared);
    const double c_tilted =
        (sx * normal_[0]) + (sy * normal_[1]) + (sz * normal_[2]);
    w += PlatePath(c_tilted) - PlatePath(sz);
  }
  return w;
}

double PupilAberration::operator()(double along, double across) const {
  if (aberration_.IsNone()) {
    return 0.0;
  }
  return Raw(along, across) - piston_ - (gradient_along_ * along) -
         (gradient_across_ * across);
}

ComplexValue AberratedTransfer(double along_per_m, double across_per_m,
                               double numerical_aperture, double rim_intensity,
                               const PupilAberration& aberration) {
  const double scale = kReadoutWavelengthM / numerical_aperture;
  const double vx = along_per_m * scale;
  const double vy = across_per_m * scale;
  const double nu = std::sqrt((vx * vx) + (vy * vy));
  // Zero from the incoherent cut-off, 2 in units of NA/λ.
  if (nu >= 2.0) {
    return {};
  }
  if (nu == 0.0) {
    return {.re = 1.0, .im = 0.0};
  }
  // S11 note: β = −ln(rim intensity) (register S11.beta).
  const double beta = -PortableLog(rim_intensity);
  const double wave_number = kTwoPi / kReadoutWavelengthM;
  // Unit vectors along and across the shift.
  const double e1x = vx / nu;
  const double e1y = vy / nu;
  const double e2x = -e1y;
  const double e2y = e1x;
  const double theta_max = PortableAcos(nu / 2.0);
  const GaussLegendreRule& along_rule = AlongRule();
  const GaussLegendreRule& across_rule = AcrossRule();
  ComplexValue sum;
  for (int half = 0; half < 2; ++half) {
    for (std::size_t i = 0; i < kAlongOrder; ++i) {
      const double theta = (along_rule.nodes[i] + 1.0) * 0.5 * theta_max;
      const SinCosValue angle = SinCosRadians(theta);
      // The lens is bounded by the pupil at 0 on the far side of ν/2 and
      // by the shifted pupil on the near side.
      const double xi = half == 0 ? angle.cos : nu - angle.cos;
      const double chord = angle.sin;
      ComplexValue row;
      for (std::size_t j = 0; j < kAcrossOrder; ++j) {
        const double zeta = chord * across_rule.nodes[j];
        const double px = (xi * e1x) + (zeta * e2x);
        const double py = (xi * e1y) + (zeta * e2y);
        const double qx = px - vx;
        const double qy = py - vy;
        const double amplitude = PortableExp(
            -0.5 * beta * ((px * px) + (py * py) + (qx * qx) + (qy * qy)));
        const double phase =
            wave_number * (aberration(px, py) - aberration(qx, qy));
        const SinCosValue rotor = SinCosRadians(phase);
        row = row + ((across_rule.weights[j] * amplitude) *
                     ComplexValue{.re = rotor.cos, .im = rotor.sin});
      }
      // dξ = sin θ dθ; the chord's Jacobian is its half-length.
      sum = sum + ((along_rule.weights[i] * angle.sin * chord) * row);
    }
  }
  return (0.5 * theta_max / PupilPower(beta)) * sum;
}

double OptimumPitDepthM() {
  return kReadoutWavelengthM / (4.0 * kSubstrateIndex);
}

double MasterPitDepthNm(const DiscReplicatorConfig& config) {
  constexpr double kNmPerMetre = 1e9;
  return config.pit_depth_nm.value_or(OptimumPitDepthM() * kNmPerMetre);
}

std::optional<PitCrossSection> PitCrossSectionFromConfig(
    const DiscReplicatorConfig& config) {
  if (!config.pit_width_um) {
    return std::nullopt;
  }
  const double depth =
      MasterPitDepthNm(config) * kMetresPerNm * config.depth_transfer;
  const SinCosValue wall = SinCosTurns(config.wall_angle_deg / kDegreesPerTurn);
  // The floor's round-trip phase against the land: φ = 4π·n·d/λ.
  return PitCrossSection{.width_m = *config.pit_width_um * kMetresPerUm,
                         .wall_run_m = depth * wall.sin / wall.cos,
                         .floor_phase_rad = 4.0 * std::numbers::pi *
                                            kSubstrateIndex * depth /
                                            kReadoutWavelengthM};
}

double PitDepthContrast(double floor_phase_rad) {
  return 0.5 * (1.0 - CosTurns(floor_phase_rad / kTwoPi));
}

double WallContrast(const PitCrossSection& pit, double depth_fraction) {
  return PitDepthContrast(pit.floor_phase_rad * depth_fraction) /
         PitDepthContrast(pit.floor_phase_rad);
}

double CrossTrackSpectrum(const PitCrossSection& pit, double across_per_m) {
  const double half_floor = 0.5 * (pit.width_m - pit.wall_run_m);
  // The flat floor: 2∫₀^a cos(2πνy) dy.
  double floor = 0.0;
  if (across_per_m == 0.0) {
    floor = 2.0 * half_floor;
  } else {
    floor =
        SinTurns(across_per_m * half_floor) / (std::numbers::pi * across_per_m);
  }
  if (pit.wall_run_m == 0.0) {
    return floor;
  }
  // The two walls, from depth fraction 1 at y = a to 0 at y = a + s.
  const GaussLegendreRule& rule = WallRule();
  double walls = 0.0;
  for (std::size_t i = 0; i < kWallOrder; ++i) {
    const double f = 0.5 * (rule.nodes[i] + 1.0);
    const double y = half_floor + (pit.wall_run_m * (1.0 - f));
    walls +=
        rule.weights[i] * WallContrast(pit, f) * CosTurns(across_per_m * y);
  }
  // Both walls; the node map's Jacobian is s/2.
  return floor + (2.0 * 0.5 * pit.wall_run_m * walls);
}

double AlongTrackWallTransfer(const PitCrossSection& pit, double along_per_m) {
  const double s = pit.wall_run_m;
  if (s == 0.0) {
    return 1.0;
  }
  // r(u) = WallContrast(u/s + ½) on [−s/2, s/2]; r′ in closed form.
  const double phi = pit.floor_phase_rad;
  const double norm = 1.0 - CosTurns(phi / kTwoPi);
  const GaussLegendreRule& rule = WallRule();
  double sum = 0.0;
  for (std::size_t i = 0; i < kWallOrder; ++i) {
    const double f = 0.5 * (rule.nodes[i] + 1.0);
    const double u = s * (f - 0.5);
    const double slope = phi * SinTurns(phi * f / kTwoPi) / (s * norm);
    sum += rule.weights[i] * slope * CosTurns(along_per_m * u);
  }
  return 0.5 * s * sum;
}

ReadoutTransferModel::ReadoutTransferModel(double numerical_aperture,
                                           double rim_intensity,
                                           std::optional<PitCrossSection> pit,
                                           ReadoutAberration aberration,
                                           double cross_track_offset_m)
    : numerical_aperture_(numerical_aperture),
      rim_intensity_(rim_intensity),
      // The incoherent cut-off 2·NA/λ.
      cutoff_per_m_(2.0 * numerical_aperture / kReadoutWavelengthM),
      pit_(pit),
      aberration_(aberration),
      cross_track_offset_m_(cross_track_offset_m),
      pupil_(numerical_aperture, aberration) {}

ComplexValue ReadoutTransferModel::TwoDimensional(double along_per_m,
                                                  double across_per_m) const {
  if (aberration_.IsNone()) {
    // The unaberrated transfer is radially symmetric (S11 note,
    // "Assumptions").
    return {.re = ReadoutTransfer(std::sqrt((along_per_m * along_per_m) +
                                            (across_per_m * across_per_m)),
                                  numerical_aperture_, rim_intensity_,
                                  kReadoutWavelengthM),
            .im = 0.0};
  }
  ComplexValue h = AberratedTransfer(
      along_per_m, across_per_m, numerical_aperture_, rim_intensity_, pupil_);
  if (aberration_.IsSymmetricAlongTrack() && across_per_m == 0.0) {
    // Zero by symmetry; the quadrature leaves rounding.
    h.im = 0.0;
  }
  return h;
}

ComplexValue ReadoutTransferModel::operator()(double along_per_m) const {
  const double along = std::abs(along_per_m);
  if (along >= cutoff_per_m_) {
    return {};
  }
  if (!pit_) {
    ComplexValue h = TwoDimensional(along, 0.0);
    // H(−ν) = H(ν)*: the spot's intensity is real.
    if (along_per_m < 0.0) {
      h = Conjugate(h);
    }
    return h;
  }
  // ∫_{−Y}^{Y} H₂(ν, ν_y)·Q(ν_y) dν_y with Q even, ν_y = Y(1 − t²).
  const double reach =
      std::sqrt((cutoff_per_m_ * cutoff_per_m_) - (along * along));
  const GaussLegendreRule& rule = CrossTrackRule();
  ComplexValue sum;
  for (std::size_t i = 0; i < kCrossTrackOrder; ++i) {
    const double t = 0.5 * (rule.nodes[i] + 1.0);
    const double across = reach * (1.0 - (t * t));
    // H₂(ν, ν_y) + H₂(ν, −ν_y). A spot symmetric along the track makes
    // the pair 2·Re H₂; one symmetric across it (no radial tilt) makes the
    // two equal (S11 note, "Aberrations").
    ComplexValue pair;
    const ComplexValue upper = TwoDimensional(along, across);
    if (cross_track_offset_m_ == 0.0) {
      if (aberration_.IsSymmetricAlongTrack()) {
        pair = {.re = 2.0 * upper.re, .im = 0.0};
      } else if (aberration_.radial_tilt_rad == 0.0) {
        pair = 2.0 * upper;
      } else {
        pair = upper + TwoDimensional(along, -across);
      }
    } else {
      // The offset track: H₂(ν, ν_y)·e^(iθ) + H₂(ν, −ν_y)·e^(−iθ),
      // θ = 2π·ν_y·y₀. Along-track symmetry makes H₂(ν, −ν_y) = H₂(ν, ν_y)*,
      // so the pair is 2·Re(H₂·e^(iθ)); across-track symmetry makes it
      // 2·cos θ·H₂.
      const SinCosValue rotor = SinCosTurns(across * cross_track_offset_m_);
      const ComplexValue turn{.re = rotor.cos, .im = rotor.sin};
      if (aberration_.IsSymmetricAlongTrack()) {
        pair = {.re = 2.0 * (upper * turn).re, .im = 0.0};
      } else if (aberration_.radial_tilt_rad == 0.0) {
        pair = (2.0 * rotor.cos) * upper;
      } else {
        pair =
            (upper * turn) + (TwoDimensional(along, -across) * Conjugate(turn));
      }
    }
    // dν_y = 2Yt dt; the node map's Jacobian is ½.
    sum = sum + ((rule.weights[i] * 0.5 * 2.0 * reach * t *
                  CrossTrackSpectrum(*pit_, across)) *
                 pair);
  }
  ComplexValue h = AlongTrackWallTransfer(*pit_, along) * sum;
  if (aberration_.IsSymmetricAlongTrack()) {
    h.im = 0.0;
  }
  if (along_per_m < 0.0) {
    h = Conjugate(h);
  }
  return h;
}

double PredictedHfmi(double numerical_aperture, double rim_intensity,
                     const PitCrossSection& pit) {
  const ReadoutTransferModel reference(numerical_aperture, rim_intensity, pit,
                                       ReadoutAberration{});
  return PitDepthContrast(pit.floor_phase_rad) * 4.0 / std::numbers::pi *
         Magnitude(reference(kHfmiReferenceFrequencyPerM));
}

}  // namespace ld_creator
