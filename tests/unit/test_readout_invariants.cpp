/*
 * File:        test_readout_invariants.cpp
 * Module:      tests
 * Purpose:     Property tests of the linear and phase-pit readouts on
 *              seeded random pit patterns
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

// The invariants of S11's two readout models (S11 note, "Verification";
// validation plan Task 2.2), each checked on 100 seeded FM-like and
// EFM-like pit patterns at the round-trip parameters and at the edges of
// the parameter register's ranges:
//
//   - passivity: the photocurrent stays in [0, 1];
//   - shift equivariance and, for a spot symmetric along the track, time
//     reversal;
//   - speed and length scaling;
//   - the limits of a shallow pit, a narrow pit and a pit wider than the
//     spot, and the correspondence between the models (contrast 4m);
//   - continuity in the parameters.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numbers>
#include <optional>
#include <thread>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/complex_value.h"
#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/phase_pit_renderer.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

// Round-trip parameters: the IEC §11 reference optics, CAV at 55 mm
// (2π · 55 mm · 30000/1001 Hz) and at 145 mm, the round trip's pitch.
constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
constexpr double kInnerSpeed = 10.3577;
constexpr double kOuterSpeed = 27.303;
constexpr double kPitch = 1.6667e-6;
constexpr double kOptimumPhase = std::numbers::pi;

constexpr int kPatternCount = 100;
// Each pattern's record, about 60 µm: three linear kernel windows.
constexpr double kRecordM = 60e-6;

// ---------------------------------------------------------------------------
// Seeded random pit patterns.

// SplitMix64 (Steele, Lea & Flood 2014): the same stream on every host,
// unlike the standard library's distributions.
class Random {
 public:
  explicit Random(std::uint64_t seed) : state_(seed) {}

  std::uint64_t Next() {
    state_ += 0x9e3779b97f4a7c15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31U);
  }
  // Uniform in [0, 1).
  double Uniform() { return static_cast<double>(Next() >> 11U) * 0x1.0p-53; }
  double Between(double low, double high) {
    return low + ((high - low) * Uniform());
  }
  int Integer(int low, int high) {
    return low + static_cast<int>(Next() %
                                  static_cast<std::uint64_t>(high - low + 1));
  }

 private:
  std::uint64_t state_;
};

// A record of pit edges on [0, length_m), read at speed `speed` for
// `samples` samples at Fr, with length_m = speed · samples / Fr, so that
// sample n reads arc length speed · n / Fr.
struct Pattern {
  std::vector<PitEdge> edges;
  double length_m = 0.0;
  double speed = 0.0;
  std::int64_t samples = 0;
  // Edges per D7 block.
  std::size_t block = 1;
};

// The recorder's carrier and slice level on each standard (S5–S7 notes and
// their PAL sections).
struct RecorderBand {
  // The random walk's range, sync tip to white, and the range of a cycle
  // out to the pre-emphasis excursions.
  double low_hz;
  double high_hz;
  double excursion_low_hz;
  double excursion_high_hz;
  // The analogue audio subcarriers and their level in s; a pattern with EFM
  // has them only where the standard records both (IEC 60856 Amendment 2
  // 13.4: PAL does not).
  double subcarrier_i_hz;
  double subcarrier_ii_hz;
  bool subcarriers_with_efm;
};

// NTSC: sync tip to white 7.6–9.3 MHz (IEC 60857-1986 9.2), excursions
// 6.5–12.15 MHz, subcarriers 2.3 and 2.8 MHz. PAL: 6.757–7.9 MHz (IEC
// 60856-1986 9.2), the pilot burst's lowest carrier 5.39 MHz to the
// 12.36 MHz excursion, subcarriers 43.75 fH and 68.25 fH.
constexpr RecorderBand kNtscBand{7.6e6,      9.3e6,    6.5e6, 12.15e6,
                                 2.301136e6, 2.8125e6, true};
constexpr RecorderBand kPalBand{6.757e6,   7.9e6,      5.39e6, 12.36e6,
                                683593.75, 1066406.25, false};

// The same radius read at 25 rev/s in place of 30000/1001: CAV 55 mm is
// 8.6394 m/s, 145 mm 22.777 m/s.
double PalSpeed(double ntsc_speed) {
  return ntsc_speed * 25.0 * 1001.0 / 30000.0;
}

// The recorder's pit/land runs (S5–S7 notes): pits where cos φ(t) > s(t).
// The carrier's instantaneous frequency is a random walk over sync tip to
// white, with now and then one cycle out to the pre-emphasis excursions
// (RecorderBand). s is the two audio subcarriers (0.065 each) and, for
// EFM-like patterns, the EFM: ±0.7, held for 3T–11T at T = 1/4.3218 MHz,
// which takes |s| to 0.83 (S6 note, "EFM level"). A pit then lasts
// arccos(s)/π of the cycle: 19–81 % with EFM, 46–54 % without.
Pattern MakePattern(std::uint64_t seed, double speed, double record_m,
                    const RecorderBand& band = kNtscBand) {
  Random random(seed);
  const bool efm = (seed % 2) == 1;
  Pattern pattern;
  pattern.speed = speed;
  pattern.samples = std::llround(record_m / speed * kReadoutRateHz);
  const double duration = static_cast<double>(pattern.samples) / kReadoutRateHz;
  pattern.length_m = speed * duration;
  pattern.block = static_cast<std::size_t>(random.Integer(1, 40));

  const double subcarrier_level =
      efm && !band.subcarriers_with_efm ? 0.0 : 0.065;
  constexpr double kEfmLevel = 0.7;
  constexpr double kEfmBit = 1.0 / 4.3218e6;
  const double phase_i = random.Between(0.0, 1.0);
  const double phase_ii = random.Between(0.0, 1.0);
  double efm_value = random.Uniform() < 0.5 ? -kEfmLevel : kEfmLevel;
  double efm_until = random.Between(0.0, 11.0) * kEfmBit;

  double frequency = random.Between(band.low_hz, band.high_hz);
  // Start part-way into a cycle, on a pit or a land.
  double t = -random.Between(0.0, 1.0 / frequency);
  EdgePolarity next =
      random.Uniform() < 0.5 ? EdgePolarity::kPitEnd : EdgePolarity::kPitStart;
  while (t < duration) {
    frequency += random.Between(-0.25e6, 0.25e6);
    frequency = std::clamp(frequency, band.low_hz, band.high_hz);
    double cycle_frequency = frequency;
    if (random.Uniform() < 0.03) {
      cycle_frequency =
          random.Between(band.excursion_low_hz, band.excursion_high_hz);
    }
    if (efm && t >= efm_until) {
      efm_value = -efm_value;
      efm_until = t + (random.Integer(3, 11) * kEfmBit);
    }
    const double s = (subcarrier_level *
                      (std::sin(2.0 * std::numbers::pi *
                                ((band.subcarrier_i_hz * t) + phase_i)) +
                       std::sin(2.0 * std::numbers::pi *
                                ((band.subcarrier_ii_hz * t) + phase_ii)))) +
                     (efm ? efm_value : 0.0);
    const double pit = std::acos(s) / std::numbers::pi / cycle_frequency;
    const double land = 1.0 / cycle_frequency - pit;
    // One run, then the other.
    for (int half = 0; half < 2; ++half) {
      t += next == EdgePolarity::kPitEnd ? pit : land;
      if (t > 0.0 && t < duration) {
        pattern.edges.push_back(
            {.arc_length_m = speed * t, .radius_m = 0.0, .polarity = next});
      }
      next = next == EdgePolarity::kPitEnd ? EdgePolarity::kPitStart
                                           : EdgePolarity::kPitEnd;
    }
  }
  return pattern;
}

std::vector<Pattern> Patterns(double speed, std::uint64_t family,
                              double record_m = kRecordM,
                              const RecorderBand& band = kNtscBand) {
  std::vector<Pattern> patterns;
  for (int k = 0; k < kPatternCount; ++k) {
    patterns.push_back(
        MakePattern((family * 1000U) + static_cast<std::uint64_t>(k), speed,
                    record_m, band));
  }
  return patterns;
}

// PAL patterns at the PAL speed of the same radius, from their own seeds.
std::vector<Pattern> PalPatterns(double ntsc_speed, std::uint64_t family) {
  return Patterns(PalSpeed(ntsc_speed), family + 100U, kRecordM, kPalBand);
}

EdgePolarity Opposite(EdgePolarity polarity) {
  return polarity == EdgePolarity::kPitEnd ? EdgePolarity::kPitStart
                                           : EdgePolarity::kPitEnd;
}

// Every edge moved `shift_m` along the track, and the record's end with it.
Pattern Shifted(const Pattern& pattern, double shift_m) {
  Pattern shifted = pattern;
  for (PitEdge& edge : shifted.edges) {
    edge.arc_length_m += shift_m;
  }
  shifted.length_m += shift_m;
  return shifted;
}

// The track read backwards: x → L − x, so each pit start becomes an end.
Pattern Reversed(const Pattern& pattern) {
  Pattern reversed = pattern;
  reversed.edges.clear();
  for (auto it = pattern.edges.rbegin(); it != pattern.edges.rend(); ++it) {
    reversed.edges.push_back(
        {.arc_length_m = pattern.length_m - it->arc_length_m,
         .radius_m = 0.0,
         .polarity = Opposite(it->polarity)});
  }
  return reversed;
}

// Pits and lands exchanged.
Pattern Complement(const Pattern& pattern) {
  Pattern complement = pattern;
  for (PitEdge& edge : complement.edges) {
    edge.polarity = Opposite(edge.polarity);
  }
  return complement;
}

// Every length × `factor` and the speed with it: the same playback times.
Pattern Stretched(const Pattern& pattern, double factor) {
  Pattern stretched = pattern;
  for (PitEdge& edge : stretched.edges) {
    edge.arc_length_m *= factor;
  }
  stretched.length_m *= factor;
  stretched.speed *= factor;
  return stretched;
}

// x_s(τ) = x₀ + v·τ.
class OffsetTrajectory final : public ISpotTrajectory {
 public:
  OffsetTrajectory(double speed, double offset_m)
      : speed_(speed), offset_m_(offset_m) {}
  [[nodiscard]] double ArcLengthAt(double tau) const override {
    return offset_m_ + (speed_ * tau);
  }
  [[nodiscard]] double SpeedAt(double /*tau*/) const override { return speed_; }
  [[nodiscard]] double TimeAtArcLength(double x) const override {
    return (x - offset_m_) / speed_;
  }

 private:
  double speed_;
  double offset_m_;
};

