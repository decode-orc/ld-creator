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
#include <cmath>
#include <limits>
#include <numbers>

#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

constexpr double kSecondsPerUs = 1e-6;
// Two pit edges per carrier cycle (S11 note, "Playback events").
constexpr double kEdgesPerCycle = 2.0;

constexpr double kMetresPerUm = 1e-6;
constexpr double kSecondsPerMs = 1e-3;
constexpr double kDegreesPerTurn = 360.0;
// Newton's method on t′(τ) = t within a warped segment: the speed is at
// least s₀ ≥ 0.05, so a few steps converge from the linear guess.
constexpr int kWarpNewtonIterations = 60;
constexpr double kWarpNewtonRelativeStep = 4.0e-16;
// An open loop's offset is sampled this many times per revolution to find
// the tracks it reaches.
constexpr double kOpenLoopSamplesPerTurn = 256.0;
constexpr double kOpenLoopMinimumSamples = 64.0;
// The revolutions read beyond the nearest track's: one neighbour, one more
// for the static offset's shift of the nearest track (S10 note, "Loss of
// tracking").
constexpr std::int64_t kTurnMargin = 2;

// One event of the playback: a jump (each repeat) or an open loop.
struct PlaybackEvent {
  double time_s = 0.0;
  bool open_loop = false;
  // Jump: its revolutions, kind, crossing and residual.
  std::int64_t tracks = 0;
  bool commanded = false;
  double crossing_s = 0.0;
  double residual_m = 0.0;
  // Open loop: its duration.
  double duration_s = 0.0;
  // Its place in the list (jumps first, then open loops), so that events at
  // the same instant keep it.
  std::size_t order = 0;
};

std::vector<PlaybackEvent> PlaybackEvents(const PlaybackConfig& playback,
                                          const StandardTiming& timing) {
  const double offset_s = playback.start_offset_us * kSecondsPerUs;
  std::vector<PlaybackEvent> events;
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
                        .crossing_s = jump.crossing_us * kSecondsPerUs,
                        .residual_m = jump.residual_um * kMetresPerUm,
                        .order = events.size()});
    }
  }
  for (const OpenLoopConfig& span : playback.open_loop) {
    events.push_back({.time_s = span.time_s,
                      .open_loop = true,
                      .duration_s = span.duration_ms * kSecondsPerMs,
                      .order = events.size()});
  }
  std::sort(events.begin(), events.end(),
            [](const PlaybackEvent& a, const PlaybackEvent& b) {
              return a.time_s < b.time_s ||
                     (a.time_s == b.time_s && a.order < b.order);
            });
  return events;
}

// The start-up's focus path and run-up durations.
double FocusDuration(const StartUpConfig& start) {
  return start.focus_start_um == 0.0
             ? 0.0
             : std::abs(start.focus_start_um) /
                   (start.focus_rate_um_per_ms / kSecondsPerMs);
}

