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
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/project/project_config.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// One forward read of the playback (S10 note, "Playback events"): from
// playback time `start_s` to `end_s`, the spot follows the track at
// recording time t′(τ) = τ + `disc_offset_s` (before the time-base error and
// the eccentricity, which S10 adds as for a run without events).
//
// A start-up segment (S10 note, "Start-up") reads at a reduced spindle
// speed: with s₀ = `speed_start`, T_h = `hold_s` and T_r = `ramp_s`,
//
//   t′(τ) = τ_s + Δ + W(τ − τ_s),
//   W(d) = s₀·d                                   for d ≤ T_h,
//        = s₀·d + (1 − s₀)·T_r·R((d − T_h)/T_r)   for T_h < d ≤ T_h + T_r,
//        = d − (1 − s₀)·(T_h + L·T_r)             beyond,
//
// with R(x) = ∫₀ˣ f, L = 1 − R(1), and f the run-up's measured shape
// (RunUpShape; register S10.start_up): the speed s₀ holds for T_h, then
// rises as s₀ + (1 − s₀)·f(x) to nominal. A segment at nominal speed has
// s₀ = 1, and W(d) = d.
struct PlaybackSegment {
  double start_s = 0.0;
  double end_s = 0.0;
  double disc_offset_s = 0.0;
  // The jump that starts it (none for the first): its tracks, summed over
  // jumps at the same instant, and whether the last of them was commanded.
  std::int64_t tracks = 0;
  bool commanded = false;
  // Started by the tracking loop closing on the nearest track, after an
  // open loop or the start-up (S10 note, "Loss of tracking").
  bool loop_closed = false;
  // The spindle's speed profile (start-up only).
  double speed_start = 1.0;
  double hold_s = 0.0;
  double ramp_s = 0.0;

  // t′(τ), dt′/dτ, and the inverse of t′ (Newton's method on the warped
  // part). O(1).
  [[nodiscard]] double DiscTimeAt(double playback_time_s) const;
  [[nodiscard]] double DiscRateAt(double playback_time_s) const;
  [[nodiscard]] double PlaybackTimeAt(double disc_time_s) const;
  // Whether the speed differs from nominal anywhere in the segment.
  [[nodiscard]] bool IsWarped() const { return speed_start != 1.0; }
  // W(d) for a time d from the segment's start, and dW/dd.
  [[nodiscard]] double Warp(double from_start_s) const;
  [[nodiscard]] double WarpRate(double from_start_s) const;
};

// The run-up's shape (S10 note, "Start-up"; register S10.start_up),
// measured on the captures' starts (signal-loss plan Task 2.1): constant
// acceleration over the first k = kRunUpLinearFraction of T_r, then constant
// deceleration into nominal speed with zero slope at its end:
//   f(x) = c·x                         for x ≤ k,
//        = 1 − c·(1 − x)²/(2·(1 − k))  beyond,   c = 2/(1 + k),
// continuous in value and slope. k = 0 is 2x − x²; k → 1 is linear.
inline constexpr double kRunUpLinearFraction = 0.85;

// f(x) and R(x) = ∫₀ˣ f for x in [0, 1] (clamped outside). Pure functions.
double RunUpShape(double x);
double RunUpShapeIntegral(double x);

// S(s) of a crossing (S10 note, "Loss of tracking"; register S10.crossing),
// measured on the captures' multi-track jumps (signal-loss plan Task 2.1):
// the cross-track speed rises over the first a = kCrossingAccelerationFraction
// of the crossing, holds, and falls to rest over the last
// b = kCrossingBrakingFraction, a trapezoid of peak v = 1/(1 − a/2 − b/2):
//   S(s) = v·s²/(2a)              for s ≤ a,
//        = v·(s − a/2)            for a < s ≤ 1 − b,
//        = 1 − v·(1 − s)²/(2b)    beyond.
inline constexpr double kCrossingAccelerationFraction = 0.01;
inline constexpr double kCrossingBrakingFraction = 0.15;