std::vector<ScanBlock> Blocks(const Pattern& pattern,
                              const ISpotTrajectory& spot) {
  std::vector<ScanBlock> blocks;
  ScanBlock block;
  for (const PitEdge& edge : pattern.edges) {
    block.edges.push_back(edge);
    if (block.edges.size() == pattern.block) {
      block.complete_until_s = spot.TimeAtArcLength(edge.arc_length_m);
      block.complete_until_m = edge.arc_length_m;
      blocks.push_back(block);
      block = ScanBlock{};
    }
  }
  block.complete_until_s = spot.TimeAtArcLength(pattern.length_m);
  block.complete_until_m = pattern.length_m;
  blocks.push_back(block);
  return blocks;
}

const CuttingTrajectory& Cutting() {
  static const CuttingTrajectory cutting(
      [] {
        DiscCutterConfig config;
        config.format = DiscFormat::kCav;
        config.start_radius_mm = 55.0;
        config.track_pitch_um = kPitch * 1e6;
        return config;
      }(),
      NtscTiming());
  return cutting;
}

// Threads for each phase-pit spectra build; Build() runs the builds of a
// test side by side.
constexpr unsigned int kBuildThreads = 2;

// ---------------------------------------------------------------------------
// The two models.

PitCrossSection Section(double width_m, double wall_run_m, double phase) {
  return {
      .width_m = width_m, .wall_run_m = wall_run_m, .floor_phase_rad = phase};
}

// A pit of the S9 geometry: width at half depth, wall angle and pressed
// depth (S9 note, "Pit geometry"; φ = 4π·n·d/λ).
PitCrossSection Pit(double width_um, double wall_angle_deg, double depth_m) {
  return Section(
      width_um * 1e-6,
      depth_m * std::tan(wall_angle_deg * std::numbers::pi / 180.0),
      4.0 * std::numbers::pi * kSubstrateIndex * depth_m / kReadoutWavelengthM);
}

// The pressed depths at the edges of the register's range: λ/(4n), and the
// production master's 0.12 µm with depth transfer 0.72 and 1.
constexpr double kShallowDepthM = 0.12e-6 * 0.72;
constexpr double kDeepDepthM = 0.12e-6;

// The round trip's 45° wall run at λ/(4n), kept while the phase or the
// width goes to a limit.
double RoundTripWallRun() { return OptimumPitDepthM(); }

PhasePitOptics Optics(double na, double rim, const PitCrossSection& pit,
                      ReadoutAberration aberration = {}) {
  return {.numerical_aperture = na,
          .rim_intensity = rim,
          .pit = pit,
          .aberration = aberration};
}

// The S10 range's worst static aberration: 1.3 µm of focus error (the CLV
// depth of focus, §11.3.2) and the whole 10 mrad tilt budget along the
// track (§11.3.1), with the largest tracking offset, 0.5 µm.
constexpr ReadoutAberration kWorstAberration{.focus_error_m = 1.3e-6,
                                             .radial_tilt_rad = 0.0,
                                             .tangential_tilt_rad = 10e-3};
constexpr double kWorstTrackingOffsetM = 0.5e-6;

// One case of the linear readout, i = 1 − m·[½·G₀ + k ⋆ d] (EdgeSumRenderer,
// with MultiTrackRenderer reading the same track for comparison).
struct LinearSpec {
  const char* name;
  ReadoutTransferModel model;
  double contrast;
  double speed;
};

struct LinearReadout {
  const char* name;
  ReadoutTransferModel model;
  double contrast;
  double speed;
  EdgeResponseTable table;
  double dc_gain;

  explicit LinearReadout(const LinearSpec& spec)
      : name(spec.name),
        model(spec.model),
        contrast(spec.contrast),
        speed(spec.speed),
        table(MakeReadoutEdgeResponse(spec.model)),
        dc_gain(spec.model.IsReference() ? 1.0 : spec.model(0.0).re) {}
};

// One case of the phase-pit readout: its spectra and the followed track's
// kernels, built as PhasePitOpticalReadout builds them.
struct PhasePitSpec {
  const char* name;
  PhasePitOptics optics;
  double speed;
  double track_offset_m = 0.0;
};

