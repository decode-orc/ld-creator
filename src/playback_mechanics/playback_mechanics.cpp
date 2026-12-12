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
#include <limits>
#include <utility>

#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

constexpr double kMetresPerUm = 1e-6;
constexpr double kSecondsPerUs = 1e-6;
constexpr double kDegreesPerTurn = 360.0;
constexpr double kMetresPerMm = 1e-3;
constexpr double kPerPpm = 1e-6;
// The rotation harmonics' amplitudes are given at 55 mm, the inner radius
// of the IEC 60857-1986 4.19.1 limit (S10 note, "Time-base spectrum").
constexpr double kHarmonicReferenceRadiusM = 55e-3;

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
    CuttingTrajectory cutting, const PlaybackMechanicsConfig& config,
    double disc_offset_s)
    : cutting_(cutting),
      eccentricity_m_(config.eccentricity_um * kMetresPerUm),
      eccentricity_phase_turns_(config.eccentricity_phase_deg /
                                kDegreesPerTurn),
      half_time_base_error_s_(0.5 * config.time_base.sinusoid.us_pp *
                              kSecondsPerUs),
      time_base_error_hz_(config.time_base.sinusoid.hz),
      time_base_error_phase_turns_(config.time_base.sinusoid.phase_deg /
                                   kDegreesPerTurn),
      wander_(WanderLines(config.time_base.wander)),
      speed_offset_(config.time_base.speed_offset_ppm * kPerPpm),
      speed_drift_per_s_(config.time_base.speed_drift_ppm_per_s * kPerPpm),
      disc_offset_s_(disc_offset_s) {
  for (const RotationHarmonicConfig& harmonic :
       config.time_base.rotation_harmonics) {
    if (harmonic.us_pp == 0.0 && harmonic.us_pp_per_mm == 0.0) {
      continue;
    }
    harmonics_.push_back({.order = static_cast<double>(harmonic.order),
                          .half_s = 0.5 * harmonic.us_pp * kSecondsPerUs,
                          .half_slope_s_per_m = 0.5 * harmonic.us_pp_per_mm *
                                                kSecondsPerUs / kMetresPerMm,
                          .phase_turns = harmonic.phase_deg / kDegreesPerTurn});
  }
}

double ImpairedSpotTrajectory::DiscTimeAt(double playback_time_s) const {
  double offset = 0.0;
  if (half_time_base_error_s_ != 0.0) {
    offset += half_time_base_error_s_ *
              SinTurns((time_base_error_hz_ * playback_time_s) +
                       time_base_error_phase_turns_);
  }
  // The disc's angle and radius: at τ + Δ.
  const double disc_time_s = playback_time_s + disc_offset_s_;
  if (!harmonics_.empty()) {
    const double radius = cutting_.RadiusAt(disc_time_s);
    const double turns = cutting_.TurnsAt(disc_time_s);
    for (const Harmonic& harmonic : harmonics_) {
      const double half =
          harmonic.half_s +
          (harmonic.half_slope_s_per_m * (radius - kHarmonicReferenceRadiusM));
      offset +=
          half * SinTurns((harmonic.order * turns) + harmonic.phase_turns);
    }
  }
  for (const WanderLine& line : wander_) {
    offset += line.amplitude_s *
              SinTurns((line.hz * playback_time_s) + line.phase_turns);
  }
  if (speed_offset_ != 0.0 || speed_drift_per_s_ != 0.0) {
    offset += playback_time_s *
              (speed_offset_ + (0.5 * speed_drift_per_s_ * playback_time_s));
  }
  return disc_time_s + offset;
}