// S(s) for s in [0, 1] (clamped outside). Pure function.
double CrossingShape(double s);

// What moves the spot off the track or out of focus (S10 note, "Loss of
// tracking", "Start-up"). Each is a span of playback time.
enum class TrackingSpanKind {
  // The focus servo pulling in from a focus error (start-up); the
  // cross-track offset is held at 0.
  kFocus,
  // The tracking loop open: the spot keeps its radius.
  kOpenLoop,
  // A jump's crossing from one track to another.
  kCrossing,
  // The tracking servo settling from a residual offset.
  kSettling,
};

// One span of TrackingSpanKind. The cross-track offset q is the spot's,
// relative to the centre of segment `segment`'s track, positive outward,
// on top of the static tracking offset:
//
//   crossing  q(τ) = q_a + (q_b − q_a)·S((τ − τ_a)/T),
//             S(s) = 2s² for s ≤ ½, 1 − 2(1 − s)² above;
//   settling  q(τ) = r·e^{−ζω_n t}·(cos ω_d t + ζ/√(1 − ζ²)·sin ω_d t),
//             t = τ − τ_a, ω_d = ω_n·√(1 − ζ²);
//   open loop q(τ) = q_a + R(t′_a) − R(t′(τ)),
//             R(t) = e·cos α + √(r(t)² − e²·sin² α), α = 2π·(n(t) + φ_e),
//             the radius of the track under the fixed spot;
//   focus     q = 0, Δz(τ) = z₀ − sgn(z₀)·ż·(τ − τ_a).
struct TrackingSpan {
  TrackingSpanKind kind = TrackingSpanKind::kSettling;
  double start_s = 0.0;
  double end_s = 0.0;
  std::size_t segment = 0;
  // q_a (crossing, open loop), r (settling).
  double from_m = 0.0;
  // q_b (crossing).
  double to_m = 0.0;
  // R(t′_a) (open loop).
  double radius_from_m = 0.0;
  // z₀ and ż (focus).
  double focus_from_m = 0.0;
  double focus_rate_m_per_s = 0.0;
  // The lowest and highest q the span reaches.
  double lowest_m = 0.0;
  double highest_m = 0.0;
};

// The spot's place across the track and in focus at one playback time.
struct TrackingState {
  // false: on the track and in focus, at the static offsets.
  bool disturbed = false;
  // A focus span: `focus_m` holds; otherwise `offset_m`.
  bool focus_path = false;
  // q (m), relative to the segment's track, on top of the static offset.
  double offset_m = 0.0;
  // Δz relative to the static focus error (m).
  double focus_m = 0.0;
};

// The track's radial runout under a fixed spot: the eccentricity e and its
// phase φ_e in turns (S10 note, "Eccentricity").
struct TrackRunout {
  double eccentricity_m = 0.0;
  double phase_turns = 0.0;
};

// The runout of a playback_mechanics block.
TrackRunout TrackRunoutFor(const PlaybackMechanicsConfig& config);

// q of a span at playback time `playback_time_s`, with t′ from `segment`.
// Pure function.
double TrackingSpanOffset(const TrackingSpan& span,
                          const PlaybackSegment& segment,
                          const CuttingTrajectory& cutting,
                          const TrackRunout& runout,
                          const TrackingServoConfig& servo,
                          double playback_time_s);

// R(t): the radius of the track at recording time t under a spot fixed to
// the player, with the eccentricity. Pure function.
double RunoutRadius(const CuttingTrajectory& cutting, const TrackRunout& runout,
                    double disc_time_s);

// A settling's offset at time t after it starts from offset r at rest.
// Pure function.
double SettlingOffset(double residual_m, const TrackingServoConfig& servo,
                      double elapsed_s);

// How long a settling from r takes to bring its envelope
// |r|·e^{−ζω_n t}/√(1 − ζ²) within kSettledOffsetM (0 if it starts there).
double SettlingDuration(double residual_m, const TrackingServoConfig& servo);

