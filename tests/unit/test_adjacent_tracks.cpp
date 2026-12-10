/*
 * File:        test_adjacent_tracks.cpp
 * Module:      tests
 * Purpose:     Unit tests for crosstalk and tracking offset in the readout
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ntsc_constants.h"
#include "pit_train.h"
#include "sinusoid_fit.h"

namespace ld_creator {
namespace {

constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
constexpr double kPitch = 1.6667e-6;

double Cutoff() { return 2.0 * kNa / kReadoutWavelengthM; }

DiscCutterConfig Cutter(DiscFormat format, double radius_mm) {
  DiscCutterConfig config;
  config.format = format;
  config.start_radius_mm = radius_mm;
  config.track_pitch_um = kPitch * 1e6;
  if (format == DiscFormat::kClv) {
    config.linear_velocity_m_s = 10.1;
  }
  return config;
}

// The neighbour one revolution in or out is one pitch away across the
// track at the same disc angle (S11 note, "Adjacent tracks").
TEST(AdjacentTracksTest, NeighbourIsOnePitchAwayAtTheSameAngle) {
  for (const DiscFormat format : {DiscFormat::kCav, DiscFormat::kClv}) {
    const CuttingTrajectory cutting(Cutter(format, 55.0), NtscTiming());
    for (const double x : {3.0, 120.0, 900.0}) {
      const double t = cutting.TimeAtArcLength(x);
      for (const int turns : {-1, 1}) {
        const double neighbour = cutting.NeighbourArcLength(x, turns);
        const double tn = cutting.TimeAtArcLength(neighbour);
        EXPECT_NEAR(cutting.RadiusAt(tn) - cutting.RadiusAt(t), turns * kPitch,
                    1e-15)
            << x;
        EXPECT_NEAR(cutting.TurnsAt(tn) - cutting.TurnsAt(t), turns, 1e-9) << x;
      }
      EXPECT_NEAR(
          cutting.NeighbourArcLength(cutting.NeighbourArcLength(x, 1), -1), x,
          1e-9);
    }
  }
  // CAV: one revolution is one frame period.
  const CuttingTrajectory cav(Cutter(DiscFormat::kCav, 55.0), NtscTiming());
  const double t = 0.4;
  EXPECT_NEAR(cav.NeighbourArcLength(cav.ArcLengthAt(t), 1),
              cav.ArcLengthAt(t + (1.0 / ntsc::kFrameRateHz)), 1e-9);
}

// H at cross-track offset y₀ for a vertical-walled pit of width w, read in
// focus: 2∫₀^Y H(√(ν² + η²))·sin(2πηw/2)/(πη)·cos(2πηy₀) dη, by the
// composite Simpson rule on 6 000 intervals: an independent quadrature.
double DirectOffsetTransfer(double along, double width, double offset) {
  const double reach = std::sqrt((Cutoff() * Cutoff()) - (along * along));
  constexpr int kIntervals = 6000;
  const double h = reach / kIntervals;
  double sum = 0.0;
  for (int i = 0; i <= kIntervals; ++i) {
    const double eta = i * h;
    const double q = eta == 0.0 ? width
                                : std::sin(std::numbers::pi * eta * width) /
                                      (std::numbers::pi * eta);
    const double value = ReadoutTransfer(std::hypot(along, eta), kNa, kRim,
                                         kReadoutWavelengthM) *
                         q * std::cos(2.0 * std::numbers::pi * eta * offset);
    const double weight = (i == 0 || i == kIntervals) ? 1.0
                          : (i % 2 == 1)              ? 4.0
                                                      : 2.0;
    sum += weight * value;
  }
  return 2.0 * sum * h / 3.0;
}

TEST(AdjacentTracksTest, OffsetTransferMatchesDirectIntegration) {
  const PitCrossSection pit{
      .width_m = 0.6e-6, .wall_run_m = 0.0, .floor_phase_rad = 3.0};
  double worst = 0.0;
  for (const double offset :
       {0.1e-6, -0.2e-6, kPitch, -kPitch, kPitch - 0.1e-6, 2.0e-6}) {
    const ReadoutTransferModel model(kNa, kRim, pit, ReadoutAberration{},
                                     offset);
    for (const double nu : {0.0, 300e3, 537e3, 782e3, 1000e3}) {
      const double direct = DirectOffsetTransfer(nu, pit.width_m, offset);
      worst = std::max(worst, std::abs(model(nu).re - direct));
      EXPECT_NEAR(model(nu).re, direct, 2e-7) << offset << " " << nu;
      EXPECT_EQ(model(nu).im, 0.0);
    }
  }
  std::printf("offset transfer worst error %.3g\n", worst);
}

// Without radial tilt the spot is symmetric across the track, so the two
// neighbours give the same transfer; with it, mirroring the tilt mirrors
// the neighbours.
TEST(AdjacentTracksTest, RadialTiltMirrorsTheNeighbours) {
  const PitCrossSection pit{
      .width_m = 0.8e-6, .wall_run_m = 0.1e-6, .floor_phase_rad = 3.0};
  const ReadoutTransferModel inner(kNa, kRim, pit, ReadoutAberration{},
                                   -kPitch);
  const ReadoutTransferModel outer(kNa, kRim, pit, ReadoutAberration{}, kPitch);
  for (const double nu : {200e3, 700e3}) {
    EXPECT_NEAR(inner(nu).re, outer(nu).re, 1e-15);
  }
  const ReadoutAberration plus{.radial_tilt_rad = 8e-3};
  const ReadoutAberration minus{.radial_tilt_rad = -8e-3};
  const ReadoutTransferModel tilted_inner(kNa, kRim, pit, plus, -kPitch);
  const ReadoutTransferModel tilted_outer(kNa, kRim, pit, plus, kPitch);
  const ReadoutTransferModel mirrored_outer(kNa, kRim, pit, minus, kPitch);
  double asymmetry = 0.0;
  for (const double nu : {200e3, 700e3}) {
    EXPECT_NEAR(tilted_inner(nu).re, mirrored_outer(nu).re, 1e-9);
    EXPECT_NEAR(tilted_inner(nu).im, mirrored_outer(nu).im, 1e-9);
    asymmetry = std::max(asymmetry,
                         std::abs(tilted_inner(nu).re - tilted_outer(nu).re) /
                             std::abs(tilted_outer(nu).re));
  }
  // Radial coma throws the spot's light to one side.
  EXPECT_GT(asymmetry, 0.05);
}

// A tracking offset moves the spot off the pits: the transfer falls,
// equally either way across a symmetric spot.
TEST(AdjacentTracksTest, TrackingOffsetLowersTheTransferSymmetrically) {
  const PitCrossSection pit{
      .width_m = 0.8e-6, .wall_run_m = 0.1e-6, .floor_phase_rad = 3.0};
  const ReadoutTransferModel centred(kNa, kRim, pit, ReadoutAberration{});
  const ReadoutTransferModel out(kNa, kRim, pit, ReadoutAberration{}, -0.1e-6);
  const ReadoutTransferModel in(kNa, kRim, pit, ReadoutAberration{}, 0.1e-6);
  for (const double nu : {0.0, 300e3, 782e3}) {
    EXPECT_LT(out(nu).re, centred(nu).re) << nu;
    EXPECT_NEAR(out(nu).re, in(nu).re, 1e-15) << nu;
  }
}

// The neighbour kernel's transform is the offset transfer within a bound
// small against the crosstalk itself (S11 note, "Adjacent tracks").
TEST(AdjacentTracksTest, NeighbourKernelTransformIsTheOffsetTransfer) {
  const PitCrossSection pit{
      .width_m = 0.8e-6, .wall_run_m = 0.1e-6, .floor_phase_rad = 3.0};
  for (const double pitch : {1.4e-6, kPitch, 2.0e-6}) {
    const ReadoutTransferModel model(kNa, kRim, pit, ReadoutAberration{},
                                     pitch);
    const EdgeResponseTable table = MakeReadoutEdgeResponse(model);
    double worst = 0.0;
    for (double nu = 110e3; nu < Cutoff(); nu += 11e3) {
      worst = std::max(worst, std::abs(table.Transfer(nu) - model(nu).re));
    }
    std::printf("neighbour kernel at %.4g um: worst error %.3g\n", pitch * 1e6,
                worst);
    EXPECT_LT(worst, 2e-5) << pitch;
  }
}

// A spiral of small radius read by a fast spot, so that several
// revolutions fit in a unit test. The pattern has a whole number of
// periods per revolution, so every revolution carries the same pattern at
// the same angle and the neighbours' carriers stay in phase with the
// followed track's (as a static picture does on a CAV disc).
struct LockedSpiral {
  static constexpr double kRadiusMm = 2.0;
  static constexpr int kPeriodsPerTurn = 8796;  // ≈ 700 pits/mm
  static constexpr double kSpeed = 50.0;        // m/s
};

std::vector<ScanBlock> LockedEdges(const CuttingTrajectory& cutting,
                                   double turns) {
  // Edges at the quarter and three-quarter periods of each pattern period,
  // the pattern being a function of the disc angle only.
  std::vector<ScanBlock> blocks;
  ScanBlock block;
  EdgePolarity polarity = EdgePolarity::kPitEnd;
  const double per_turn = LockedSpiral::kPeriodsPerTurn;
  for (double k = 0.25; k < turns * per_turn; k += 0.5) {
    const double t = k / (per_turn * ntsc::kFrameRateHz);
    block.edges.push_back(PitEdge{.arc_length_m = cutting.ArcLengthAt(t),
                                  .radius_m = cutting.RadiusAt(t),
                                  .polarity = polarity});
    polarity = polarity == EdgePolarity::kPitEnd ? EdgePolarity::kPitStart
                                                 : EdgePolarity::kPitEnd;
    if (block.edges.size() == 97) {
      block.complete_until_s =
          block.edges.back().arc_length_m / LockedSpiral::kSpeed;
      block.complete_until_m = block.edges.back().arc_length_m;
      blocks.push_back(block);
      block = ScanBlock{};
    }
  }
  block.complete_until_s =
      cutting.ArcLengthAt(turns / ntsc::kFrameRateHz) / LockedSpiral::kSpeed;
  block.complete_until_m = cutting.ArcLengthAt(turns / ntsc::kFrameRateHz);
  blocks.push_back(block);
  return blocks;
}

std::vector<double> RenderLocked(const std::vector<ReadTrack>& tracks,
                                 const CuttingTrajectory& cutting,
                                 double contrast, double turns) {
  const test::ConstantSpeedTrajectory spot(LockedSpiral::kSpeed);
  const double length = cutting.ArcLengthAt(turns / ntsc::kFrameRateHz);
  const auto samples = static_cast<std::int64_t>(
      std::floor(length / LockedSpiral::kSpeed * kReadoutRateHz));
  MultiTrackRenderer renderer(
      tracks, &cutting, &spot, contrast,
      {.sample_count = samples, .end_arc_length_m = length}, std::nullopt);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block : LockedEdges(cutting, turns)) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  return levels;
}

// Plan Task 9.2: the crosstalk a rendered pattern carries is the
// neighbours' fundamental through their offset transfer, (2/π)·m·(H_in +
// H_out), in phase with the followed track's; and the mean includes the
// neighbours' ½·m·G.
TEST(AdjacentTracksTest, RenderedCrosstalkIsTheNeighboursThroughTheirKernels) {
  const PitCrossSection pit{
      .width_m = 0.8e-6, .wall_run_m = 0.1e-6, .floor_phase_rad = 3.0};
  const double m = PitDepthContrast(pit.floor_phase_rad);
  const CuttingTrajectory cutting(
      Cutter(DiscFormat::kCav, LockedSpiral::kRadiusMm), NtscTiming());
  const ReadoutTransferModel main(kNa, kRim, pit, ReadoutAberration{});
  const ReadoutTransferModel inner(kNa, kRim, pit, ReadoutAberration{},
                                   -kPitch);
  const ReadoutTransferModel outer(kNa, kRim, pit, ReadoutAberration{}, kPitch);
  const EdgeResponseTable main_table = MakeReadoutEdgeResponse(main);
  const EdgeResponseTable inner_table = MakeReadoutEdgeResponse(inner);
  const EdgeResponseTable outer_table = MakeReadoutEdgeResponse(outer);
  const ReadTrack followed{
      .response = &main_table, .turns = 0, .dc_gain = main(0.0).re};
  const std::vector<double> alone = RenderLocked({followed}, cutting, m, 3.0);
  const std::vector<double> together = RenderLocked(
      {followed,
       ReadTrack{
           .response = &inner_table, .turns = -1, .dc_gain = inner(0.0).re},
       ReadTrack{
           .response = &outer_table, .turns = 1, .dc_gain = outer(0.0).re}},
      cutting, m, 3.0);
  ASSERT_EQ(alone.size(), together.size());

  // The middle revolution, which has both neighbours.
  const double r = cutting.RadiusAt(1.5 / ntsc::kFrameRateHz);
  const double revolution = 2.0 * std::numbers::pi * r;
  const auto per_turn = static_cast<std::size_t>(
      revolution / LockedSpiral::kSpeed * kReadoutRateHz);
  std::vector<double> difference;
  std::vector<double> followed_only;
  std::vector<double> positions;
  for (std::size_t n = per_turn + (per_turn / 10);
       n < (2 * per_turn) - (per_turn / 10); ++n) {
    const double x =
        static_cast<double>(n) / kReadoutRateHz * LockedSpiral::kSpeed;
    // Pattern phase as a function of the disc angle.
    const double t = cutting.TimeAtArcLength(x);
    positions.push_back(t * ntsc::kFrameRateHz);
    difference.push_back(together[n] - alone[n]);
    followed_only.push_back(alone[n]);
  }
  double mean = 0.0;
  for (const double value : difference) {
    mean += value;
  }
  mean /= static_cast<double>(difference.size());
  for (double& value : difference) {
    value -= mean;
  }
  const double turn_frequency = LockedSpiral::kPeriodsPerTurn;
  const test::SinusoidFit crosstalk =
      test::FitSinusoid(difference, positions, turn_frequency);
  const test::SinusoidFit signal =
      test::FitSinusoid(followed_only, positions, turn_frequency);
  const double v_inner =
      LockedSpiral::kPeriodsPerTurn / (2.0 * std::numbers::pi * (r - kPitch));
  const double v_outer =
      LockedSpiral::kPeriodsPerTurn / (2.0 * std::numbers::pi * (r + kPitch));
  const double predicted =
      2.0 / std::numbers::pi * m * (inner(v_inner).re + outer(v_outer).re);
  std::printf("crosstalk fundamental %.6g predicted %.6g (%.1f dB)\n",
              crosstalk.amplitude, std::abs(predicted),
              20.0 * std::log10(crosstalk.amplitude / signal.amplitude));
  EXPECT_NEAR(crosstalk.amplitude, std::abs(predicted),
              0.01 * std::abs(predicted));
  // In phase with the followed track's carrier (or in antiphase, where the
  // offset transfer is negative).
  const double phase = std::remainder(crosstalk.phase_rad - signal.phase_rad,
                                      2.0 * std::numbers::pi);
  EXPECT_NEAR(std::abs(phase), predicted > 0.0 ? 0.0 : std::numbers::pi, 0.02);
  EXPECT_NEAR(mean, -0.5 * m * (inner(0.0).re + outer(0.0).re), 1e-6);
}

}  // namespace
}  // namespace ld_creator
