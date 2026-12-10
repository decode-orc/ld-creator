// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Simon Inns
//
// Development probe: renders pit trains through ld-creator's phase-pit
// readout at any of its discretisations, for scripts/phase_pit_convergence.py
// (validation plan Task 2.3). Not part of the build; compiled against
// build/libld_creator_core.a by that script. One run per case and settings:
//
//   phase_pit_convergence CASE [KEY=VALUE]...
//
// CASE is w04, w06 or w08 (0.4, 0.6, 0.8 µm pits, 45° walls, one track),
// focus (1.0 µm pit, wall run 0.1 µm, 1 µm focus error, 7 mrad tangential
// tilt, one track) or neighbours (0.6 µm, 45° walls, both neighbouring
// tracks carrying the same pattern). The keys override the discretisations
// (defaults are the model's):
//
//   theta, across, splits, grid, modefloor, trackfloor PhasePitSpectraSettings
//   chord, qtable                                        PhasePitFieldSettings
//   ipp, core, taper                                     PhasePitKernelSettings
//   train_theta, train_across                            PhasePitTrainSettings
//
// The single-track cases render 300 µm of a 50 %-duty train at 350, 600 and
// 802 pits/mm at 10.3577 m/s, as tests/unit/test_phase_pit_readout.cpp
// does, and fit the mean and the first two harmonics jointly by least
// squares over a whole number of periods 40 µm clear of the ends. The
// neighbours case renders the unit test's spiral (2 mm, 8796 periods per
// turn, three turns, 50 m/s) with and without the neighbours and fits the
// difference's fundamental and mean on the middle turn. Each also prints
// PhasePitPeriodicResponse's harmonics, the reference the tests use.
// Output: one JSON object on stdout.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/phase_pit_renderer.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"
#include "ntsc_constants.h"

using namespace ld_creator;

namespace {

constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
constexpr double kPitch = 1.6667e-6;
constexpr double kInnerSpeed = 10.3577;
constexpr double kTrainLength = 300e-6;
constexpr double kClear = 40e-6;
constexpr unsigned int kThreads = 32;

class ConstantSpeed final : public ISpotTrajectory {
 public:
  explicit ConstantSpeed(double speed) : speed_(speed) {}
  double ArcLengthAt(double tau) const override { return speed_ * tau; }
  double SpeedAt(double) const override { return speed_; }
  double TimeAtArcLength(double x) const override { return x / speed_; }

 private:
  double speed_;
};

struct Settings {
  PhasePitFieldSettings field;
  PhasePitSpectraSettings spectra;
  PhasePitKernelSettings kernel;
  PhasePitTrainSettings train;
};

Settings Parse(int argc, char** argv) {
  Settings s;
  for (int i = 2; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto eq = arg.find('=');
    if (eq == std::string::npos) {
      throw std::invalid_argument("expected KEY=VALUE: " + arg);
    }
    const std::string key = arg.substr(0, eq);
    const std::string value = arg.substr(eq + 1);
    const double v = std::stod(value);
    const auto n = static_cast<std::size_t>(std::llround(v));
    if (key == "theta")
      s.spectra.panel_order = n;
    else if (key == "across")
      s.spectra.across_order = n;
    else if (key == "splits")
      s.spectra.panel_splits = static_cast<int>(n);
    else if (key == "grid")
      s.spectra.grid_per_unit = static_cast<int>(n);
    else if (key == "modefloor")
      s.spectra.mode_floor = v;
    else if (key == "trackfloor")
      s.spectra.track_part_floor = v;
    else if (key == "chord")
      s.field.chord_order = n;
    else if (key == "qtable")
      s.field.spectrum_per_unit = static_cast<int>(n);
    else if (key == "ipp")
      s.kernel.intervals_per_period = n;
    else if (key == "core")
      s.kernel.window_core_intervals = n;
    else if (key == "taper")
      s.kernel.window_taper_intervals = n;
    else if (key == "train_theta")
      s.train.panel_order = n;
    else if (key == "train_across")
      s.train.across_order = n;
    else
      throw std::invalid_argument("unknown key: " + key);
  }
  return s;
}

PitCrossSection Pit(double width_um, double wall_run_um) {
  return {.width_m = width_um * 1e-6,
          .wall_run_m = wall_run_um * 1e-6,
          .floor_phase_rad = std::numbers::pi};
}

DiscCutterConfig Cutter(double radius_mm) {
  DiscCutterConfig config;
  config.format = DiscFormat::kCav;
  config.start_radius_mm = radius_mm;
  config.track_pitch_um = kPitch * 1e6;
  return config;
}

struct Readout {
  PhasePitSpectra spectra;
  std::vector<PhasePitTrackKernels> kernels;
  std::vector<PhasePitTrack> tracks;

