/*
 * File:        test_tracking_readout.cpp
 * Module:      tests
 * Purpose:     Unit tests for the S11 readout off the track and out of focus
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/phase_pit_renderer.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ld_creator/standards/standard_timing.h"
#include "ntsc_constants.h"
#include "pit_train.h"

namespace ld_creator {
namespace {

constexpr double kPitchM = 1.6667e-6;
constexpr double kSpeed = 10.0;
constexpr double kPeriod = 1e-3 / 640.0;
constexpr double kRecordM = 6e-3;
// 575 µs at 80 MHz.
constexpr std::int64_t kSamples = 46'000;
constexpr ReadoutExtent kExtent{.sample_count = kSamples,
                                .end_arc_length_m = kRecordM};

DiscCutterConfig Cav() {
  return {.format = DiscFormat::kCav,
          .start_radius_mm = 55.0,
          .track_pitch_um = 1.6667,
          .linear_velocity_m_s = std::nullopt};
}

const EdgeResponseTable& Narrow() {
  static const EdgeResponseTable table = MakeReadoutEdgeResponse(0.40, 0.23);
  return table;
}

const EdgeResponseTable& Wide() {
  static const EdgeResponseTable table = MakeReadoutEdgeResponse(0.30, 0.5);
  return table;
}

// A crossing that stays on the track: from 100 µs the spot moves out by
// 0.3 µm over 300 µs, then settles. The render's first 8000 samples are on
// track.
PlaybackSchedule OffTrackSchedule(const CuttingTrajectory& cutting) {
  const PlaybackConfig playback{.field_count = 2,
                                .jumps = {{.kind = TrackJumpKind::kUnintended,
                                           .time_s = 100e-6,
                                           .tracks = 0,
                                           .crossing_us = 300.0,
                                           .residual_um = 0.3}}};
  return {playback, cutting, NtscTiming()};
}

TrackingGeometry OffsetGeometry(const PlaybackSchedule& schedule) {
  return {
      .schedule = &schedule,
      .pitch_m = kPitchM,
      .focus_limit_m = kFocusRenderLimitM,
      .offset_grid = MakeNodeGrid(0.0, schedule.LowestOffset(),
                                  schedule.HighestOffset(), kPitchM / 32.0)};
}

template <typename Renderer>
std::vector<double> RenderAll(Renderer* renderer, std::size_t per_block) {
  std::vector<double> levels;
  PhotocurrentBlock out;
  const auto take = [&] {
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  };
  for (const ScanBlock& block :
       test::PitTrain(kPeriod, kRecordM, kSpeed, per_block)) {
    renderer->Process(block, &out);
    take();
    while (renderer->Drain(&out)) {
      take();
    }
  }
  renderer->Finish(&out);
  take();
  while (renderer->Drain(&out)) {
    take();
  }
  return levels;
}

TEST(ReadoutNodeGridTest, GridHoldsTheAnchorAndCoversTheRange) {
  const ReadoutNodeGrid grid = MakeNodeGrid(0.1, -0.35, 0.22, 0.1);
  EXPECT_NEAR(grid.first_m, -0.4, 1e-15);
  EXPECT_EQ(grid.count, 8U);
  EXPECT_NEAR(grid.ValueAt(5), 0.1, 1e-15);
  EXPECT_LE(grid.ValueAt(0), -0.35);
  EXPECT_GE(grid.ValueAt(grid.count - 1), 0.22);
}

TEST(ReadoutNodeGridTest, LocateGivesTheNodeBelowAndTheWeightAbove) {
  const ReadoutNodeGrid grid = MakeNodeGrid(0.0, -0.3, 0.3, 0.1);
  const ReadoutNodeGrid::Place mid = grid.Locate(0.125);
  EXPECT_NEAR(grid.ValueAt(mid.node) + (mid.weight * grid.spacing_m), 0.125,
              1e-15);
  EXPECT_NEAR(mid.weight, 0.25, 1e-12);
  // Clamped at both ends; the top is the last interval at weight 1.
  EXPECT_EQ(grid.Locate(-1.0).node, 0U);
  EXPECT_EQ(grid.Locate(-1.0).weight, 0.0);
  EXPECT_EQ(grid.Locate(1.0).node, grid.count - 2);
  EXPECT_EQ(grid.Locate(1.0).weight, 1.0);
  // One node: that node.
  const ReadoutNodeGrid single = MakeNodeGrid(0.0, 0.0, 0.0, 0.1);
  EXPECT_EQ(single.count, 1U);
  EXPECT_EQ(single.Locate(0.05).node, 0U);
  EXPECT_EQ(single.Locate(0.05).weight, 0.0);
}

TEST(FocusSignalLimitTest, IsTwoPitchesOfBlurCappedAtTenMicrometres) {
  const double sine = 0.40 / 1.525;
  const double tangent = sine / std::sqrt(1.0 - (sine * sine));
  EXPECT_NEAR(FocusSignalLimit(1.0e-6, 0.40), 2.0e-6 / tangent, 1e-18);
  // At the LaserVision pitch the blur reaches two pitches beyond 12 µm.
  EXPECT_EQ(FocusSignalLimit(kPitchM, 0.40), kFocusRenderLimitM);
}

TEST(TrackingGeometryTest, OffsetIsMeasuredFromTheNearestTrack) {
  const CuttingTrajectory cutting(Cav(), NtscTiming());
  const PlaybackConfig playback{.field_count = 10,
                                .jumps = {{.kind = TrackJumpKind::kCommanded,
                                           .field = 3,
                                           .tracks = 2,
                                           .crossing_us = 600.0}}};
  const PlaybackSchedule schedule(playback, cutting, NtscTiming());
  const double static_offset = 0.1 * kPitchM;
  const TrackingGeometry geometry{
      .schedule = &schedule,
      .pitch_m = kPitchM,
      .static_offset_m = static_offset,
      .focus_limit_m = kFocusRenderLimitM,
      .offset_grid = MakeNodeGrid(static_offset, -0.5 * kPitchM, 0.5 * kPitchM,
                                  kPitchM / 32.0)};
  // Before the jump: on track.
  EXPECT_EQ(geometry.Locate(0.01).kind, NodeSample::Kind::kStatic);
  // Half way, q = p: u = 1.1p, one track out at 0.1p. On the measured
  // trapezoid S(s) = ½ at s = ½·(1 − a/2 − b/2) + a/2.
  const TrackingSpan& crossing = schedule.TrackingSpans()[0];
  const double half_way = (0.5 * (1.0 - (0.5 * kCrossingAccelerationFraction) -
                                  (0.5 * kCrossingBrakingFraction))) +
                          (0.5 * kCrossingAccelerationFraction);
  const double mid =
      crossing.start_s + (half_way * (crossing.end_s - crossing.start_s));
  const NodeSample sample = geometry.Locate(mid);
  EXPECT_EQ(sample.kind, NodeSample::Kind::kOffset);
  EXPECT_EQ(sample.turn, 1);
  EXPECT_NEAR(geometry.offset_grid.ValueAt(sample.node) +
                  (sample.weight * geometry.offset_grid.spacing_m),
              static_offset, 1e-15);
  // On a node: weight 0 there, or 1 from the node below, as rounding falls.
  EXPECT_NEAR(std::min(sample.weight, 1.0 - sample.weight), 0.0, 1e-9);
}

TEST(TrackingGeometryTest, FocusBeyondTheLimitHasNoSignal) {
  const CuttingTrajectory cutting(Cav(), NtscTiming());
  const PlaybackConfig playback{
      .field_count = 10,
      .start_up = StartUpConfig{.speed_fraction = 0.3,
                                .focus_start_um = -12.0,
                                .focus_rate_um_per_ms = 4.0,
                                .run_up_ms = 20.0}};
  const PlaybackSchedule schedule(playback, cutting, NtscTiming());
  const TrackingGeometry geometry{
      .schedule = &schedule,
      .pitch_m = kPitchM,
      .focus_limit_m = kFocusRenderLimitM,
      .focus_grid = MakeNodeGrid(0.0, -kFocusRenderLimitM, kFocusRenderLimitM,
                                 kFocusNodeSpacingM)};
  // −12 µm at 4 µm/ms: beyond −10 µm for the first 0.5 ms.
  EXPECT_EQ(geometry.Locate(0.0004).kind, NodeSample::Kind::kNoSignal);
  const NodeSample focus = geometry.Locate(0.002);
  EXPECT_EQ(focus.kind, NodeSample::Kind::kFocus);
  EXPECT_NEAR(geometry.focus_grid.ValueAt(focus.node) +
                  (focus.weight * geometry.focus_grid.spacing_m),
              -4e-6, 1e-15);
  // The run-up: open loop about the track.
  EXPECT_EQ(geometry.Locate(0.01).kind, NodeSample::Kind::kOffset);
}

TEST(MultiTrackTrackingTest, NodesOfTheStaticTracksReproduceTheStaticRead) {
  const CuttingTrajectory cutting(Cav(), NtscTiming());
  const PlaybackSchedule schedule = OffTrackSchedule(cutting);
  const TrackingGeometry geometry = OffsetGeometry(schedule);
  const std::vector<ReadTrack> tracks = {{.response = &Narrow(), .turns = 0}};
  const test::ConstantSpeedTrajectory spot(kSpeed);
  MultiTrackRenderer plain(tracks, &cutting, &spot, 0.8, kExtent, std::nullopt);
  const std::vector<double> reference = RenderAll(&plain, 200);
  MultiTrackRenderer tracked(tracks, &cutting, &spot, 0.8, kExtent,
                             std::nullopt);
  tracked.SetTracking({.geometry = geometry,
                       .offset_nodes = std::vector<std::vector<ReadTrack>>(
                           geometry.offset_grid.count, tracks)});
  const std::vector<double> levels = RenderAll(&tracked, 61);
  ASSERT_EQ(levels.size(), reference.size());
  for (std::size_t n = 0; n < levels.size(); ++n) {
    ASSERT_NEAR(levels[n], reference[n], 1e-12) << n;
  }
}

TEST(MultiTrackTrackingTest, SampleBetweenNodesBlendsTheirPhotocurrents) {
  const CuttingTrajectory cutting(Cav(), NtscTiming());
  const PlaybackSchedule schedule = OffTrackSchedule(cutting);
  const TrackingGeometry geometry = OffsetGeometry(schedule);
  const std::vector<ReadTrack> narrow = {{.response = &Narrow(), .turns = 0}};
  const std::vector<ReadTrack> wide = {{.response = &Wide(), .turns = 0}};
  const test::ConstantSpeedTrajectory spot(kSpeed);
  MultiTrackRenderer narrow_read(narrow, &cutting, &spot, 0.8, kExtent,
                                 std::nullopt);
  MultiTrackRenderer wide_read(wide, &cutting, &spot, 0.8, kExtent,
                               std::nullopt);
  const std::vector<double> a = RenderAll(&narrow_read, 200);
  const std::vector<double> b = RenderAll(&wide_read, 200);
  // Even nodes narrow, odd wide.
  std::vector<std::vector<ReadTrack>> nodes;
  for (std::size_t k = 0; k < geometry.offset_grid.count; ++k) {
    nodes.push_back(k % 2 == 0 ? narrow : wide);
  }
  std::vector<double> levels;
  for (const unsigned int threads : {1U, 4U}) {
    MultiTrackRenderer tracked(narrow, &cutting, &spot, 0.8, kExtent,
                               std::nullopt, nullptr, threads);
    tracked.SetTracking({.geometry = geometry, .offset_nodes = nodes});
    const std::vector<double> rendered = RenderAll(&tracked, 97);
    if (levels.empty()) {
      levels = rendered;
    } else {
      // Independent of the thread count.
      ASSERT_EQ(rendered, levels);
    }
  }
  ASSERT_EQ(levels.size(), a.size());
  std::size_t disturbed = 0;
  for (std::size_t n = 0; n < levels.size(); ++n) {
    const NodeSample place =
        geometry.Locate(static_cast<double>(n) / kReadoutRateHz);
    if (place.kind == NodeSample::Kind::kStatic) {
      ASSERT_NEAR(levels[n], a[n], 1e-12) << n;
      continue;
    }
    ++disturbed;
    const double low = place.node % 2 == 0 ? a[n] : b[n];
    const double high = place.node % 2 == 0 ? b[n] : a[n];
    ASSERT_NEAR(levels[n], ((1.0 - place.weight) * low) + (place.weight * high),
                1e-12)
        << n;
  }
  EXPECT_GT(disturbed, 30'000U);
}

// The phase-pit kernels of one field.
struct PhasePitNode {
  PhasePitSpectra spectra;
  PhasePitTrackKernels kernels;
  std::vector<PhasePitTrack> tracks;

  explicit PhasePitNode(double width_um)
      : spectra(BuildPhasePitSpectra(
            PhasePitPupilField({.numerical_aperture = 0.40,
                                .rim_intensity = 0.23,
                                .pit = {.width_m = width_um * 1e-6,
                                        .wall_run_m = 0.104e-6,
                                        .floor_phase_rad = 2.9}},
                               {0.0}),
            2)),
        kernels(MakePhasePitTrackKernels(spectra, 0)),
        tracks({{.bank = &kernels.bank,
                 .mode_of = kernels.mode_of,
                 .mean = kernels.mean,
                 .turns = 0}}) {}
};

std::vector<double> RenderPhasePit(const PhasePitNode& node,
                                   const PhasePitTrackingNodes* tracking,
                                   const CuttingTrajectory& cutting,
                                   unsigned int threads) {
  const test::ConstantSpeedTrajectory spot(kSpeed);
  PhasePitRenderer renderer(node.tracks, node.spectra.modes.size(),
                            node.spectra.contrast, &cutting, &spot, kExtent,
                            std::nullopt, threads);
  if (tracking != nullptr) {
    renderer.SetTracking(*tracking);
  }
  return RenderAll(&renderer, 113);
}

TEST(PhasePitTrackingTest, SampleBetweenNodesBlendsTheirPhotocurrents) {
  const CuttingTrajectory cutting(Cav(), NtscTiming());
  const PlaybackSchedule schedule = OffTrackSchedule(cutting);
  const TrackingGeometry geometry = OffsetGeometry(schedule);
  const PhasePitNode narrow(0.5);
  const PhasePitNode wide(0.7);
  const std::vector<double> a = RenderPhasePit(narrow, nullptr, cutting, 2);
  const std::vector<double> b = RenderPhasePit(wide, nullptr, cutting, 2);
  PhasePitTrackingNodes tracking{.geometry = geometry};
  for (std::size_t k = 0; k < geometry.offset_grid.count; ++k) {
    const PhasePitNode& node = k % 2 == 0 ? narrow : wide;
    tracking.offset_nodes.push_back(node.tracks);
    tracking.offset_mode_counts.push_back(node.spectra.modes.size());
  }
  const std::vector<double> levels =
      RenderPhasePit(narrow, &tracking, cutting, 1);
  EXPECT_EQ(RenderPhasePit(narrow, &tracking, cutting, 4), levels);
  ASSERT_EQ(levels.size(), a.size());
  for (std::size_t n = 0; n < levels.size(); ++n) {
    const NodeSample place =
        geometry.Locate(static_cast<double>(n) / kReadoutRateHz);
    if (place.kind == NodeSample::Kind::kStatic) {
      ASSERT_EQ(levels[n], a[n]) << n;
      continue;
    }
    const double low = place.node % 2 == 0 ? a[n] : b[n];
    const double high = place.node % 2 == 0 ? b[n] : a[n];
    ASSERT_NEAR(levels[n], ((1.0 - place.weight) * low) + (place.weight * high),
                1e-12)
        << n;
  }
}

}  // namespace
}  // namespace ld_creator
