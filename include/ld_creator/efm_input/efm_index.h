/*
 * File:        efm_index.h
 * Module:      efm_input
 * Purpose:     Reads and checks the .efm.meta frame index of an EFM stream
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ld_creator {

// One `efm_frame` row (CVBS spec, EFM extension, "SQLite Schema").
struct EfmFrameRow {
  std::int64_t cvbs_file_id = 0;
  std::int64_t frame_id = 0;
  std::int64_t t_value_offset = 0;
  std::int64_t t_value_count = 0;

  bool operator==(const EfmFrameRow&) const = default;
};

// A whole frame index, rows in (cvbs_file_id, frame_id) order.
struct EfmIndex {
  std::int64_t user_version = 0;
  std::vector<EfmFrameRow> rows;
};

struct EfmIndexResult {
  std::optional<EfmIndex> index;
  std::string error;
};

// Reads an EFM frame index. Injected so E1 can be tested without a database.
class IEfmIndexReader {
 public:
  virtual ~IEfmIndexReader() = default;
  virtual EfmIndexResult Read(const std::string& index_path) = 0;
};

// Reads a .efm.meta SQLite database, read-only. Unknown columns are ignored
// (EFM extension, "Consumer Requirements" 4).
class SqliteEfmIndexReader final : public IEfmIndexReader {
 public:
  EfmIndexResult Read(const std::string& index_path) override;
};

// The frame index for a .efm path: <base>.efm → <base>.efm.meta.
std::string EfmIndexPathFor(const std::string& efm_path);

// The EFM extension's schema version this reader implements; later
// versions only add columns and tables.
inline constexpr std::int64_t kEfmIndexSchemaVersion = 1;

// Checks the index against the extension's frame validity rules and the
// video it belongs to (E1 note, "Checks"; plan Task 2.4):
//   - user_version is 1 or later;
//   - every row's cvbs_file_id is the video's;
//   - the rows are frames 0 … video_frame_count − 1, each once, so the EFM
//     stream has the video's frame count;
//   - the first offset is 0, and each offset is the sum of the counts
//     before it (rules 3 and 4);
//   - the counts sum to the .efm's size (rule 6).
// Returns an error naming the first row that breaks a rule, or an empty
// string. Pure function.
std::string CheckEfmIndex(const EfmIndex& index, std::int64_t cvbs_file_id,
                          std::int64_t video_frame_count,
                          std::int64_t efm_file_bytes);

}  // namespace ld_creator