struct PhasePitReadout {
  const char* name;
  PhasePitOptics optics;
  double speed;
  PhasePitPupilField field;
  PhasePitSpectra spectra;
  PhasePitTrackKernels kernels;

  explicit PhasePitReadout(const PhasePitSpec& spec)
      : name(spec.name),
        optics(spec.optics),
        speed(spec.speed),
        field(spec.optics, {spec.track_offset_m}),
        spectra(BuildPhasePitSpectra(field, kBuildThreads)),
        kernels(MakePhasePitTrackKernels(spectra, 0)) {}
};

// Builds every case at once, one thread each: each is a pure function of
// its parameters. The readouts stay where they are built (the renderers
// point into them).
template <typename Readout, typename Spec>
std::vector<std::unique_ptr<Readout>> Build(const std::vector<Spec>& specs) {
  std::vector<std::unique_ptr<Readout>> built(specs.size());
  std::vector<std::thread> threads;
  threads.reserve(specs.size());
  for (std::size_t k = 0; k < specs.size(); ++k) {
    threads.emplace_back([&built, &specs, k] {
      built[k] = std::make_unique<Readout>(specs[k]);
    });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }
  return built;
}

std::vector<double> Render(const LinearReadout& readout, const Pattern& pattern,
                           double offset_m = 0.0,
                           std::optional<double> contrast = std::nullopt,
                           unsigned int threads = 1) {
  const OffsetTrajectory spot(pattern.speed, offset_m);
  EdgeSumRenderer renderer(
      &readout.table, &spot, contrast.value_or(readout.contrast),
      {.sample_count = pattern.samples, .end_arc_length_m = pattern.length_m},
      readout.dc_gain, nullptr, threads);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block : Blocks(pattern, spot)) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  EXPECT_EQ(static_cast<std::int64_t>(levels.size()), pattern.samples);
  return levels;
}

std::vector<double> RenderMultiTrack(const LinearReadout& readout,
                                     const Pattern& pattern,
                                     unsigned int threads = 1) {
  const OffsetTrajectory spot(pattern.speed, 0.0);
  MultiTrackRenderer renderer(
      {{.response = &readout.table, .turns = 0, .dc_gain = readout.dc_gain}},
      &Cutting(), &spot, readout.contrast,
      {.sample_count = pattern.samples, .end_arc_length_m = pattern.length_m},
      std::nullopt, nullptr, threads);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block : Blocks(pattern, spot)) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  return levels;
}

std::vector<double> Render(
    const PhasePitReadout& readout, const Pattern& pattern,
    double offset_m = 0.0,
    std::optional<ComplexValue> contrast = std::nullopt) {
  const OffsetTrajectory spot(pattern.speed, offset_m);
  PhasePitRenderer renderer(
      {{.bank = &readout.kernels.bank,
        .mode_of = readout.kernels.mode_of,
        .mean = readout.kernels.mean,
        .turns = 0}},
      readout.spectra.modes.size(), contrast.value_or(readout.spectra.contrast),
      &Cutting(), &spot,
      {.sample_count = pattern.samples, .end_arc_length_m = pattern.length_m},
      std::nullopt, 1);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block : Blocks(pattern, spot)) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  EXPECT_EQ(static_cast<std::int64_t>(levels.size()), pattern.samples);
  return levels;
}

// The linear cases: the ideal disc (stripes, m = 1) at the register's
// optics and its range edges, the round trip's pits, the range edges of the
// pit geometry, and the worst aberration. Speeds: CAV at 55 and 145 mm.
const std::vector<std::unique_ptr<LinearReadout>>& LinearCases() {
  static const std::vector<std::unique_ptr<LinearReadout>> cases = [] {
    const PitCrossSection round_trip = Pit(0.6, 45.0, OptimumPitDepthM());
    const PitCrossSection narrow = Pit(0.5, 45.0, OptimumPitDepthM());
    const PitCrossSection small = Pit(0.4, 65.0, kShallowDepthM);
    const PitCrossSection large = Pit(0.8, 30.0, kDeepDepthM);
    return Build<LinearReadout>(std::vector<LinearSpec>{
        {"stripes, m = 1, 55 mm",
         ReadoutTransferModel(kNa, kRim, std::nullopt, {}), 1.0, kInnerSpeed},
        {"stripes, m = 1, NA 0.39, rim 0.22, 145 mm",
         ReadoutTransferModel(0.39, 0.22, std::nullopt, {}), 1.0, kOuterSpeed},
        {"stripes, m = 1, NA 0.41, rim 0.24, 55 mm",
         ReadoutTransferModel(0.41, 0.24, std::nullopt, {}), 1.0, kInnerSpeed},
        {"0.6 µm, 45°, λ/4n, 55 mm",
         ReadoutTransferModel(kNa, kRim, round_trip, {}),
         PitDepthContrast(round_trip.floor_phase_rad), kInnerSpeed},
        {"0.5 µm, 45°, λ/4n, 55 mm",
         ReadoutTransferModel(kNa, kRim, narrow, {}),
         PitDepthContrast(narrow.floor_phase_rad), kInnerSpeed},
        {"0.4 µm, 65°, 86 nm, NA 0.39, rim 0.22, 145 mm",
         ReadoutTransferModel(0.39, 0.22, small, {}),
         PitDepthContrast(small.floor_phase_rad), kOuterSpeed},
        {"0.8 µm, 30°, 120 nm, NA 0.41, rim 0.24, 55 mm",
         ReadoutTransferModel(0.41, 0.24, large, {}),
         PitDepthContrast(large.floor_phase_rad), kInnerSpeed},
        {"0.6 µm, 45°, focus 1.3 µm, tangential tilt 10 mrad, offset 0.5 µm, "
         "55 mm",
         ReadoutTransferModel(kNa, kRim, round_trip, kWorstAberration,
                              -kWorstTrackingOffsetM),
         PitDepthContrast(round_trip.floor_phase_rad), kInnerSpeed}});
  }();
  return cases;
}

// The phase-pit cases, as the linear ones with pits; the first two are the
// round trip's 0.6 and 0.5 µm pits, as LinearCases()[3] and [4].
const std::vector<std::unique_ptr<PhasePitReadout>>& PhasePitCases() {
  static const std::vector<std::unique_ptr<PhasePitReadout>> cases = [] {
    return Build<PhasePitReadout>(std::vector<PhasePitSpec>{
        {"0.6 µm, 45°, λ/4n, 55 mm",
         Optics(kNa, kRim, Pit(0.6, 45.0, OptimumPitDepthM())), kInnerSpeed},
        {"0.5 µm, 45°, λ/4n, 55 mm",
         Optics(kNa, kRim, Pit(0.5, 45.0, OptimumPitDepthM())), kInnerSpeed},
        {"0.4 µm, 65°, 86 nm, NA 0.39, rim 0.22, 145 mm",
         Optics(0.39, 0.22, Pit(0.4, 65.0, kShallowDepthM)), kOuterSpeed},
        {"0.8 µm, 30°, 120 nm, NA 0.41, rim 0.24, 55 mm",
         Optics(0.41, 0.24, Pit(0.8, 30.0, kDeepDepthM)), kInnerSpeed},
        {"0.6 µm, 45°, focus 1.3 µm, tangential tilt 10 mrad, offset 0.5 µm, "
         "55 mm",
         Optics(kNa, kRim, Pit(0.6, 45.0, OptimumPitDepthM()),
                kWorstAberration),
         kInnerSpeed, -kWorstTrackingOffsetM}});
  }();
  return cases;
}

