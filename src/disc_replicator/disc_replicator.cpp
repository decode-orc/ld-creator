/*
 * File:        disc_replicator.cpp
 * Module:      disc_replicator
 * Purpose:     S9: the pressed disc's pit map from the cut pit map
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/disc_replicator/disc_replicator.h"

#include <algorithm>
#include <cassert>
#include <limits>
#include <utility>

namespace ld_creator {

void ExactCopyReplicator::Process(const PitEdgeBlock& input,
                                  PitEdgeBlock* output) {
  *output = input;
  complete_until_m_ = input.complete_until_m;
}

void ExactCopyReplicator::Finish(PitEdgeBlock* output) {
  output->edges.clear();
  output->complete_until_m = complete_until_m_;
}

std::vector<ArcInterval> ModulationLossIntervals(const DefectMap& map) {
  std::vector<ArcInterval> intervals;
  for (const DefectCrossing& crossing : map.Crossings()) {
    if (map.Defects()[crossing.defect].loss != DefectLoss::kModulation) {
      continue;
    }
    // Crossings are by start, so each either extends the last interval or
    // begins a new one.
    if (!intervals.empty() && crossing.start_m <= intervals.back().end_m) {
      intervals.back().end_m = std::max(intervals.back().end_m, crossing.end_m);
    } else {
      intervals.push_back(
          {.start_m = crossing.start_m, .end_m = crossing.end_m});
    }
  }
  return intervals;
}

DefectReplicator::DefectReplicator(std::vector<ArcInterval> intervals,
                                   const CuttingTrajectory* cutting)
    : intervals_(std::move(intervals)), cutting_(cutting) {
  assert(cutting_ != nullptr);
}

void DefectReplicator::Emit(double arc_m, EdgePolarity polarity,
                            PitEdgeBlock* output) {
  output->edges.push_back(
      {.arc_length_m = arc_m,
       .radius_m = cutting_->RadiusAt(cutting_->TimeAtArcLength(arc_m)),
       .polarity = polarity});
  pressed_pit_ = polarity == EdgePolarity::kPitStart;
}

void DefectReplicator::PassBoundaries(double arc_m, bool include_starts_at,
                                      PitEdgeBlock* output) {
  while (next_ < intervals_.size()) {
    const ArcInterval& interval = intervals_[next_];
    if (!inside_) {
      const bool reached = include_starts_at ? interval.start_m <= arc_m
                                             : interval.start_m < arc_m;
      if (!reached) {
        return;
      }
      inside_ = true;
      if (pressed_pit_) {
        Emit(interval.start_m, EdgePolarity::kPitEnd, output);
      }
    }
    if (!(interval.end_m < arc_m)) {
      return;
    }
    inside_ = false;
    ++next_;
    if (cut_pit_ != pressed_pit_) {
      Emit(interval.end_m,
           cut_pit_ ? EdgePolarity::kPitStart : EdgePolarity::kPitEnd, output);
    }
  }
}

void DefectReplicator::Process(const PitEdgeBlock& input,
                               PitEdgeBlock* output) {
  output->edges.clear();
  for (const PitEdge& edge : input.edges) {
    if (!started_) {
      // The pattern before the first edge is the state that edge leaves.
      cut_pit_ = edge.polarity == EdgePolarity::kPitEnd;
      pressed_pit_ = cut_pit_;
      started_ = true;
    }
    PassBoundaries(edge.arc_length_m, true, output);
    cut_pit_ = edge.polarity == EdgePolarity::kPitStart;
    if (!inside_) {
      output->edges.push_back(edge);
      pressed_pit_ = cut_pit_;
    }
  }
  complete_until_m_ = input.complete_until_m;
  if (started_) {
    // Every edge before the watermark is known, so so is every boundary.
    PassBoundaries(complete_until_m_, false, output);
    output->complete_until_m = complete_until_m_;
  } else {
    // The state at a boundary is not known until the first edge.
    output->complete_until_m =
        next_ < intervals_.size()
            ? std::min(complete_until_m_, intervals_[next_].start_m)
            : complete_until_m_;
  }
}

void DefectReplicator::Finish(PitEdgeBlock* output) {
  output->edges.clear();
  if (started_) {
    PassBoundaries(std::numeric_limits<double>::infinity(), true, output);
  }
  output->complete_until_m = complete_until_m_;
}

}  // namespace ld_creator
