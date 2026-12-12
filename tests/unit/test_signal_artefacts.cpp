/*
 * File:        test_signal_artefacts.cpp
 * Module:      tests
 * Purpose:     Unit tests of the measured artefacts: spur lines (S12, S13)
 *              and laser rot (S9, S11)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>
#include <sqlite3.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/disc_replicator/rot_map.h"
#include "ld_creator/dsp/counter_noise.h"
#include "ld_creator/dsp/spur_lines.h"
#include "ld_creator/optical_readout/defect_reflectivity.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/rot_noise.h"
#include "ld_creator/pipeline/dropout_truth.h"
#include "ld_creator/player_front_end/player_front_end.h"
#include "ld_creator/standards/standard_timing.h"
#include "sinusoid_fit.h"

namespace ld_creator {
namespace {

constexpr double kPitchUm = 1.6667;
constexpr double kPitchM = kPitchUm * 1e-6;

CuttingTrajectory CavTrajectory() {
  return CuttingTrajectory({.format = DiscFormat::kCav,
                            .start_radius_mm = 55.0,
                            .track_pitch_um = kPitchUm,
                            .linear_velocity_m_s = std::nullopt},
                           TimingFor(VideoStandard::kNtsc));
}

DefectsConfig Rot(double coverage, std::int64_t seed = 7) {
  DefectsConfig config;
  config.seed = seed;
  config.rot = RotDefectsConfig{.coverage = coverage};
  return config;
}

// Rot with a carrier loss of `loss_db` at 55 mm growing `per_mm` outward.
DefectsConfig RotLoss(double coverage, double loss_db, double per_mm) {
  DefectsConfig config = Rot(coverage);
  config.rot = RotDefectsConfig{
      .coverage = coverage, .loss_db = loss_db, .loss_db_per_mm = per_mm};
  return config;
}

// The cell of the spiral's point at `arc_m`, as RotMap finds it.
bool CellRotted(const RotMap& map, const CuttingTrajectory& cutting,
                double arc_m) {
  const double radius = cutting.RadiusAt(cutting.TimeAtArcLength(arc_m));
  const auto ring =
      static_cast<std::int64_t>(std::floor(radius / kDefectCellRadialM));
  const double turns = radius / kPitchM;
  const auto sector = static_cast<std::int64_t>(
      std::floor((turns - std::floor(turns)) *
                 static_cast<double>(DefectSectorCount(ring))));
  return map.Rotted(ring, sector);
}

// S12 and S13 notes, "Spurs": a line's amplitude is A·10^(L/20) and its
// phase φ at t = 0, so a least-squares fit of a·cos(2πft − θ) returns
// a and θ = −φ.
TEST(SpurLinesTest, LineHasItsLevelAndPhase) {
  const double reference = 0.13571;
  const SpurLines lines(
      {{.frequency_hz = 8.468e6, .level_db = -40.0, .phase_deg = 30.0}},
      kReadoutRateHz, reference);
  std::vector<double> values(200000, 0.0);
  lines.Add(0, &values);
  std::vector<double> times(values.size());
  for (std::size_t n = 0; n < times.size(); ++n) {
    times[n] = static_cast<double>(n) / kReadoutRateHz;
  }
  const test::SinusoidFit fit = test::FitSinusoid(values, times, 8.468e6);
  EXPECT_NEAR(fit.amplitude, reference * 0.01, reference * 1e-9);
  EXPECT_NEAR(std::remainder(fit.phase_rad + (std::numbers::pi / 6.0),
                             2.0 * std::numbers::pi),
              0.0, 1e-7);
}

TEST(SpurLinesTest, ValueDependsOnlyOnTheSampleIndex) {
  const SpurLines lines({{.frequency_hz = 2.256e6, .level_db = -50.0},
                         {.frequency_hz = 119.25e3, .level_db = -44.0}},
                        kReadoutRateHz, 1.0);
  std::vector<double> whole(1000, 0.0);
  lines.Add(5000, &whole);
  std::vector<double> head(300, 0.0);
  std::vector<double> tail(700, 0.0);
  lines.Add(5000, &head);
  lines.Add(5300, &tail);
  head.insert(head.end(), tail.begin(), tail.end());
  EXPECT_EQ(head, whole);
  EXPECT_EQ(lines.At(5123), whole[123]);
}

// A run of two hours at 80 MHz reaches index 5.8·10¹¹: the phase still
// comes from the index's fraction of the period. 10 MHz at 80 MHz is an
// eighth of a turn per sample, exact in binary.
TEST(SpurLinesTest, PhaseHoldsAtLateSampleIndices) {
  const SpurLines lines({{.frequency_hz = 10.0e6, .level_db = 0.0}},
                        kReadoutRateHz, 1.0);
  const std::int64_t late = 576000000000 + 3;
  EXPECT_NEAR(lines.At(late), std::cos(2.0 * std::numbers::pi * 0.375), 1e-9);
}

TEST(ProfiledFrontEndTest, SpursAreAddedAtTheTestPoint) {
  PlayerFrontEndConfig config;
  config.spurs = {{.frequency_hz = 8.468e6, .level_db = -36.0}};
  ASSERT_TRUE(NeedsProfiledFrontEnd(config));
  ProfiledFrontEnd front_end(config, 0.75,
                             std::make_unique<ReferenceFrontEnd>());
  ReadoutBlock input;
  input.photocurrent.first_sample = 0;
  input.photocurrent.level.assign(4096, 0.75);
  PhotocurrentBlock output;
  front_end.Process(input, &output);
  const SpurLines lines = ReferenceSpurLines(config.spurs);
  ASSERT_EQ(output.level.size(), 4096U);
  for (std::size_t n = 0; n < output.level.size(); n += 97) {
    EXPECT_DOUBLE_EQ(output.level[n],
                     0.75 + lines.At(static_cast<std::int64_t>(n)));
  }
}

TEST(RotMapTest, FullCoverageIsOneSpanAndNoRotIsNone) {
  const CuttingTrajectory cutting = CavTrajectory();
  const RotMap full(Rot(1.0), cutting, -0.002, 3.0);
  ASSERT_EQ(full.Spans().size(), 1U);
  EXPECT_EQ(full.Spans()[0].start_m, -0.002);
  EXPECT_EQ(full.Spans()[0].end_m, 3.0);
  EXPECT_TRUE(full.Contains(1.5));
  EXPECT_TRUE(RotMap(Rot(0.0), cutting, 0.0, 3.0).Spans().empty());
  EXPECT_TRUE(RotMap(DefectsConfig{}, cutting, 0.0, 3.0).Spans().empty());
}

// Each span runs between cell edges, in a rotted cell; about the coverage's
// share of the arc is rotted; and two maps of overlapping arcs agree.
TEST(RotMapTest, SpansFollowTheRottedCellsWhateverTheInterval) {
  const CuttingTrajectory cutting = CavTrajectory();
  const RotMap map(Rot(0.5), cutting, 0.0, 20.0);
  ASSERT_GT(map.Spans().size(), 50U);
  double rotted_m = 0.0;
  for (const RotSpan& span : map.Spans()) {
    rotted_m += span.end_m - span.start_m;
    if (span.start_m > 0.0) {
      EXPECT_TRUE(CellRotted(map, cutting, span.start_m + 1e-6));
      EXPECT_FALSE(CellRotted(map, cutting, span.start_m - 1e-6));
    }
    if (span.end_m < 20.0) {
      EXPECT_TRUE(CellRotted(map, cutting, span.end_m - 1e-6));
      EXPECT_FALSE(CellRotted(map, cutting, span.end_m + 1e-6));
    }
  }
  // About 345 cells of one ring: ±4 standard errors of a binomial share.
  EXPECT_NEAR(rotted_m / 20.0, 0.5, 4.0 * std::sqrt(0.25 / 345.0));

  const RotMap later(Rot(0.5), cutting, 10.0, 30.0);
  for (double x = 10.0005; x < 20.0; x += 0.0137) {
    EXPECT_EQ(map.Contains(x), later.Contains(x)) << x;
  }
  // Another seed rots other cells.
  const RotMap other(Rot(0.5, 8), cutting, 0.0, 20.0);
  int differ = 0;
  for (double x = 0.0005; x < 20.0; x += 0.0137) {
    differ += map.Contains(x) != other.Contains(x) ? 1 : 0;
  }
  EXPECT_GT(differ, 100);
}

TEST(RotMapTest, LocalKeyIsLinearInRadiusFromTheProgrammeStart) {
  const RotMap map(Rot(1.0), CavTrajectory(), 0.0, 1.0);
  EXPECT_DOUBLE_EQ(map.CnrDbAt(55e-3), kDefaultRotCnrDb);
  EXPECT_NEAR(map.CnrDbAt(100e-3),
              kDefaultRotCnrDb + (45.0 * kDefaultRotCnrDbPerMm), 1e-12);
}

TEST(RotMapTest, LossIsLinearInRadiusAndNeverNegative) {
  const RotMap map(RotLoss(1.0, 1.0, -0.05), CavTrajectory(), 0.0, 1.0);
  EXPECT_DOUBLE_EQ(map.LossDbAt(55e-3), 1.0);
  EXPECT_NEAR(map.LossDbAt(65e-3), 0.5, 1e-12);
  EXPECT_EQ(map.LossDbAt(80e-3), 0.0);
  EXPECT_TRUE(map.HasLoss());
  EXPECT_FALSE(
      RotMap(RotLoss(1.0, 0.0, 0.0), CavTrajectory(), 0.0, 1.0).HasLoss());
  EXPECT_FALSE(RotMap(Rot(0.0), CavTrajectory(), 0.0, 1.0).HasLoss());
}

// S9 note, "Laser rot": deep in the rot the track keeps 10^(−L/20) of its
// reflectivity, L the loss at the spiral's radius there (to the δ table's
// interpolation); at a span's edge half the loss; away from the rot all.
TEST(RotLossTest, ReflectivityKeepsTheLossAtTheSpiralsRadius) {
  constexpr double kNa = 0.40;
  constexpr double kRim = 0.23;
  const CuttingTrajectory cutting = CavTrajectory();
  const RotMap full(RotLoss(1.0, 2.0, 0.5), cutting, -0.002, 400.0);
  const DefectMap none({}, cutting, -0.002, 400.0);
  DefectReflectivity reflectivity(none, kNa, kRim);
  EXPECT_TRUE(reflectivity.Empty());
  reflectivity.AddRot(full, cutting);
  EXPECT_FALSE(reflectivity.Empty());
  for (const double x : {0.0, 1.234, 57.9, 211.05, 399.9}) {
    const double radius = cutting.RadiusAt(cutting.TimeAtArcLength(x));
    EXPECT_NEAR(reflectivity.At(x),
                std::pow(10.0, -full.LossDbAt(radius) / 20.0), 1e-6)
        << x;
  }
  const double edge_loss = 1.0 - reflectivity.At(0.0);
  EXPECT_NEAR(1.0 - reflectivity.At(-0.002), 0.5 * edge_loss, 1e-6);
  EXPECT_EQ(reflectivity.At(-0.003), 1.0);

  // Partial coverage: 1 well outside every span.
  const RotMap half(RotLoss(0.5, 2.0, 0.5), cutting, 0.0, 20.0);
  DefectReflectivity partial(none, kNa, kRim);
  partial.AddRot(half, cutting);
  int outside = 0;
  for (double x = 0.0005; x < 20.0; x += 0.0137) {
    if (!half.Contains(x - 1e-4) && !half.Contains(x) &&
        !half.Contains(x + 1e-4)) {
      EXPECT_EQ(partial.At(x), 1.0) << x;
      ++outside;
    } else if (half.Contains(x - 1e-4) && half.Contains(x + 1e-4)) {
      EXPECT_LT(partial.At(x), 1.0) << x;
    }
  }
  EXPECT_GT(outside, 100);

  // No loss configured: nothing added.
  const RotMap lossless(RotLoss(1.0, 0.0, 0.0), cutting, 0.0, 20.0);
  DefectReflectivity unchanged(none, kNa, kRim);
  unchanged.AddRot(lossless, cutting);
  EXPECT_TRUE(unchanged.Empty());
}

// S9 note, "Laser rot": inside the rot the grid value is the second
// sequence scaled by the S9 noise's scale at the local key, over the base
// scale (to the table's hold: 10⁻⁴ dB, 1.2·10⁻⁵ in amplitude); outside it,
// nothing.
TEST(RotNoiseTest, ScaleIsTheSurfaceNoiseAtTheLocalKey) {
  const CuttingTrajectory cutting = CavTrajectory();
  const RotMap map(Rot(0.5), cutting, 0.0, 2.0);
  const double base = std::sqrt(RoughnessDensity(60.0) * kNoiseGridSpacingM);
  const RotNoise noise(&map, cutting, base, 99);
  const GaussianSequence sequence(99);
  int inside = 0;
  int outside = 0;
  for (std::int64_t j = 1000; j < 8000000; j += 9973) {
    const double arc_m = static_cast<double>(j) * kNoiseGridSpacingM;
    if (!map.Contains(arc_m)) {
      EXPECT_EQ(noise.ValueAt(j), 0.0);
      ++outside;
      continue;
    }
    const double radius = cutting.RadiusAt(cutting.TimeAtArcLength(arc_m));
    const double scale =
        std::sqrt(RoughnessDensity(map.CnrDbAt(radius)) * kNoiseGridSpacingM);
    EXPECT_NEAR(noise.ValueAt(j), sequence(j) * scale / base,
                2e-5 * std::abs(sequence(j) * scale / base));
    ++inside;
  }
  EXPECT_GT(inside, 50);
  EXPECT_GT(outside, 50);
  EXPECT_NE(RotNoiseSeed(7), RotNoiseSeed(8));
}

TEST(RotSpansTest, FollowedTrackSpansAreInCuttingTimeWithNoLoss) {
  const CuttingTrajectory cutting = CavTrajectory();
  const RotMap map(Rot(1.0), cutting, -0.002, 2.0);
  const double duration = cutting.TimeAtArcLength(1.0);
  const std::vector<RunDropout> spans = RotRunSpans(map, cutting, duration);
  ASSERT_EQ(spans.size(), 1U);
  EXPECT_EQ(spans[0].start_s, 0.0);
  EXPECT_DOUBLE_EQ(spans[0].end_s, duration);
  EXPECT_EQ(spans[0].depth, 0.0);
}

struct DatabaseCloser {
  void operator()(sqlite3* database) const { sqlite3_close(database); }
};

// The rot's rows go to their own table, with class 'rot'; without them the
// truth's bytes are those of a run without rot.
TEST(DropoutTruthDatabaseTest, RotRowsGoToAClassedTableOfTheirOwn) {
  const std::vector<DropoutRunRow> losses = {
      {.frame_id = 3, .sample_start = 10, .sample_count = 4, .severity = 90}};
  const std::vector<DropoutRunRow> rot = {
      {.frame_id = 3, .sample_start = 0, .sample_count = 900, .severity = 0},
      {.frame_id = 4, .sample_start = 0, .sample_count = 50, .severity = 0}};
  EXPECT_EQ(SerializeDropoutTruth(5, losses, nullptr),
            SerializeDropoutTruth(5, losses));
  const std::vector<std::byte> bytes = SerializeDropoutTruth(5, losses, &rot);
  EXPECT_NE(bytes, SerializeDropoutTruth(5, losses));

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
  const auto count = [&database](const char* sql) {
    sqlite3_stmt* statement = nullptr;
    EXPECT_EQ(sqlite3_prepare_v2(database.get(), sql, -1, &statement, nullptr),
              SQLITE_OK);
    EXPECT_EQ(sqlite3_step(statement), SQLITE_ROW);
    const std::int64_t value = sqlite3_column_int64(statement, 0);
    sqlite3_finalize(statement);
    return value;
  };
  EXPECT_EQ(count("SELECT COUNT(*) FROM dropout_run"), 1);
  EXPECT_EQ(count("SELECT COUNT(*) FROM ld_creator_truth_span "
                  "WHERE class = 'rot' AND cvbs_file_id = 5"),
            2);
  EXPECT_EQ(count("SELECT SUM(sample_count) FROM ld_creator_truth_span"), 950);
}

}  // namespace
}  // namespace ld_creator
