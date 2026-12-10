/*
 * File:        cutting_trajectory.h
 * Module:      disc_cutter
 * Purpose:     S8: recording time to arc length and radius on the spiral
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>

#include "ld_creator/project/project_config.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// The cutting spot's path along a perfect spiral (S8 note, "Model and
// equations"). Time t is recording time in seconds from the D1 origin; arc
// length x is in metres along the track from the cutting position at t = 0;
// radius r is in metres.
//
//   CAV (IEC 60857-1986 4.7.1, IEC 60856-1986 4.7): one revolution per
//     frame, ω = 2π·fr,
//     r(t) = r₀ + p·fr·t,   x(t) = 2π·fr·(r₀·t + p·fr·t²/2)
//   CLV (IEC 60857-1986 4.7.2, IEC 60856-1986 4.7): constant linear
//     velocity v,
//     r(t) = √(r₀² + p·v·t/π),   x(t) = v·t
//
// with p the track pitch (4.15) and fr the frame rate, 30000/1001 Hz on
// NTSC and 25 Hz on PAL (register S8.cav_rotation). Pure functions of t:
// immutable and safe to share between threads.
class CuttingTrajectory {
 public:
  // CAV turns once per frame of `timing` (NTSC 30000/1001 rev/s, PAL 25).
  CuttingTrajectory(const DiscCutterConfig& config,
                    const StandardTiming& timing);

  [[nodiscard]] double RadiusAt(double time_s) const;
  [[nodiscard]] double ArcLengthAt(double time_s) const;

  // Track speed dx/dt in m/s: 2π·fr·r(t) for CAV, v for CLV.
  [[nodiscard]] double SpeedAt(double time_s) const;

  // Revolutions since t = 0, (r(t) − r₀)/p: the radius gains one pitch per
  // revolution. CAV: fr·t; CLV: v·t / (π·(r(t) + r₀)), the form that does
  // not cancel.
  [[nodiscard]] double TurnsAt(double time_s) const;

  // dr/dt in m/s: p·fr for CAV, p·v/(2π·r(t)) for CLV.
  [[nodiscard]] double RadialSpeedAt(double time_s) const;

  [[nodiscard]] DiscFormat Format() const { return format_; }
  [[nodiscard]] double StartRadius() const { return start_radius_m_; }
  [[nodiscard]] double TrackPitch() const { return track_pitch_m_; }

  // The arc length at `turns` revolutions from t = 0 (negative: before
  // it), where the radius is r₀ + turns·p: CAV x(turns/fr); CLV
  // π·turns·(2r₀ + p·turns), from v·t with r² − r₀² = p·v·t/π. O(1).
  [[nodiscard]] double ArcLengthAtTurns(double turns) const;

  // The inverse of ArcLengthAt for x ≥ 0: the time at which the spot reaches
  // arc length `arc_length_m`. CAV solves the quadratic in the form that
  // does not cancel, t = 2x / (a + √(a² + 2·b·x)), a = 2π·fr·r₀,
  // b = 2π·fr²·p.
  [[nodiscard]] double TimeAtArcLength(double arc_length_m) const;

  // The arc length of the point at the same disc angle `turns` revolutions
  // further out (negative: further in), on the neighbouring track (S11
  // note, "Adjacent tracks"). CAV: x(t + turns/fr). CLV: the time at which
  // the radius is r(t) + turns·p, t′ = π·(r′ − r₀)·(r′ + r₀)/(p·v), the form
  // that does not cancel, then x = v·t′. Before the start of the spiral the
  // result is negative. O(1).
  [[nodiscard]] double NeighbourArcLength(double arc_length_m, int turns) const;

  // The recording time of the point at the same disc angle as time `time_s`,
  // `turns` revolutions further out (negative: further in): the time
  // NeighbourArcLength reaches. CAV: t + turns/fr, exact to the rounding of
  // turns/fr. CLV: π·(r′ − r₀)·(r′ + r₀)/(p·v) with r′ = r(t) + turns·p.
  // Before the start of the spiral the result is negative. O(1).
  [[nodiscard]] double NeighbourTime(double time_s, std::int64_t turns) const;

 private:
  DiscFormat format_;
  // Frames, and so CAV revolutions, per second.
  double frame_rate_hz_;
  double start_radius_m_;
  double track_pitch_m_;
  double linear_velocity_m_s_;
};

}  // namespace ld_creator
