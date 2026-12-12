/*
 * File:        dropout_truth.h
 * Module:      pipeline
 * Purpose:     The dropout truth of a run with disc defects, its summary
 *              and the disc_replicator defect tap
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/disc_replicator/rot_map.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// One dropout_run row of the CVBS dropout extension (schema version 5):
// samples sample_start … sample_start + sample_count − 1 of input frame
// frame_id, at the input's 4fsc clock.
struct DropoutRunRow {
  std::int64_t frame_id = 0;
  std::int64_t sample_start = 0;
  std::int64_t sample_count = 0;
  std::int64_t severity = 0;

  bool operator==(const DropoutRunRow&) const = default;
};

// A crossing of the followed track within the run, in cutting time (no
// time-base error): what the truth and the summary are made from.
struct RunDropout {
  double start_s = 0.0;
  double end_s = 0.0;
  // δ, or 1 for a modulation loss.
  double depth = 0.0;
  std::size_t defect = 0;
  std::size_t crossing = 0;
};

// The crossings of `map` that the followed track meets in the run, recording
// times [0, duration_s], clipped to it, by start. A crossing that only a
// neighbour meets (before arc length 0 or after the run's end) is not one.
std::vector<RunDropout> RunDropouts(const DefectMap& map,
                                    const CuttingTrajectory& cutting,
                                    double duration_s);

// The dropout truth rows (HLD open-points plan Task 2.4). A dropout covers
// the D1 samples whose time (n + origin)/4fsc lies in [start, end] (the
// nearest one if none does), in the run's stream from 0H of its first
// frame; overlapping dropouts merge, keeping the larger severity; a run is
// split at frame boundaries, with frame_id = first_frame + the run's frame.
// severity = round(100·depth). Rows by frame and sample.
std::vector<DropoutRunRow> DropoutTruthRows(
    const std::vector<RunDropout>& dropouts, const StandardTiming& timing,
    std::int64_t first_frame);

// `<name>.dropouts.meta`: the rows in an SQLite database with the dropout
// extension's schema (PRAGMA user_version = 5; table dropout_run and its
// index), built in memory and serialised, so the same rows give the same
// bytes. With `rot_rows` (a run with laser rot; S9 note, "Laser rot"), a
// further table ld_creator_truth_span holds them with class 'rot', apart
// from dropout_run so they neither merge with the losses nor change a
// run's truth without rot (RF output reference, "Dropout truth"). Throws
// std::runtime_error if SQLite fails.
std::vector<std::byte> SerializeDropoutTruth(
    std::int64_t cvbs_file_id, const std::vector<DropoutRunRow>& rows,
    const std::vector<DropoutRunRow>* rot_rows = nullptr);

// The followed track's spans through `map`'s rotted cells in the run,
// recording times [0, duration_s], clipped to it, by start, with depth 0
// (rot takes no signal away).
std::vector<RunDropout> RotRunSpans(const RotMap& map,
                                    const CuttingTrajectory& cutting,
                                    double duration_s);

// The dropout truth's path for RF path `<name>.s16`.
std::string DropoutTruthPath(const std::string& rf_path);

// What the run summary reports (HLD open-points plan Task 2.3).
struct DefectRunSummary {
  // Distinct defects the followed track meets.
  std::int64_t defects_met = 0;
  std::int64_t dropouts = 0;
  // The longest dropout and the share of the run's time in dropout.
  double longest_dropout_s = 0.0;
  double dropout_share = 0.0;
};
DefectRunSummary SummariseDefects(const std::vector<RunDropout>& dropouts,
                                  double duration_s);

// The disc_replicator tap's defect table, `<base>.defects.csv`: a header
// line, then one line per dropout whose start lies in [from_s, to_s):
// the defect, its class and loss, its centre (radius in m, angle in turns),
// size (length and width in m, a scratch's angle in degrees, a defocused
// defect's distance and footprint radius in m), depth, the track's radius,
// and the crossing in arc length (m) and cutting time (s).
std::string DefectTapCsv(const DefectMap& map,
                         const std::vector<RunDropout>& dropouts, double from_s,
                         double to_s);
std::string DefectTapPath(const std::string& base_path);

}  // namespace ld_creator
