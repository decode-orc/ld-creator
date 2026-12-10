/*
 * File:        cutting_trajectory.cpp
 * Module:      disc_cutter
 * Purpose:     S8: recording time to arc length and radius on the spiral
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/disc_cutter/cutting_trajectory.h"

#include <cmath>
#include <numbers>

namespace ld_creator {

namespace {

constexpr double kMetresPerMm = 1e-3;
constexpr double kMetresPerUm = 1e-6;

}  // namespace

CuttingTrajectory::CuttingTrajectory(const DiscCutterConfig& config,
                                     const StandardTiming& timing)
    : format_(config.format),
      frame_rate_hz_(timing.frame_rate_hz_value),
      start_radius_m_(config.start_radius_mm * kMetresPerMm),
      track_pitch_m_(config.track_pitch_um * kMetresPerUm),
      linear_velocity_m_s_(config.linear_velocity_m_s.value_or(0.0)) {}

double CuttingTrajectory::RadiusAt(double time_s) const {
  if (format_ == DiscFormat::kCav) {
    // IEC 60857-1986 4.7.1 and IEC 60856-1986 4.7.1: one revolution, one
    // pitch, per frame.
    return start_radius_m_ + (track_pitch_m_ * frame_rate_hz_ * time_s);
  }
  // Area swept per unit time is p·v: 2π·r·dr = p·v·dt.
  return std::sqrt(
      (start_radius_m_ * start_radius_m_) +
      (track_pitch_m_ * linear_velocity_m_s_ * time_s / std::numbers::pi));
}

double CuttingTrajectory::ArcLengthAt(double time_s) const {
  if (format_ == DiscFormat::kCav) {
    // x = ∫ ω·r dt with ω = 2π·fr.
    return 2.0 * std::numbers::pi * frame_rate_hz_ *
           ((start_radius_m_ * time_s) +
            (0.5 * track_pitch_m_ * frame_rate_hz_ * time_s * time_s));
  }
  return linear_velocity_m_s_ * time_s;
}

double CuttingTrajectory::SpeedAt(double time_s) const {
  if (format_ == DiscFormat::kCav) {
    return 2.0 * std::numbers::pi * frame_rate_hz_ * RadiusAt(time_s);
  }
  return linear_velocity_m_s_;
}

double CuttingTrajectory::TurnsAt(double time_s) const {
  if (format_ == DiscFormat::kCav) {
    return frame_rate_hz_ * time_s;
  }
  // Turns = (r − r₀)/p, and r² − r₀² = p·v·t/π (RadiusAt), so
  // (r − r₀)/p = v·t/(π·(r + r₀)), free of the cancellation in r − r₀.
  return linear_velocity_m_s_ * time_s /
         (std::numbers::pi * (RadiusAt(time_s) + start_radius_m_));
}

double CuttingTrajectory::RadialSpeedAt(double time_s) const {
  if (format_ == DiscFormat::kCav) {
    return track_pitch_m_ * frame_rate_hz_;
  }
  // dr/dt from 2π·r·dr = p·v·dt.
  return track_pitch_m_ * linear_velocity_m_s_ /
         (2.0 * std::numbers::pi * RadiusAt(time_s));
}

double CuttingTrajectory::TimeAtArcLength(double arc_length_m) const {
  if (format_ == DiscFormat::kCav) {
    // x = a·t + b·t²/2 (ArcLengthAt).
    const double a = 2.0 * std::numbers::pi * frame_rate_hz_ * start_radius_m_;
    const double b = 2.0 * std::numbers::pi * frame_rate_hz_ * frame_rate_hz_ *
                     track_pitch_m_;
    // The positive root of b·t²/2 + a·t − x = 0, in the form
    // t = 2x/(a + √(a² + 2bx)) that has no cancellation.
    return 2.0 * arc_length_m /
           (a + std::sqrt((a * a) + (2.0 * b * arc_length_m)));
  }
  return arc_length_m / linear_velocity_m_s_;
}

double CuttingTrajectory::ArcLengthAtTurns(double turns) const {
  if (format_ == DiscFormat::kCav) {
    return ArcLengthAt(turns / frame_rate_hz_);
  }
  return std::numbers::pi * turns *
         ((2.0 * start_radius_m_) + (track_pitch_m_ * turns));
}

double CuttingTrajectory::NeighbourArcLength(double arc_length_m,
                                             int turns) const {
  const double time_s = TimeAtArcLength(arc_length_m);
  if (format_ == DiscFormat::kCav) {
    return ArcLengthAt(time_s + (static_cast<double>(turns) / frame_rate_hz_));
  }
  const double radius =
      RadiusAt(time_s) + (static_cast<double>(turns) * track_pitch_m_);
  const double neighbour_time_s =
      std::numbers::pi * (radius - start_radius_m_) *
      (radius + start_radius_m_) / (track_pitch_m_ * linear_velocity_m_s_);
  return linear_velocity_m_s_ * neighbour_time_s;
}

double CuttingTrajectory::NeighbourTime(double time_s,
                                        std::int64_t turns) const {
  if (format_ == DiscFormat::kCav) {
    return time_s + (static_cast<double>(turns) / frame_rate_hz_);
  }
  const double radius =
      RadiusAt(time_s) + (static_cast<double>(turns) * track_pitch_m_);
  return std::numbers::pi * (radius - start_radius_m_) *
         (radius + start_radius_m_) / (track_pitch_m_ * linear_velocity_m_s_);
}

}  // namespace ld_creator