  Readout(const PhasePitPupilField& field, const std::vector<int>& turns,
          const Settings& s)
      : spectra(BuildPhasePitSpectra(field, kThreads, s.spectra)) {
    kernels.reserve(turns.size());
    for (std::size_t k = 0; k < turns.size(); ++k) {
      kernels.push_back(MakePhasePitTrackKernels(spectra, k, s.kernel));
      tracks.push_back({.bank = &kernels.back().bank,
                        .mode_of = kernels.back().mode_of,
                        .mean = kernels.back().mean,
                        .turns = turns[k]});
    }
  }
};

std::vector<double> Render(const Readout& readout,
                           const CuttingTrajectory& cutting, double speed,
                           double length,
                           const std::vector<ScanBlock>& blocks) {
  const ConstantSpeed spot(speed);
  const auto samples =
      static_cast<std::int64_t>(std::floor(length / speed * kReadoutRateHz));
  PhasePitRenderer renderer(
      readout.tracks, readout.spectra.modes.size(), readout.spectra.contrast,
      &cutting, &spot, {.sample_count = samples, .end_arc_length_m = length},
      std::nullopt, kThreads);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block : blocks) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  return levels;
}

// As tests/support/pit_train.h: a 50 % train starting on a pit.
std::vector<ScanBlock> PitTrain(double period, double length, double speed) {
  std::vector<ScanBlock> blocks;
  ScanBlock block;
  EdgePolarity polarity = EdgePolarity::kPitEnd;
  for (double x = 0.25 * period; x < length; x += 0.5 * period) {
    block.edges.push_back(
        PitEdge{.arc_length_m = x, .radius_m = 0.0, .polarity = polarity});
    polarity = polarity == EdgePolarity::kPitEnd ? EdgePolarity::kPitStart
                                                 : EdgePolarity::kPitEnd;
    if (block.edges.size() == 50) {
      block.complete_until_s = x / speed;
      block.complete_until_m = x;
      blocks.push_back(block);
      block = ScanBlock{};
    }
  }
  block.complete_until_s = length / speed;
  block.complete_until_m = length;
  blocks.push_back(block);
  return blocks;
}

// Least squares y ≈ c₀ + Σ_{h=1,2} (a_h cos hωt + b_h sin hωt) by the 5×5
// normal equations (Gaussian elimination with partial pivoting).
std::vector<double> FitHarmonics(const std::vector<double>& y,
                                 const std::vector<double>& phase_turns,
                                 int harmonics) {
  const std::size_t n = 1 + 2 * static_cast<std::size_t>(harmonics);
  std::vector<double> a(n * n, 0.0);
  std::vector<double> rhs(n, 0.0);
  std::vector<double> basis(n);
  for (std::size_t i = 0; i < y.size(); ++i) {
    basis[0] = 1.0;
    for (int h = 1; h <= harmonics; ++h) {
      const double angle = 2.0 * std::numbers::pi * h * phase_turns[i];
      basis[2 * h - 1] = std::cos(angle);
      basis[2 * h] = std::sin(angle);
    }
    for (std::size_t r = 0; r < n; ++r) {
      rhs[r] += basis[r] * y[i];
      for (std::size_t c = 0; c < n; ++c) {
        a[r * n + c] += basis[r] * basis[c];
      }
    }
  }
  for (std::size_t col = 0; col < n; ++col) {
    std::size_t pivot = col;
    for (std::size_t r = col + 1; r < n; ++r) {
      if (std::abs(a[r * n + col]) > std::abs(a[pivot * n + col])) pivot = r;
    }
    for (std::size_t c = 0; c < n; ++c)
      std::swap(a[col * n + c], a[pivot * n + c]);
    std::swap(rhs[col], rhs[pivot]);
    for (std::size_t r = col + 1; r < n; ++r) {
      const double f = a[r * n + col] / a[col * n + col];
      for (std::size_t c = col; c < n; ++c) a[r * n + c] -= f * a[col * n + c];
      rhs[r] -= f * rhs[col];
    }
  }
  std::vector<double> x(n);
  for (std::size_t r = n; r-- > 0;) {
    double sum = rhs[r];
    for (std::size_t c = r + 1; c < n; ++c) sum -= a[r * n + c] * x[c];
    x[r] = sum / a[r * n + r];
  }
  return x;
}

