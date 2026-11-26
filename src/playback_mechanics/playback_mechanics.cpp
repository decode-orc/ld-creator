/*
 * File:        playback_mechanics.cpp
 * Module:      playback_mechanics
 * Purpose:     S10: the spot's path over the pressed disc during playback
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/playback_mechanics/playback_mechanics.h"

#include <algorithm>
#include <cmath>

#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

constexpr double kMetresPerUm = 1e-6;
constexpr double kSecondsPerUs = 1e-6;
constexpr double kDegreesPerTurn = 360.0;

// Newton's method on x_s(τ) = x: stops when a step is below this fraction
// of τ's magnitude (a few ulp) or after kNewtonIterations. The spot speed
// varies by under 0.5 % (S10 note), so convergence is quadratic from the
// locked inverse and takes 3–4 steps.
constexpr double kNewtonRelativeStep = 4.0e-16;
constexpr int kNewtonIterations = 8;

// arcsin q = arctan(q / √(1 − q²)) for |q| < 1.
double PortableAsin(double q) {
  return PortableAtan(q / std::sqrt(1.0 - (q * q)));
}

}  // namespace

ImpairedSpotTrajectory::ImpairedSpotTrajectory(
    CuttingTrajectory cutting, const PlaybackMechanicsConfig& config)
    : cutting_(cutting),
      eccentricity_m_(config.eccentricity_um * kMetresPerUm),
      eccentricity_phase_turns_(config.eccentricity_phase_deg /
                                kDegreesPerTurn),
      half_time_base_error_s_(0.5 * config.time_base_error_us_pp *
                              kSecondsPerUs),
      time_base_error_hz_(config.time_base_error_hz),
      time_base_error_phase_turns_(config.time_base_error_phase_deg /
                                   kDegreesPerTurn) {}

double ImpairedSpotTrajectory::DiscTimeAt(double playback_time_s) const {
  if (half_time_base_error_s_ == 0.0) {
    return playback_time_s;
  }
  return playback_time_s + (half_time_base_error_s_ *
                            SinTurns((time_base_error_hz_ * playback_time_s) +
                                     time_base_error_phase_turns_));
}

double ImpairedSpotTrajectory::EccentricOffsetAt(double time_s) const {
  if (eccentricity_m_ == 0.0) {
    return 0.0;
  }
  const double radius = cutting_.RadiusAt(time_s);
  const double angle =
      SinTurns(cutting_.TurnsAt(time_s) + eccentricity_phase_turns_);
  return radius * PortableAsin(eccentricity_m_ / radius * angle);
}

double ImpairedSpotTrajectory::EccentricOffsetRateAt(double time_s) const {
  if (eccentricity_m_ == 0.0) {
    return 0.0;
  }
  const double radius = cutting_.RadiusAt(time_s);
  const double radial_speed = cutting_.RadialSpeedAt(time_s);
  // Revolutions per second: ω/2π = v/(2πr) for CAV and CLV alike.
  const double turn_rate = cutting_.SpeedAt(time_s) / (kTwoPi * radius);
  const SinCosValue angle =
      SinCosTurns(cutting_.TurnsAt(time_s) + eccentricity_phase_turns_);
  const double q = eccentricity_m_ / radius * angle.sin;
  const double q_rate =
      (-eccentricity_m_ * radial_speed / (radius * radius) * angle.sin) +
      (eccentricity_m_ / radius * angle.cos * kTwoPi * turn_rate);
  return (radial_speed * PortableAsin(q)) +
         (radius * q_rate / std::sqrt(1.0 - (q * q)));
}

double ImpairedSpotTrajectory::ArcLengthAt(double playback_time_s) const {
  const double disc_time = DiscTimeAt(playback_time_s);
  return cutting_.ArcLengthAt(disc_time) + EccentricOffsetAt(disc_time);
}

double ImpairedSpotTrajectory::SpeedAt(double playback_time_s) const {
  const double disc_time = DiscTimeAt(playback_time_s);
  double rate = 1.0;
  if (half_time_base_error_s_ != 0.0) {
    rate += half_time_base_error_s_ * kTwoPi * time_base_error_hz_ *
            CosTurns((time_base_error_hz_ * playback_time_s) +
                     time_base_error_phase_turns_);
  }
  return rate *
         (cutting_.SpeedAt(disc_time) + EccentricOffsetRateAt(disc_time));
}

double ImpairedSpotTrajectory::TimeAtArcLength(double arc_length_m) const {
  double tau = cutting_.TimeAtArcLength(arc_length_m);
  for (int iteration = 0; iteration < kNewtonIterations; ++iteration) {
    const double step = (ArcLengthAt(tau) - arc_length_m) / SpeedAt(tau);
    tau -= step;
    if (std::abs(step) <= kNewtonRelativeStep * std::max(1.0, std::abs(tau))) {
      break;
    }
  }
  return tau;
}

std::unique_ptr<ISpotTrajectory> MakeSpotTrajectory(
    const CuttingTrajectory& cutting, const PlaybackMechanicsConfig& config) {
  if (!config.HasTimingError()) {
    return std::make_unique<LockedSpotTrajectory>(cutting);
  }
  return std::make_unique<ImpairedSpotTrajectory>(cutting, config);
}

void PlaybackMechanics::Process(const PitEdgeBlock& input, ScanBlock* output) {
  output->edges = input.edges;
  complete_until_s_ = std::max(
      complete_until_s_,
      std::max(0.0, trajectory_->TimeAtArcLength(input.complete_until_m)));
  output->complete_until_s = complete_until_s_;
}

void PlaybackMechanics::Finish(ScanBlock* output) {
  output->edges.clear();
  output->complete_until_s = complete_until_s_;
}

void LockedPlaybackMechanics::Process(const PitEdgeBlock& input,
                                      ScanBlock* output) {
  output->edges = input.edges;
  // Every edge before arc length complete_until_m is in; the spot reaches
  // that arc length at this playback time.
  complete_until_s_ = std::max(
      complete_until_s_,
      std::max(0.0, trajectory_.TimeAtArcLength(input.complete_until_m)));
  output->complete_until_s = complete_until_s_;
}

void LockedPlaybackMechanics::Finish(ScanBlock* output) {
  output->edges.clear();
  output->complete_until_s = complete_until_s_;
}

}  // namespace ld_creator
