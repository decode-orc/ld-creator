/*
 * File:        playback_schedule.h
 * Module:      playback_mechanics
 * Purpose:     S10: the playback's track jumps, resolved into forward reads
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
#include "ld_creator/project/project_config.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// One forward read of the playback (S10 note, "Playback events"): from
// playback time `start_s` to `end_s`, the spot follows the track at
// recording time τ + `disc_offset_s` (before the time-base error and the
// eccentricity, which S10 adds as for a run without events).
struct PlaybackSegment {
  double start_s = 0.0;
  double end_s = 0.0;
  double disc_offset_s = 0.0;
  // The jump that starts it (none for the first): its tracks, summed over
  // jumps at the same instant, and whether the last of them was commanded.
  std::int64_t tracks = 0;
  bool commanded = false;
};

// An arc-length interval of the record, in metres.
struct ReadArcInterval {
  double start_m = 0.0;
  double end_m = 0.0;
};

// The playback's events resolved into forward reads (S10 note, "Playback
// events"; register S10.playback):
//
//   - the spot starts at recording time t₀ = F·T_frame + (f − 1)·T_field +
//     o, with F the start frame, f the start field and o the start offset;
//   - a commanded jump at playback field N is at τ_N = N·T_field − o, the
//     instant the spot crosses into disc field N's blanking;
//   - a jump of n tracks at τ moves the offset to the same disc angle n
//     revolutions away: on CAV by exactly n·T_frame, on CLV to the
//     recording time CuttingTrajectory::NeighbourTime gives.
//
// Jumps at the same instant are applied in list order. A jump at or after
// the playback's end is ignored; the validator refuses one.
//
// Immutable; safe to share between threads.
class PlaybackSchedule {
 public:
  // One forward read of `duration_s` from recording time 0: a run without
  // events.
  explicit PlaybackSchedule(double duration_s);

  PlaybackSchedule(const PlaybackConfig& playback,
                   const CuttingTrajectory& cutting,
                   const StandardTiming& timing);

  [[nodiscard]] const std::vector<PlaybackSegment>& Segments() const {
    return segments_;
  }
  [[nodiscard]] double Duration() const { return duration_s_; }

  // The segment that holds playback time `playback_time_s`: the last that
  // starts at or before it (the first before the start). O(log S).
  [[nodiscard]] std::size_t SegmentIndexAt(double playback_time_s) const;

  // The recording time the locked spot reads at `playback_time_s`.
  [[nodiscard]] double DiscTimeAt(double playback_time_s) const;

  // The lowest and highest recording time any segment reads.
  [[nodiscard]] double EarliestDiscTime() const;
  [[nodiscard]] double LatestDiscTime() const;

  // The arc-length intervals the readout can need, merged and in order:
  // each segment's arc span, widened by one revolution on each side for the
  // neighbouring tracks and by `margin_m` for the spot's excursion under
  // the time-base error and the eccentricity.
  [[nodiscard]] std::vector<ReadArcInterval> ReadIntervals(
      const CuttingTrajectory& cutting, double margin_m) const;

  // The longest span of recording time whose edges the readout holds at
  // once (S11 note, "Playback events"): at the start and end of each
  // segment, the read intervals between the lowest arc any later segment
  // reads and the highest any earlier segment read, measured in recording
  // time. O(S²) in the segment count S.
  [[nodiscard]] double PeakRetainedRecordingTime(
      const CuttingTrajectory& cutting, double margin_m) const;

 private:
  std::vector<PlaybackSegment> segments_;
  double duration_s_ = 0.0;
};

// The playback time of the start of playback field `field` of a run that
// starts `start_offset_s` into a disc field: N·T_field − o.
double PlaybackFieldStart(const StandardTiming& timing, std::int64_t field,
                          double start_offset_s);

// The recording time at which the spot starts: F·T_frame + (f − 1)·T_field
// + o.
double PlaybackStartDiscTime(const PlaybackConfig& playback,
                             const StandardTiming& timing);

// A field period, 1/(2·fr).
double FieldPeriod(const StandardTiming& timing);

// The upper bound on pit edges per second of recording time that the
// validator uses to bound the retained edges: two per cycle of the carrier
// at blanking plus the full deviation (register S11.retained_edges).
double EdgeRateBound(double blanking_hz, double deviation_hz);

// Bytes the readout holds per retained edge: its arc length, step and the
// pattern after it, three doubles (register S11.retained_edges).
inline constexpr double kRetainedBytesPerEdge = 24.0;

// The most memory the retained edges may take: 4 × 10⁹ bytes, about 300
// frames, inside the 12 GB a run is capped at with its other buffers
// (register S11.retained_edges).
inline constexpr double kRetainedEdgeBytesLimit = 4.0e9;

}  // namespace ld_creator
