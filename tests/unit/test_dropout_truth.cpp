/*
 * File:        test_dropout_truth.cpp
 * Module:      tests
 * Purpose:     Unit tests for the dropout truth, its database and the run
 *              summary of disc defects
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>
#include <sqlite3.h>

#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/pipeline/dropout_truth.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {
namespace {

// The time of D1 sample n (from 0H of the run's first frame) plus `part`
// of a sample.
double SampleTime(const StandardTiming& timing, double n) {
  return (n + timing.stored_origin_samples_value) / timing.sample_rate_hz_value;
}

RunDropout Dropout(const StandardTiming& timing, double first, double last,
                   double depth) {
  return {.start_s = SampleTime(timing, first),
          .end_s = SampleTime(timing, last),
          .depth = depth};
}

class DropoutTruthRowsTest : public ::testing::TestWithParam<VideoStandard> {};

// A dropout covers the samples whose time lies in it, at the input's 4fsc
// clock with its origin (NTSC 57/90, PAL ½), numbered from 0H of the frame.
TEST_P(DropoutTruthRowsTest, CoversTheSamplesInsideTheDropout) {
  const StandardTiming& timing = TimingFor(GetParam());
  const std::vector<DropoutRunRow> rows =
      DropoutTruthRows({Dropout(timing, 1000.25, 1010.5, 0.874)}, timing, 40);
  ASSERT_EQ(rows.size(), 1U);
  EXPECT_EQ(rows[0], (DropoutRunRow{.frame_id = 40,
                                    .sample_start = 1001,
                                    .sample_count = 10,
                                    .severity = 87}));
}

TEST_P(DropoutTruthRowsTest, SplitsAtFrameBoundaries) {
  const StandardTiming& timing = TimingFor(GetParam());
  const auto per_frame = static_cast<double>(timing.samples_per_frame);
  const std::vector<DropoutRunRow> rows = DropoutTruthRows(
      {Dropout(timing, (2 * per_frame) - 5.5, (2 * per_frame) + 3.2, 1.0)},
      timing, 7);
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows[0],
            (DropoutRunRow{.frame_id = 8,
                           .sample_start = timing.samples_per_frame - 5,
                           .sample_count = 5,
                           .severity = 100}));
  EXPECT_EQ(rows[1], (DropoutRunRow{.frame_id = 9,
                                    .sample_start = 0,
                                    .sample_count = 4,
                                    .severity = 100}));
}

TEST_P(DropoutTruthRowsTest, MergesOverlapsAndKeepsShortDropouts) {
  const StandardTiming& timing = TimingFor(GetParam());
  const std::vector<DropoutRunRow> rows = DropoutTruthRows(
      {Dropout(timing, 500.0, 520.0, 0.8), Dropout(timing, 510.0, 530.0, 0.95),
       // Shorter than a sample: the nearest one.
       Dropout(timing, 900.1, 900.3, 0.76)},
      timing, 0);
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows[0], (DropoutRunRow{.frame_id = 0,
                                    .sample_start = 500,
                                    .sample_count = 31,
                                    .severity = 95}));
  EXPECT_EQ(rows[1], (DropoutRunRow{.frame_id = 0,
                                    .sample_start = 900,
                                    .sample_count = 1,
                                    .severity = 76}));
}

INSTANTIATE_TEST_SUITE_P(Standards, DropoutTruthRowsTest,
                         ::testing::Values(VideoStandard::kNtsc,
                                           VideoStandard::kPal));

struct DatabaseCloser {
  void operator()(sqlite3* database) const { sqlite3_close(database); }
};

// The database's bytes read back: user_version and every row.
TEST(DropoutTruthDatabaseTest, HoldsTheRowsInTheExtensionSchema) {
  const std::vector<DropoutRunRow> rows = {
      {.frame_id = 3, .sample_start = 10, .sample_count = 4, .severity = 90},
      {.frame_id = 4, .sample_start = 0, .sample_count = 2, .severity = 100}};
  const std::vector<std::byte> bytes = SerializeDropoutTruth(5, rows);
  // Deterministic: the same rows give the same bytes.
  EXPECT_EQ(bytes, SerializeDropoutTruth(5, rows));

  sqlite3* raw = nullptr;
  ASSERT_EQ(sqlite3_open(":memory:", &raw), SQLITE_OK);
  const std::unique_ptr<sqlite3, DatabaseCloser> database(raw);
  auto* copy = static_cast<unsigned char*>(sqlite3_malloc64(bytes.size()));
  std::memcpy(copy, bytes.data(), bytes.size());
  ASSERT_EQ(sqlite3_deserialize(
                database.get(), "main", copy,
                static_cast<sqlite3_int64>(bytes.size()),
                static_cast<sqlite3_int64>(bytes.size()),
                SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY),
            SQLITE_OK);
  sqlite3_stmt* statement = nullptr;
  ASSERT_EQ(sqlite3_prepare_v2(database.get(), "PRAGMA user_version", -1,
                               &statement, nullptr),
            SQLITE_OK);
  ASSERT_EQ(sqlite3_step(statement), SQLITE_ROW);
  EXPECT_EQ(sqlite3_column_int(statement, 0), 5);
  sqlite3_finalize(statement);
  ASSERT_EQ(sqlite3_prepare_v2(database.get(),
                               "SELECT cvbs_file_id, frame_id, sample_start, "
                               "sample_count, severity FROM dropout_run "
                               "ORDER BY frame_id, sample_start",
                               -1, &statement, nullptr),
            SQLITE_OK);
  std::vector<DropoutRunRow> read;
  while (sqlite3_step(statement) == SQLITE_ROW) {
    EXPECT_EQ(sqlite3_column_int64(statement, 0), 5);
    read.push_back({.frame_id = sqlite3_column_int64(statement, 1),
                    .sample_start = sqlite3_column_int64(statement, 2),
                    .sample_count = sqlite3_column_int64(statement, 3),
                    .severity = sqlite3_column_int64(statement, 4)});
  }
  sqlite3_finalize(statement);
  EXPECT_EQ(read, rows);
}

TEST(DropoutTruthDatabaseTest, PathSitsBesideTheRf) {
  EXPECT_EQ(DropoutTruthPath("/out/disc.s16"), "/out/disc.dropouts.meta");
  EXPECT_EQ(DropoutTruthPath("/out/disc.ddd.flac"), "/out/disc.dropouts.meta");
}

// RunDropouts: the followed track's crossings in the run, in cutting time;
// a crossing before the record (a neighbour's only) is not one.
TEST(RunDropoutsTest, KeepsTheFollowedTracksCrossingsInTheRun) {
  const CuttingTrajectory cutting({.format = DiscFormat::kCav,
                                   .start_radius_mm = 55.0,
                                   .track_pitch_um = 1.6667,
                                   .linear_velocity_m_s = std::nullopt},
                                  TimingFor(VideoStandard::kNtsc));
  constexpr double kPitch = 1.6667e-6;
  const double base = 55e-3 / kPitch;
  std::vector<Defect> defects(3);
  // One turn before the run (only the inner neighbour of turn 0 meets it),
  // one at turn 2.3, one at turn 30 (after the run's 20 frames).
  const double turns[] = {-0.6, 2.3, 30.4};
  for (std::size_t i = 0; i < defects.size(); ++i) {
    const double total = base + turns[i];
    defects[i].angle_turns = total - std::floor(total);
    defects[i].radius_m = kPitch * total;
    defects[i].length_m = 20e-6;
    defects[i].width_m = 1e-6;
    defects[i].depth = 0.9;
  }
  defects[1].loss = DefectLoss::kModulation;
  const double duration = 20.0 * 1001.0 / 30000.0;
  const DefectMap map(defects, cutting, cutting.ArcLengthAtTurns(-2.0),
                      cutting.ArcLengthAtTurns(40.0));
  const std::vector<RunDropout> dropouts = RunDropouts(map, cutting, duration);
  ASSERT_EQ(dropouts.size(), 1U);
  EXPECT_EQ(dropouts[0].defect, 1U);
  EXPECT_EQ(dropouts[0].depth, 1.0);
  const double centre = cutting.TimeAtArcLength(cutting.ArcLengthAtTurns(2.3));
  EXPECT_NEAR(0.5 * (dropouts[0].start_s + dropouts[0].end_s), centre, 1e-12);
  EXPECT_NEAR(dropouts[0].end_s - dropouts[0].start_s,
              20e-6 / cutting.SpeedAt(centre), 1e-12);

  const DefectRunSummary summary = SummariseDefects(dropouts, duration);
  EXPECT_EQ(summary.defects_met, 1);
  EXPECT_EQ(summary.dropouts, 1);
  EXPECT_NEAR(summary.longest_dropout_s, 20e-6 / cutting.SpeedAt(centre),
              1e-12);
  EXPECT_NEAR(summary.dropout_share, summary.longest_dropout_s / duration,
              1e-15);

  const std::string csv = DefectTapCsv(map, dropouts, 0.0, duration);
  EXPECT_NE(csv.find("spot,modulation,"), std::string::npos);
  EXPECT_EQ(DefectTapCsv(map, dropouts, duration, 2 * duration).find("spot,"),
            std::string::npos);
}

TEST(RunDropoutsTest, SummaryCountsOverlapsOnce) {
  const std::vector<RunDropout> dropouts = {
      {.start_s = 1.0, .end_s = 3.0, .depth = 0.8, .defect = 0},
      {.start_s = 2.0, .end_s = 4.0, .depth = 0.9, .defect = 1},
      {.start_s = 6.0, .end_s = 6.5, .depth = 0.9, .defect = 0}};
  const DefectRunSummary summary = SummariseDefects(dropouts, 10.0);
  EXPECT_EQ(summary.defects_met, 2);
  EXPECT_EQ(summary.dropouts, 3);
  EXPECT_DOUBLE_EQ(summary.longest_dropout_s, 2.0);
  EXPECT_DOUBLE_EQ(summary.dropout_share, 0.35);
}

}  // namespace
}  // namespace ld_creator
