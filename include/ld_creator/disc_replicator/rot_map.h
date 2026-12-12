/*
 * File:        rot_map.h
 * Module:      disc_replicator
 * Purpose:     S9: the disc's laser rot, the defect map's cells it covers
 *              and where the spiral runs through them
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// An interval of the spiral's arc length inside rotted cells.
struct RotSpan {
  double start_m = 0.0;
  double end_m = 0.0;
};

// The arc step at which the spiral's cell is sampled before each change is
// bisected: a sixteenth of a cell's arc.
inline constexpr double kRotSampleStepM = 62.5e-6;

// Laser rot (S9 note, "Laser rot"; register S9.defect_rot): the defect
// map's polar cells (kDefectCellRadialM by kDefectCellArcM; defect_map.h)
// each rotted with probability `coverage`, drawn from the defects' seed and
// the cell alone (SplitMix64, as DefectMap), so whether a cell is rotted
// never depends on the run. The spiral's point at arc length x lies at
// radius r(x) and angle frac(r/p) turns (DefectMap's convention), in ring
// ⌊r/kDefectCellRadialM⌋ and sector ⌊angle·DefectSectorCount(ring)⌋.
//
// The spans are found by sampling the cell every kRotSampleStepM of arc and
// bisecting each change to 10⁻⁹ m, then merged. Coverage 1 is one span and
// 0 none. O((to − from)/kRotSampleStepM) construction. Immutable; safe to
// share between threads.
class RotMap {
 public:
  RotMap(const DefectsConfig& config, const CuttingTrajectory& cutting,
         double from_m, double to_m);

  // The rotted spans within [from_m, to_m], by start, disjoint.
  [[nodiscard]] const std::vector<RotSpan>& Spans() const { return spans_; }
  // Whether arc length x lies in a span. O(log spans).
  [[nodiscard]] bool Contains(double arc_m) const;
  // The rot's local noise key at radius r: cnr_db + cnr_db_per_mm·(r − 55 mm).
  [[nodiscard]] double CnrDbAt(double radius_m) const;
  // The rot's carrier loss at radius r, loss_db + loss_db_per_mm·(r − 55 mm),
  // at least 0.
  [[nodiscard]] double LossDbAt(double radius_m) const;
  // Whether any span keeps less than all the reflectivity: some span, and a
  // loss key or slope not 0.
  [[nodiscard]] bool HasLoss() const {
    return !spans_.empty() &&
           (config_.loss_db != 0.0 || config_.loss_db_per_mm != 0.0);
  }
  // Whether the cell (ring, sector) is rotted. Pure in (seed, cell).
  [[nodiscard]] bool Rotted(std::int64_t ring, std::int64_t sector) const;
  [[nodiscard]] double FromM() const { return from_m_; }
  [[nodiscard]] double ToM() const { return to_m_; }

 private:
  [[nodiscard]] bool RottedAt(const CuttingTrajectory& cutting,
                              double arc_m) const;

  RotDefectsConfig config_;
  std::uint64_t key_ = 0;
  double pitch_m_ = 0.0;
  double from_m_ = 0.0;
  double to_m_ = 0.0;
  std::vector<RotSpan> spans_;
};

}  // namespace ld_creator
