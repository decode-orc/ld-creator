/*
 * File:        playback_mechanics.h
 * Module:      playback_mechanics
 * Purpose:     S10: the spot's path over the pressed disc during playback
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <memory>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"
#include "ld_creator/playback_mechanics/time_base_spectrum.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// The ideal player's spot trajectory: locked to the disc and tracking
// perfectly, so x_s(τ) = x(τ), the S8 cutting trajectory evaluated at the
// playback time, and ρ = 0 (S10 note; register S10.lock).
//
// `disc_offset_s` is a forward read of a PlaybackSchedule: the spot reads
// recording time τ + offset (0 without track jumps).
class LockedSpotTrajectory final : public ISpotTrajectory {
 public:
  explicit LockedSpotTrajectory(CuttingTrajectory cutting,
                                double disc_offset_s = 0.0)
      : cutting_(cutting), disc_offset_s_(disc_offset_s) {}

  [[nodiscard]] double ArcLengthAt(double playback_time_s) const override {
    return cutting_.ArcLengthAt(playback_time_s + disc_offset_s_);
  }
  [[nodiscard]] double SpeedAt(double playback_time_s) const override {
    return cutting_.SpeedAt(playback_time_s + disc_offset_s_);
  }
  [[nodiscard]] double TimeAtArcLength(double arc_length_m) const override {
    return cutting_.TimeAtArcLength(arc_length_m) - disc_offset_s_;
  }

 private:
  CuttingTrajectory cutting_;
  double disc_offset_s_;
};

// The spot trajectory of a disc with eccentricity and a time-base error,
// on a spindle turning at the nominal angular velocity with no tangential
// correction (S10 note, "Eccentricity", "Time-base error" and "Time-base
// spectrum"; registers S10.eccentricity, S10.time_base_error,
// S10.rotation_harmonics, S10.wander, S10.speed_offset):
//
//   t′(τ) = τ + (A/2)·sin(2π·(f_w·τ + φ_w))
//             + Σ_k (A_k(r(τ))/2)·sin(2π·(k·n(τ) + φ_k))
//             + Σ_i a_i·sin(2π·(f_i·τ + θ_i))
//             + ε·τ + (d/2)·τ²
//   A_k(r) = A_k + s_k·(r − 55 mm)
//   x_s(τ) = x(t′) + r(t′)·asin((e/r(t′))·sin(2π·(n(t′) + φ_e)))
//
// with x, r and n (revolutions, CuttingTrajectory::TurnsAt) the S8
// cutting trajectory, A the peak-to-peak sinusoid at f_w, A_k the
// peak-to-peak of rotation harmonic k at 55 mm and s_k its slope, a_i the
// wander's lines (WanderLines), ε the speed offset, d the drift, e the
// eccentricity and φ the phases in turns. The second term of x_s is the
// exact arc offset of the track point under a fixed spot when the track's
// centre is e from the spindle axis (law of sines in the triangle
// spindle–track centre–spot). t′ is explicit in τ, so the inverse is
// solved by Newton's method.
//
// `disc_offset_s` Δ is a forward read of a PlaybackSchedule (S10 note,
// "Playback events"): t′ gains Δ, and the rotation harmonics' radius and
// angle are taken at τ + Δ, the disc's, while the sinusoid, the wander and
// the speed error stay functions of τ, the player's.
//
// Every transcendental function is from dsp/portable_math.h. Immutable;
// safe to share between threads. O(H + W) per call, with H harmonics and
// W wander lines (Newton: ≤ 8 iterations).
class ImpairedSpotTrajectory final : public ISpotTrajectory {
 public:
  ImpairedSpotTrajectory(CuttingTrajectory cutting,
                         const PlaybackMechanicsConfig& config,
                         double disc_offset_s = 0.0);

  [[nodiscard]] double ArcLengthAt(double playback_time_s) const override;
  [[nodiscard]] double SpeedAt(double playback_time_s) const override;
  [[nodiscard]] double TimeAtArcLength(double arc_length_m) const override;

  // t′(τ): the recording time of the track point the spot reads at τ,
  // before the eccentric offset.
  [[nodiscard]] double DiscTimeAt(double playback_time_s) const;
  // dt′/dτ.
  [[nodiscard]] double DiscTimeRateAt(double playback_time_s) const;
  // The eccentric arc offset at recording time t, in metres.
  [[nodiscard]] double EccentricOffsetAt(double time_s) const;

 private:
  // A rotation harmonic in seconds and turns: half its peak-to-peak at
  // 55 mm, the half slope per metre, its order and phase.
  struct Harmonic {
    double order;
    double half_s;
    double half_slope_s_per_m;
    double phase_turns;
  };

  [[nodiscard]] double EccentricOffsetRateAt(double time_s) const;

  CuttingTrajectory cutting_;
  double eccentricity_m_;
  double eccentricity_phase_turns_;
  double half_time_base_error_s_;
  double time_base_error_hz_;
  double time_base_error_phase_turns_;
  std::vector<Harmonic> harmonics_;
  std::vector<WanderLine> wander_;
  double speed_offset_;
  double speed_drift_per_s_;
  double disc_offset_s_;
};

// A spot trajectory for the project's playback_mechanics block: the
// locked trajectory when it has no timing error, otherwise
// ImpairedSpotTrajectory, reading recording time τ + `disc_offset_s`.
std::unique_ptr<ISpotTrajectory> MakeSpotTrajectory(
    const CuttingTrajectory& cutting, const PlaybackMechanicsConfig& config,
    double disc_offset_s = 0.0);

// A start-up segment's spot trajectory (S10 note, "Start-up"): `inner`,
// the trajectory at nominal speed with the segment's offset, read at the
// warped time τ_s + W(τ − τ_s) of `segment` (PlaybackSegment::Warp), so
// the spot's speed is W′ times inner's. The time-base error's spindle
// terms then run on the warped time too, which the S10 note declares.
//
// Immutable; safe to share between threads. Owns `inner`.
class WarpedSpotTrajectory final : public ISpotTrajectory {
 public:
  WarpedSpotTrajectory(std::unique_ptr<ISpotTrajectory> inner,
                       const PlaybackSegment& segment)
      : inner_(std::move(inner)), segment_(segment) {}

  [[nodiscard]] double ArcLengthAt(double playback_time_s) const override;
  [[nodiscard]] double SpeedAt(double playback_time_s) const override;
  [[nodiscard]] double TimeAtArcLength(double arc_length_m) const override;

 private:
  [[nodiscard]] double InnerTime(double playback_time_s) const {
    return segment_.start_s + segment_.Warp(playback_time_s - segment_.start_s);
  }

  std::unique_ptr<ISpotTrajectory> inner_;
  PlaybackSegment segment_;
};

// The spot trajectory of a playback with track jumps (S10 note, "Playback
// events"): segment k of `schedule` is MakeSpotTrajectory with its offset
// (in a WarpedSpotTrajectory for a start-up segment), so x_s is strictly
// increasing within a segment and steps at each jump.
//
// TimeAtArcLength(x) is the first playback time at which the spot reads x
// or beyond: inside the first segment whose span reaches x, its inverse;
// at a segment that starts beyond x (a jump over it), the instant before
// that segment starts. LowestArcFrom(τ) is the lowest of x_s(τ) and every
// later segment's start.
//
// Immutable; safe to share between threads. O(log S) per call with S
// segments, O(S) for TimeAtArcLength.
class ScheduledSpotTrajectory final : public ISpotTrajectory {
 public:
  ScheduledSpotTrajectory(const CuttingTrajectory& cutting,
                          const PlaybackMechanicsConfig& config,
                          const PlaybackSchedule& schedule);

  [[nodiscard]] double ArcLengthAt(double playback_time_s) const override;
  [[nodiscard]] double SpeedAt(double playback_time_s) const override;
  [[nodiscard]] double TimeAtArcLength(double arc_length_m) const override;
  [[nodiscard]] double LowestArcFrom(double playback_time_s) const override;

 private:
  [[nodiscard]] std::size_t IndexAt(double playback_time_s) const;

  std::vector<double> starts_;
  std::vector<std::unique_ptr<ISpotTrajectory>> segments_;
  // x_s at each segment's start and end.
  std::vector<double> start_arcs_;
  std::vector<double> end_arcs_;
  // The lowest start arc of segments k + 1 onward (∞ past the last).
  std::vector<double> later_low_;
};

// S10 playback_mechanics: D6 → D7 for any spot trajectory. The edges pass
// unchanged; the D6 arc-length watermark becomes the playback time at
// which the spot reaches it.
//
// O(1) per edge. Block-size independent. Thread safety: one thread at a
// time; Trajectory() may be shared.
//
// With a PlaybackSchedule of track jumps, the trajectory is a
// ScheduledSpotTrajectory, and only the edges inside the schedule's read
// intervals pass: the spot never reaches the others (S10 note, "Playback
// events"). The arc-length watermark passes on as `complete_until_m`.
class PlaybackMechanics final : public IPlaybackMechanics {
 public:
  PlaybackMechanics(const CuttingTrajectory& cutting,
                    const PlaybackMechanicsConfig& config)
      : trajectory_(MakeSpotTrajectory(cutting, config)) {}

  // `schedule`, passing the edges inside `read_intervals` (its
  // ReadIntervals).
  PlaybackMechanics(const CuttingTrajectory& cutting,
                    const PlaybackMechanicsConfig& config,
                    const PlaybackSchedule& schedule,
                    std::vector<ReadArcInterval> read_intervals);

  void Process(const PitEdgeBlock& input, ScanBlock* output) override;
  void Finish(ScanBlock* output) override;

  [[nodiscard]] const ISpotTrajectory& Trajectory() const {
    return *trajectory_;
  }

 private:
  std::unique_ptr<ISpotTrajectory> trajectory_;
  // Empty: every edge passes.
  std::vector<ReadArcInterval> read_intervals_;
  std::size_t next_interval_ = 0;
  double complete_until_s_ = 0.0;
  double complete_until_m_ = 0.0;
};

// S10 playback_mechanics at its ideal setting: D6 → D7. The edges pass
// unchanged; the D6 arc-length watermark becomes the playback time at which
// the spot reaches it. PlaybackMechanics does the same for any trajectory.
//
// O(1) per edge. Block-size independent. Thread safety: one thread at a
// time; Trajectory() may be shared.
class LockedPlaybackMechanics final : public IPlaybackMechanics {
 public:
  explicit LockedPlaybackMechanics(const CuttingTrajectory& cutting)
      : trajectory_(cutting) {}

  void Process(const PitEdgeBlock& input, ScanBlock* output) override;
  void Finish(ScanBlock* output) override;

  // The spot trajectory x_s(τ), which S11 and S12 read (S10 note,
  // "Input/output contract").
  [[nodiscard]] const ISpotTrajectory& Trajectory() const {
    return trajectory_;
  }

 private:
  LockedSpotTrajectory trajectory_;
  double complete_until_s_ = 0.0;
  double complete_until_m_ = 0.0;
};

}  // namespace ld_creator