void PrintHarmonic(const char* name, ComplexValue amplitude,
                   bool comma = true) {
  std::printf("\"%s\": [%.17g, %.17g]%s", name, amplitude.re, amplitude.im,
              comma ? ", " : "");
}

void SingleTrack(const PhasePitOptics& optics, const Settings& s) {
  const CuttingTrajectory cutting(Cutter(55.0), NtscTiming());
  const PhasePitPupilField field(optics, {0.0}, s.field);
  const Readout readout(field, {0}, s);
  std::printf("{\"modes\": %zu, \"trains\": [", readout.spectra.modes.size());
  bool first = true;
  for (const double pits_per_mm : {350.0, 600.0, 802.0}) {
    const double period = 1e-3 / pits_per_mm;
    const std::vector<double> levels =
        Render(readout, cutting, kInnerSpeed, kTrainLength,
               PitTrain(period, kTrainLength, kInnerSpeed));
    // A whole number of periods, 40 µm clear of each end.
    const double per_period = kReadoutRateHz * period / kInnerSpeed;
    const auto skip =
        static_cast<std::size_t>(kClear / kInnerSpeed * kReadoutRateHz);
    const auto count = static_cast<std::size_t>(std::round(
        std::floor(static_cast<double>(levels.size() - 2 * skip) / per_period) *
        per_period));
    std::vector<double> y;
    std::vector<double> turns;
    for (std::size_t n = skip; n < skip + count; ++n) {
      y.push_back(levels[n]);
      turns.push_back(static_cast<double>(n) / kReadoutRateHz * kInnerSpeed /
                      period);
    }
    const std::vector<double> fit = FitHarmonics(y, turns, 2);
    const PhasePitTrainResponse response =
        PhasePitPeriodicResponse(field, 1.0 / period, s.train);
    const auto peak = [&](std::size_t n) {
      return n < response.harmonics.size() ? 2.0 * response.harmonics[n]
                                           : ComplexValue{};
    };
    std::printf("%s{\"pits_per_mm\": %.0f, \"mean\": %.17g, ",
                first ? "" : ", ", pits_per_mm, fit[0]);
    PrintHarmonic("first", {.re = fit[1], .im = fit[2]});
    PrintHarmonic("second", {.re = fit[3], .im = fit[4]});
    std::printf("\"ref_mean\": %.17g, ", response.mean);
    PrintHarmonic("ref_first", peak(1));
    PrintHarmonic("ref_second", peak(2), false);
    std::printf("}");
    first = false;
  }
  std::printf("]}\n");
}

