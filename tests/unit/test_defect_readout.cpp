/*
 * File:        test_defect_readout.cpp
 * Module:      tests
 * Purpose:     Unit tests for the reflectivity loss of disc defects in the
 *              S11 renderers and its placement in playback time
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/optical_readout/defect_reflectivity.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/phase_pit_renderer.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/playback_mechanics/playback_mechanics.h"
#include "ld_creator/standards/standard_timing.h"
#include "pit_train.h"

namespace ld_creator {
namespace {

constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
constexpr double kPitchUm = 1.6667;
constexpr double kPitch = kPitchUm * 1e-6;
// CAV at 55 mm on NTSC.
constexpr double kSpeed = 10.3577;
constexpr double kPeriod = 1e-3 / 640.0;

DiscCutterConfig Cav() {
  return {.format = DiscFormat::kCav,
          .start_radius_mm = 55.0,
          .track_pitch_um = kPitchUm,
          .linear_velocity_m_s = std::nullopt};
}

CuttingTrajectory Cutting(VideoStandard standard = VideoStandard::kNtsc) {
  return CuttingTrajectory(Cav(), TimingFor(standard));
}

// A defect centred on the followed track at arc length `arc_m`.
Defect OnTrack(const CuttingTrajectory& cutting, double arc_m, DefectKind kind,
               double length_m, double width_m, double depth) {
  const double turns = cutting.TurnsAt(cutting.TimeAtArcLength(arc_m));
  const double total = (cutting.StartRadius() / kPitch) + turns;
  Defect defect;
  defect.kind = kind;
  defect.angle_turns = total - std::floor(total);
  defect.radius_m = kPitch * (std::floor(total) + defect.angle_turns);
  defect.length_m = length_m;
  defect.width_m = width_m;
  defect.depth = depth;
  return defect;
}

const EdgeResponseTable& Spread() {
  static const EdgeResponseTable table = MakeReadoutEdgeResponse(kNa, kRim);
  return table;
}

TEST(DefectReflectivityTest, SpotKeepsOneMinusItsDepthAndHalfAtItsEdge) {
  const CuttingTrajectory cutting = Cutting();
  const Defect spot =
      OnTrack(cutting, 1e-3, DefectKind::kSpot, 40e-6, 40e-6, 0.9);
  const DefectMap map({spot}, cutting, 0.0, 2e-3);
  ASSERT_EQ(map.Crossings().size(), 1U);
  const double a = map.Crossings().front().start_m;
  const double b = map.Crossings().front().end_m;
  EXPECT_NEAR(b - a, 40e-6, 1e-12);
  const DefectReflectivity reflectivity(map, kNa, kRim);
  // 20 µm inside both edges the line spread is wholly inside.
  EXPECT_NEAR(reflectivity.At(0.5 * (a + b)), 0.1, 1e-12);
  EXPECT_NEAR(reflectivity.At(a), 1.0 - (0.9 * 0.5), 1e-9);
  EXPECT_NEAR(reflectivity.At(b), 1.0 - (0.9 * 0.5), 1e-9);
  EXPECT_EQ(reflectivity.At(a - 25e-6), 1.0);
  EXPECT_EQ(reflectivity.At(b + 25e-6), 1.0);
  // The edge is the spot's: 10–90 % within a micrometre.
  const auto level = [&](double x) { return (1.0 - reflectivity.At(x)) / 0.9; };
  double x10 = a - 5e-6;
  while (level(x10) < 0.1) {
    x10 += 1e-9;
  }
  double x90 = x10;
  while (level(x90) < 0.9) {
    x90 += 1e-9;
  }
  EXPECT_GT(x90 - x10, 0.2e-6);
  EXPECT_LT(x90 - x10, 1.0e-6);
}

// A defocused defect's edge is its footprint's projection: 10–90 % over
// 1.374 footprint radii (the survey's distance estimate, S9 note).
TEST(DefectReflectivityTest, DefocusedEdgeIsTheFootprintsProjection) {
  const CuttingTrajectory cutting = Cutting();
  Defect disc = OnTrack(cutting, 3e-3, DefectKind::kDefocused, 1e-3, 1e-3, 1.0);
  disc.distance_m = 0.4e-3;
  disc.footprint_radius_m = DefectFootprintRadiusM(disc.distance_m, kNa);
  const DefectMap map({disc}, cutting, 0.0, 6e-3);
  const DefectCrossing& c = map.Crossings().front();
  const DefectReflectivity reflectivity(map, kNa, kRim);
  EXPECT_NEAR(reflectivity.At(c.start_m), 0.5, 1e-12);
  EXPECT_NEAR(reflectivity.At(0.5 * (c.start_m + c.end_m)), 0.0, 1e-12);
  const auto crossing = [&](double target) {
    double low = c.start_m - disc.footprint_radius_m;
    double high = c.start_m + disc.footprint_radius_m;
    for (int i = 0; i < 80; ++i) {
      const double mid = 0.5 * (low + high);
      (1.0 - reflectivity.At(mid) < target ? low : high) = mid;
    }
    return low;
  };
  EXPECT_NEAR((crossing(0.9) - crossing(0.1)) / disc.footprint_radius_m, 1.374,
              0.002);
}

TEST(DefectReflectivityTest, OverlappingDefectsMultiply) {
  const CuttingTrajectory cutting = Cutting();
  const Defect a = OnTrack(cutting, 1e-3, DefectKind::kSpot, 60e-6, 60e-6, 0.5);
  const Defect b = OnTrack(cutting, 1e-3, DefectKind::kSpot, 60e-6, 60e-6, 0.6);
  const DefectMap map({a, b}, cutting, 0.0, 2e-3);
  const DefectReflectivity reflectivity(map, kNa, kRim);
  EXPECT_NEAR(reflectivity.At(1e-3), 0.5 * 0.4, 1e-12);
}

TEST(DefectReflectivityTest, ModulationLossesHaveNoReflectivityLoss) {
  const CuttingTrajectory cutting = Cutting();
  Defect spot = OnTrack(cutting, 1e-3, DefectKind::kSpot, 40e-6, 40e-6, 0.9);
  spot.loss = DefectLoss::kModulation;
  const DefectMap map({spot}, cutting, 0.0, 2e-3);
  const DefectReflectivity reflectivity(map, kNa, kRim);
  EXPECT_TRUE(reflectivity.Empty());
  EXPECT_EQ(reflectivity.At(1e-3), 1.0);
}

// Renders a pit train with EdgeSumRenderer through `spot`, every edge in one
// block.
std::vector<double> RenderLinear(const ISpotTrajectory& spot, double length_m,
                                 const DefectReflectivity* reflectivity) {
  const auto samples = static_cast<std::int64_t>(std::floor(
                           spot.TimeAtArcLength(length_m) * kReadoutRateHz)) -
                       200;
  EdgeSumRenderer renderer(
      &Spread(), &spot, 1.0,
      {.sample_count = samples, .end_arc_length_m = length_m}, 1.0,
      reflectivity);
  ScanBlock all;
  for (const ScanBlock& block :
       test::PitTrain(kPeriod, length_m, kSpeed, 1000)) {
    all.edges.insert(all.edges.end(), block.edges.begin(), block.edges.end());
  }
  all.complete_until_s = spot.TimeAtArcLength(length_m);
  std::vector<double> levels;
  PhotocurrentBlock out;
  renderer.Process(all, &out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  EXPECT_EQ(static_cast<std::int64_t>(levels.size()), samples);
  return levels;
}

// Task 2.2: a defect is read when the spot reaches it. Under eccentricity
// and a time-base error the readout is the defect-free readout times
// g(x_s(τ)), and its 50 % point is at τ = x_s⁻¹(a), not at the cutting
// time of a. Both standards.
TEST(DefectPlacementTest, DefectIsReadWhereTheSpotTrajectoryMeetsIt) {
  for (const VideoStandard standard :
       {VideoStandard::kNtsc, VideoStandard::kPal}) {
    const CuttingTrajectory cutting = Cutting(standard);
    const ImpairedSpotTrajectory spot(cutting,
                                      {.eccentricity_um = 40.0,
                                       .eccentricity_phase_deg = 30.0,
                                       .time_base_error_us_pp = 3.0,
                                       .time_base_error_hz = 30.0,
                                       .time_base_error_phase_deg = 70.0});
    constexpr double kLength = 4e-3;
    const Defect defect =
        OnTrack(cutting, 2.5e-3, DefectKind::kSpot, 30e-6, 30e-6, 0.8);
    const DefectMap map({defect}, cutting, 0.0, kLength);
    const DefectReflectivity reflectivity(map, kNa, kRim);
    const std::vector<double> clean = RenderLinear(spot, kLength, nullptr);
    const std::vector<double> lossy =
        RenderLinear(spot, kLength, &reflectivity);
    ASSERT_EQ(clean.size(), lossy.size());
    for (std::size_t n = 0; n < clean.size(); ++n) {
      const double x =
          spot.ArcLengthAt(static_cast<double>(n) / kReadoutRateHz);
      ASSERT_NEAR(lossy[n], reflectivity.At(x) * clean[n], 1e-13) << n;
    }
    // The 50 % point: g = 1 − δ/2 at the crossing's start.
    const double a = map.Crossings().front().start_m;
    const double expected = spot.TimeAtArcLength(a);
    std::size_t n = 0;
    while (reflectivity.At(spot.ArcLengthAt(static_cast<double>(n + 1) /
                                            kReadoutRateHz)) > 0.6) {
      ++n;
    }
    EXPECT_LE(static_cast<double>(n) / kReadoutRateHz, expected);
    EXPECT_GT(static_cast<double>(n + 1) / kReadoutRateHz, expected);
    // The displacement from the cutting time is far more than a sample.
    EXPECT_GT(std::abs(expected - cutting.TimeAtArcLength(a)), 20.0e-9);
  }
}

// MultiTrackRenderer with both neighbours: inside a defocused defect that
// covers the three tracks, the sample is g₀ times the defect-free one.
TEST(DefectReadoutTest, MultiTrackSampleScalesWhereEveryTrackIsCovered) {
  const CuttingTrajectory cutting = Cutting();
  const test::ConstantSpeedTrajectory spot(kSpeed);
  constexpr double kLength = 400e-6;
  Defect disc =
      OnTrack(cutting, 200e-6, DefectKind::kDefocused, 300e-6, 300e-6, 0.7);
  disc.footprint_radius_m = 10e-6;
  // The neighbours are a revolution away along the spiral.
  const DefectMap map({disc}, cutting, cutting.ArcLengthAtTurns(-2.0),
                      cutting.ArcLengthAtTurns(2.0));
  const DefectReflectivity reflectivity(map, kNa, kRim);
  const auto render = [&](const DefectReflectivity* r) {
    const auto samples = static_cast<std::int64_t>(
        std::floor(kLength / kSpeed * kReadoutRateHz));
    MultiTrackRenderer renderer(
        {{.response = &Spread(), .turns = 0, .dc_gain = 1.0},
         {.response = &Spread(), .turns = -1, .dc_gain = 0.2},
         {.response = &Spread(), .turns = 1, .dc_gain = 0.2}},
        &cutting, &spot, 0.8,
        {.sample_count = samples, .end_arc_length_m = kLength}, std::nullopt,
        r);
    std::vector<double> levels;
    PhotocurrentBlock out;
    for (const ScanBlock& block : test::PitTrain(kPeriod, kLength, kSpeed, 9)) {
      renderer.Process(block, &out);
      levels.insert(levels.end(), out.level.begin(), out.level.end());
    }
    renderer.Finish(&out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
    return levels;
  };
  const std::vector<double> clean = render(nullptr);
  const std::vector<double> lossy = render(&reflectivity);
  ASSERT_EQ(clean.size(), lossy.size());
  std::size_t inside = 0;
  for (std::size_t n = 0; n < clean.size(); ++n) {
    const double x = static_cast<double>(n) / kReadoutRateHz * kSpeed;
    if (x > 120e-6 && x < 280e-6) {
      ++inside;
      EXPECT_NEAR(lossy[n], 0.3 * clean[n], 1e-12) << n;
    }
  }
  EXPECT_GT(inside, 1000U);
}

PhasePitOptics Optics() {
  return {.numerical_aperture = kNa,
          .rim_intensity = kRim,
          .pit = {.width_m = 0.6e-6,
                  .wall_run_m = 0.104e-6,
                  .floor_phase_rad = 2.9},
          .aberration = {}};
}

struct PhasePitHarness {
  PhasePitSpectra spectra;
  PhasePitTrackKernels kernels;
  explicit PhasePitHarness(unsigned int threads)
      : spectra(
            BuildPhasePitSpectra(PhasePitPupilField(Optics(), {0.0}), threads)),
        kernels(MakePhasePitTrackKernels(spectra, 0)) {}
};

const PhasePitHarness& Harness() {
  static const PhasePitHarness harness(2);
  return harness;
}

std::vector<double> RenderPhasePit(const CuttingTrajectory& cutting,
                                   double length_m, std::size_t per_block,
                                   unsigned int threads,
                                   const DefectReflectivity* reflectivity) {
  const test::ConstantSpeedTrajectory spot(kSpeed);
  const PhasePitHarness& harness = Harness();
  const auto samples =
      static_cast<std::int64_t>(std::floor(length_m / kSpeed * kReadoutRateHz));
  PhasePitRenderer renderer(
      {{.bank = &harness.kernels.bank,
        .mode_of = harness.kernels.mode_of,
        .mean = harness.kernels.mean,
        .turns = 0}},
      harness.spectra.modes.size(), harness.spectra.contrast, &cutting, &spot,
      {.sample_count = samples, .end_arc_length_m = length_m}, std::nullopt,
      threads, reflectivity);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block :
       test::PitTrain(kPeriod, length_m, kSpeed, per_block)) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  return levels;
}

// The phase-pit readout of one track: the sample is g times the
// defect-free one everywhere, and does not depend on the block size or the
// thread count.
TEST(DefectReadoutTest, PhasePitSampleScalesByTheReflectivity) {
  const CuttingTrajectory cutting = Cutting();
  constexpr double kLength = 150e-6;
  const Defect spot =
      OnTrack(cutting, 70e-6, DefectKind::kSpot, 25e-6, 25e-6, 0.85);
  const DefectMap map({spot}, cutting, -1e-3, 1e-3);
  const DefectReflectivity reflectivity(map, kNa, kRim);
  const std::vector<double> clean =
      RenderPhasePit(cutting, kLength, 50, 1, nullptr);
  const std::vector<double> lossy =
      RenderPhasePit(cutting, kLength, 50, 1, &reflectivity);
  const std::vector<double> other =
      RenderPhasePit(cutting, kLength, 7, 4, &reflectivity);
  ASSERT_EQ(clean.size(), lossy.size());
  ASSERT_EQ(other.size(), lossy.size());
  for (std::size_t n = 0; n < clean.size(); ++n) {
    const double x = static_cast<double>(n) / kReadoutRateHz * kSpeed;
    EXPECT_NEAR(lossy[n], reflectivity.At(x) * clean[n], 1e-12) << n;
    ASSERT_EQ(lossy[n], other[n]) << n;
  }
}

}  // namespace
}  // namespace ld_creator