bool IsEven(const LinearReadout& readout) { return readout.model.IsEven(); }
bool IsEven(const PhasePitReadout& readout) {
  return readout.optics.aberration.IsSymmetricAlongTrack();
}

// max |a[n] − b[n]| over the samples from `first` on.
double Largest(const std::vector<double>& a, const std::vector<double>& b,
               std::size_t first = 0) {
  double worst = 0.0;
  const std::size_t end = std::min(a.size(), b.size());
  for (std::size_t n = first; n < end; ++n) {
    worst = std::max(worst, std::abs(a[n] - b[n]));
  }
  return worst;
}

// The first sample whose window lies past the record's start by `reach_m`.
std::size_t FirstClear(const Pattern& pattern, double reach_m) {
  return static_cast<std::size_t>(
             std::ceil(reach_m / pattern.speed * kReadoutRateHz)) +
         1;
}

// ---------------------------------------------------------------------------
// Tolerances.
//
// Linear model: an edge-response table read within 1e-10 per edge, so 1e-8
// in i for the ≤ 64 edges of a window (S11 note, "Rendering"); the kernel's
// transfer within 1.1e-4 of H from 110 cycles/mm.
constexpr double kLinearTableBound = 1e-8;
constexpr double kLinearTransferBound = 1.1e-4;
// Phase-pit model: the level within 2e-4 of land (S11 note, "Phase-pit
// readout", accuracy; harmonics within 1e-4).
constexpr double kPhasePitLevelBound = 2e-4;
// Shift, reversal and speed: the renderers read the same tables at the same
// offsets, or mirrored ones from tables symmetric by construction, so these
// hold to rounding.
constexpr double kSymmetryBound = 1e-12;

// ---------------------------------------------------------------------------
// The patterns.

TEST(ReadoutInvariantsTest, PatternsAreSeededAndHoldTheRecordersRuns) {
  for (const double speed : {kInnerSpeed, kOuterSpeed}) {
    double shortest = 1.0;
    double longest = 0.0;
    std::size_t edges = 0;
    for (const Pattern& pattern : Patterns(speed, 1)) {
      for (std::size_t k = 1; k < pattern.edges.size(); ++k) {
        const double run =
            pattern.edges[k].arc_length_m - pattern.edges[k - 1].arc_length_m;
        shortest = std::min(shortest, run);
        longest = std::max(longest, run);
        EXPECT_NE(pattern.edges[k].polarity, pattern.edges[k - 1].polarity);
      }
      edges += pattern.edges.size();
    }
    std::printf("%.4f m/s: %zu edges, runs %.3f–%.3f µm\n", speed, edges,
                shortest * 1e6, longest * 1e6);
    // A pit or land lasts 19–81 % of a cycle of 6.5–12.15 MHz.
    EXPECT_GE(shortest, 0.18 / 12.15e6 * speed);
    EXPECT_LE(longest, 0.82 / 6.5e6 * speed);
  }
  const Pattern first = MakePattern(1234, kInnerSpeed, kRecordM);
  const Pattern second = MakePattern(1234, kInnerSpeed, kRecordM);
  ASSERT_EQ(first.edges.size(), second.edges.size());
  for (std::size_t k = 0; k < first.edges.size(); ++k) {
    EXPECT_EQ(first.edges[k].arc_length_m, second.edges[k].arc_length_m);
  }
}

// ---------------------------------------------------------------------------
// Passivity. The linear model's kernel is non-negative (S11 note, "Linear
// readout model"), so i lies in [1 − m·G₀, 1] ⊂ [0, 1] for m ≤ 1. The
// phase-pit model is |field|² of a reflectance of modulus at most 1, read
// through the pupil.

TEST(ReadoutInvariantsTest, LinearPhotocurrentStaysBetweenZeroAndLand) {
  for (const auto& readout : LinearCases()) {
    double low = 1.0;
    double high = 0.0;
    double renderers = 0.0;
    for (const Pattern& pattern : Patterns(readout->speed, 1)) {
      const std::vector<double> levels = Render(*readout, pattern);
      renderers = std::max(
          renderers, Largest(levels, RenderMultiTrack(*readout, pattern)));
      for (const double level : levels) {
        low = std::min(low, level);
        high = std::max(high, level);
      }
    }
    std::printf("linear %s: i in [%.6f, %.9f], renderers differ %.1e\n",
                readout->name, low, high, renderers);
    EXPECT_GE(low, -kLinearTableBound) << readout->name;
    EXPECT_LE(high, 1.0 + kLinearTableBound) << readout->name;
    // EdgeSumRenderer and MultiTrackRenderer read one track alike.
    EXPECT_LE(renderers, kSymmetryBound) << readout->name;
  }
}

// The samples a block makes ready are shared over the worker threads, each
// summed as one thread would, so the photocurrent is the same bit for bit
// for any thread count. The records are long enough, and read as one
// block, for the workers to start.
TEST(ReadoutInvariantsTest, LinearPhotocurrentDoesNotDependOnThreadCount) {
  constexpr double kLongRecordM = 3e-3;
  for (const auto& readout : LinearCases()) {
    Pattern pattern = Patterns(readout->speed, 1, kLongRecordM).front();
    pattern.block = pattern.edges.size();
    EXPECT_EQ(Render(*readout, pattern, 0.0, std::nullopt, 4),
              Render(*readout, pattern))
        << readout->name;
    EXPECT_EQ(RenderMultiTrack(*readout, pattern, 4),
              RenderMultiTrack(*readout, pattern))
        << readout->name;
  }
}

TEST(ReadoutInvariantsTest, PhasePitPhotocurrentStaysBetweenZeroAndLand) {
  for (const auto& readout : PhasePitCases()) {
    double low = 1.0;
    double high = 0.0;
    for (const Pattern& pattern : Patterns(readout->speed, 2)) {
      for (const double level : Render(*readout, pattern)) {
        low = std::min(low, level);
        high = std::max(high, level);
      }
    }
    std::printf("phase pit %s (%zu modes): i in [%.6f, %.9f]\n", readout->name,
                readout->spectra.modes.size(), low, high);
    EXPECT_GE(low, -kPhasePitLevelBound) << readout->name;
    EXPECT_LE(high, 1.0 + kPhasePitLevelBound) << readout->name;
  }
}

// ---------------------------------------------------------------------------
// Shift equivariance: the pits and the spot moved by the same random
// distance (any fraction of a sample) give the same samples, away from the
// record's start, where the shifted record holds Δ more of its first state.

template <typename Readout>
double WorstShiftError(const Readout& readout, double reach_m,
                       std::uint64_t family, bool pal = false) {
  Random random(family);
  double worst = 0.0;
  for (const Pattern& pattern : pal ? PalPatterns(readout.speed, family)
                                    : Patterns(readout.speed, family)) {
    const double shift = random.Between(0.0, 3e-6);
    const std::vector<double> levels = Render(readout, pattern);
    const std::vector<double> shifted =
        Render(readout, Shifted(pattern, shift), shift);
    worst =
        std::max(worst, Largest(levels, shifted, FirstClear(pattern, reach_m)));
  }
  return worst;
}

TEST(ReadoutInvariantsTest, LinearShiftingThePitsShiftsThePhotocurrent) {
  for (const auto& readout : LinearCases()) {
    const double worst =
        WorstShiftError(*readout, readout->table.HalfWidth(), 3);
    std::printf("linear %s: shift %.2e\n", readout->name, worst);
    EXPECT_LE(worst, kSymmetryBound) << readout->name;
  }
}

