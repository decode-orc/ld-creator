/*
 * File:        recording_limiter.cpp
 * Module:      recording_limiter
 * Purpose:     S7: pit-edge times where the limited carrier changes level
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/recording_limiter/recording_limiter.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>

#include "ld_creator/dsp/hermite_phase.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

constexpr double kIntervalS = 1.0 / kModellingRateHz;

// A Newton step this small in u means the root is found to the resolution
// of a double near 1.
constexpr double kConvergedStep = 2.0 * std::numeric_limits<double>::epsilon();

// Recording time of a point `u` of the way through interval `index`.
double TimeAt(std::int64_t index, double u) {
  return (static_cast<double>(index) + u) / kModellingRateHz;
}

// The phase of crossing k, (k + ½)π. Every interval evaluates it the same
// way, so a crossing that falls exactly on a sample belongs to one interval.
double TargetPhase(std::int64_t k) {
  return (static_cast<double>(k) + 0.5) * std::numbers::pi;
}

// The angle of edge k past kπ at slice level s (S7 note, "With a slice
// level"): arccos s for a pit end (even k), π − arccos s = arccos(−s) for a
// pit start (odd k).
double EdgeAngle(std::int64_t k, double slice) {
  return PortableAcos(k % 2 == 0 ? slice : -slice);
}

// The phase of edge k at slice level s. At s = 0 it is TargetPhase(k)
// exactly, so a sample with s = 0 brackets edges as the video-only rule
// does.
double TargetPhaseAt(std::int64_t k, double slice) {
  if (slice == 0.0) {
    return TargetPhase(k);
  }
  return (static_cast<double>(k) * std::numbers::pi) + EdgeAngle(k, slice);
}

// The slice level's interpolant on one interval, and its derivative in u:
// a cubic Hermite on [0, 1], or, when the interval holds a break (an EFM
// transition, where s′ jumps), one on [0, split] and one on [split, 1],
// each on its own end values and one-sided slopes (S7 note, "s between
// samples"). Without a break, split = 1 and the first piece is the whole
// interval.
struct SlicePiece {
  double s0 = 0.0;
  double s1 = 0.0;
  // The end slopes times the piece's length: slopes per unit of its own
  // coordinate v ∈ [0, 1].
  double slope0 = 0.0;
  double slope1 = 0.0;
};

struct SliceInterpolant {
  double split = 1.0;
  SlicePiece first;
  SlicePiece second;

  [[nodiscard]] double At(double u) const {
    if (u <= split) {
      const double v = u / split;
      return HermiteValue(first.s0, first.s1, first.slope0, first.slope1, v);
    }
    const double v = (u - split) / (1.0 - split);
    return HermiteValue(second.s0, second.s1, second.slope0, second.slope1, v);
  }
  [[nodiscard]] double SlopeAt(double u) const {
    if (u <= split) {
      const double v = u / split;
      return HermiteValueSlope(first.s0, first.s1, first.slope0, first.slope1,
                               v) /
             split;
    }
    const double v = (u - split) / (1.0 - split);
    return HermiteValueSlope(second.s0, second.s1, second.slope0, second.slope1,
                             v) /
           (1.0 - split);
  }
};

// The extreme values of a quadratic q(u) = a·u² + b·u + c on [0, 1], given
// q(0), q(1) and q at the vertex if it lies inside.
struct QuadraticRange {
  double lowest = 0.0;
  double highest = 0.0;
};

QuadraticRange RangeOnUnitInterval(double a, double b, double c) {
  const double at0 = c;
  const double at1 = a + b + c;
  QuadraticRange range{.lowest = std::min(at0, at1),
                       .highest = std::max(at0, at1)};
  if (a != 0.0) {
    const double vertex = -b / (2.0 * a);
    if (vertex > 0.0 && vertex < 1.0) {
      const double at_vertex = (((a * vertex) + b) * vertex) + c;
      range.lowest = std::min(range.lowest, at_vertex);
      range.highest = std::max(range.highest, at_vertex);
    }
  }
  return range;
}

// d/du of HermitePhaseIncrement (hermite_phase.h).
double HermitePhaseSlope(double phase_step_rad, double frequency0_hz,
                         double frequency1_hz, double u) {
  const double u2 = u * u;
  const double h01 = (6.0 * u) - (6.0 * u2);
  const double h10 = (3.0 * u2) - (4.0 * u) + 1.0;
  const double h11 = (3.0 * u2) - (2.0 * u);
  return (h01 * phase_step_rad) +
         (kIntervalS * kTwoPi *
          ((h10 * frequency0_hz) + (h11 * frequency1_hz)));
}

// The fraction u ∈ (0, 1] of the interval at which the interpolant has risen
// by `rise_rad` ∈ (0, phase_step_rad]. The interpolant is monotone, so the
// root is unique; Newton's method converges quadratically and the bracket
// keeps every iterate inside [0, 1].
double SolveCrossing(double phase_step_rad, double frequency0_hz,
                     double frequency1_hz, double rise_rad) {
  double low = 0.0;
  double high = 1.0;
  double u = rise_rad / phase_step_rad;
  for (int iteration = 0; iteration < kMaximumEdgeIterations; ++iteration) {
    const double residual =
        HermitePhaseIncrement(phase_step_rad, frequency0_hz, frequency1_hz,
                              kIntervalS, u) -
        rise_rad;
    if (residual == 0.0) {
      return u;
    }
    if (residual < 0.0) {
      low = u;
    } else {
      high = u;
    }
    const double slope =
        HermitePhaseSlope(phase_step_rad, frequency0_hz, frequency1_hz, u);
    double next = u - (residual / slope);
    if (!(next > low && next < high)) {
      next = 0.5 * (low + high);
    }
    // Converged: the step is at the resolution of u, which is below
    // 10⁻²³ s of edge time.
    if (std::abs(next - u) <= kConvergedStep) {
      return next;
    }
    u = next;
  }
  return u;
}

// The fraction u ∈ [0, 1] of the interval at which edge k lies, the root of
//   G(u) = Δφ(u) − (kπ − φ₀) − α_k(s(u)),
// which is increasing on the interval (checked by the caller). Newton's
// method inside the bracket, with bisection when a step leaves it, as
// SolveCrossing.
double SolveSlicedCrossing(double phase_step_rad, double frequency0_hz,
                           double frequency1_hz, double base_rad,
                           std::int64_t k, const SliceInterpolant& slice) {
  const double direction = (k % 2 == 0) ? 1.0 : -1.0;
  const auto residual_at = [&](double u) {
    return HermitePhaseIncrement(phase_step_rad, frequency0_hz, frequency1_hz,
                                 kIntervalS, u) -
           base_rad - EdgeAngle(k, slice.At(u));
  };
  double low = 0.0;
  double high = 1.0;
  const double start = residual_at(0.0);
  const double end = residual_at(1.0);
  double u = (start < 0.0 && end > 0.0) ? -start / (end - start) : 0.5;
  for (int iteration = 0; iteration < kMaximumEdgeIterations; ++iteration) {
    const double residual = residual_at(u);
    if (residual == 0.0) {
      return u;
    }
    if (residual < 0.0) {
      low = u;
    } else {
      high = u;
    }
    // dα/ds = ∓1/√(1 − s²) for α = arccos(±s).
    const double s = slice.At(u);
    const double angle_slope =
        -direction * slice.SlopeAt(u) / std::sqrt(1.0 - (s * s));
    const double slope =
        HermitePhaseSlope(phase_step_rad, frequency0_hz, frequency1_hz, u) -
        angle_slope;
    double next = slope > 0.0 ? u - (residual / slope) : 0.5 * (low + high);
    if (!(next > low && next < high)) {
      next = 0.5 * (low + high);
    }
    if (std::abs(next - u) <= kConvergedStep) {
      return next;
    }
    u = next;
  }
  return u;
}

// Throws unless edge crossings are unique on the interval after D3 sample
// `index`.
void CheckSliceSlope(double phase_step_rad, double frequency0_hz,
                     double frequency1_hz, const SliceInterpolant& slice,
                     std::int64_t index) {
  // G_k(u) = Δφ(u) − kπ − α_k(s(u)) is increasing on the interval, so each
  // edge is crossed once, if
  //   min φ′(u) > max |s′(u)| / √(1 − max s(u)²)    (S7 note).
  // φ′ and s′ are quadratics in u (on each piece of s), bounded exactly.
  // On each piece |s| is bounded by max(|s₀|, |s₁|) + (4/27)·(|Δs′₀| +
  // |Δs′₁|), since the Hermite weights of the end values lie in [0, 1] and
  // those of the slopes within ±4/27.
  constexpr double kSlopeWeightBound = 4.0 / 27.0;
  // φ′(u) in u is the slope of the Hermite interpolant of φ on its ends.
  const QuadraticCoefficients phase_slope_terms = HermiteValueSlopeCoefficients(
      0.0, phase_step_rad, kIntervalS * kTwoPi * frequency0_hz,
      kIntervalS * kTwoPi * frequency1_hz);
  const QuadraticRange phase_slope = RangeOnUnitInterval(
      phase_slope_terms.a, phase_slope_terms.b, phase_slope_terms.c);
  double largest_slice = 0.0;
  double largest_slice_slope = 0.0;
  const auto bound_piece = [&](const SlicePiece& piece, double length) {
    const QuadraticCoefficients terms = HermiteValueSlopeCoefficients(
        piece.s0, piece.s1, piece.slope0, piece.slope1);
    const QuadraticRange range = RangeOnUnitInterval(terms.a, terms.b, terms.c);
    largest_slice = std::max(
        largest_slice, std::max(std::abs(piece.s0), std::abs(piece.s1)) +
                           (kSlopeWeightBound *
                            (std::abs(piece.slope0) + std::abs(piece.slope1))));
    largest_slice_slope = std::max(
        largest_slice_slope,
        std::max(std::abs(range.lowest), std::abs(range.highest)) / length);
  };
  bound_piece(slice.first, slice.split);
  if (slice.split < 1.0) {
    bound_piece(slice.second, 1.0 - slice.split);
  }
  if (!(largest_slice < 1.0) ||
      !(largest_slice_slope <
        phase_slope.lowest *
            std::sqrt(1.0 - (largest_slice * largest_slice)))) {
    throw std::runtime_error(
        "recording_limiter: the slice level changes too fast for the "
        "carrier after D3 sample " +
        std::to_string(index) +
        " (|s′|/√(1 − s²) must stay below φ′; S7 note)");
  }
}

}  // namespace

void RecordingLimiter::Process(const CarrierPhaseBlock& input,
                               RecordedEdgeBlock* output) {
  assert(input.frequency_hz.size() == input.phase_rad.size());
  assert(input.slice_level.size() == input.phase_rad.size());
  assert(input.slice_slope_per_s.size() == input.phase_rad.size());
  output->edges.clear();
  std::size_t next_break = 0;
  for (std::size_t i = 0; i < input.phase_rad.size(); ++i) {
    const std::int64_t index =
        input.first_sample + static_cast<std::int64_t>(i);
    const double phase = input.phase_rad[i];
    const double slice = input.slice_level[i];
    if (!started_) {
      // The first edge is the first whose phase at sample 0 lies above φ.
      next_k_ = static_cast<std::int64_t>(std::floor(phase / std::numbers::pi));
      while (TargetPhaseAt(next_k_, slice) <= phase) {
        ++next_k_;
      }
      while (TargetPhaseAt(next_k_ - 1, slice) > phase) {
        --next_k_;
      }
      started_ = true;
    } else {
      assert(index == previous_index_ + 1);
      // The break, if any, in the interval that ends at this sample.
      while (next_break < input.slice_breaks.size() &&
             input.slice_breaks[next_break].interval < previous_index_) {
        ++next_break;
      }
      const SliceBreak* slice_break = nullptr;
      if (next_break < input.slice_breaks.size() &&
          input.slice_breaks[next_break].interval == previous_index_) {
        slice_break = &input.slice_breaks[next_break];
        ++next_break;
      }
      CutInterval(phase, input.frequency_hz[i], slice,
                  input.slice_slope_per_s[i], slice_break, output);
    }
    previous_index_ = index;
    previous_phase_rad_ = phase;
    previous_frequency_hz_ = input.frequency_hz[i];
    previous_slice_ = slice;
    previous_slice_slope_per_s_ = input.slice_slope_per_s[i];
  }
  output->complete_until_s = started_ ? TimeAt(previous_index_, 0.0) : 0.0;
}

void RecordingLimiter::Finish(RecordedEdgeBlock* output) {
  output->edges.clear();
  output->complete_until_s = started_ ? TimeAt(previous_index_, 0.0) : 0.0;
}

void RecordingLimiter::CutInterval(double phase1_rad, double frequency1_hz,
                                   double slice1, double slice_slope1_per_s,
                                   const SliceBreak* slice_break,
                                   RecordedEdgeBlock* output) {
  const double phase0 = previous_phase_rad_;
  const double frequency0 = previous_frequency_hz_;
  const double step = phase1_rad - phase0;
  // Monotone interpolant: positive secant, end slopes within (0, 3]·secant.
  const double ratio0 = kTwoPi * frequency0 * kIntervalS / step;
  const double ratio1 = kTwoPi * frequency1_hz * kIntervalS / step;
  if (!(step > 0.0) || !(ratio0 > 0.0 && ratio0 <= kMonotoneSlopeRatio) ||
      !(ratio1 > 0.0 && ratio1 <= kMonotoneSlopeRatio)) {
    throw std::runtime_error(
        "recording_limiter: carrier phase is not monotonic after D3 sample " +
        std::to_string(previous_index_));
  }
  const bool sliced = previous_slice_ != 0.0 || slice1 != 0.0 ||
                      previous_slice_slope_per_s_ != 0.0 ||
                      slice_slope1_per_s != 0.0 || slice_break != nullptr;
  if (!sliced) {
    // s ≡ 0 on the interval: the video-only crossings φ = (k + ½)π.
    while (TargetPhase(next_k_) <= phase1_rad) {
      const double u = SolveCrossing(step, frequency0, frequency1_hz,
                                     TargetPhase(next_k_) - phase0);
      // cos φ falls through zero at even k, ending the pit (cos φ > 0).
      const EdgePolarity polarity =
          (next_k_ % 2 == 0) ? EdgePolarity::kPitEnd : EdgePolarity::kPitStart;
      output->edges.push_back(RecordedEdge{.time_s = TimeAt(previous_index_, u),
                                           .polarity = polarity});
      ++next_k_;
    }
    return;
  }

  SliceInterpolant slice;
  if (slice_break == nullptr) {
    slice.first = {.s0 = previous_slice_,
                   .s1 = slice1,
                   .slope0 = previous_slice_slope_per_s_ * kIntervalS,
                   .slope1 = slice_slope1_per_s * kIntervalS};
  } else {
    // Split at the break: s is continuous there, s′ one-sided on each side.
    const double split = slice_break->fraction;
    slice.split = split;
    const double before = split * kIntervalS;
    slice.first = {.s0 = previous_slice_,
                   .s1 = slice_break->slice_level,
                   .slope0 = previous_slice_slope_per_s_ * before,
                   .slope1 = slice_break->slope_before_per_s * before};
    if (split < 1.0) {
      const double after = (1.0 - split) * kIntervalS;
      slice.second = {.s0 = slice_break->slice_level,
                      .s1 = slice1,
                      .slope0 = slice_break->slope_after_per_s * after,
                      .slope1 = slice_slope1_per_s * after};
    }
  }
  CheckSliceSlope(step, frequency0, frequency1_hz, slice, previous_index_);
  while (TargetPhaseAt(next_k_, slice1) <= phase1_rad) {
    const double base =
        (static_cast<double>(next_k_) * std::numbers::pi) - phase0;
    const double u = SolveSlicedCrossing(step, frequency0, frequency1_hz, base,
                                         next_k_, slice);
    // cos φ falls through s at φ = 2πj + arccos s (even k), ending the pit.
    const EdgePolarity polarity =
        (next_k_ % 2 == 0) ? EdgePolarity::kPitEnd : EdgePolarity::kPitStart;
    output->edges.push_back(RecordedEdge{.time_s = TimeAt(previous_index_, u),
                                         .polarity = polarity});
    ++next_k_;
  }
}

}  // namespace ld_creator