// The offset at which the servo is taken to be settled (register
// S10.tracking_servo): 0.1 nm.
inline constexpr double kSettledOffsetM = 1e-10;

// One event of a playback's loss of tracking, as the validator checks it:
// the span of playback time from `start_s` to `end_s` in which it moves the
// spot, and what it is.
struct PlaybackEventSpan {
  double start_s = 0.0;
  double end_s = 0.0;
  std::string what;
};

// The jumps (each repeat), the open-loop spans and the start-up of
// `playback`, with the span each takes, by start. Jumps at the same
// instant are one entry. Pure function.
std::vector<PlaybackEventSpan> PlaybackEventSpans(
    const PlaybackConfig& playback, const StandardTiming& timing);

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

  // `runout` places the tracks under the spot with the tracking loop open
  // (TrackRunoutFor); it has no other effect.
  PlaybackSchedule(const PlaybackConfig& playback,
                   const CuttingTrajectory& cutting,
                   const StandardTiming& timing,
                   const TrackRunout& runout = {});

  [[nodiscard]] const std::vector<PlaybackSegment>& Segments() const {
    return segments_;
  }
  [[nodiscard]] double Duration() const { return duration_s_; }

  // The segment that holds playback time `playback_time_s`: the last that
  // starts at or before it (the first before the start). O(log S).
  [[nodiscard]] std::size_t SegmentIndexAt(double playback_time_s) const;

  // The recording time the locked spot reads at `playback_time_s`.
  [[nodiscard]] double DiscTimeAt(double playback_time_s) const;

  // The spans in which the spot is off the track or out of focus, in
  // order and disjoint. Empty without loss of tracking.
  [[nodiscard]] const std::vector<TrackingSpan>& TrackingSpans() const {
    return spans_;
  }
  [[nodiscard]] bool HasTrackingSpans() const { return !spans_.empty(); }
  // The state at `playback_time_s`. O(log N) in the spans.
  [[nodiscard]] TrackingState TrackingStateAt(double playback_time_s) const;
  // The lowest revolution, relative to the track of the segment then
  // played, that the readout reaches at or after `playback_time_s`: −1 on
  // track (the inner neighbour), lower while a span carries the spot
  // inward. O(log N).
  [[nodiscard]] std::int64_t LowestTurnFrom(double playback_time_s) const;
  // The lowest and highest cross-track offset q (relative to a segment's
  // track) any span reaches, and the largest |Δz| of a focus span: what the
  // readout's nodes must cover. 0 without spans.
  [[nodiscard]] double LowestOffset() const;
  [[nodiscard]] double HighestOffset() const;
  [[nodiscard]] double LargestFocusOffset() const;
  // The track pitch the offsets are measured in.
  [[nodiscard]] double TrackPitch() const { return pitch_m_; }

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
  // Builds the segments and spans of the loss of tracking.
  void Build(const PlaybackConfig& playback, const CuttingTrajectory& cutting,
             const StandardTiming& timing, const TrackRunout& runout);
  // The revolutions segment k's reads reach, relative to its track: [−1, 1]
  // on track, wider where a span carries the spot across.
  [[nodiscard]] std::pair<std::int64_t, std::int64_t> TurnRange(
      std::size_t segment) const;

  std::vector<PlaybackSegment> segments_;
  double duration_s_ = 0.0;
  std::vector<TrackingSpan> spans_;
  // The lowest turn of span k onward (suffix minimum of each span's).
  std::vector<std::int64_t> later_lowest_turn_;
  double pitch_m_ = 0.0;
  // What TrackingSpanOffset needs.
  std::optional<CuttingTrajectory> cutting_;
  TrackRunout runout_;
  TrackingServoConfig servo_;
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

// The most memory the retained edges may take: 4 × 10⁹ bytes, about 250
// frames, inside the 12 GB a run is capped at with its other buffers
// (register S11.retained_edges).
inline constexpr double kRetainedEdgeBytesLimit = 4.0e9;

}  // namespace ld_creator
