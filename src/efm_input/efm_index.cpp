/*
 * File:        efm_index.cpp
 * Module:      efm_input
 * Purpose:     Reads and checks the .efm.meta frame index of an EFM stream
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/efm_input/efm_index.h"

#include <sqlite3.h>

#include <cstddef>
#include <memory>

namespace ld_creator {

namespace {

struct DatabaseCloser {
  void operator()(sqlite3* database) const { sqlite3_close(database); }
};
struct StatementFinalizer {
  void operator()(sqlite3_stmt* statement) const {
    sqlite3_finalize(statement);
  }
};

EfmIndexResult Failure(const std::string& message) {
  return EfmIndexResult{.index = std::nullopt, .error = message};
}

}  // namespace

EfmIndexResult SqliteEfmIndexReader::Read(const std::string& index_path) {
  sqlite3* raw_database = nullptr;
  const int opened = sqlite3_open_v2(index_path.c_str(), &raw_database,
                                     SQLITE_OPEN_READONLY, nullptr);
  const std::unique_ptr<sqlite3, DatabaseCloser> database(raw_database);
  if (opened != SQLITE_OK) {
    return Failure("cannot open EFM frame index " + index_path);
  }
  const auto prepare = [&database](const char* query) {
    sqlite3_stmt* raw_statement = nullptr;
    const int prepared =
        sqlite3_prepare_v2(database.get(), query, -1, &raw_statement, nullptr);
    std::unique_ptr<sqlite3_stmt, StatementFinalizer> statement(raw_statement);
    return prepared == SQLITE_OK ? std::move(statement) : nullptr;
  };

  EfmIndex index;
  const auto version = prepare("PRAGMA user_version");
  if (version == nullptr || sqlite3_step(version.get()) != SQLITE_ROW) {
    return Failure("EFM frame index " + index_path +
                   " is not a readable SQLite database: " +
                   sqlite3_errmsg(database.get()));
  }
  index.user_version = sqlite3_column_int64(version.get(), 0);

  const auto rows = prepare(
      "SELECT cvbs_file_id, frame_id, t_value_offset, t_value_count "
      "FROM efm_frame ORDER BY cvbs_file_id, frame_id");
  if (rows == nullptr) {
    return Failure(
        "EFM frame index " + index_path +
        " has no readable efm_frame table: " + sqlite3_errmsg(database.get()));
  }
  int step = SQLITE_ROW;
  while ((step = sqlite3_step(rows.get())) == SQLITE_ROW) {
    index.rows.push_back(
        {.cvbs_file_id = sqlite3_column_int64(rows.get(), 0),
         .frame_id = sqlite3_column_int64(rows.get(), 1),
         .t_value_offset = sqlite3_column_int64(rows.get(), 2),
         .t_value_count = sqlite3_column_int64(rows.get(), 3)});
  }
  if (step != SQLITE_DONE) {
    return Failure("cannot read the efm_frame rows of " + index_path + ": " +
                   sqlite3_errmsg(database.get()));
  }
  return EfmIndexResult{.index = std::move(index), .error = {}};
}

std::string EfmIndexPathFor(const std::string& efm_path) {
  return efm_path + ".meta";
}

std::string CheckEfmIndex(const EfmIndex& index, std::int64_t cvbs_file_id,
                          std::int64_t video_frame_count,
                          std::int64_t efm_file_bytes) {
  if (index.user_version < kEfmIndexSchemaVersion) {
    return "has user_version " + std::to_string(index.user_version) +
           "; an EFM frame index has version 1 or later";
  }
  std::int64_t offset = 0;
  for (std::size_t position = 0; position < index.rows.size(); ++position) {
    const EfmFrameRow& row = index.rows[position];
    const auto expected_frame = static_cast<std::int64_t>(position);
    const std::string where = "row for frame " + std::to_string(row.frame_id);
    if (row.cvbs_file_id != cvbs_file_id) {
      return where + " has cvbs_file_id " + std::to_string(row.cvbs_file_id) +
             "; the video's .meta has cvbs_file_id " +
             std::to_string(cvbs_file_id);
    }
    if (row.frame_id != expected_frame) {
      return "has no row for frame " + std::to_string(expected_frame) +
             " (the rows must be frames 0–" +
             std::to_string(video_frame_count - 1) + ", each once)";
    }
    if (row.t_value_count < 0 || row.t_value_offset != offset) {
      return where + " has t_value_offset " +
             std::to_string(row.t_value_offset) +
             "; the counts before it sum to " + std::to_string(offset);
    }
    offset += row.t_value_count;
  }
  const auto rows = static_cast<std::int64_t>(index.rows.size());
  if (rows != video_frame_count) {
    return "has rows for " + std::to_string(rows) + " frames; the video has " +
           std::to_string(video_frame_count);
  }
  if (offset != efm_file_bytes) {
    return "counts " + std::to_string(offset) +
           " t-values, but the .efm holds " + std::to_string(efm_file_bytes) +
           " bytes";
  }
  return {};
}

}  // namespace ld_creator