TEST(ReadoutInvariantsTest, PhasePitShiftingThePitsShiftsThePhotocurrent) {
  for (const auto& readout : PhasePitCases()) {
    const double worst =
        WorstShiftError(*readout, readout->kernels.bank.HalfWidth(), 4);
    std::printf("phase pit %s: shift %.2e\n", readout->name, worst);
    EXPECT_LE(worst, kSymmetryBound) << readout->name;
  }
}

// ---------------------------------------------------------------------------
// Time reversal: with a spot symmetric along the track, the reversed track
// (x → L − x, pit starts and ends exchanged) gives the reversed samples,
// record ends included. A tangential tilt breaks the symmetry (coma), by far
// more than the quadrature error.

template <typename Readout>
double WorstReversalError(const Readout& readout, std::uint64_t family,
                          bool pal = false) {
  double worst = 0.0;
  for (const Pattern& pattern : pal ? PalPatterns(readout.speed, family)
                                    : Patterns(readout.speed, family)) {
    const std::vector<double> levels = Render(readout, pattern);
    const std::vector<double> reversed = Render(readout, Reversed(pattern));
    const auto count = static_cast<std::size_t>(pattern.samples);
    for (std::size_t n = 1; n < count; ++n) {
      worst = std::max(worst, std::abs(levels[n] - reversed[count - n]));
    }
  }
  return worst;
}

TEST(ReadoutInvariantsTest, LinearReversingTheTrackReversesThePhotocurrent) {
  for (const auto& readout : LinearCases()) {
    const double worst = WorstReversalError(*readout, 5);
    std::printf("linear %s: reversal %.2e\n", readout->name, worst);
    if (IsEven(*readout)) {
      EXPECT_LE(worst, kSymmetryBound) << readout->name;
    } else {
      EXPECT_GE(worst, 1e-2) << readout->name;
    }
  }
}

TEST(ReadoutInvariantsTest, PhasePitReversingTheTrackReversesThePhotocurrent) {
  for (const auto& readout : PhasePitCases()) {
    const double worst = WorstReversalError(*readout, 6);
    std::printf("phase pit %s: reversal %.2e\n", readout->name, worst);
    if (IsEven(*readout)) {
      EXPECT_LE(worst, kSymmetryBound) << readout->name;
    } else {
      EXPECT_GE(worst, 1e-2) << readout->name;
    }
  }
}

// ---------------------------------------------------------------------------
// Speed and length scaling.

// The same pattern read at twice the speed, for half the samples.
Pattern AtDoubleSpeed(const Pattern& pattern) {
  Pattern fast = pattern;
  fast.speed *= 2.0;
  fast.samples /= 2;
  return fast;
}

template <typename Readout>
double WorstDoubleSpeedError(const Readout& readout, std::uint64_t family,
                             bool pal = false) {
  double worst = 0.0;
  for (const Pattern& pattern : pal ? PalPatterns(readout.speed, family)
                                    : Patterns(readout.speed, family)) {
    const std::vector<double> slow = Render(readout, pattern);
    const std::vector<double> fast = Render(readout, AtDoubleSpeed(pattern));
    for (std::size_t n = 0; n < fast.size(); ++n) {
      worst = std::max(worst, std::abs(fast[n] - slow[2 * n]));
    }
  }
  return worst;
}

// The photocurrent is a function of the spot's position alone: at twice the
// speed sample n reads what sample 2n read.
TEST(ReadoutInvariantsTest, DoublingTheSpeedReadsTheTrackTwiceAsFast) {
  for (const auto& readout : LinearCases()) {
    const double worst = WorstDoubleSpeedError(*readout, 7);
    std::printf("linear %s: double speed %.2e\n", readout->name, worst);
    EXPECT_LE(worst, kSymmetryBound) << readout->name;
  }
  for (const auto& readout : PhasePitCases()) {
    const double worst = WorstDoubleSpeedError(*readout, 8);
    std::printf("phase pit %s: double speed %.2e\n", readout->name, worst);
    EXPECT_LE(worst, kSymmetryBound) << readout->name;
  }
}

// λ/NA is the optics' one length: halving every length (the pits, their
// walls and λ/NA, NA 0.30 → 0.60) and the speed gives the same RF. The
// phase-pit model's grid, quadrature, window and tables are all in units of
// λ/NA, so the two agree to rounding. The linear kernel's window and table
// spacing are in metres, so its DC mass M (S11 note, "Rendering") differs
// between the two; a pattern's slowly varying level, ±½ at most, is read
// through M instead of G₀, and EFM moves that level by up to 0.31.
TEST(ReadoutInvariantsTest, HalvingEveryLengthAndTheSpeedLeavesTheRfUnchanged) {
  const double run = RoundTripWallRun();
  const PitCrossSection small = Section(0.4e-6, run, kOptimumPhase);
  const PitCrossSection large = Section(0.8e-6, 2.0 * run, kOptimumPhase);
  const auto phase_pits = Build<PhasePitReadout>(std::vector<PhasePitSpec>{
      {"NA 0.60", Optics(0.60, kRim, small), kInnerSpeed},
      {"NA 0.30", Optics(0.30, kRim, large), 2.0 * kInnerSpeed}});
  const auto linear = Build<LinearReadout>(std::vector<LinearSpec>{
      {"NA 0.60, stripes", ReadoutTransferModel(0.60, kRim, std::nullopt, {}),
       1.0, kInnerSpeed},
      {"NA 0.30, stripes", ReadoutTransferModel(0.30, kRim, std::nullopt, {}),
       1.0, 2.0 * kInnerSpeed},
      {"NA 0.60, 0.4 µm", ReadoutTransferModel(0.60, kRim, small, {}), 1.0,
       kInnerSpeed},
      {"NA 0.30, 0.8 µm", ReadoutTransferModel(0.30, kRim, large, {}), 1.0,
       2.0 * kInnerSpeed}});
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 9);
  double worst = 0.0;
  for (const Pattern& pattern : patterns) {
    worst = std::max(worst,
                     Largest(Render(*phase_pits[0], pattern),
                             Render(*phase_pits[1], Stretched(pattern, 2.0))));
  }
  std::printf("phase pit, NA 0.60/0.30, 0.4/0.8 µm: %.2e\n", worst);
  EXPECT_LE(worst, kSymmetryBound);
  for (std::size_t k = 0; k < linear.size(); k += 2) {
    const LinearReadout& fine = *linear[k];
    const LinearReadout& coarse = *linear[k + 1];
    // Even seeds are FM with audio, odd ones FM with EFM.
    double fm = 0.0;
    double efm = 0.0;
    for (std::size_t p = 0; p < patterns.size(); ++p) {
      const double error = Largest(Render(fine, patterns[p]),
                                   Render(coarse, Stretched(patterns[p], 2.0)));
      if (p % 2 == 0) {
        fm = std::max(fm, error);
      } else {
        efm = std::max(efm, error);
      }
    }
    const double mass = std::abs(fine.table.Mass() / fine.dc_gain -
                                 coarse.table.Mass() / coarse.dc_gain);
    std::printf("linear, %s / %s: FM %.2e, EFM %.2e (ΔM/G₀ %.2e)\n", fine.name,
                coarse.name, fm, efm, mass);
    EXPECT_LE(std::max(fm, efm),
              (0.5 * mass * fine.dc_gain) + (2.0 * kLinearTransferBound))
        << fine.name;
  }
}

