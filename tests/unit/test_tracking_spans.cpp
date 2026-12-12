/*
 * File:        test_tracking_spans.cpp
 * Module:      tests
 * Purpose:     Unit tests for the S10 loss of tracking and start-up
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/playback_mechanics/playback_mechanics.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ld_creator/standards/standard_timing.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

constexpr double kPitchM = 1.6667e-6;
constexpr double kPalFrameS = 0.04;

DiscCutterConfig Cav() {
  return {.format = DiscFormat::kCav,
          .start_radius_mm = 55.0,
          .track_pitch_um = 1.6667,
          .linear_velocity_m_s = std::nullopt};
}

TrackJumpConfig Crossing(std::int64_t field, std::int64_t tracks,
                         double crossing_us, double residual_um) {
  return {.kind = TrackJumpKind::kCommanded,
          .field = field,
          .tracks = tracks,
          .crossing_us = crossing_us,
          .residual_um = residual_um};
}

TEST(TrackingSpansTest, PlaybackWithoutLossOfTrackingHasNoSpans) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .field_count = 6,
      .jumps = {{.kind = TrackJumpKind::kCommanded, .field = 2, .tracks = 1}}};
  EXPECT_FALSE(playback.HasLossOfTracking());
  const PlaybackSchedule schedule(playback, cutting, timing);
  EXPECT_FALSE(schedule.HasTrackingSpans());
  EXPECT_FALSE(schedule.TrackingStateAt(0.05).disturbed);
  EXPECT_EQ(schedule.LowestTurnFrom(0.0), -1);
}

TEST(TrackingSpansTest, CrossingStartsAtTheJumpAndLandsWithItsResidual) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{.field_count = 10,
                                .jumps = {Crossing(3, 2, 500.0, 0.1)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 2U);
  ASSERT_EQ(schedule.TrackingSpans().size(), 2U);
  const TrackingSpan& crossing = schedule.TrackingSpans()[0];
  EXPECT_EQ(crossing.kind, TrackingSpanKind::kCrossing);
  EXPECT_NEAR(crossing.start_s, 0.06, 1e-15);
  EXPECT_NEAR(crossing.end_s, 0.0605, 1e-15);
  EXPECT_EQ(crossing.segment, 0U);
  // The new read starts at landing, two revolutions on.
  const PlaybackSegment& landed = schedule.Segments()[1];
  EXPECT_NEAR(landed.start_s, 0.0605, 1e-15);
  EXPECT_EQ(landed.tracks, 2);
  EXPECT_NEAR(landed.disc_offset_s - schedule.Segments()[0].disc_offset_s,
              2.0 * kPalFrameS, 1e-15);
  // Endpoints, 0 and 2p + r, and the measured trapezoid between: with
  // a = 0.01, b = 0.15 and v = 1/(1 − a/2 − b/2), S(½) = v·(½ − a/2).
  const double target = (2.0 * kPitchM) + 0.1e-6;
  const double peak = 1.0 / (1.0 - 0.005 - 0.075);
  EXPECT_DOUBLE_EQ(schedule.TrackingStateAt(0.06).offset_m, 0.0);
  EXPECT_NEAR(schedule.TrackingStateAt(0.06025).offset_m,
              target * peak * (0.5 - 0.005), 1e-15);
  EXPECT_NEAR(schedule.TrackingStateAt(0.0605 - 1e-12).offset_m, target, 1e-12);
  // The path starts at rest and comes to rest: S(a/2) = v·a/8, and
  // S(1 − b/2) = 1 − v·b/8.
  EXPECT_NEAR(schedule.TrackingStateAt(0.06 + (0.005 * 500e-6)).offset_m,
              target * peak * 0.01 / 8.0, 1e-15);
  EXPECT_NEAR(schedule.TrackingStateAt(0.06 + (0.925 * 500e-6)).offset_m,
              target * (1.0 - (peak * 0.15 / 8.0)), 1e-15);
  // The settling starts from the residual relative to the new track.
  const TrackingSpan& settling = schedule.TrackingSpans()[1];
  EXPECT_EQ(settling.kind, TrackingSpanKind::kSettling);
  EXPECT_EQ(settling.segment, 1U);
  EXPECT_DOUBLE_EQ(settling.from_m, 0.1e-6);
  EXPECT_DOUBLE_EQ(schedule.TrackingStateAt(0.0605).offset_m, 0.1e-6);
  EXPECT_NEAR(settling.end_s - settling.start_s,
              SettlingDuration(0.1e-6, TrackingServoConfig{}), 1e-15);
  // The crossing reaches two tracks out; the readout looks below the start.
  EXPECT_DOUBLE_EQ(schedule.HighestOffset(), target);
  EXPECT_LE(schedule.LowestTurnFrom(0.0), -2);
}

TEST(TrackingSpansTest, JumpsAtOneInstantTakeTheLastJumpsCrossing) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .field_count = 10,
      .jumps = {Crossing(3, -2, 100.0, 0.0), Crossing(3, 1, 300.0, -0.05)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 2U);
  EXPECT_EQ(schedule.Segments()[1].tracks, -1);
  const TrackingSpan& crossing = schedule.TrackingSpans()[0];
  EXPECT_NEAR(crossing.end_s - crossing.start_s, 300e-6, 1e-15);
  EXPECT_NEAR(crossing.to_m, -kPitchM - 0.05e-6, 1e-18);
  const std::vector<PlaybackEventSpan> events =
      PlaybackEventSpans(playback, timing);
  ASSERT_EQ(events.size(), 1U);
  EXPECT_NEAR(events[0].end_s - events[0].start_s, 300e-6, 1e-15);
}

TEST(TrackingSpansTest, SettlingOvershootMatchesTheClosedForm) {
  const TrackingServoConfig servo{.damping = 0.35,
                                  .natural_frequency_rad_s = 250.0};
  const double r = 0.2e-6;
  const double root = std::sqrt(1.0 - (0.35 * 0.35));
  const double first_overshoot = std::numbers::pi / (250.0 * root);
  EXPECT_DOUBLE_EQ(SettlingOffset(r, servo, 0.0), r);
  EXPECT_NEAR(SettlingOffset(r, servo, first_overshoot),
              -r * std::exp(-std::numbers::pi * 0.35 / root), 1e-18);
  // Zero velocity at the start: symmetric about t = 0 to first order.
  const double step = 1e-7;
  EXPECT_NEAR(SettlingOffset(r, servo, step), r, 1e-15);
  // The envelope reaches the settled offset at the duration.
  const double length = SettlingDuration(r, servo);
  EXPECT_NEAR(r * std::exp(-0.35 * 250.0 * length) / root, kSettledOffsetM,
              1e-20);
  EXPECT_EQ(SettlingDuration(0.5 * kSettledOffsetM, servo), 0.0);
  EXPECT_EQ(SettlingDuration(0.0, servo), 0.0);
}

TEST(TrackingSpansTest, OpenLoopDriftsOnePitchPerRevolutionAndClosesNearest) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  // 90 ms open: 2.25 revolutions at 25 per second.
  const PlaybackConfig playback{
      .field_count = 10, .open_loop = {{.time_s = 0.05, .duration_ms = 90.0}}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 2U);
  const TrackingSpan& open = schedule.TrackingSpans()[0];
  EXPECT_EQ(open.kind, TrackingSpanKind::kOpenLoop);
  // CAV, no eccentricity: q = −p·fr·(τ − τ_a), inward as the spiral moves
  // out under the spot.
  for (const double elapsed : {0.01, 0.04, 0.08}) {
    EXPECT_NEAR(schedule.TrackingStateAt(0.05 + elapsed).offset_m,
                -kPitchM * 25.0 * elapsed, 1e-12)
        << elapsed;
  }
  EXPECT_NEAR(open.lowest_m, -2.25 * kPitchM, 1e-12);
  // The loop closes two tracks in, a quarter pitch outside it.
  const PlaybackSegment& closed = schedule.Segments()[1];
  EXPECT_TRUE(closed.loop_closed);
  EXPECT_FALSE(closed.commanded);
  EXPECT_EQ(closed.tracks, -2);
  EXPECT_NEAR(closed.start_s, 0.14, 1e-15);
  ASSERT_EQ(schedule.TrackingSpans().size(), 2U);
  EXPECT_NEAR(schedule.TrackingSpans()[1].from_m, -0.25 * kPitchM, 1e-12);
}

TEST(TrackingSpansTest, OpenLoopFollowsTheEccentricityOverARevolution) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const TrackRunout runout{.eccentricity_m = 20e-6, .phase_turns = 0.1};
  const PlaybackConfig playback{
      .field_count = 10, .open_loop = {{.time_s = 0.05, .duration_ms = 60.0}}};
  const PlaybackSchedule schedule(playback, cutting, timing, runout);
  const TrackingSpan& open = schedule.TrackingSpans()[0];
  // After exactly one revolution the eccentricity's terms return: one
  // pitch in, to within the √ term's change with the radius.
  EXPECT_NEAR(schedule.TrackingStateAt(0.09).offset_m, -kPitchM, 1e-10);
  // Within it the spot swings across 2e of tracks, plus the spiral.
  EXPECT_GT(open.highest_m - open.lowest_m, 2.0 * 20e-6);
  EXPECT_LT(open.highest_m - open.lowest_m, (2.0 * 20e-6) + (2.0 * kPitchM));
  // R at the runout's extremes: r + e and r − e.
  const double t_out = (-0.1 + 1.0) * kPalFrameS;
  EXPECT_NEAR(RunoutRadius(cutting, runout, t_out),
              cutting.RadiusAt(t_out) + 20e-6, 1e-15);
  const double t_in = (0.5 - 0.1) * kPalFrameS;
  EXPECT_NEAR(RunoutRadius(cutting, runout, t_in),
              cutting.RadiusAt(t_in) - 20e-6, 1e-15);
}

TEST(TrackingSpansTest, WarpHoldsThenRampsToNominalSpeedContinuously) {
  const PlaybackSegment segment{.start_s = 0.0,
                                .end_s = 1.0,
                                .disc_offset_s = 2.0,
                                .speed_start = 0.3,
                                .hold_s = 0.01,
                                .ramp_s = 0.05};
  ASSERT_TRUE(segment.IsWarped());
  EXPECT_DOUBLE_EQ(segment.WarpRate(0.005), 0.3);
  EXPECT_DOUBLE_EQ(segment.Warp(0.005), 0.0015);
  // The measured shape, k = 0.85, c = 2/(1 + k): constant acceleration
  // to x = k, s₀ + (1 − s₀)·c·x at x = ½; then deceleration, at x = 0.95
  // 1 − c·0.05²/(2·0.15).
  const double c = 2.0 / 1.85;
  EXPECT_NEAR(segment.WarpRate(0.035), 0.3 + (0.7 * c * 0.5), 1e-12);
  EXPECT_NEAR(segment.WarpRate(0.0575),
              0.3 + (0.7 * (1.0 - (c * 0.0025 / 0.3))), 1e-12);
  EXPECT_NEAR(RunUpShape(0.85 - 1e-12), RunUpShape(0.85 + 1e-12), 1e-9);
  EXPECT_NEAR(segment.WarpRate(0.06), 1.0, 1e-12);
  EXPECT_DOUBLE_EQ(segment.WarpRate(0.5), 1.0);
  // Continuous at both joins.
  const double eps = 1e-9;
  EXPECT_NEAR(segment.Warp(0.01 - eps), segment.Warp(0.01 + eps), 1e-8);
  EXPECT_NEAR(segment.Warp(0.06 - eps), segment.Warp(0.06 + eps), 1e-8);
  EXPECT_NEAR(segment.WarpRate(0.01 + eps), 0.3, 1e-6);
  // Beyond: d − (1 − s₀)·(T_h + L·T_r), L = 1 − R(1), with
  // R(1) = c·k²/2 + (1 − k) − c·(1 − k)²/6.
  const double lag =
      1.0 - ((c * 0.85 * 0.85 / 2.0) + 0.15 - (c * 0.15 * 0.15 / 6.0));
  EXPECT_NEAR(RunUpShapeIntegral(1.0), 1.0 - lag, 1e-15);
  EXPECT_NEAR(segment.Warp(0.5), 0.5 - (0.7 * (0.01 + (lag * 0.05))), 1e-15);
  for (const double tau : {0.0, 0.004, 0.02, 0.059, 0.3}) {
    EXPECT_NEAR(segment.DiscTimeAt(tau), 2.0 + segment.Warp(tau), 1e-15);
    EXPECT_NEAR(segment.PlaybackTimeAt(segment.DiscTimeAt(tau)), tau, 1e-12)
        << tau;
  }
  // A nominal segment is exactly τ + Δ.
  const PlaybackSegment nominal{
      .start_s = 0.5, .end_s = 1.0, .disc_offset_s = 0.123};
  EXPECT_EQ(nominal.DiscTimeAt(0.7), 0.7 + 0.123);
  EXPECT_EQ(nominal.PlaybackTimeAt(0.7 + 0.123), (0.7 + 0.123) - 0.123);
}

TEST(TrackingSpansTest, StartUpPullsInFocusThenRunsUpOpenLoopThenCloses) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{.field_count = 10,
                                .start_up = StartUpConfig{
                                    .speed_fraction = 0.3,
                                    .focus_start_um = 8.0,
                                    .focus_rate_um_per_ms = 2.0,
                                    .run_up_ms = 50.0,
                                }};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_GE(schedule.TrackingSpans().size(), 3U);
  const TrackingSpan& focus = schedule.TrackingSpans()[0];
  EXPECT_EQ(focus.kind, TrackingSpanKind::kFocus);
  EXPECT_DOUBLE_EQ(focus.start_s, 0.0);
  EXPECT_NEAR(focus.end_s, 0.004, 1e-15);
  const TrackingState pulling = schedule.TrackingStateAt(0.001);
  EXPECT_TRUE(pulling.focus_path);
  EXPECT_DOUBLE_EQ(pulling.offset_m, 0.0);
  EXPECT_NEAR(pulling.focus_m, 6e-6, 1e-15);
  EXPECT_DOUBLE_EQ(schedule.LargestFocusOffset(), 8e-6);
  const TrackingSpan& run_up = schedule.TrackingSpans()[1];
  EXPECT_EQ(run_up.kind, TrackingSpanKind::kOpenLoop);
  EXPECT_NEAR(run_up.start_s, 0.004, 1e-15);
  EXPECT_NEAR(run_up.end_s, 0.054, 1e-15);
  const PlaybackSegment& first = schedule.Segments()[0];
  EXPECT_DOUBLE_EQ(first.speed_start, 0.3);
  EXPECT_NEAR(first.hold_s, 0.004, 1e-15);
  EXPECT_NEAR(first.ramp_s, 0.05, 1e-15);
  // Disc time read in the run-up: s₀·T_r + (1 − s₀)·R(1)·T_r = 33.8 ms,
  // about 0.844 of a revolution, so the loop closes one track in.
  const double drift_turns =
      ((0.3 * 0.05) + (0.7 * 0.05 * RunUpShapeIntegral(1.0))) * 25.0;
  ASSERT_EQ(schedule.Segments().size(), 2U);
  const PlaybackSegment& closed = schedule.Segments()[1];
  EXPECT_TRUE(closed.loop_closed);
  EXPECT_EQ(closed.tracks, -1);
  EXPECT_FALSE(closed.IsWarped());
  EXPECT_NEAR(schedule.TrackingSpans()[2].from_m, (1.0 - drift_turns) * kPitchM,
              1e-12);
  // The new read continues one revolution in from where the ramp ends.
  EXPECT_NEAR(closed.DiscTimeAt(0.06), first.DiscTimeAt(0.06) - kPalFrameS,
              1e-12);
  const std::vector<PlaybackEventSpan> events =
      PlaybackEventSpans(playback, timing);
  ASSERT_EQ(events.size(), 1U);
  EXPECT_NEAR(events[0].end_s, 0.054, 1e-15);
}

TEST(TrackingSpansTest, StartUpInFocusHasNoFocusPath) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .field_count = 10,
      .start_up = StartUpConfig{.speed_fraction = 0.5, .run_up_ms = 20.0}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  EXPECT_EQ(schedule.TrackingSpans()[0].kind, TrackingSpanKind::kOpenLoop);
  EXPECT_DOUBLE_EQ(schedule.TrackingSpans()[0].start_s, 0.0);
  EXPECT_DOUBLE_EQ(schedule.Segments()[0].WarpRate(0.0), 0.5);
}

TEST(TrackingSpansTest, EventSpansAreInStartOrderWithTheirLengths) {
  const StandardTiming& timing = PalTiming();
  const PlaybackConfig playback{
      .field_count = 20,
      .jumps = {Crossing(5, 1, 200.0, 0.0)},
      .open_loop = {{.time_s = 0.03, .duration_ms = 5.0}}};
  const std::vector<PlaybackEventSpan> events =
      PlaybackEventSpans(playback, timing);
  ASSERT_EQ(events.size(), 2U);
  EXPECT_EQ(events[0].what, "an open loop");
  EXPECT_NEAR(events[0].end_s, 0.035, 1e-15);
  EXPECT_EQ(events[1].what, "a jump");
  EXPECT_NEAR(events[1].start_s, 0.1, 1e-15);
  EXPECT_NEAR(events[1].end_s, 0.1002, 1e-15);
}

TEST(TrackingSpansTest, SettlingIsCutShortByTheNextEventWhichStartsFromIt) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  // A slow servo: the first settling is still under way at the next jump.
  const PlaybackConfig playback{
      .field_count = 10,
      .jumps = {Crossing(2, 1, 0.0, 0.3), Crossing(3, 1, 100.0, 0.0)},
      .tracking_servo = {.damping = 0.2, .natural_frequency_rad_s = 50.0}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  const std::vector<TrackingSpan>& spans = schedule.TrackingSpans();
  ASSERT_EQ(spans.size(), 2U);
  EXPECT_EQ(spans[0].kind, TrackingSpanKind::kSettling);
  EXPECT_NEAR(spans[0].end_s, 0.06, 1e-15);
  const double left = SettlingOffset(0.3e-6, playback.tracking_servo, 0.02);
  EXPECT_EQ(spans[1].kind, TrackingSpanKind::kCrossing);
  EXPECT_DOUBLE_EQ(spans[1].from_m, left);
  EXPECT_DOUBLE_EQ(schedule.TrackingStateAt(0.06).offset_m, left);
}

TEST(WarpedSpotTrajectoryTest, ReadsTheWarpedDiscTimeAtTheWarpedSpeed) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .field_count = 10,
      .start_up = StartUpConfig{.speed_fraction = 0.4, .run_up_ms = 30.0}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  const ScheduledSpotTrajectory spot(cutting, PlaybackMechanicsConfig{},
                                     schedule);
  const PlaybackSegment& first = schedule.Segments()[0];
  for (const double tau : {0.001, 0.015, 0.029}) {
    EXPECT_NEAR(spot.ArcLengthAt(tau),
                cutting.ArcLengthAt(first.DiscTimeAt(tau)), 1e-12);
    EXPECT_NEAR(spot.SpeedAt(tau),
                cutting.SpeedAt(first.DiscTimeAt(tau)) * first.WarpRate(tau),
                1e-9);
    EXPECT_NEAR(spot.TimeAtArcLength(spot.ArcLengthAt(tau)), tau, 1e-9);
  }
}

}  // namespace
}  // namespace ld_creator
