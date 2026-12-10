/*
 * File:        playback_schedule.cpp
 * Module:      playback_mechanics
 * Purpose:     S10: the playback's track jumps, resolved into forward reads
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/playback_mechanics/playback_schedule.h"

#include <algorithm>
#include <cassert>
#include <limits>

namespace ld_creator {

namespace {

constexpr double kSecondsPerUs = 1e-6;
// Two pit edges per carrier cycle (S11 note, "Playback events").
constexpr double kEdgesPerCycle = 2.0;

// A jump of `tracks` revolutions at playback time `time_s`.
struct JumpEvent {
  double time_s;
  std::int64_t tracks;
  bool commanded;
  // Its place in the list, so that jumps at the same instant keep it.
  std::size_t order;
};

std::vector<JumpEvent> JumpEvents(const PlaybackConfig& playback,
                                  const StandardTiming& timing) {
  const double offset_s = playback.start_offset_us * kSecondsPerUs;
  std::vector<JumpEvent> events;
  for (const TrackJumpConfig& jump : playback.jumps) {
    for (std::int64_t k = 0; k <= std::max<std::int64_t>(jump.repeat, 0); ++k) {
      const double time_s =
          jump.kind == TrackJumpKind::kCommanded
              ? PlaybackFieldStart(timing, jump.field + (k * jump.every_fields),
                                   offset_s)
              : jump.time_s + (static_cast<double>(k) * jump.every_s);
      events.push_back({.time_s = time_s,
                        .tracks = jump.tracks,
                        .commanded = jump.kind == TrackJumpKind::kCommanded,
                        .order = events.size()});
    }
  }
  std::sort(events.begin(), events.end(),
            [](const JumpEvent& a, const JumpEvent& b) {
              return a.time_s < b.time_s ||
                     (a.time_s == b.time_s && a.order < b.order);
            });
  return events;
}

// The segment's arc span, widened for the neighbours and the excursion.
ReadArcInterval WidenedSpan(const PlaybackSegment& segment,
                            const CuttingTrajectory& cutting, double margin_m) {
  const double start_m =
      cutting.ArcLengthAt(segment.start_s + segment.disc_offset_s);
  const double end_m =
      cutting.ArcLengthAt(segment.end_s + segment.disc_offset_s);
  return {.start_m = cutting.NeighbourArcLength(start_m, -1) - margin_m,
          .end_m = cutting.NeighbourArcLength(end_m, 1) + margin_m};
}

// The recording time of the merged intervals inside [low_m, high_m].
double RecordingTimeWithin(const std::vector<ReadArcInterval>& intervals,
                           const CuttingTrajectory& cutting, double low_m,
                           double high_m) {
  double total_s = 0.0;
  for (const ReadArcInterval& interval : intervals) {
    // No edge lies before the record's start.
    const double from = std::max({interval.start_m, low_m, 0.0});
    const double to = std::min(interval.end_m, high_m);
    if (to > from) {
      total_s += cutting.TimeAtArcLength(to) - cutting.TimeAtArcLength(from);
    }
  }
  return total_s;
}

}  // namespace

double FieldPeriod(const StandardTiming& timing) {
  return PlaybackFieldStart(timing, 1, 0.0);
}

double PlaybackFieldStart(const StandardTiming& timing, std::int64_t field,
                          double start_offset_s) {
  // N·T_field = N·den/(2·num), with fr = num/den exact.
  return (static_cast<double>(field) *
          static_cast<double>(timing.frame_rate_hz.denominator) /
          (2.0 * static_cast<double>(timing.frame_rate_hz.numerator))) -
         start_offset_s;
}

double PlaybackStartDiscTime(const PlaybackConfig& playback,
                             const StandardTiming& timing) {
  const std::int64_t field =
      (2 * playback.start_frame) + (playback.start_field - 1);
  return PlaybackFieldStart(timing, field, 0.0) +
         (playback.start_offset_us * kSecondsPerUs);
}

double EdgeRateBound(double blanking_hz, double deviation_hz) {
  return kEdgesPerCycle * (blanking_hz + deviation_hz);
}

PlaybackSchedule::PlaybackSchedule(double duration_s)
    : segments_({{.start_s = 0.0, .end_s = duration_s, .disc_offset_s = 0.0}}),
      duration_s_(duration_s) {}

PlaybackSchedule::PlaybackSchedule(const PlaybackConfig& playback,
                                   const CuttingTrajectory& cutting,
                                   const StandardTiming& timing)
    : duration_s_(PlaybackFieldStart(timing, playback.field_count, 0.0)) {
  const bool cav = cutting.Format() == DiscFormat::kCav;
  double offset_s = PlaybackStartDiscTime(playback, timing);
  double start_s = 0.0;
  // The jump that starts the segment being built.
  std::int64_t tracks = 0;
  bool commanded = false;
  for (const JumpEvent& event : JumpEvents(playback, timing)) {
    if (!(event.time_s > 0.0 && event.time_s < duration_s_)) {
      continue;
    }
    if (event.time_s > start_s) {
      segments_.push_back({.start_s = start_s,
                           .end_s = event.time_s,
                           .disc_offset_s = offset_s,
                           .tracks = tracks,
                           .commanded = commanded});
      start_s = event.time_s;
      tracks = 0;
    }
    tracks += event.tracks;
    commanded = event.commanded;
    // CAV: exactly n revolution periods; CLV: the same disc angle n
    // revolutions away (CuttingTrajectory::NeighbourTime).
    offset_s =
        cav ? offset_s + (static_cast<double>(event.tracks) /
                          timing.frame_rate_hz_value)
            : cutting.NeighbourTime(event.time_s + offset_s, event.tracks) -
                  event.time_s;
  }
  segments_.push_back({.start_s = start_s,
                       .end_s = duration_s_,
                       .disc_offset_s = offset_s,
                       .tracks = tracks,
                       .commanded = commanded});
}

std::size_t PlaybackSchedule::SegmentIndexAt(double playback_time_s) const {
  const auto it = std::upper_bound(
      segments_.begin(), segments_.end(), playback_time_s,
      [](double time, const PlaybackSegment& s) { return time < s.start_s; });
  return it == segments_.begin()
             ? 0
             : static_cast<std::size_t>(it - segments_.begin()) - 1;
}

double PlaybackSchedule::DiscTimeAt(double playback_time_s) const {
  return playback_time_s +
         segments_[SegmentIndexAt(playback_time_s)].disc_offset_s;
}

double PlaybackSchedule::EarliestDiscTime() const {
  double earliest = std::numeric_limits<double>::infinity();
  for (const PlaybackSegment& segment : segments_) {
    earliest = std::min(earliest, segment.start_s + segment.disc_offset_s);
  }
  return earliest;
}

double PlaybackSchedule::LatestDiscTime() const {
  double latest = -std::numeric_limits<double>::infinity();
  for (const PlaybackSegment& segment : segments_) {
    latest = std::max(latest, segment.end_s + segment.disc_offset_s);
  }
  return latest;
}

std::vector<ReadArcInterval> PlaybackSchedule::ReadIntervals(
    const CuttingTrajectory& cutting, double margin_m) const {
  std::vector<ReadArcInterval> spans;
  spans.reserve(segments_.size());
  for (const PlaybackSegment& segment : segments_) {
    spans.push_back(WidenedSpan(segment, cutting, margin_m));
  }
  std::sort(spans.begin(), spans.end(),
            [](const ReadArcInterval& a, const ReadArcInterval& b) {
              return a.start_m < b.start_m;
            });
  std::vector<ReadArcInterval> merged;
  for (const ReadArcInterval& span : spans) {
    if (!merged.empty() && span.start_m <= merged.back().end_m) {
      merged.back().end_m = std::max(merged.back().end_m, span.end_m);
    } else {
      merged.push_back(span);
    }
  }
  return merged;
}

double PlaybackSchedule::PeakRetainedRecordingTime(
    const CuttingTrajectory& cutting, double margin_m) const {
  const std::vector<ReadArcInterval> intervals =
      ReadIntervals(cutting, margin_m);
  std::vector<ReadArcInterval> spans;
  spans.reserve(segments_.size());
  for (const PlaybackSegment& segment : segments_) {
    spans.push_back(WidenedSpan(segment, cutting, margin_m));
  }
  const std::size_t count = spans.size();
  // The lowest arc any segment from k on reads.
  std::vector<double> later_low(count + 1,
                                std::numeric_limits<double>::infinity());
  for (std::size_t k = count; k-- > 0;) {
    later_low[k] = std::min(later_low[k + 1], spans[k].start_m);
  }
  double peak_s = 0.0;
  double earlier_high = -std::numeric_limits<double>::infinity();
  for (std::size_t k = 0; k < count; ++k) {
    // At its start: what earlier segments read and later ones will.
    peak_s = std::max(peak_s, RecordingTimeWithin(intervals, cutting,
                                                  later_low[k], earlier_high));
    earlier_high = std::max(earlier_high, spans[k].end_m);
    // At its end: the spot's own neighbourhood and what later ones read.
    const double here_m =
        cutting.ArcLengthAt(segments_[k].end_s + segments_[k].disc_offset_s);
    const double low = std::min(
        later_low[k + 1], cutting.NeighbourArcLength(here_m, -1) - margin_m);
    peak_s = std::max(
        peak_s, RecordingTimeWithin(intervals, cutting, low, earlier_high));
  }
  return peak_s;
}

}  // namespace ld_creator