// The unit test's spiral: every revolution carries the same pattern at the
// same angle, read with and without both neighbours.
void Neighbours(const PhasePitOptics& optics, const Settings& s) {
  constexpr double kRadiusMm = 2.0;
  constexpr int kPeriodsPerTurn = 8796;
  constexpr double kSpeed = 50.0;
  const CuttingTrajectory cutting(Cutter(kRadiusMm), NtscTiming());
  const double turns = 3.0;
  std::vector<ScanBlock> blocks;
  {
    ScanBlock block;
    EdgePolarity polarity = EdgePolarity::kPitEnd;
    for (double k = 0.25; k < turns * kPeriodsPerTurn; k += 0.5) {
      const double t = k / (kPeriodsPerTurn * ntsc::kFrameRateHz);
      block.edges.push_back(PitEdge{.arc_length_m = cutting.ArcLengthAt(t),
                                    .radius_m = cutting.RadiusAt(t),
                                    .polarity = polarity});
      polarity = polarity == EdgePolarity::kPitEnd ? EdgePolarity::kPitStart
                                                   : EdgePolarity::kPitEnd;
      if (block.edges.size() == 97) {
        block.complete_until_s = block.edges.back().arc_length_m / kSpeed;
        block.complete_until_m = block.edges.back().arc_length_m;
        blocks.push_back(block);
        block = ScanBlock{};
      }
    }
    block.complete_until_s =
        cutting.ArcLengthAt(turns / ntsc::kFrameRateHz) / kSpeed;
    block.complete_until_m = cutting.ArcLengthAt(turns / ntsc::kFrameRateHz);
    blocks.push_back(block);
  }
  const double length = cutting.ArcLengthAt(turns / ntsc::kFrameRateHz);
  const PhasePitPupilField alone_field(optics, {0.0}, s.field);
  const PhasePitPupilField together_field(optics, {0.0, -kPitch, kPitch},
                                          s.field);
  const Readout alone_readout(alone_field, {0}, s);
  const Readout together_readout(together_field, {0, -1, 1}, s);
  const std::vector<double> alone =
      Render(alone_readout, cutting, kSpeed, length, blocks);
  const std::vector<double> together =
      Render(together_readout, cutting, kSpeed, length, blocks);

  const double r = cutting.RadiusAt(1.5 / ntsc::kFrameRateHz);
  const double revolution = 2.0 * std::numbers::pi * r;
  const auto per_turn =
      static_cast<std::size_t>(revolution / kSpeed * kReadoutRateHz);
  std::vector<double> difference;
  std::vector<double> alone_middle;
  std::vector<double> positions;
  for (std::size_t n = per_turn + (per_turn / 10);
       n < (2 * per_turn) - (per_turn / 10); ++n) {
    const double x = static_cast<double>(n) / kReadoutRateHz * kSpeed;
    positions.push_back(cutting.TimeAtArcLength(x) * ntsc::kFrameRateHz *
                        kPeriodsPerTurn);
    difference.push_back(together[n] - alone[n]);
    alone_middle.push_back(alone[n]);
  }
  // As the unit test: the mean is the plain average, the crosstalk the
  // fundamental of the difference.
  double mean = 0.0;
  for (const double value : difference) mean += value;
  mean /= static_cast<double>(difference.size());
  const std::vector<double> fit = FitHarmonics(difference, positions, 1);
  const std::vector<double> alone_fit =
      FitHarmonics(alone_middle, positions, 1);
  const double frequency = kPeriodsPerTurn / revolution;
  const PhasePitTrainResponse one =
      PhasePitPeriodicResponse(alone_field, frequency, s.train);
  const PhasePitTrainResponse three =
      PhasePitPeriodicResponse(together_field, frequency, s.train);
  std::printf("{\"modes\": %zu, \"modes_alone\": %zu, \"mean_change\": %.17g, ",
              together_readout.spectra.modes.size(),
              alone_readout.spectra.modes.size(), mean);
  PrintHarmonic("crosstalk", {.re = fit[1], .im = fit[2]});
  PrintHarmonic("alone_first", {.re = alone_fit[1], .im = alone_fit[2]});
  std::printf("\"ref_mean_change\": %.17g, ", three.mean - one.mean);
  PrintHarmonic("ref_crosstalk", 2.0 * (three.harmonics[1] - one.harmonics[1]));
  PrintHarmonic("ref_alone_first", 2.0 * one.harmonics[1], false);
  std::printf("}\n");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s CASE [KEY=VALUE]...\n", argv[0]);
    return 2;
  }
  try {
    const Settings s = Parse(argc, argv);
    const std::string name = argv[1];
    const auto optics = [](PitCrossSection pit,
                           ReadoutAberration aberration = {}) {
      return PhasePitOptics{.numerical_aperture = kNa,
                            .rim_intensity = kRim,
                            .pit = pit,
                            .aberration = aberration};
    };
    if (name == "w04") {
      SingleTrack(optics(Pit(0.4, 0.104)), s);
    } else if (name == "w06") {
      SingleTrack(optics(Pit(0.6, 0.104)), s);
    } else if (name == "w08") {
      SingleTrack(optics(Pit(0.8, 0.104)), s);
    } else if (name == "focus") {
      SingleTrack(optics(Pit(1.0, 0.1), {.focus_error_m = 1.0e-6,
                                         .radial_tilt_rad = 0.0,
                                         .tangential_tilt_rad = 7e-3}),
                  s);
    } else if (name == "neighbours") {
      Neighbours(optics(Pit(0.6, 0.104)), s);
    } else {
      throw std::invalid_argument("unknown case: " + name);
    }
  } catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
  return 0;
}