// The segment's arc span, widened by the revolutions its reads reach
// ([−1, 1] on track) and by the excursion.
ReadArcInterval WidenedSpan(const PlaybackSegment& segment,
                            const CuttingTrajectory& cutting, double margin_m,
                            std::pair<std::int64_t, std::int64_t> turns) {
  const double start_m =
      cutting.ArcLengthAt(segment.DiscTimeAt(segment.start_s));
  const double end_m = cutting.ArcLengthAt(segment.DiscTimeAt(segment.end_s));
  return {.start_m = cutting.NeighbourArcLength(start_m,
                                                static_cast<int>(turns.first)) -
                     margin_m,
          .end_m = cutting.NeighbourArcLength(end_m,
                                              static_cast<int>(turns.second)) +
                   margin_m};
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

double RunUpShape(double x) {
  constexpr double kHalf = 0.5;
  const double k = kRunUpLinearFraction;
  const double c = 2.0 / (1.0 + k);
  if (x <= 0.0) {
    return 0.0;
  }
  if (x >= 1.0) {
    return 1.0;
  }
  if (x <= k) {
    return c * x;
  }
  const double rest = 1.0 - x;
  return 1.0 - (c * rest * rest * kHalf / (1.0 - k));
}

double RunUpShapeIntegral(double x) {
  constexpr double kHalf = 0.5;
  constexpr double kSixth = 1.0 / 6.0;
  const double k = kRunUpLinearFraction;
  const double c = 2.0 / (1.0 + k);
  const double clamped = std::clamp(x, 0.0, 1.0);
  if (clamped <= k) {
    return c * clamped * clamped * kHalf;
  }
  // ∫ₖˣ 1 − c(1 − u)²/(2(1 − k)) du.
  const double head = 1.0 - k;
  const double rest = 1.0 - clamped;
  return (c * k * k * kHalf) + (clamped - k) -
         (c * kSixth * ((head * head * head) - (rest * rest * rest)) / head);
}

double CrossingShape(double s) {
  constexpr double kHalf = 0.5;
  const double a = kCrossingAccelerationFraction;
  const double b = kCrossingBrakingFraction;
  const double peak = 1.0 / (1.0 - (kHalf * a) - (kHalf * b));
  if (s <= 0.0) {
    return 0.0;
  }
  if (s >= 1.0) {
    return 1.0;
  }
  if (s <= a) {
    return peak * s * s * kHalf / a;
  }
  if (s <= 1.0 - b) {
    return peak * (s - (kHalf * a));
  }
  const double rest = 1.0 - s;
  return 1.0 - (peak * rest * rest * kHalf / b);
}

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

double PlaybackSegment::Warp(double from_start_s) const {
  if (!IsWarped()) {
    return from_start_s;
  }
  const double s0 = speed_start;
  if (from_start_s <= hold_s) {
    return s0 * from_start_s;
  }
  const double into = from_start_s - hold_s;
  if (ramp_s > 0.0 && into <= ramp_s) {
    return (s0 * from_start_s) +
           ((1.0 - s0) * ramp_s * RunUpShapeIntegral(into / ramp_s));
  }
  return from_start_s -
         ((1.0 - s0) * (hold_s + ((1.0 - RunUpShapeIntegral(1.0)) * ramp_s)));
}

double PlaybackSegment::WarpRate(double from_start_s) const {
  if (!IsWarped()) {
    return 1.0;
  }
  if (from_start_s <= hold_s) {
    return speed_start;
  }
  const double into = from_start_s - hold_s;
  if (ramp_s > 0.0 && into <= ramp_s) {
    return speed_start + ((1.0 - speed_start) * RunUpShape(into / ramp_s));
  }
  return 1.0;
}

double PlaybackSegment::DiscTimeAt(double playback_time_s) const {
  if (!IsWarped()) {
    return playback_time_s + disc_offset_s;
  }
  return start_s + disc_offset_s + Warp(playback_time_s - start_s);
}

double PlaybackSegment::DiscRateAt(double playback_time_s) const {
  return WarpRate(playback_time_s - start_s);
}

double PlaybackSegment::PlaybackTimeAt(double disc_time_s) const {
  if (!IsWarped()) {
    return disc_time_s - disc_offset_s;
  }
  const double target = disc_time_s - start_s - disc_offset_s;
  // W is increasing with W′ ≥ s₀: Newton from the slowest guess.
  double d = target / speed_start;
  if (target <= speed_start * hold_s) {
    return start_s + d;
  }
  d = std::min(
      d, target + ((1.0 - speed_start) *
                   (hold_s + ((1.0 - RunUpShapeIntegral(1.0)) * ramp_s))));
  for (int iteration = 0; iteration < kWarpNewtonIterations; ++iteration) {
    const double step = (Warp(d) - target) / WarpRate(d);
    d -= step;
    if (std::abs(step) <=
        kWarpNewtonRelativeStep * std::max(1.0, std::abs(d))) {
      break;
    }
  }
  return start_s + d;
}

TrackRunout TrackRunoutFor(const PlaybackMechanicsConfig& config) {
  return {.eccentricity_m = config.eccentricity_um * kMetresPerUm,
          .phase_turns = config.eccentricity_phase_deg / kDegreesPerTurn};
}

double RunoutRadius(const CuttingTrajectory& cutting, const TrackRunout& runout,
                    double disc_time_s) {
  const double radius = cutting.RadiusAt(disc_time_s);
  if (runout.eccentricity_m == 0.0) {
    return radius;
  }
  // The spot, fixed to the player at distance R from the spindle axis, is
  // on the track of radius r about a centre e from the axis when
  // r² = R² − 2Re·cos α + e², so R = e·cos α + √(r² − e²·sin² α), with α
  // the angle at the axis between the spot and the centre (the angle of
  // ImpairedSpotTrajectory's arc offset).
  const SinCosValue angle =
      SinCosTurns(cutting.TurnsAt(disc_time_s) + runout.phase_turns);
  const double e = runout.eccentricity_m;
  return (e * angle.cos) +
         std::sqrt((radius * radius) - (e * e * angle.sin * angle.sin));
}

double SettlingOffset(double residual_m, const TrackingServoConfig& servo,
                      double elapsed_s) {
  if (residual_m == 0.0 || elapsed_s <= 0.0) {
    return residual_m;
  }
  const double zeta = servo.damping;
  const double root = std::sqrt(1.0 - (zeta * zeta));
  const double damped_rad_s = servo.natural_frequency_rad_s * root;
  const SinCosValue phase = SinCosTurns(damped_rad_s * elapsed_s / kTwoPi);
  return residual_m *
         PortableExp(-zeta * servo.natural_frequency_rad_s * elapsed_s) *
         (phase.cos + ((zeta / root) * phase.sin));
}

double SettlingDuration(double residual_m, const TrackingServoConfig& servo) {
  const double zeta = servo.damping;
  const double envelope = std::abs(residual_m) / std::sqrt(1.0 - (zeta * zeta));
  if (envelope <= kSettledOffsetM) {
    return 0.0;
  }
  return PortableLog(envelope / kSettledOffsetM) /
         (zeta * servo.natural_frequency_rad_s);
}

double TrackingSpanOffset(const TrackingSpan& span,
                          const PlaybackSegment& segment,
                          const CuttingTrajectory& cutting,
                          const TrackRunout& runout,
                          const TrackingServoConfig& servo,
                          double playback_time_s) {
  switch (span.kind) {
    case TrackingSpanKind::kFocus:
      return 0.0;
    case TrackingSpanKind::kCrossing: {
      const double length = span.end_s - span.start_s;
      const double s =
          length > 0.0 ? (playback_time_s - span.start_s) / length : 1.0;
      return span.from_m + ((span.to_m - span.from_m) * CrossingShape(s));
    }
    case TrackingSpanKind::kSettling:
      return SettlingOffset(span.from_m, servo, playback_time_s - span.start_s);
    case TrackingSpanKind::kOpenLoop:
      return span.from_m + span.radius_from_m -
             RunoutRadius(cutting, runout, segment.DiscTimeAt(playback_time_s));
  }
  return 0.0;
}

std::vector<PlaybackEventSpan> PlaybackEventSpans(
    const PlaybackConfig& playback, const StandardTiming& timing) {
  std::vector<PlaybackEventSpan> spans;
  if (const std::optional<StartUpConfig>& start = playback.start_up) {
    spans.push_back(
        {.start_s = 0.0,
         .end_s = FocusDuration(*start) + (start->run_up_ms * kSecondsPerMs),
         .what = "the start-up"});
  }
  // The time of the last jump listed, so that jumps at the same instant
  // are one entry, as they are one splice.
  std::optional<double> last_jump_s;
  for (const PlaybackEvent& event : PlaybackEvents(playback, timing)) {
    const double end_s =
        event.time_s + (event.open_loop ? event.duration_s : event.crossing_s);
    if (!event.open_loop && last_jump_s == event.time_s) {
      spans.back().end_s = std::max(spans.back().end_s, end_s);
      continue;
    }
    spans.push_back({.start_s = event.time_s,
                     .end_s = end_s,
                     .what = event.open_loop ? "an open loop" : "a jump"});
    last_jump_s = event.open_loop ? std::nullopt : std::optional(event.time_s);
  }
  return spans;
}

PlaybackSchedule::PlaybackSchedule(double duration_s)
    : segments_({{.start_s = 0.0, .end_s = duration_s, .disc_offset_s = 0.0}}),
      duration_s_(duration_s) {}

PlaybackSchedule::PlaybackSchedule(const PlaybackConfig& playback,
                                   const CuttingTrajectory& cutting,
                                   const StandardTiming& timing,
                                   const TrackRunout& runout)
    : duration_s_(PlaybackFieldStart(timing, playback.field_count, 0.0)),
      pitch_m_(cutting.TrackPitch()),
      cutting_(cutting),
      runout_(runout),
      servo_(playback.tracking_servo) {
  Build(playback, cutting, timing, runout);
}

void PlaybackSchedule::Build(const PlaybackConfig& playback,
                             const CuttingTrajectory& cutting,
                             const StandardTiming& timing,
                             const TrackRunout& runout) {
  const bool cav = cutting.Format() == DiscFormat::kCav;
  // The segment being built.
  PlaybackSegment current{
      .start_s = 0.0, .disc_offset_s = PlaybackStartDiscTime(playback, timing)};

  // The spot's offset at `time_s` if a settling is under way, which the
  // next event starts from; the settling ends there.
  const auto take_offset = [this](double time_s) {
    if (spans_.empty()) {
      return 0.0;
    }
    TrackingSpan& last = spans_.back();
    if (last.kind != TrackingSpanKind::kSettling || !(last.end_s > time_s)) {
      return 0.0;
    }
    const double offset =
        SettlingOffset(last.from_m, servo_, time_s - last.start_s);
    last.end_s = time_s;
    return offset;
  };
  // Starts a segment at `time_s` after jumps of `tracks` each (applied in
  // order, as one splice): CAV exactly n revolution periods; CLV the same
  // disc angle n revolutions away (CuttingTrajectory::NeighbourTime).
  const auto start_segment = [&](double time_s,
                                 const std::vector<std::int64_t>& tracks,
                                 bool commanded, bool loop_closed) {
    double offset_s = current.disc_offset_s;
    if (current.IsWarped()) {
      // The equivalent nominal offset where the warp ends.
      offset_s = current.DiscTimeAt(time_s) - time_s;
    }
    if (time_s > current.start_s) {
      current.end_s = time_s;
      segments_.push_back(current);
      current = PlaybackSegment{.start_s = time_s};
    }
    current.disc_offset_s = offset_s;
    current.commanded = commanded;
    current.loop_closed = loop_closed;
    current.speed_start = 1.0;
    current.hold_s = 0.0;
    current.ramp_s = 0.0;
    for (const std::int64_t n : tracks) {
      current.tracks += n;
      current.disc_offset_s =
          cav ? current.disc_offset_s +
                    (static_cast<double>(n) / timing.frame_rate_hz_value)
              : cutting.NeighbourTime(time_s + current.disc_offset_s, n) -
                    time_s;
    }
  };
  // A settling from `residual_m` at `time_s`.
  const auto settle = [&](double time_s, double residual_m) {
    const double length = SettlingDuration(residual_m, servo_);
    if (length > 0.0 && time_s < duration_s_) {
      spans_.push_back({.kind = TrackingSpanKind::kSettling,
                        .start_s = time_s,
                        .end_s = std::min(time_s + length, duration_s_),
                        .segment = segments_.size(),
                        .from_m = residual_m});
    }
  };
  // The tracking loop closing at `time_s` at the end of the open loop
  // spans_.back(): onto the nearest track, then settling.
  const auto close_loop = [&](double time_s) {
    const TrackingSpan& open = spans_.back();
    const double offset =
        TrackingSpanOffset(open, current, cutting, runout, servo_, time_s);
    const auto tracks =
        static_cast<std::int64_t>(std::llround(offset / pitch_m_));
    start_segment(time_s, {tracks}, false, true);
    settle(time_s, offset - (static_cast<double>(tracks) * pitch_m_));
  };
  // An open loop over [from_s, to_s) of the current segment, from offset
  // `from_m`.
  const auto open_loop = [&](double from_s, double to_s, double from_m) {
    spans_.push_back({.kind = TrackingSpanKind::kOpenLoop,
                      .start_s = from_s,
                      .end_s = std::min(to_s, duration_s_),
                      .segment = segments_.size(),
                      .from_m = from_m,
                      .radius_from_m = RunoutRadius(
                          cutting, runout, current.DiscTimeAt(from_s))});
  };

  if (const std::optional<StartUpConfig>& start = playback.start_up) {
    const double hold_s = FocusDuration(*start);
    const double ramp_s = start->run_up_ms * kSecondsPerMs;
    current.speed_start = start->speed_fraction;
    current.hold_s = hold_s;
    current.ramp_s = ramp_s;
    if (hold_s > 0.0) {
      const double focus_m = start->focus_start_um * kMetresPerUm;
      spans_.push_back({.kind = TrackingSpanKind::kFocus,
                        .start_s = 0.0,
                        .end_s = std::min(hold_s, duration_s_),
                        .focus_from_m = focus_m,
                        .focus_rate_m_per_s = start->focus_rate_um_per_ms *
                                              kMetresPerUm / kSecondsPerMs});
    }
    if (hold_s < duration_s_) {
      open_loop(hold_s, hold_s + ramp_s, 0.0);
      if (hold_s + ramp_s < duration_s_) {
        close_loop(hold_s + ramp_s);
      }
    }
  }

  const std::vector<PlaybackEvent> events = PlaybackEvents(playback, timing);
  for (std::size_t e = 0; e < events.size(); ++e) {
    const PlaybackEvent& event = events[e];
    if (!(event.time_s > 0.0 && event.time_s < duration_s_)) {
      continue;
    }
    const double from_m = take_offset(event.time_s);
    if (event.open_loop) {
      const double end_s = event.time_s + event.duration_s;
      open_loop(event.time_s, end_s, from_m);
      if (end_s < duration_s_) {
        close_loop(end_s);
      }
      continue;
    }
    // Jumps at the same instant are one splice: the crossing and residual
    // of the last.
    std::vector<std::int64_t> tracks = {event.tracks};
    std::size_t last = e;
    while (last + 1 < events.size() && !events[last + 1].open_loop &&
           events[last + 1].time_s == event.time_s) {
      ++last;
      tracks.push_back(events[last].tracks);
    }
    const PlaybackEvent& final = events[last];
    e = last;
    std::int64_t total = 0;
    for (const std::int64_t n : tracks) {
      total += n;
    }
    double land_s = event.time_s;
    if (final.crossing_s > 0.0) {
      land_s = event.time_s + final.crossing_s;
      spans_.push_back(
          {.kind = TrackingSpanKind::kCrossing,
           .start_s = event.time_s,
           .end_s = std::min(land_s, duration_s_),
           .segment = segments_.size(),
           .from_m = from_m,
           .to_m = (static_cast<double>(total) * pitch_m_) + final.residual_m});
      if (!(land_s < duration_s_)) {
        break;
      }
    }
    start_segment(land_s, tracks, final.commanded, false);
    settle(land_s, final.residual_m);
  }
  current.end_s = duration_s_;
  segments_.push_back(current);

  // Each span's reach across the tracks, and the lowest turn from each on.
  for (TrackingSpan& span : spans_) {
    switch (span.kind) {
      case TrackingSpanKind::kFocus:
        break;
      case TrackingSpanKind::kCrossing:
        span.lowest_m = std::min(span.from_m, span.to_m);
        span.highest_m = std::max(span.from_m, span.to_m);
        break;
      case TrackingSpanKind::kSettling: {
        // The first overshoot, r·e^{−πζ/√(1 − ζ²)}, the largest after r.
        const double zeta = servo_.damping;
        const double overshoot =
            -span.from_m * PortableExp(-std::numbers::pi * zeta /
                                       std::sqrt(1.0 - (zeta * zeta)));
        span.lowest_m = std::min(span.from_m, overshoot);
        span.highest_m = std::max(span.from_m, overshoot);
        break;
      }
      case TrackingSpanKind::kOpenLoop: {
        const PlaybackSegment& segment = segments_[span.segment];
        const double turns =
            std::abs(cutting.TurnsAt(segment.DiscTimeAt(span.end_s)) -
                     cutting.TurnsAt(segment.DiscTimeAt(span.start_s)));
        const auto samples = static_cast<std::int64_t>(std::ceil(std::max(
            kOpenLoopMinimumSamples, kOpenLoopSamplesPerTurn * turns)));
        span.lowest_m = span.from_m;
        span.highest_m = span.from_m;
        for (std::int64_t k = 1; k <= samples; ++k) {
          const double time_s = span.start_s + ((span.end_s - span.start_s) *
                                                static_cast<double>(k) /
                                                static_cast<double>(samples));
          const double offset = TrackingSpanOffset(span, segment, cutting,
                                                   runout, servo_, time_s);
          span.lowest_m = std::min(span.lowest_m, offset);
          span.highest_m = std::max(span.highest_m, offset);
        }
        break;
      }
    }
  }
  later_lowest_turn_.assign(spans_.size() + 1, -1);
  for (std::size_t k = spans_.size(); k-- > 0;) {
    const auto lowest =
        static_cast<std::int64_t>(std::floor(spans_[k].lowest_m / pitch_m_)) -
        kTurnMargin;
    later_lowest_turn_[k] = std::min(later_lowest_turn_[k + 1], lowest);
  }
}

std::pair<std::int64_t, std::int64_t> PlaybackSchedule::TurnRange(
    std::size_t segment) const {
  std::int64_t low = -1;
  std::int64_t high = 1;
  for (const TrackingSpan& span : spans_) {
    if (span.segment != segment || span.kind == TrackingSpanKind::kFocus) {
      continue;
    }
    low = std::min(
        low, static_cast<std::int64_t>(std::floor(span.lowest_m / pitch_m_)) -
                 kTurnMargin);
    high = std::max(
        high, static_cast<std::int64_t>(std::ceil(span.highest_m / pitch_m_)) +
                  kTurnMargin);
  }
  return {low, high};
}

TrackingState PlaybackSchedule::TrackingStateAt(double playback_time_s) const {
  // Spans come only from a playback, which sets cutting_.
  if (spans_.empty() || !cutting_.has_value()) {
    return {};
  }
  const auto it =
      std::upper_bound(spans_.begin(), spans_.end(), playback_time_s,
                       [](double time, const TrackingSpan& span) {
                         return time < span.start_s;
                       });
  if (it == spans_.begin()) {
    return {};
  }
  const TrackingSpan& span = *(it - 1);
  if (!(playback_time_s < span.end_s)) {
    return {};
  }
  if (span.kind == TrackingSpanKind::kFocus) {
    const double moved =
        span.focus_rate_m_per_s * (playback_time_s - span.start_s);
    const double left = std::max(0.0, std::abs(span.focus_from_m) - moved);
    return {.disturbed = true,
            .focus_path = true,
            .focus_m = span.focus_from_m < 0.0 ? -left : left};
  }
  return {
      .disturbed = true,
      .offset_m = TrackingSpanOffset(span, segments_[span.segment], *cutting_,
                                     runout_, servo_, playback_time_s)};
}

std::int64_t PlaybackSchedule::LowestTurnFrom(double playback_time_s) const {
  if (spans_.empty()) {
    return -1;
  }
  // The first span that ends after the time.
  const auto it = std::upper_bound(
      spans_.begin(), spans_.end(), playback_time_s,
      [](double time, const TrackingSpan& span) { return time < span.end_s; });
  return later_lowest_turn_[static_cast<std::size_t>(it - spans_.begin())];
}

double PlaybackSchedule::LowestOffset() const {
  double lowest = 0.0;
  for (const TrackingSpan& span : spans_) {
    lowest = std::min(lowest, span.lowest_m);
  }
  return lowest;
}

double PlaybackSchedule::HighestOffset() const {
  double highest = 0.0;
  for (const TrackingSpan& span : spans_) {
    highest = std::max(highest, span.highest_m);
  }
  return highest;
}

double PlaybackSchedule::LargestFocusOffset() const {
  double largest = 0.0;
  for (const TrackingSpan& span : spans_) {
    if (span.kind == TrackingSpanKind::kFocus) {
      largest = std::max(largest, std::abs(span.focus_from_m));
    }
  }
  return largest;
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
  return segments_[SegmentIndexAt(playback_time_s)].DiscTimeAt(playback_time_s);
}

double PlaybackSchedule::EarliestDiscTime() const {
  double earliest = std::numeric_limits<double>::infinity();
  for (const PlaybackSegment& segment : segments_) {
    earliest = std::min(earliest, segment.DiscTimeAt(segment.start_s));
  }
  return earliest;
}

double PlaybackSchedule::LatestDiscTime() const {
  double latest = -std::numeric_limits<double>::infinity();
  for (const PlaybackSegment& segment : segments_) {
    latest = std::max(latest, segment.DiscTimeAt(segment.end_s));
  }
  return latest;
}

std::vector<ReadArcInterval> PlaybackSchedule::ReadIntervals(
    const CuttingTrajectory& cutting, double margin_m) const {
  std::vector<ReadArcInterval> spans;
  spans.reserve(segments_.size());
  for (std::size_t k = 0; k < segments_.size(); ++k) {
    spans.push_back(WidenedSpan(segments_[k], cutting, margin_m, TurnRange(k)));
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
  for (std::size_t k = 0; k < segments_.size(); ++k) {
    spans.push_back(WidenedSpan(segments_[k], cutting, margin_m, TurnRange(k)));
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
        cutting.ArcLengthAt(segments_[k].DiscTimeAt(segments_[k].end_s));
    const double low = std::min(
        later_low[k + 1], cutting.NeighbourArcLength(
                              here_m, static_cast<int>(TurnRange(k).first)) -
                              margin_m);
    peak_s = std::max(
        peak_s, RecordingTimeWithin(intervals, cutting, low, earlier_high));
  }
  return peak_s;
}

}  // namespace ld_creator
