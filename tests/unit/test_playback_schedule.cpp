/*
 * File:        test_playback_schedule.cpp
 * Module:      tests
 * Purpose:     Unit tests for the S10 playback schedule and its trajectory
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/playback_mechanics/playback_mechanics.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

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
          .linear_velocity_m_s = 10.1};
}

TrackJumpConfig Commanded(std::int64_t field, std::int64_t tracks,
                          std::int64_t repeat = 0,
                          std::int64_t every_fields = 0) {
  return {.kind = TrackJumpKind::kCommanded,
          .field = field,
          .tracks = tracks,
          .repeat = repeat,
          .every_fields = every_fields};
}

TrackJumpConfig Unintended(double time_s, std::int64_t tracks) {
  return {
      .kind = TrackJumpKind::kUnintended, .time_s = time_s, .tracks = tracks};
}

TEST(PlaybackScheduleTest, ContinuousReadIsOneSegmentFromRecordingTimeZero) {
  const PlaybackSchedule schedule(0.5);
  ASSERT_EQ(schedule.Segments().size(), 1U);
  EXPECT_EQ(schedule.Segments()[0].disc_offset_s, 0.0);
  EXPECT_EQ(schedule.Duration(), 0.5);
  EXPECT_EQ(schedule.DiscTimeAt(0.25), 0.25);
}

TEST(PlaybackScheduleTest, StartsAtTheGivenFrameAndField) {
  const StandardTiming& timing = NtscTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .start_frame = 3, .start_field = 2, .field_count = 4};
  const PlaybackSchedule schedule(playback, cutting, timing);
  // Field 7 of the run: 7·1001/60000 s.
  EXPECT_NEAR(schedule.Segments()[0].disc_offset_s, 7.0 * 1001.0 / 60000.0,
              1e-15);
  EXPECT_NEAR(schedule.Duration(), 4.0 * 1001.0 / 60000.0, 1e-15);
}

TEST(PlaybackScheduleTest, StillFrameRepeatsTheSameRecordingInterval) {
  const StandardTiming& timing = NtscTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  // Frame 2 shown three times: back one track at fields 2 and 4.
  const PlaybackConfig playback{
      .start_frame = 2, .field_count = 6, .jumps = {Commanded(2, -1, 1, 2)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 3U);
  const double frame_s = 1001.0 / 30000.0;
  for (const PlaybackSegment& segment : schedule.Segments()) {
    EXPECT_NEAR(segment.start_s + segment.disc_offset_s, 2.0 * frame_s, 1e-15);
    EXPECT_NEAR(segment.end_s + segment.disc_offset_s, 3.0 * frame_s, 1e-15);
  }
  EXPECT_EQ(schedule.Segments()[1].tracks, -1);
  EXPECT_TRUE(schedule.Segments()[1].commanded);
}

TEST(PlaybackScheduleTest, CommandedJumpIsAtTheFieldsStartExactly) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{.field_count = 10, .jumps = {Commanded(3, 2)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 2U);
  EXPECT_NEAR(schedule.Segments()[1].start_s, 0.06, 1e-15);
  EXPECT_NEAR(schedule.Segments()[0].end_s, 0.06, 1e-15);
}

TEST(PlaybackScheduleTest, StartOffsetMovesTheFieldStarts) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .start_offset_us = 5000.0, .field_count = 10, .jumps = {Commanded(1, 1)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  // Field 1 starts 15 ms into the playback: 20 ms after the disc's field 0.
  EXPECT_NEAR(schedule.Segments()[1].start_s, 0.015, 1e-15);
  EXPECT_NEAR(
      schedule.Segments()[1].start_s + schedule.Segments()[0].disc_offset_s,
      0.02, 1e-15);
}

TEST(PlaybackScheduleTest, CavJumpLandsAtTheSameDiscAngle) {
  const StandardTiming& timing = NtscTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .start_frame = 10, .field_count = 20, .jumps = {Unintended(0.0123, -3)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 2U);
  const double before =
      cutting.TurnsAt(0.0123 + schedule.Segments()[0].disc_offset_s);
  const double after =
      cutting.TurnsAt(0.0123 + schedule.Segments()[1].disc_offset_s);
  EXPECT_NEAR(after - before, -3.0, 1e-12);
  EXPECT_NEAR(
      cutting.RadiusAt(0.0123 + schedule.Segments()[0].disc_offset_s) -
          cutting.RadiusAt(0.0123 + schedule.Segments()[1].disc_offset_s),
      3.0 * 1.6667e-6, 1e-15);
}

TEST(PlaybackScheduleTest, ClvOffsetMatchesNRevolutionsAtTheJumpsRadius) {
  const StandardTiming& timing = NtscTiming();
  const CuttingTrajectory cutting(Clv(), timing);
  const PlaybackConfig playback{
      .start_frame = 20, .field_count = 20, .jumps = {Unintended(0.05, 5)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 2U);
  const double from = 0.05 + schedule.Segments()[0].disc_offset_s;
  const double to = 0.05 + schedule.Segments()[1].disc_offset_s;
  EXPECT_NEAR(cutting.TurnsAt(to) - cutting.TurnsAt(from), 5.0, 1e-9);
  EXPECT_NEAR(cutting.RadiusAt(to) - cutting.RadiusAt(from), 5.0 * 1.6667e-6,
              1e-15);
  // About five revolutions of 2π·55 mm at 10.1 m/s.
  EXPECT_NEAR(to - from, 5.0 * 2.0 * std::numbers::pi * 0.055 / 10.1, 1e-3);
}

TEST(PlaybackScheduleTest, JumpsAtOneInstantAreAppliedInOrderAsOneSplice) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .start_frame = 5,
      .field_count = 10,
      .jumps = {Commanded(4, -2), Unintended(0.08, 1)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  ASSERT_EQ(schedule.Segments().size(), 2U);
  EXPECT_EQ(schedule.Segments()[1].tracks, -1);
  EXPECT_FALSE(schedule.Segments()[1].commanded);
  EXPECT_NEAR(schedule.Segments()[1].disc_offset_s, 0.2 - 0.04, 1e-15);
}

TEST(PlaybackScheduleTest, JumpsOutsideThePlaybackAreIgnored) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{.field_count = 4,
                                .jumps = {Commanded(0, 1), Commanded(4, 1)}};
  EXPECT_EQ(PlaybackSchedule(playback, cutting, timing).Segments().size(), 1U);
}

TEST(PlaybackScheduleTest, ReadIntervalsAreMergedAndWidenedByARevolution) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .start_frame = 2, .field_count = 6, .jumps = {Commanded(2, -1, 1, 2)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  const std::vector<ReadArcInterval> intervals =
      schedule.ReadIntervals(cutting, 1e-3);
  ASSERT_EQ(intervals.size(), 1U);
  EXPECT_NEAR(intervals[0].start_m, cutting.ArcLengthAt(0.04) - 1e-3, 1e-9);
  EXPECT_NEAR(intervals[0].end_m, cutting.ArcLengthAt(0.16) + 1e-3, 1e-9);
  // A jump far ahead leaves a gap the spot never reads.
  const PlaybackConfig ahead{.field_count = 6, .jumps = {Commanded(2, 20)}};
  EXPECT_EQ(PlaybackSchedule(ahead, cutting, timing)
                .ReadIntervals(cutting, 1e-3)
                .size(),
            2U);
}

TEST(PlaybackScheduleTest, ReversePlayRetainsWhatIsReadOutOfOrder) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  // A forward read holds about its neighbours: two revolutions.
  const PlaybackConfig forward{.start_frame = 1, .field_count = 40};
  EXPECT_NEAR(PlaybackSchedule(forward, cutting, timing)
                  .PeakRetainedRecordingTime(cutting, 0.0),
              0.08, 1e-6);
  // Reverse ×1 from frame 20: each frame read once, then back two tracks.
  // Frames 20 down to 3 are read, and all of them, with a revolution either
  // side, are held once the first read ends: 20 frames.
  const PlaybackConfig reverse{
      .start_frame = 20, .field_count = 36, .jumps = {Commanded(2, -2, 16, 2)}};
  const double held = PlaybackSchedule(reverse, cutting, timing)
                          .PeakRetainedRecordingTime(cutting, 0.0);
  EXPECT_NEAR(held, 20 * 0.04, 1e-6);
}

TEST(PlaybackScheduleTest, EdgeRateBoundIsTwoPerCycleAtTheHighestCarrier) {
  EXPECT_DOUBLE_EQ(EdgeRateBound(8.1e6, 1.7e6), 2.0 * 9.8e6);
}

TEST(ScheduledSpotTrajectoryTest, EachSegmentReadsTheLockedTrackAtItsOffset) {
  const StandardTiming& timing = NtscTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{.start_frame = 4,
                                .field_count = 8,
                                .jumps = {Commanded(2, -1), Commanded(5, 3)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  const ScheduledSpotTrajectory spot(cutting, PlaybackMechanicsConfig{},
                                     schedule);
  for (const PlaybackSegment& segment : schedule.Segments()) {
    const double tau = 0.5 * (segment.start_s + segment.end_s);
    EXPECT_EQ(spot.ArcLengthAt(tau),
              cutting.ArcLengthAt(tau + segment.disc_offset_s));
    EXPECT_EQ(spot.SpeedAt(tau), cutting.SpeedAt(tau + segment.disc_offset_s));
  }
}

TEST(ScheduledSpotTrajectoryTest, OneSegmentEqualsTheTrajectoryWithoutEvents) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  PlaybackMechanicsConfig config;
  config.eccentricity_um = 50.0;
  config.time_base.sinusoid.us_pp = 2.0;
  config.time_base.sinusoid.hz = 25.0;
  const ImpairedSpotTrajectory plain(cutting, config);
  const ScheduledSpotTrajectory scheduled(cutting, config,
                                          PlaybackSchedule(0.2));
  for (const double tau : {0.0, 0.0123, 0.1, 0.1999}) {
    EXPECT_EQ(scheduled.ArcLengthAt(tau), plain.ArcLengthAt(tau));
    EXPECT_EQ(scheduled.SpeedAt(tau), plain.SpeedAt(tau));
  }
}

TEST(ScheduledSpotTrajectoryTest,
     TimeAtArcLengthIsTheFirstReachAndStopsShortOfAJumpOverIt) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  // Frames 0–1, then a jump to frame 10.
  const PlaybackConfig playback{.field_count = 8, .jumps = {Commanded(4, 8)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  const ScheduledSpotTrajectory spot(cutting, PlaybackMechanicsConfig{},
                                     schedule);
  // Inside the first read: its inverse.
  EXPECT_NEAR(spot.TimeAtArcLength(cutting.ArcLengthAt(0.03)), 0.03, 1e-12);
  // Jumped over: the instant before the jump, which reads below it.
  const double over = spot.TimeAtArcLength(cutting.ArcLengthAt(0.2));
  EXPECT_LT(over, 0.08);
  EXPECT_NEAR(over, 0.08, 1e-15);
  EXPECT_LT(spot.ArcLengthAt(over), cutting.ArcLengthAt(0.2));
  // Never reached.
  EXPECT_EQ(spot.TimeAtArcLength(cutting.ArcLengthAt(1.0)),
            std::numeric_limits<double>::infinity());
}

TEST(ScheduledSpotTrajectoryTest, LowestArcFromSeesLaterReadsBack) {
  const StandardTiming& timing = PalTiming();
  const CuttingTrajectory cutting(Cav(), timing);
  const PlaybackConfig playback{
      .start_frame = 5, .field_count = 8, .jumps = {Commanded(4, -3)}};
  const PlaybackSchedule schedule(playback, cutting, timing);
  const ScheduledSpotTrajectory spot(cutting, PlaybackMechanicsConfig{},
                                     schedule);
  // Before the jump, the lowest arc still to read is the jump's landing.
  EXPECT_NEAR(spot.LowestArcFrom(0.01), cutting.ArcLengthAt(0.16), 1e-12);
  // After it, the spot's own position.
  EXPECT_EQ(spot.LowestArcFrom(0.1), spot.ArcLengthAt(0.1));
}

}  // namespace
}  // namespace ld_creator
