/*
 * File:        dropout_truth.cpp
 * Module:      pipeline
 * Purpose:     The dropout truth of a run with disc defects, its summary
 *              and the disc_replicator defect tap
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/pipeline/dropout_truth.h"

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <numbers>
#include <set>
#include <stdexcept>

#include "ld_creator/project/number_format.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

namespace {

constexpr double kPercent = 100.0;
// The extension's severity is a percentage, 0–100.
constexpr std::int64_t kMaximumSeverity = 100;
constexpr double kDegreesPerRadian = 180.0 / std::numbers::pi;

struct DatabaseCloser {
  void operator()(sqlite3* database) const { sqlite3_close(database); }
};
struct StatementFinalizer {
  void operator()(sqlite3_stmt* statement) const {
    sqlite3_finalize(statement);
  }
};

void Execute(sqlite3* database, const char* sql) {
  char* message = nullptr;
  if (sqlite3_exec(database, sql, nullptr, nullptr, &message) != SQLITE_OK) {
    const std::string text = message != nullptr ? message : "unknown error";
    sqlite3_free(message);
    throw std::runtime_error("dropout truth: " + text);
  }
}

// The CVBS dropout extension, schema version 5
// (docs-tech/cvbs-file-format-specification, "Dropout Extension Format").
constexpr const char* kSchema =
    "PRAGMA user_version = 5;"
    "CREATE TABLE dropout_run ("
    "    cvbs_file_id    INTEGER NOT NULL,"
    "    frame_id        INTEGER NOT NULL"
    "        CHECK (frame_id >= 0),"
    "    sample_start    INTEGER NOT NULL"
    "        CHECK (sample_start >= 0),"
    "    sample_count    INTEGER NOT NULL"
    "        CHECK (sample_count > 0),"
    "    severity        INTEGER NOT NULL"
    "        CHECK (severity >= 0 AND severity <= 100),"
    "    PRIMARY KEY (cvbs_file_id, frame_id, sample_start)"
    ");"
    "CREATE INDEX idx_dropout_run_frame"
    "    ON dropout_run (cvbs_file_id, frame_id);";

// ld-creator's own spans beside the dropout extension's table (S9 note,
// "Laser rot"): what the truth marks that is not a loss, by class.
constexpr const char* kSpanSchema =
    "CREATE TABLE ld_creator_truth_span ("
    "    cvbs_file_id    INTEGER NOT NULL,"
    "    frame_id        INTEGER NOT NULL"
    "        CHECK (frame_id >= 0),"
    "    sample_start    INTEGER NOT NULL"
    "        CHECK (sample_start >= 0),"
    "    sample_count    INTEGER NOT NULL"
    "        CHECK (sample_count > 0),"
    "    class           TEXT NOT NULL,"
    "    PRIMARY KEY (cvbs_file_id, frame_id, sample_start, class)"
    ");";

const char* KindName(DefectKind kind) {
  switch (kind) {
    case DefectKind::kSpot:
      return "spot";
    case DefectKind::kScratch:
      return "scratch";
    case DefectKind::kDefocused:
      return "defocused";
  }
  return "spot";
}

}  // namespace

std::vector<RunDropout> RunDropouts(const DefectMap& map,
                                    const CuttingTrajectory& cutting,
                                    double duration_s) {
  std::vector<RunDropout> dropouts;
  const std::vector<DefectCrossing>& crossings = map.Crossings();
  for (std::size_t i = 0; i < crossings.size(); ++i) {
    const DefectCrossing& crossing = crossings[i];
    const double start =
        std::max(0.0, cutting.TimeAtArcLength(std::max(0.0, crossing.start_m)));
    const double end = std::min(
        duration_s, cutting.TimeAtArcLength(std::max(0.0, crossing.end_m)));
    if (!(end > start)) {
      continue;
    }
    const Defect& defect = map.Defects()[crossing.defect];
    dropouts.push_back(
        {.start_s = start,
         .end_s = end,
         .depth = defect.loss == DefectLoss::kModulation ? 1.0 : defect.depth,
         .defect = crossing.defect,
         .crossing = i});
  }
  return dropouts;
}

std::vector<DropoutRunRow> DropoutTruthRows(
    const std::vector<RunDropout>& dropouts, const StandardTiming& timing,
    std::int64_t first_frame) {
  struct SampleRun {
    std::int64_t start;
    std::int64_t end;  // exclusive
    std::int64_t severity;
  };
  const double rate = timing.sample_rate_hz_value;
  const double origin = timing.stored_origin_samples_value;
  std::vector<SampleRun> runs;
  for (const RunDropout& dropout : dropouts) {
    auto start =
        static_cast<std::int64_t>(std::ceil((dropout.start_s * rate) - origin));
    auto last =
        static_cast<std::int64_t>(std::floor((dropout.end_s * rate) - origin));
    if (last < start) {
      start = std::llround((0.5 * (dropout.start_s + dropout.end_s) * rate) -
                           origin);
      last = start;
    }
    start = std::max<std::int64_t>(start, 0);
    if (last < start) {
      continue;
    }
    runs.push_back(
        {.start = start,
         .end = last + 1,
         .severity = std::clamp<std::int64_t>(
             std::llround(kPercent * dropout.depth), 0, kMaximumSeverity)});
  }
  std::sort(
      runs.begin(), runs.end(),
      [](const SampleRun& a, const SampleRun& b) { return a.start < b.start; });
  std::vector<SampleRun> merged;
  for (const SampleRun& run : runs) {
    if (!merged.empty() && run.start < merged.back().end) {
      merged.back().end = std::max(merged.back().end, run.end);
      merged.back().severity = std::max(merged.back().severity, run.severity);
    } else {
      merged.push_back(run);
    }
  }
  const std::int64_t per_frame = timing.samples_per_frame;
  std::vector<DropoutRunRow> rows;
  for (const SampleRun& run : merged) {
    std::int64_t sample = run.start;
    while (sample < run.end) {
      const std::int64_t frame = sample / per_frame;
      const std::int64_t frame_end = (frame + 1) * per_frame;
      const std::int64_t end = std::min(run.end, frame_end);
      rows.push_back({.frame_id = first_frame + frame,
                      .sample_start = sample - (frame * per_frame),
                      .sample_count = end - sample,
                      .severity = run.severity});
      sample = end;
    }
  }
  return rows;
}

std::vector<RunDropout> RotRunSpans(const RotMap& map,
                                    const CuttingTrajectory& cutting,
                                    double duration_s) {
  std::vector<RunDropout> spans;
  for (std::size_t i = 0; i < map.Spans().size(); ++i) {
    const RotSpan& span = map.Spans()[i];
    const double start =
        std::max(0.0, cutting.TimeAtArcLength(std::max(0.0, span.start_m)));
    const double end = std::min(
        duration_s, cutting.TimeAtArcLength(std::max(0.0, span.end_m)));
    if (!(end > start)) {
      continue;
    }
    spans.push_back(
        {.start_s = start, .end_s = end, .depth = 0.0, .crossing = i});
  }
  return spans;
}

std::vector<std::byte> SerializeDropoutTruth(
    std::int64_t cvbs_file_id, const std::vector<DropoutRunRow>& rows,
    const std::vector<DropoutRunRow>* rot_rows) {
  sqlite3* raw_database = nullptr;
  if (sqlite3_open(":memory:", &raw_database) != SQLITE_OK) {
    sqlite3_close(raw_database);
    throw std::runtime_error("dropout truth: cannot open SQLite in memory");
  }
  const std::unique_ptr<sqlite3, DatabaseCloser> database(raw_database);
  Execute(database.get(), kSchema);
  Execute(database.get(), "BEGIN;");
  sqlite3_stmt* raw_statement = nullptr;
  if (sqlite3_prepare_v2(database.get(),
                         "INSERT INTO dropout_run (cvbs_file_id, frame_id, "
                         "sample_start, sample_count, severity) "
                         "VALUES (?, ?, ?, ?, ?)",
                         -1, &raw_statement, nullptr) != SQLITE_OK) {
    throw std::runtime_error(std::string("dropout truth: ") +
                             sqlite3_errmsg(database.get()));
  }
  const std::unique_ptr<sqlite3_stmt, StatementFinalizer> statement(
      raw_statement);
  for (const DropoutRunRow& row : rows) {
    constexpr int kFileColumn = 1;
    constexpr int kFrameColumn = 2;
    constexpr int kStartColumn = 3;
    constexpr int kCountColumn = 4;
    constexpr int kSeverityColumn = 5;
    sqlite3_bind_int64(statement.get(), kFileColumn, cvbs_file_id);
    sqlite3_bind_int64(statement.get(), kFrameColumn, row.frame_id);
    sqlite3_bind_int64(statement.get(), kStartColumn, row.sample_start);
    sqlite3_bind_int64(statement.get(), kCountColumn, row.sample_count);
    sqlite3_bind_int64(statement.get(), kSeverityColumn, row.severity);
    if (sqlite3_step(statement.get()) != SQLITE_DONE) {
      throw std::runtime_error(std::string("dropout truth: ") +
                               sqlite3_errmsg(database.get()));
    }
    sqlite3_reset(statement.get());
  }
  if (rot_rows != nullptr) {
    Execute(database.get(), kSpanSchema);
    sqlite3_stmt* raw_span = nullptr;
    if (sqlite3_prepare_v2(database.get(),
                           "INSERT INTO ld_creator_truth_span (cvbs_file_id, "
                           "frame_id, sample_start, sample_count, class) "
                           "VALUES (?, ?, ?, ?, 'rot')",
                           -1, &raw_span, nullptr) != SQLITE_OK) {
      throw std::runtime_error(std::string("dropout truth: ") +
                               sqlite3_errmsg(database.get()));
    }
    const std::unique_ptr<sqlite3_stmt, StatementFinalizer> span(raw_span);
    for (const DropoutRunRow& row : *rot_rows) {
      constexpr int kFileColumn = 1;
      constexpr int kFrameColumn = 2;
      constexpr int kStartColumn = 3;
      constexpr int kCountColumn = 4;
      sqlite3_bind_int64(span.get(), kFileColumn, cvbs_file_id);
      sqlite3_bind_int64(span.get(), kFrameColumn, row.frame_id);
      sqlite3_bind_int64(span.get(), kStartColumn, row.sample_start);
      sqlite3_bind_int64(span.get(), kCountColumn, row.sample_count);
      if (sqlite3_step(span.get()) != SQLITE_DONE) {
        throw std::runtime_error(std::string("dropout truth: ") +
                                 sqlite3_errmsg(database.get()));
      }
      sqlite3_reset(span.get());
    }
  }
  Execute(database.get(), "COMMIT;");
  sqlite3_int64 size = 0;
  unsigned char* bytes = sqlite3_serialize(database.get(), "main", &size, 0);
  if (bytes == nullptr) {
    throw std::runtime_error("dropout truth: cannot serialise the database");
  }
  std::vector<std::byte> data(static_cast<std::size_t>(size));
  std::memcpy(data.data(), bytes, data.size());
  sqlite3_free(bytes);
  return data;
}

std::string DropoutTruthPath(const std::string& rf_path) {
  return RfPathStem(rf_path) + ".dropouts.meta";
}

DefectRunSummary SummariseDefects(const std::vector<RunDropout>& dropouts,
                                  double duration_s) {
  DefectRunSummary summary;
  std::set<std::size_t> defects;
  std::vector<std::pair<double, double>> spans;
  for (const RunDropout& dropout : dropouts) {
    defects.insert(dropout.defect);
    summary.longest_dropout_s =
        std::max(summary.longest_dropout_s, dropout.end_s - dropout.start_s);
    spans.emplace_back(dropout.start_s, dropout.end_s);
  }
  summary.defects_met = static_cast<std::int64_t>(defects.size());
  summary.dropouts = static_cast<std::int64_t>(dropouts.size());
  std::sort(spans.begin(), spans.end());
  double covered = 0.0;
  double reached = 0.0;
  for (const auto& [start, end] : spans) {
    const double from = std::max(start, reached);
    if (end > from) {
      covered += end - from;
      reached = end;
    }
  }
  summary.dropout_share = duration_s > 0.0 ? covered / duration_s : 0.0;
  return summary;
}

std::string DefectTapCsv(const DefectMap& map,
                         const std::vector<RunDropout>& dropouts, double from_s,
                         double to_s) {
  std::string text =
      "defect,kind,loss,radius_m,angle_turns,length_m,width_m,angle_deg,"
      "distance_m,footprint_radius_m,depth,track_radius_m,start_arc_m,"
      "end_arc_m,start_time_s,end_time_s\n";
  for (const RunDropout& dropout : dropouts) {
    if (dropout.start_s < from_s || dropout.start_s >= to_s) {
      continue;
    }
    const Defect& defect = map.Defects()[dropout.defect];
    const DefectCrossing& crossing = map.Crossings()[dropout.crossing];
    const std::string id = std::to_string(defect.ring) + ":" +
                           std::to_string(defect.sector) + ":" +
                           std::to_string(defect.index);
    text += id + "," + KindName(defect.kind) + "," +
            (defect.loss == DefectLoss::kModulation ? "modulation"
                                                    : "reflectivity") +
            "," + FormatDouble(defect.radius_m) + "," +
            FormatDouble(defect.angle_turns) + "," +
            FormatDouble(defect.length_m) + "," + FormatDouble(defect.width_m) +
            "," + FormatDouble(defect.angle_rad * kDegreesPerRadian) + "," +
            FormatDouble(defect.distance_m) + "," +
            FormatDouble(defect.footprint_radius_m) + "," +
            FormatDouble(defect.depth) + "," +
            FormatDouble(crossing.track_radius_m) + "," +
            FormatDouble(crossing.start_m) + "," +
            FormatDouble(crossing.end_m) + "," + FormatDouble(dropout.start_s) +
            "," + FormatDouble(dropout.end_s) + "\n";
  }
  return text;
}

std::string DefectTapPath(const std::string& base_path) {
  return base_path + ".defects.csv";
}

}  // namespace ld_creator
