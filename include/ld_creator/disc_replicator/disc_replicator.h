/*
 * File:        disc_replicator.h
 * Module:      disc_replicator
 * Purpose:     S9: the pressed disc's pit map from the cut pit map
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/pipeline/stage_interfaces.h"

namespace ld_creator {

// S9 disc_replicator at its ideal setting: the pressed disc is an exact copy
// of the cut pit map, so D6 = D5 (S9 note; register S9.copy). Replication
// impairments implement the same interface (plan Task 8.3).
//
// O(1) per edge. Block-size independent. Thread safety: one thread at a
// time.
class ExactCopyReplicator final : public IDiscReplicator {
 public:
  void Process(const PitEdgeBlock& input, PitEdgeBlock* output) override;
  void Finish(PitEdgeBlock* output) override;

 private:
  double complete_until_m_ = 0.0;
};

// The union of the modulation-loss crossings of `map`, as disjoint
// intervals [start, end] of arc length in order.
struct ArcInterval {
  double start_m = 0.0;
  double end_m = 0.0;
};
std::vector<ArcInterval> ModulationLossIntervals(const DefectMap& map);

// S9 with the modulation part of the disc's defects (D2; S9 note, "Disc
// defects"): the pits inside a modulation-loss interval are not
// replicated, so the pattern there is land. An edge with a ≤ x ≤ b is
// removed; at a, a pit that is open is ended, and at b, a pit that the
// cut pattern has open is started again. Every other edge passes
// unchanged, so outside the intervals D6 = D5. The neighbours read the
// same spiral, so the multi-track and phase-pit readouts see the loss on
// every track that crosses the defect.
//
// O(1) per edge and boundary. Block-size independent: a boundary is
// emitted when the first later edge or the watermark passes it. Ownership:
// borrows `cutting` (the radius of an inserted edge). Thread safety: one
// thread at a time.
class DefectReplicator final : public IDiscReplicator {
 public:
  DefectReplicator(std::vector<ArcInterval> intervals,
                   const CuttingTrajectory* cutting);

  void Process(const PitEdgeBlock& input, PitEdgeBlock* output) override;
  void Finish(PitEdgeBlock* output) override;

 private:
  // Emits the boundaries before `arc_m`: starts at it too when
  // `include_starts_at`, ends never.
  void PassBoundaries(double arc_m, bool include_starts_at,
                      PitEdgeBlock* output);
  void Emit(double arc_m, EdgePolarity polarity, PitEdgeBlock* output);

  std::vector<ArcInterval> intervals_;
  const CuttingTrajectory* cutting_;
  std::size_t next_ = 0;
  bool inside_ = false;
  // The cut pattern's state and the pressed pattern's, true on a pit.
  bool cut_pit_ = false;
  bool pressed_pit_ = false;
  bool started_ = false;
  double complete_until_m_ = 0.0;
};

}  // namespace ld_creator