// ---------------------------------------------------------------------------
// Limits.

// max |i − 1| over every pattern.
template <typename Readout>
double LargestDeparture(const Readout& readout,
                        const std::vector<Pattern>& patterns) {
  double worst = 0.0;
  for (const Pattern& pattern : patterns) {
    for (const double level : Render(readout, pattern)) {
      worst = std::max(worst, std::abs(level - 1.0));
    }
  }
  return worst;
}

// i − 1 = −m·[½G₀ + k ⋆ d] with k ≥ 0, so |i − 1| ≤ m·G₀: m ∝ φ² as φ → 0
// (with the walls' contrast tending to f², S9 note) and G₀ ∝ w as w → 0.
TEST(ReadoutInvariantsTest, LinearShallowOrNarrowPitsReadAsLand) {
  const auto shallow = Build<LinearReadout>(std::vector<LinearSpec>{
      {"φ = π/8",
       ReadoutTransferModel(
           kNa, kRim, Section(0.6e-6, RoundTripWallRun(), kOptimumPhase / 8.0),
           {}),
       PitDepthContrast(kOptimumPhase / 8.0), kInnerSpeed},
      {"φ = π/16",
       ReadoutTransferModel(
           kNa, kRim, Section(0.6e-6, RoundTripWallRun(), kOptimumPhase / 16.0),
           {}),
       PitDepthContrast(kOptimumPhase / 16.0), kInnerSpeed},
      {"w = 0.1 µm",
       ReadoutTransferModel(kNa, kRim, Section(0.1e-6, 0.0, kOptimumPhase), {}),
       1.0, kInnerSpeed},
      {"w = 0.05 µm",
       ReadoutTransferModel(kNa, kRim, Section(0.05e-6, 0.0, kOptimumPhase),
                            {}),
       1.0, kInnerSpeed},
      {"w = 0.025 µm",
       ReadoutTransferModel(kNa, kRim, Section(0.025e-6, 0.0, kOptimumPhase),
                            {}),
       1.0, kInnerSpeed}});
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 10);
  std::vector<double> departures;
  for (const auto& readout : shallow) {
    departures.push_back(LargestDeparture(*readout, patterns));
    std::printf("linear, %s: max |i − 1| %.3e, m·G₀ %.3e\n", readout->name,
                departures.back(), readout->contrast * readout->dc_gain);
    EXPECT_LE(departures.back(), readout->contrast * readout->dc_gain)
        << readout->name;
  }
  // Halving φ quarters i − 1; halving w halves it.
  EXPECT_NEAR(departures[1] / departures[0], 0.25, 0.01);
  EXPECT_NEAR(departures[3] / departures[2], 0.5, 0.01);
  EXPECT_NEAR(departures[4] / departures[3], 0.5, 0.01);
}

// c = e^{iφ} − 1: i − 1 is of order φ² (the imaginary part of c, of order
// φ, meets the walls' imaginary contrast, also of order φ).
TEST(ReadoutInvariantsTest, PhasePitShallowPitsReadAsLand) {
  const auto shallow = Build<PhasePitReadout>(std::vector<PhasePitSpec>{
      {"φ = π/8",
       Optics(kNa, kRim,
              Section(0.6e-6, RoundTripWallRun(), kOptimumPhase / 8.0)),
       kInnerSpeed},
      {"φ = π/16",
       Optics(kNa, kRim,
              Section(0.6e-6, RoundTripWallRun(), kOptimumPhase / 16.0)),
       kInnerSpeed}});
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 11);
  std::vector<double> departures;
  for (const auto& readout : shallow) {
    departures.push_back(LargestDeparture(*readout, patterns));
    std::printf("phase pit, %s: max |i − 1| %.3e\n", readout->name,
                departures.back());
  }
  EXPECT_NEAR(departures[1] / departures[0], 0.25, 0.01);
  // At φ = 0 exactly, c = 0 and every sample is land.
  for (const double level :
       Render(*shallow[1], patterns[0], 0.0, PitFloorContrast(0.0))) {
    EXPECT_EQ(level, 1.0);
  }
}

// The narrow pits of the limits below: vertical walls, so the profile is
// real and the spectra do not depend on φ.
std::vector<PhasePitSpec> NarrowPits() {
  std::vector<PhasePitSpec> specs;
  for (const double width : {0.1e-6, 0.05e-6, 0.025e-6}) {
    specs.push_back({"narrow",
                     Optics(kNa, kRim, Section(width, 0.0, kOptimumPhase)),
                     kInnerSpeed});
  }
  return specs;
}

std::vector<LinearSpec> LinearOf(const std::vector<PhasePitSpec>& specs) {
  std::vector<LinearSpec> linear;
  for (const PhasePitSpec& spec : specs) {
    linear.push_back(
        {spec.name, ReadoutTransferModel(kNa, kRim, spec.optics.pit, {}),
         PitDepthContrast(spec.optics.pit.floor_phase_rad), spec.speed});
  }
  return linear;
}

// The model correspondence (S11 note, "Phase-pit readout"). The odd part of
// the phase-pit photocurrent in c, (i(c) − i(−c))/2, is its term linear in
// the pattern, 2·Re[c·(h ⋆ a)]. With a real profile (vertical walls, or any
// walls at φ = π, where the real part of the profile is the linear model's)
// and a spot symmetric along the track, h ⋆ a is real and
//   2·Re[c·(h ⋆ a)] = 2·Re c·(h ⋆ a) = −4m·(h ⋆ a),   m = (1 − cos φ)/2,
// with h the linear model's kernel, so 1 + (i(c) − i(−c))/2 is exactly the
// linear model with contrast 4m, 1 − 4m·[½G₀ + k ⋆ d], at any width. The
// even part, (i(c) + i(−c))/2 − 1 = |c|²·Σ_j |ℓ_j ⋆ a|², is never negative.
// The two kernels have different windows (20 µm and 10 µm), so they agree
// within 4m times the linear kernel's transfer error.
struct Decomposition {
  double linear_error = 0.0;
  double bilinear_low = 1.0;
};

Decomposition Decompose(const PhasePitReadout& phase_pit,
                        const LinearReadout& linear, double phase,
                        const std::vector<Pattern>& patterns) {
  const ComplexValue c = PitFloorContrast(phase);
  const ComplexValue minus_c{.re = -c.re, .im = -c.im};
  const double four_m = 4.0 * PitDepthContrast(phase);
  Decomposition result;
  for (const Pattern& pattern : patterns) {
    const std::vector<double> plus = Render(phase_pit, pattern, 0.0, c);
    const std::vector<double> minus = Render(phase_pit, pattern, 0.0, minus_c);
    const std::vector<double> reference = Render(linear, pattern, 0.0, four_m);
    for (std::size_t n = 0; n < plus.size(); ++n) {
      const double odd = 0.5 * (plus[n] - minus[n]);
      const double even = (0.5 * (plus[n] + minus[n])) - 1.0;
      result.linear_error =
          std::max(result.linear_error, std::abs(1.0 + odd - reference[n]));
      result.bilinear_low = std::min(result.bilinear_low, even);
    }
  }
  return result;
}

