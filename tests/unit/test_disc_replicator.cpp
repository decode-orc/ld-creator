/*
 * File:        test_disc_replicator.cpp
 * Module:      tests
 * Purpose:     Unit tests for S9 and S10 at their ideal settings
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/disc_replicator.h"
#include "ld_creator/playback_mechanics/playback_mechanics.h"
#include "ld_creator/standards/standard_timing.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

PitEdgeBlock SomeEdges() {
  PitEdgeBlock block;
  block.edges = {{.arc_length_m = 1e-6,
                  .radius_m = 0.055,
                  .polarity = EdgePolarity::kPitEnd},
                 {.arc_length_m = 1.6e-6,
                  .radius_m = 0.055,
                  .polarity = EdgePolarity::kPitStart}};
  block.complete_until_m = 2e-6;
  return block;
}

DiscCutterConfig Cav() {
  return {.format = DiscFormat::kCav,
          .start_radius_mm = 55.0,
          .track_pitch_um = 1.6667,
          .linear_velocity_m_s = std::nullopt};
}

DiscCutterConfig Clv() {
  return {.format = DiscFormat::kClv,
          .start_radius_mm = 55.0,
          .track_pitch_um = 1.6667,
          .linear_velocity_m_s = 11.0};
}

// Plan Task 5.1 acceptance: S9 is an exact copy.
TEST(ExactCopyReplicatorTest, PressedDiscEqualsTheCutPitMap) {
  ExactCopyReplicator replicator;
  const PitEdgeBlock input = SomeEdges();
  PitEdgeBlock output;
  replicator.Process(input, &output);
  ASSERT_EQ(output.edges.size(), input.edges.size());
  for (std::size_t i = 0; i < input.edges.size(); ++i) {
    EXPECT_EQ(output.edges[i].arc_length_m, input.edges[i].arc_length_m);
    EXPECT_EQ(output.edges[i].radius_m, input.edges[i].radius_m);
    EXPECT_EQ(output.edges[i].polarity, input.edges[i].polarity);
  }
  EXPECT_EQ(output.complete_until_m, input.complete_until_m);
  replicator.Finish(&output);
  EXPECT_TRUE(output.edges.empty());
  EXPECT_EQ(output.complete_until_m, input.complete_until_m);
}

// Plan Task 5.1 acceptance: the spot follows the S8 trajectory.
TEST(LockedPlaybackMechanicsTest, SpotTrajectoryEqualsTheCuttingTrajectory) {
  for (const DiscCutterConfig& config : {Cav(), Clv()}) {
    const CuttingTrajectory cutting(config, NtscTiming());
    const LockedPlaybackMechanics mechanics(cutting);
    for (double tau = 0.0; tau < 100.0; tau += 3.7) {
      EXPECT_EQ(mechanics.Trajectory().ArcLengthAt(tau),
                cutting.ArcLengthAt(tau));
      EXPECT_EQ(mechanics.Trajectory().SpeedAt(tau), cutting.SpeedAt(tau));
    }
  }
}

TEST(LockedPlaybackMechanicsTest, PassesEdgesAndConvertsTheWatermark) {
  const CuttingTrajectory cutting(Cav(), NtscTiming());
  LockedPlaybackMechanics mechanics(cutting);
  const PitEdgeBlock input = SomeEdges();
  ScanBlock output;
  mechanics.Process(input, &output);
  ASSERT_EQ(output.edges.size(), input.edges.size());
  EXPECT_EQ(output.edges[1].arc_length_m, input.edges[1].arc_length_m);
  EXPECT_NEAR(cutting.ArcLengthAt(output.complete_until_s),
              input.complete_until_m, 1e-18);
}

TEST(CuttingTrajectoryTest, TimeAtArcLengthInvertsArcLength) {
  for (const DiscCutterConfig& config : {Cav(), Clv()}) {
    const CuttingTrajectory cutting(config, NtscTiming());
    for (double t = 0.0; t < 3600.0; t += 61.3) {
      const double x = cutting.ArcLengthAt(t);
      EXPECT_NEAR(cutting.TimeAtArcLength(x), t, 1e-12 * (1.0 + t)) << t;
    }
  }
}

TEST(CuttingTrajectoryTest, SpeedIsTheDerivativeOfArcLength) {
  for (const DiscCutterConfig& config : {Cav(), Clv()}) {
    const CuttingTrajectory cutting(config, NtscTiming());
    for (double t = 1.0; t < 1000.0; t += 97.0) {
      const double step = 1e-3;
      const double numeric =
          (cutting.ArcLengthAt(t + step) - cutting.ArcLengthAt(t - step)) /
          (2.0 * step);
      EXPECT_NEAR(cutting.SpeedAt(t), numeric, 1e-7 * numeric);
    }
  }
}

// A pit train: an edge every 0.5 µm from 0.25 µm, starting with a pit end.
std::vector<PitEdge> Train(double length_m) {
  std::vector<PitEdge> edges;
  EdgePolarity polarity = EdgePolarity::kPitEnd;
  for (double x = 0.25e-6; x < length_m; x += 0.5e-6) {
    edges.push_back(
        {.arc_length_m = x, .radius_m = 0.055, .polarity = polarity});
    polarity = polarity == EdgePolarity::kPitEnd ? EdgePolarity::kPitStart
                                                 : EdgePolarity::kPitEnd;
  }
  return edges;
}

// The pattern p (1 on a pit) at x, from edges in order; the state before
// the first edge is the one it leaves.
bool PitAt(const std::vector<PitEdge>& edges, double x) {
  bool pit = !edges.empty() && edges.front().polarity == EdgePolarity::kPitEnd;
  for (const PitEdge& edge : edges) {
    if (edge.arc_length_m > x) {
      break;
    }
    pit = edge.polarity == EdgePolarity::kPitStart;
  }
  return pit;
}

std::vector<PitEdge> Replicate(const std::vector<PitEdge>& edges,
                               std::vector<ArcInterval> intervals,
                               std::size_t edges_per_block) {
  const CuttingTrajectory cutting(Cav(), TimingFor(VideoStandard::kNtsc));
  DefectReplicator replicator(std::move(intervals), &cutting);
  std::vector<PitEdge> out;
  PitEdgeBlock output;
  for (std::size_t i = 0; i < edges.size(); i += edges_per_block) {
    PitEdgeBlock input;
    const std::size_t end = std::min(edges.size(), i + edges_per_block);
    input.edges.assign(edges.begin() + static_cast<std::ptrdiff_t>(i),
                       edges.begin() + static_cast<std::ptrdiff_t>(end));
    input.complete_until_m = end < edges.size()
                                 ? edges[end].arc_length_m
                                 : edges.back().arc_length_m + 1e-6;
    replicator.Process(input, &output);
    EXPECT_LE(output.complete_until_m, input.complete_until_m);
    out.insert(out.end(), output.edges.begin(), output.edges.end());
  }
  replicator.Finish(&output);
  out.insert(out.end(), output.edges.begin(), output.edges.end());
  return out;
}

// D2's modulation loss: the pattern is land inside each interval and the
// cut pattern outside it; the edges stay alternating and in order.
TEST(DefectReplicatorTest, LeavesLandInsideTheDefectAndTheCutPatternOutside) {
  const std::vector<PitEdge> cut = Train(60e-6);
  const std::vector<ArcInterval> intervals = {
      {.start_m = 10.1e-6, .end_m = 20.6e-6},
      {.start_m = 30.35e-6, .end_m = 31.0e-6}};
  const std::vector<PitEdge> pressed = Replicate(cut, intervals, 1000);
  for (std::size_t i = 1; i < pressed.size(); ++i) {
    EXPECT_GE(pressed[i].arc_length_m, pressed[i - 1].arc_length_m);
    EXPECT_NE(pressed[i].polarity, pressed[i - 1].polarity) << i;
  }
  for (double x = 0.01e-6; x < 60e-6; x += 0.0371e-6) {
    bool inside = false;
    for (const ArcInterval& interval : intervals) {
      inside = inside || (x >= interval.start_m && x <= interval.end_m);
    }
    EXPECT_EQ(PitAt(pressed, x), !inside && PitAt(cut, x)) << x;
  }
  // An inserted edge carries the trajectory's radius there.
  const auto inserted =
      std::find_if(pressed.begin(), pressed.end(),
                   [](const PitEdge& e) { return e.arc_length_m == 10.1e-6; });
  ASSERT_NE(inserted, pressed.end());
  EXPECT_NEAR(inserted->radius_m, 0.055, 1e-9);
}

TEST(DefectReplicatorTest, OutputDoesNotDependOnBlockSize) {
  const std::vector<PitEdge> cut = Train(40e-6);
  const std::vector<ArcInterval> intervals = {
      {.start_m = 0.1e-6, .end_m = 3.3e-6},
      {.start_m = 17.5e-6, .end_m = 22e-6}};
  const std::vector<PitEdge> whole = Replicate(cut, intervals, 10000);
  for (const std::size_t block : {1U, 3U, 7U}) {
    const std::vector<PitEdge> split = Replicate(cut, intervals, block);
    ASSERT_EQ(split.size(), whole.size()) << block;
    for (std::size_t i = 0; i < whole.size(); ++i) {
      EXPECT_EQ(split[i].arc_length_m, whole[i].arc_length_m);
      EXPECT_EQ(split[i].polarity, whole[i].polarity);
    }
  }
}

TEST(DefectReplicatorTest, NoIntervalsIsAnExactCopy) {
  const std::vector<PitEdge> cut = Train(20e-6);
  const std::vector<PitEdge> pressed = Replicate(cut, {}, 5);
  ASSERT_EQ(pressed.size(), cut.size());
  for (std::size_t i = 0; i < cut.size(); ++i) {
    EXPECT_EQ(pressed[i].arc_length_m, cut[i].arc_length_m);
    EXPECT_EQ(pressed[i].polarity, cut[i].polarity);
  }
}

TEST(DefectReplicatorTest, ModulationLossIntervalsAreTheUnionOfCrossings) {
  const CuttingTrajectory cutting(Cav(), TimingFor(VideoStandard::kNtsc));
  // Two overlapping spots and one apart, on the track at 0.25 turns.
  const double radius = 1.6667e-6 * (std::floor(55.2e-3 / 1.6667e-6) + 0.25);
  std::vector<Defect> defects(3);
  for (std::size_t i = 0; i < defects.size(); ++i) {
    defects[i].radius_m = radius;
    defects[i].length_m = 10e-6;
    defects[i].width_m = 1e-6;
    defects[i].loss = DefectLoss::kModulation;
  }
  defects[0].angle_turns = 0.25;
  defects[1].angle_turns = 0.25 + (5e-6 / (2.0 * std::numbers::pi * radius));
  // On the track a quarter turn on, a quarter pitch further out.
  defects[2].angle_turns = 0.5;
  defects[2].radius_m = radius + (0.25 * 1.6667e-6);
  const DefectMap map(defects, cutting, 0.0, cutting.ArcLengthAtTurns(400.0));
  const std::vector<ArcInterval> intervals = ModulationLossIntervals(map);
  ASSERT_EQ(intervals.size(), 2U);
  EXPECT_NEAR(intervals[0].end_m - intervals[0].start_m, 15e-6, 1e-9);
  EXPECT_NEAR(intervals[1].end_m - intervals[1].start_m, 10e-6, 1e-9);
}

}  // namespace
}  // namespace ld_creator
