/*
 * File:        disc_cutter.cpp
 * Module:      disc_cutter
 * Purpose:     S8: places recorded edges on the spiral as cut pit edges
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/disc_cutter/disc_cutter.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>

#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

constexpr double kMetresPerUm = 1e-6;

// FWHM = 2√(2 ln 2)·s for a Gaussian.
constexpr double kFwhmPerSigma = 2.3548200450309493;
constexpr double kInverseSqrtTwoPi = 0.3989422804014327;

// The crossing solver stops at a bracket or step below this (S8 note:
// far below the 4 ps edge budget, 4e-11 m at 10 m/s) or after this many
// iterations; Newton converges in a few.
constexpr double kCrossingToleranceM = 1e-15;
constexpr int kCrossingIterations = 200;

// Bisection steps for Φ⁻¹(threshold): the bracket ±8 shrinks to 1e-15.
constexpr int kInverseSteps = 60;

}  // namespace

DiscCutter::DiscCutter(const DiscCutterConfig& config)
    : trajectory_(config),
      model_(config.exposure_model),
      sigma_m_(config.cutting_spot_fwhm_um * kMetresPerUm / kFwhmPerSigma),
      reach_m_(kExposureReachSigmas * sigma_m_),
      threshold_(config.exposure_threshold) {
  if (model_ != ExposureModel::kGaussianSpot) {
    return;
  }
  const double sigma = sigma_m_;
  const auto density = [sigma](double u) {
    const double z = u / sigma;
    return kInverseSqrtTwoPi * PortableExp(-0.5 * z * z) / sigma;
  };
  const double intervals = std::ceil(reach_m_ / kExposureTableSpacingM);
  cdf_ = std::make_unique<EdgeResponseTable>(density, reach_m_,
                                             reach_m_ / intervals);
  // The isolated rising edge crosses where Φ = threshold.
  double low = -reach_m_;
  double high = reach_m_;
  for (int step = 0; step < kInverseSteps; ++step) {
    const double mid = 0.5 * (low + high);
    if ((*cdf_)(mid) < threshold_) {
      low = mid;
    } else {
      high = mid;
    }
  }
  rising_offset_m_ = 0.5 * (low + high);
}

void DiscCutter::Process(const RecordedEdgeBlock& input, PitEdgeBlock* output) {
  output->edges.clear();
  const double known = trajectory_.ArcLengthAt(input.complete_until_s);
  if (model_ == ExposureModel::kPerfectStep) {
    output->edges.reserve(input.edges.size());
    for (const RecordedEdge& edge : input.edges) {
      output->edges.push_back(
          PitEdge{.arc_length_m = trajectory_.ArcLengthAt(edge.time_s),
                  .radius_m = trajectory_.RadiusAt(edge.time_s),
                  .polarity = edge.polarity});
    }
    complete_until_m_ = std::max(complete_until_m_, known);
    output->complete_until_m = complete_until_m_;
    return;
  }

  for (const RecordedEdge& edge : input.edges) {
    if (!started_) {
      // The laser state before the first edge is the state that edge
      // leaves.
      base_ = edge.polarity == EdgePolarity::kPitEnd ? 1.0 : 0.0;
      started_ = true;
    }
    laser_.push_back(
        {.arc_length_m = trajectory_.ArcLengthAt(edge.time_s),
         .sign = edge.polarity == EdgePolarity::kPitStart ? 1.0 : -1.0});
  }
  Resolve(known, false, output);

  // Every later crossing lies at or after the start of its laser edge's
  // bracket, which is at least the midpoint from the last resolved laser
  // edge to the next one (or to `known`, if it has not arrived).
  const bool have_previous = std::isfinite(previous_arc_m_);
  const double next_arc =
      next_ < laser_.size() ? laser_[next_].arc_length_m : known;
  const double bound =
      have_previous ? 0.5 * (previous_arc_m_ + next_arc) : next_arc - reach_m_;
  complete_until_m_ = std::max(complete_until_m_, std::min(bound, known));
  output->complete_until_m = complete_until_m_;
}

void DiscCutter::Finish(PitEdgeBlock* output) {
  output->edges.clear();
  if (model_ == ExposureModel::kGaussianSpot) {
    Resolve(std::numeric_limits<double>::infinity(), true, output);
  }
  output->complete_until_m = complete_until_m_;
}

void DiscCutter::Resolve(double known_until_m, bool final,
                         PitEdgeBlock* output) {
  while (next_ < laser_.size()) {
    const LaserEdge& edge = laser_[next_];
    const bool have_next = next_ + 1 < laser_.size();
    if (!have_next && !final) {
      break;
    }
    const double high =
        have_next ? 0.5 * (edge.arc_length_m + laser_[next_ + 1].arc_length_m)
                  : edge.arc_length_m + reach_m_;
    if (!final && known_until_m < high + reach_m_) {
      break;
    }
    const double low = std::isfinite(previous_arc_m_)
                           ? 0.5 * (previous_arc_m_ + edge.arc_length_m)
                           : edge.arc_length_m - reach_m_;
    const bool rising = edge.sign > 0.0;
    const double at_low = Exposure(low) - threshold_;
    const double at_high = Exposure(high) - threshold_;
    const bool crosses = rising ? (at_low < 0.0 && at_high >= 0.0)
                                : (at_low > 0.0 && at_high <= 0.0);
    if (crosses) {
      // An isolated falling edge crosses where 1 − Φ = threshold.
      const double start =
          edge.arc_length_m + (rising ? rising_offset_m_ : -rising_offset_m_);
      Emit(Crossing(low, high, start, rising),
           rising ? EdgePolarity::kPitStart : EdgePolarity::kPitEnd, output);
    }
    previous_arc_m_ = edge.arc_length_m;
    ++next_;
    // Laser edges more than the reach behind every later bracket no longer
    // affect E there: fold them into the base state.
    while (next_ > 0 &&
           laser_.front().arc_length_m < previous_arc_m_ - reach_m_) {
      base_ += laser_.front().sign;
      laser_.pop_front();
      --next_;
    }
  }
}

double DiscCutter::Exposure(double u) const {
  double exposure = base_;
  for (const LaserEdge& edge : laser_) {
    const double z = u - edge.arc_length_m;
    if (z >= reach_m_) {
      exposure += edge.sign;
    } else if (z <= -reach_m_) {
      break;
    } else {
      exposure += edge.sign * (*cdf_)(z);
    }
  }
  return exposure;
}

double DiscCutter::ExposureSlope(double u) const {
  double slope = 0.0;
  for (const LaserEdge& edge : laser_) {
    const double z = u - edge.arc_length_m;
    if (z <= -reach_m_) {
      break;
    }
    slope += edge.sign * cdf_->Slope(z);
  }
  return slope;
}

double DiscCutter::Crossing(double low, double high, double start,
                            bool rising) const {
  // g < 0 below the crossing and ≥ 0 above it, for either direction.
  const double direction = rising ? 1.0 : -1.0;
  double u = (start > low && start < high) ? start : 0.5 * (low + high);
  for (int iteration = 0; iteration < kCrossingIterations; ++iteration) {
    const double g = direction * (Exposure(u) - threshold_);
    if (g < 0.0) {
      low = u;
    } else {
      high = u;
    }
    const double slope = direction * ExposureSlope(u);
    double next = slope > 0.0 ? u - (g / slope) : 0.5 * (low + high);
    if (!(next > low && next < high)) {
      next = 0.5 * (low + high);
    }
    if (std::abs(next - u) <= kCrossingToleranceM ||
        high - low <= kCrossingToleranceM) {
      return next;
    }
    u = next;
  }
  return u;
}

void DiscCutter::Emit(double arc_length_m, EdgePolarity polarity,
                      PitEdgeBlock* output) {
  if (have_output_ && polarity == last_polarity_) {
    throw std::runtime_error(
        "disc_cutter: the cutting exposure lost one edge of a pit or land "
        "without its partner; reduce disc_cutter.cutting_spot_fwhm_um or "
        "move disc_cutter.exposure_threshold towards 0.5");
  }
  have_output_ = true;
  last_polarity_ = polarity;
  output->edges.push_back(
      PitEdge{.arc_length_m = arc_length_m,
              .radius_m = trajectory_.RadiusAt(
                  trajectory_.TimeAtArcLength(std::max(0.0, arc_length_m))),
              .polarity = polarity});
}

}  // namespace ld_creator