TEST(ReadoutInvariantsTest, PhasePitLinearTermIsTheLinearModelWithContrast4m) {
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 12);
  const std::vector<PhasePitSpec> narrow = {NarrowPits()[0]};
  const auto narrow_phase_pit = Build<PhasePitReadout>(narrow);
  const auto narrow_linear = Build<LinearReadout>(LinearOf(narrow));
  struct Case {
    const PhasePitReadout* phase_pit;
    const LinearReadout* linear;
    double phase;
  };
  const std::vector<Case> cases = {
      // The round trip's pits, 45° walls at φ = π.
      {PhasePitCases()[0].get(), LinearCases()[3].get(), kOptimumPhase},
      {PhasePitCases()[1].get(), LinearCases()[4].get(), kOptimumPhase},
      // A 0.1 µm pit with vertical walls, at λ/(4n) and at 86 nm.
      {narrow_phase_pit[0].get(), narrow_linear[0].get(), kOptimumPhase},
      {narrow_phase_pit[0].get(), narrow_linear[0].get(),
       Pit(0.1, 0.0, kShallowDepthM).floor_phase_rad}};
  for (const Case& test : cases) {
    const Decomposition result =
        Decompose(*test.phase_pit, *test.linear, test.phase, patterns);
    const double bound =
        4.0 * PitDepthContrast(test.phase) * kLinearTransferBound;
    std::printf(
        "%.2f µm, φ = %.3f: linear term %.2e from the linear model's with 4m "
        "(bound %.1e), bilinear term ≥ %.1e\n",
        test.phase_pit->optics.pit.width_m * 1e6, test.phase,
        result.linear_error, bound, result.bilinear_low);
    EXPECT_LE(result.linear_error, bound);
    EXPECT_GE(result.bilinear_low, -kSymmetryBound);
  }
}

// As the width w → 0 the photocurrent tends to land in proportion to w,
// and the bilinear term vanishes against the linear one in proportion to
// w, so the phase-pit model tends to the linear model with contrast 4m
// (S11 note, "Phase-pit readout", small-signal limit).
TEST(ReadoutInvariantsTest, PhasePitNarrowPitsReadAsLandAndAsTheLinearModel) {
  const std::vector<PhasePitSpec> specs = NarrowPits();
  const auto phase_pits = Build<PhasePitReadout>(specs);
  const auto linear = Build<LinearReadout>(LinearOf(specs));
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 13);
  std::vector<double> lands;
  std::vector<double> departures;
  for (std::size_t k = 0; k < specs.size(); ++k) {
    double land = 0.0;
    double difference = 0.0;
    double signal = 0.0;
    for (const Pattern& pattern : patterns) {
      const std::vector<double> levels = Render(*phase_pits[k], pattern);
      const std::vector<double> reference =
          Render(*linear[k], pattern, 0.0, 4.0 * linear[k]->contrast);
      for (std::size_t n = 0; n < levels.size(); ++n) {
        land = std::max(land, std::abs(levels[n] - 1.0));
        difference = std::max(difference, std::abs(levels[n] - reference[n]));
        signal = std::max(signal, std::abs(reference[n] - 1.0));
      }
    }
    lands.push_back(land);
    departures.push_back(difference / signal);
    std::printf(
        "phase pit, w = %.3f µm: max |i − 1| %.3e; from the linear model "
        "with 4m %.3e, %.2f %% of its largest |i − 1|\n",
        specs[k].optics.pit.width_m * 1e6, land, difference,
        100.0 * departures.back());
  }
  for (std::size_t k = 1; k < specs.size(); ++k) {
    // i − 1 = (linear, ∝ w) + (bilinear, ∝ w²): the ratio tends to ½ from
    // above.
    EXPECT_GT(lands[k] / lands[k - 1], 0.5);
    EXPECT_LT(lands[k] / lands[k - 1], 0.54);
    EXPECT_NEAR(departures[k] / departures[k - 1], 0.5, 0.01);
  }
  EXPECT_LT(lands[2] / lands[1], lands[1] / lands[0]);
  EXPECT_LT(departures.back(), 0.03);
}

// A pit far wider than the spot reads as a stripe across every track. At
// φ = π its reflectance is 1 − 2a = −2d, so the field, and the
// photocurrent, are even in d: exchanging pits and lands changes nothing,
// and a 50 %-duty train, with no zero order, reads no fundamental. For a
// pit of width w the light beyond its sides, the tail of the spot's
// cross-track line spread (as 1/y², from H's corner at 0), leaves an odd
// part falling as 1/w.
TEST(ReadoutInvariantsTest, PhasePitPitAsWideAsEveryTrackReadsNoOddSignal) {
  std::vector<PhasePitSpec> specs;
  for (const double width : {0.6e-6, 2.5e-6, 5.0e-6}) {
    specs.push_back({"wide",
                     Optics(kNa, kRim, Section(width, 0.0, kOptimumPhase)),
                     kInnerSpeed});
  }
  const auto readouts = Build<PhasePitReadout>(specs);
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 14);
  std::vector<double> odds;
  std::vector<double> fundamentals;
  for (const auto& readout : readouts) {
    double odd = 0.0;
    double signal = 0.0;
    for (const Pattern& pattern : patterns) {
      const std::vector<double> levels = Render(*readout, pattern);
      const auto [low, high] =
          std::minmax_element(levels.begin(), levels.end());
      signal = std::max(signal, *high - *low);
      odd =
          std::max(odd, Largest(levels, Render(*readout, Complement(pattern))));
    }
    odds.push_back(odd / signal);
    fundamentals.push_back(
        PhasePitPeriodicResponse(readout->field, 700e3).Fundamental());
    std::printf(
        "phase pit, w = %.1f µm (%zu modes): pits ↔ lands changes i by %.3e, "
        "%.1f %% of its peak-to-peak; 50 %% train at 700 cycles/mm: "
        "fundamental %.3e\n",
        readout->optics.pit.width_m * 1e6, readout->spectra.modes.size(), odd,
        100.0 * odds.back(), fundamentals.back());
  }
  // A 0.6 µm pit's photocurrent is mostly odd; doubling a wide pit's width
  // halves what remains.
  EXPECT_GT(odds[0], 0.9);
  EXPECT_NEAR(odds[2] / odds[1], 0.5, 0.1);
  EXPECT_NEAR(fundamentals[2] / fundamentals[1], 0.5, 0.1);
  EXPECT_LT(odds[2], 0.1);
  EXPECT_LT(fundamentals[2], 0.1 * fundamentals[0]);
}

// ---------------------------------------------------------------------------
// Continuity: steps δ and δ/2 of a parameter change the photocurrent by Δ₁
// and Δ₂, small and nearly in proportion (Δ₂/Δ₁ = ½ for a change linear in
// δ, ¼ for a quadratic one; a jump would leave Δ₂ near Δ₁). The phase-pit
// model's mode set may change between steps, which the S11 note's level
// bound covers.

struct Steps {
  double full = 0.0;
  double half = 0.0;
};

template <typename Readout>
Steps StepsOf(const Readout& base, const Readout& full, const Readout& half,
              const std::vector<Pattern>& patterns) {
  Steps steps;
  for (const Pattern& pattern : patterns) {
    const std::vector<double> levels = Render(base, pattern);
    steps.full = std::max(steps.full, Largest(Render(full, pattern), levels));
    steps.half = std::max(steps.half, Largest(Render(half, pattern), levels));
  }
  return steps;
}