double ImpairedSpotTrajectory::DiscTimeRateAt(double playback_time_s) const {
  double rate = 1.0;
  if (half_time_base_error_s_ != 0.0) {
    rate += half_time_base_error_s_ * kTwoPi * time_base_error_hz_ *
            CosTurns((time_base_error_hz_ * playback_time_s) +
                     time_base_error_phase_turns_);
  }
  if (!harmonics_.empty()) {
    // The disc's angle and radius: at τ + Δ.
    const double disc_time_s = playback_time_s + disc_offset_s_;
    const double radius = cutting_.RadiusAt(disc_time_s);
    const double radial_speed = cutting_.RadialSpeedAt(disc_time_s);
    const double turns = cutting_.TurnsAt(disc_time_s);
    // Revolutions per second: v/(2πr) for CAV and CLV alike.
    const double turn_rate = cutting_.SpeedAt(disc_time_s) / (kTwoPi * radius);
    for (const Harmonic& harmonic : harmonics_) {
      const double half =
          harmonic.half_s +
          (harmonic.half_slope_s_per_m * (radius - kHarmonicReferenceRadiusM));
      const SinCosValue angle =
          SinCosTurns((harmonic.order * turns) + harmonic.phase_turns);
      rate += (harmonic.half_slope_s_per_m * radial_speed * angle.sin) +
              (half * kTwoPi * harmonic.order * turn_rate * angle.cos);
    }
  }
  for (const WanderLine& line : wander_) {
    rate += line.amplitude_s * kTwoPi * line.hz *
            CosTurns((line.hz * playback_time_s) + line.phase_turns);
  }
  if (speed_offset_ != 0.0 || speed_drift_per_s_ != 0.0) {
    rate += speed_offset_ + (speed_drift_per_s_ * playback_time_s);
  }
  return rate;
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
  return DiscTimeRateAt(playback_time_s) *
         (cutting_.SpeedAt(disc_time) + EccentricOffsetRateAt(disc_time));
}

double ImpairedSpotTrajectory::TimeAtArcLength(double arc_length_m) const {
  double tau = cutting_.TimeAtArcLength(arc_length_m) - disc_offset_s_;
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
    const CuttingTrajectory& cutting, const PlaybackMechanicsConfig& config,
    double disc_offset_s) {
  if (!config.HasTimingError()) {
    return std::make_unique<LockedSpotTrajectory>(cutting, disc_offset_s);
  }
  return std::make_unique<ImpairedSpotTrajectory>(cutting, config,
                                                  disc_offset_s);
}

double WarpedSpotTrajectory::ArcLengthAt(double playback_time_s) const {
  return inner_->ArcLengthAt(InnerTime(playback_time_s));
}

double WarpedSpotTrajectory::SpeedAt(double playback_time_s) const {
  return inner_->SpeedAt(InnerTime(playback_time_s)) *
         segment_.WarpRate(playback_time_s - segment_.start_s);
}

double WarpedSpotTrajectory::TimeAtArcLength(double arc_length_m) const {
  // The inner time τ_e = τ_s + W(d) has disc time τ_e + Δ, which
  // PlaybackTimeAt inverts.
  return segment_.PlaybackTimeAt(inner_->TimeAtArcLength(arc_length_m) +
                                 segment_.disc_offset_s);
}

ScheduledSpotTrajectory::ScheduledSpotTrajectory(
    const CuttingTrajectory& cutting, const PlaybackMechanicsConfig& config,
    const PlaybackSchedule& schedule) {
  for (const PlaybackSegment& segment : schedule.Segments()) {
    starts_.push_back(segment.start_s);
    std::unique_ptr<ISpotTrajectory> trajectory =
        MakeSpotTrajectory(cutting, config, segment.disc_offset_s);
    if (segment.IsWarped()) {
      trajectory = std::make_unique<WarpedSpotTrajectory>(std::move(trajectory),
                                                          segment);
    }
    segments_.push_back(std::move(trajectory));
    start_arcs_.push_back(segments_.back()->ArcLengthAt(segment.start_s));
    end_arcs_.push_back(segments_.back()->ArcLengthAt(segment.end_s));
  }
  later_low_.assign(segments_.size(), std::numeric_limits<double>::infinity());
  for (std::size_t k = segments_.size(); k-- > 1;) {
    later_low_[k - 1] = std::min(later_low_[k], start_arcs_[k]);
  }
}