template <typename Readout>
void ExpectContinuous(const char* what, const Readout& base,
                      const Readout& full, const Readout& half,
                      const std::vector<Pattern>& patterns) {
  const Steps steps = StepsOf(base, full, half, patterns);
  std::printf("%s: Δ₁ %.3e, Δ₂ %.3e, Δ₂/Δ₁ %.3f\n", what, steps.full,
              steps.half, steps.half / steps.full);
  EXPECT_LT(steps.full, 0.05) << what;
  EXPECT_GT(steps.half / steps.full, 0.24) << what;
  EXPECT_LT(steps.half / steps.full, 0.52) << what;
}

TEST(ReadoutInvariantsTest, LinearPhotocurrentIsContinuousInTheParameters) {
  const auto stripes = [](double na, double rim) {
    return LinearSpec{"stripes",
                      ReadoutTransferModel(na, rim, std::nullopt, {}), 1.0,
                      kInnerSpeed};
  };
  const auto pits = [](double width) {
    return LinearSpec{
        "pits",
        ReadoutTransferModel(
            kNa, kRim, Section(width, RoundTripWallRun(), kOptimumPhase), {}),
        1.0, kInnerSpeed};
  };
  const auto readouts = Build<LinearReadout>(std::vector<LinearSpec>{
      stripes(kNa, kRim), stripes(kNa + 0.004, kRim),
      stripes(kNa + 0.002, kRim), stripes(kNa, kRim + 0.01),
      stripes(kNa, kRim + 0.005), pits(0.6e-6), pits(0.62e-6), pits(0.61e-6)});
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 15);
  ExpectContinuous("linear, NA + 0.004", *readouts[0], *readouts[1],
                   *readouts[2], patterns);
  ExpectContinuous("linear, rim + 0.01", *readouts[0], *readouts[3],
                   *readouts[4], patterns);
  ExpectContinuous("linear, width + 0.02 µm", *readouts[5], *readouts[6],
                   *readouts[7], patterns);
}

TEST(ReadoutInvariantsTest, PhasePitPhotocurrentIsContinuousInTheParameters) {
  const auto with = [](double na, double width, double phase) {
    return PhasePitSpec{
        "step", Optics(na, kRim, Section(width, RoundTripWallRun(), phase)),
        kInnerSpeed};
  };
  const auto readouts = Build<PhasePitReadout>(std::vector<PhasePitSpec>{
      with(kNa, 0.6e-6, kOptimumPhase), with(kNa, 0.62e-6, kOptimumPhase),
      with(kNa, 0.61e-6, kOptimumPhase),
      with(kNa + 0.004, 0.6e-6, kOptimumPhase),
      with(kNa + 0.002, 0.6e-6, kOptimumPhase),
      with(kNa, 0.6e-6, kOptimumPhase - 0.1),
      with(kNa, 0.6e-6, kOptimumPhase - 0.05)});
  for (const auto& readout : readouts) {
    std::printf("%zu ", readout->spectra.modes.size());
  }
  std::printf("modes\n");
  const std::vector<Pattern> patterns = Patterns(kInnerSpeed, 16);
  ExpectContinuous("phase pit, width + 0.02 µm", *readouts[0], *readouts[1],
                   *readouts[2], patterns);
  ExpectContinuous("phase pit, NA + 0.004", *readouts[0], *readouts[3],
                   *readouts[4], patterns);
  ExpectContinuous("phase pit, φ − 0.1", *readouts[0], *readouts[5],
                   *readouts[6], patterns);
}

// ---------------------------------------------------------------------------
// PAL parity plan Task 3.4: the readout is spatial, so its invariants hold
// for PAL's pit patterns as for NTSC's: the 7.1 MHz carrier family
// (5.39–12.36 MHz) at 25 rev/s, with the PAL subcarriers or EFM, never both
// (S11 note, PAL).

TEST(ReadoutInvariantsTest, PalPatternsHoldThePalRecordersRuns) {
  for (const double ntsc_speed : {kInnerSpeed, kOuterSpeed}) {
    const double speed = PalSpeed(ntsc_speed);
    double shortest = 1.0;
    double longest = 0.0;
    for (const Pattern& pattern : PalPatterns(ntsc_speed, 1)) {
      for (std::size_t k = 1; k < pattern.edges.size(); ++k) {
        const double run =
            pattern.edges[k].arc_length_m - pattern.edges[k - 1].arc_length_m;
        shortest = std::min(shortest, run);
        longest = std::max(longest, run);
        EXPECT_NE(pattern.edges[k].polarity, pattern.edges[k - 1].polarity);
      }
    }
    std::printf("PAL %.4f m/s: runs %.3f–%.3f µm\n", speed, shortest * 1e6,
                longest * 1e6);
    EXPECT_GE(shortest, 0.18 / 12.36e6 * speed);
    EXPECT_LE(longest, 0.82 / 5.39e6 * speed);
  }
  EXPECT_NEAR(PalSpeed(kInnerSpeed), 8.6394, 1e-3);
  EXPECT_NEAR(PalSpeed(kOuterSpeed), 22.777, 5e-3);
}

TEST(ReadoutInvariantsTest, PalPhotocurrentStaysBetweenZeroAndLand) {
  for (const auto& readout : LinearCases()) {
    double low = 1.0;
    double high = 0.0;
    for (const Pattern& pattern : PalPatterns(readout->speed, 1)) {
      for (const double level : Render(*readout, pattern)) {
        low = std::min(low, level);
        high = std::max(high, level);
      }
    }
    EXPECT_GE(low, -kLinearTableBound) << readout->name;
    EXPECT_LE(high, 1.0 + kLinearTableBound) << readout->name;
  }
  for (const auto& readout : PhasePitCases()) {
    double low = 1.0;
    double high = 0.0;
    for (const Pattern& pattern : PalPatterns(readout->speed, 2)) {
      for (const double level : Render(*readout, pattern)) {
        low = std::min(low, level);
        high = std::max(high, level);
      }
    }
    EXPECT_GE(low, -kPhasePitLevelBound) << readout->name;
    EXPECT_LE(high, 1.0 + kPhasePitLevelBound) << readout->name;
  }
}

TEST(ReadoutInvariantsTest, PalShiftReversalAndSpeedInvariantsHold) {
  for (const auto& readout : LinearCases()) {
    EXPECT_LE(WorstShiftError(*readout, readout->table.HalfWidth(), 3, true),
              kSymmetryBound)
        << readout->name;
    const double reversal = WorstReversalError(*readout, 5, true);
    if (IsEven(*readout)) {
      EXPECT_LE(reversal, kSymmetryBound) << readout->name;
    } else {
      EXPECT_GE(reversal, 1e-2) << readout->name;
    }
    EXPECT_LE(WorstDoubleSpeedError(*readout, 7, true), kSymmetryBound)
        << readout->name;
  }
  for (const auto& readout : PhasePitCases()) {
    EXPECT_LE(
        WorstShiftError(*readout, readout->kernels.bank.HalfWidth(), 4, true),
        kSymmetryBound)
        << readout->name;
    const double reversal = WorstReversalError(*readout, 6, true);
    if (IsEven(*readout)) {
      EXPECT_LE(reversal, kSymmetryBound) << readout->name;
    } else {
      EXPECT_GE(reversal, 1e-2) << readout->name;
    }
    EXPECT_LE(WorstDoubleSpeedError(*readout, 8, true), kSymmetryBound)
        << readout->name;
  }
}

}  // namespace
}  // namespace ld_creator