std::size_t ScheduledSpotTrajectory::IndexAt(double playback_time_s) const {
  const auto it =
      std::upper_bound(starts_.begin(), starts_.end(), playback_time_s);
  return it == starts_.begin()
             ? 0
             : static_cast<std::size_t>(it - starts_.begin()) - 1;
}

double ScheduledSpotTrajectory::ArcLengthAt(double playback_time_s) const {
  return segments_[IndexAt(playback_time_s)]->ArcLengthAt(playback_time_s);
}

double ScheduledSpotTrajectory::SpeedAt(double playback_time_s) const {
  return segments_[IndexAt(playback_time_s)]->SpeedAt(playback_time_s);
}

double ScheduledSpotTrajectory::TimeAtArcLength(double arc_length_m) const {
  for (std::size_t k = 0; k < segments_.size(); ++k) {
    if (start_arcs_[k] >= arc_length_m) {
      // A segment that starts at or beyond x: the spot reaches x as it
      // starts, and every earlier instant reads below x.
      return k == 0 ? starts_[0]
                    : std::nextafter(starts_[k],
                                     -std::numeric_limits<double>::infinity());
    }
    if (end_arcs_[k] >= arc_length_m) {
      return segments_[k]->TimeAtArcLength(arc_length_m);
    }
  }
  // The spot never reaches x: every instant reads below it.
  return std::numeric_limits<double>::infinity();
}

double ScheduledSpotTrajectory::LowestArcFrom(double playback_time_s) const {
  const std::size_t k = IndexAt(playback_time_s);
  return std::min(segments_[k]->ArcLengthAt(playback_time_s), later_low_[k]);
}

PlaybackMechanics::PlaybackMechanics(
    const CuttingTrajectory& cutting, const PlaybackMechanicsConfig& config,
    const PlaybackSchedule& schedule,
    std::vector<ReadArcInterval> read_intervals)
    : trajectory_(
          std::make_unique<ScheduledSpotTrajectory>(cutting, config, schedule)),
      read_intervals_(std::move(read_intervals)) {}

void PlaybackMechanics::Process(const PitEdgeBlock& input, ScanBlock* output) {
  if (read_intervals_.empty()) {
    output->edges = input.edges;
  } else {
    // Edges arrive in arc order, so the intervals are passed in order.
    output->edges.clear();
    for (const PitEdge& edge : input.edges) {
      while (next_interval_ < read_intervals_.size() &&
             read_intervals_[next_interval_].end_m < edge.arc_length_m) {
        ++next_interval_;
      }
      if (next_interval_ < read_intervals_.size() &&
          read_intervals_[next_interval_].start_m <= edge.arc_length_m) {
        output->edges.push_back(edge);
      }
    }
  }
  complete_until_s_ = std::max(
      complete_until_s_,
      std::max(0.0, trajectory_->TimeAtArcLength(input.complete_until_m)));
  complete_until_m_ = std::max(complete_until_m_, input.complete_until_m);
  output->complete_until_s = complete_until_s_;
  output->complete_until_m = complete_until_m_;
}

void PlaybackMechanics::Finish(ScanBlock* output) {
  output->edges.clear();
  output->complete_until_s = complete_until_s_;
  output->complete_until_m = complete_until_m_;
}

void LockedPlaybackMechanics::Process(const PitEdgeBlock& input,
                                      ScanBlock* output) {
  output->edges = input.edges;
  // Every edge before arc length complete_until_m is in; the spot reaches
  // that arc length at this playback time.
  complete_until_s_ = std::max(
      complete_until_s_,
      std::max(0.0, trajectory_.TimeAtArcLength(input.complete_until_m)));
  complete_until_m_ = std::max(complete_until_m_, input.complete_until_m);
  output->complete_until_s = complete_until_s_;
  output->complete_until_m = complete_until_m_;
}

void LockedPlaybackMechanics::Finish(ScanBlock* output) {
  output->edges.clear();
  output->complete_until_s = complete_until_s_;
  output->complete_until_m = complete_until_m_;
}

}  // namespace ld_creator
