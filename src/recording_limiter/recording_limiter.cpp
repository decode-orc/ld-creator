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
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>

#include "ld_creator/dsp/hermite_phase.h"
#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

// A Newton step this small in u means the root is found to the resolution
// of a double near 1.
constexpr double kConvergedStep = 2.0 * std::numeric_limits<double>::epsilon();

// Recording time of a point `u` of the way through interval `index`, at
// Fm = `rate_hz`.
double TimeAt(double rate_hz, std::int64_t index, double u) {
  return (static_cast<double>(index) + u) / rate_hz;
}

// The phase of crossing k, (k + ½)π. Every interval evaluates it the same
// way, so a crossing that falls exactly on a sample belongs to one interval.
double TargetPhase(std::int64_t k) {
  return (static_cast<double>(k) + 0.5) * std::numbers::pi;
}

// The half-cycle that holds phase φ: the multiple of π nearest it.
std::int64_t HalfCycleOf(double phase_rad) {
  return static_cast<std::int64_t>(std::round(phase_rad / std::numbers::pi));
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
double HermitePhaseSlope(double interval_s, double phase_step_rad,
                         double frequency0_hz, double frequency1_hz, double u) {
  const double u2 = u * u;
  const double h01 = (6.0 * u) - (6.0 * u2);
  const double h10 = (3.0 * u2) - (4.0 * u) + 1.0;
  const double h11 = (3.0 * u2) - (2.0 * u);
  return (h01 * phase_step_rad) +
         (interval_s * kTwoPi *
          ((h10 * frequency0_hz) + (h11 * frequency1_hz)));
}

// The fraction u ∈ (0, 1] of the interval at which the interpolant has risen
// by `rise_rad` ∈ (0, phase_step_rad]. The interpolant is monotone, so the
// root is unique; Newton's method converges quadratically and the bracket
// keeps every iterate inside [0, 1].
double SolveCrossing(double interval_s, double phase_step_rad,
                     double frequency0_hz, double frequency1_hz,
                     double rise_rad) {
  double low = 0.0;
  double high = 1.0;
  double u = rise_rad / phase_step_rad;
  for (int iteration = 0; iteration < kMaximumEdgeIterations; ++iteration) {
    const double residual =
        HermitePhaseIncrement(phase_step_rad, frequency0_hz, frequency1_hz,
                              interval_s, u) -
        rise_rad;
    if (residual == 0.0) {
      return u;
    }
    if (residual < 0.0) {
      low = u;
    } else {
      high = u;
    }
    const double slope = HermitePhaseSlope(interval_s, phase_step_rad,
                                           frequency0_hz, frequency1_hz, u);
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
double SolveSlicedCrossing(double interval_s, double phase_step_rad,
                           double frequency0_hz, double frequency1_hz,
                           double base_rad, std::int64_t k,
                           const SliceInterpolant& slice) {
  const double direction = (k % 2 == 0) ? 1.0 : -1.0;
  const auto residual_at = [&](double u) {
    return HermitePhaseIncrement(phase_step_rad, frequency0_hz, frequency1_hz,
                                 interval_s, u) -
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
    const double slope = HermitePhaseSlope(interval_s, phase_step_rad,
                                           frequency0_hz, frequency1_hz, u) -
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

// Whether each edge's branch function is increasing on the interval, so
// that the arccos solver finds each edge exactly once (S7 note, "Monotone
// branches"). Where it is not, the interval is cut across the carrier's
// extremes instead (CutAcrossExtremes).
bool BranchesAreMonotone(double interval_s, double phase_step_rad,
                         double frequency0_hz, double frequency1_hz,
                         const SliceInterpolant& slice) {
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
      0.0, phase_step_rad, interval_s * kTwoPi * frequency0_hz,
      interval_s * kTwoPi * frequency1_hz);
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
  return largest_slice < 1.0 &&
         largest_slice_slope <
             phase_slope.lowest *
                 std::sqrt(1.0 - (largest_slice * largest_slice));
}

// d²/du² of HermitePhaseIncrement: linear in u.
double HermitePhaseCurvature(double interval_s, double phase_step_rad,
                             double frequency0_hz, double frequency1_hz,
                             double u) {
  const double h01 = 6.0 - (12.0 * u);
  const double h10 = (6.0 * u) - 4.0;
  const double h11 = (6.0 * u) - 2.0;
  return (h01 * phase_step_rad) +
         (interval_s * kTwoPi *
          ((h10 * frequency0_hz) + (h11 * frequency1_hz)));
}

// d²y/du² of HermiteValue: linear in u.
double HermiteValueCurvature(double value0, double value1, double step_slope0,
                             double step_slope1, double u) {
  const double h01 = 6.0 - (12.0 * u);
  const double h10 = (6.0 * u) - 4.0;
  const double h11 = (6.0 * u) - 2.0;
  return (h01 * (value1 - value0)) + (h10 * step_slope0) + (h11 * step_slope1);
}

// The extreme values of a quadratic q(u) = a·u² + b·u + c on [low, high].
QuadraticRange RangeOnInterval(const QuadraticCoefficients& q, double low,
                               double high) {
  const auto at = [&q](double u) { return (((q.a * u) + q.b) * u) + q.c; };
  QuadraticRange range{.lowest = std::min(at(low), at(high)),
                       .highest = std::max(at(low), at(high))};
  if (q.a != 0.0) {
    const double vertex = -q.b / (2.0 * q.a);
    if (vertex > low && vertex < high) {
      range.lowest = std::min(range.lowest, at(vertex));
      range.highest = std::max(range.highest, at(vertex));
    }
  }
  return range;
}

// The root of an increasing function g on [low, high], g(low) ≤ 0 ≤
// g(high): Newton's method from the secant estimate, with bisection when a
// step leaves the bracket, as SolveCrossing.
template <typename Value, typename Slope>
double SolveIncreasing(const Value& value, const Slope& slope, double low,
                       double high) {
  const double at_low = value(low);
  const double at_high = value(high);
  if (!(at_low < 0.0)) {
    return low;
  }
  if (!(at_high > 0.0)) {
    return high;
  }
  double u = low + ((high - low) * (-at_low / (at_high - at_low)));
  for (int iteration = 0; iteration < kMaximumEdgeIterations; ++iteration) {
    const double residual = value(u);
    if (residual == 0.0) {
      return u;
    }
    if (residual < 0.0) {
      low = u;
    } else {
      high = u;
    }
    const double gradient = slope(u);
    double next =
        gradient > 0.0 ? u - (residual / gradient) : 0.5 * (low + high);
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

// One smooth piece of a sliced interval, on [start, start + length] in u,
// and the difference F(u) = cos φ(u) − s(u) on it, whose sign is the cut:
// pit where F > 0 (S7 note, "Past the carrier's peak"). φ is taken as
// mπ + θ(u), with m the multiple of π nearest the interval's middle, so
// that cos φ = (−1)^m·cos θ is evaluated on a small angle.
struct DifferencePiece {
  double interval_s = 0.0;  // 1 / Fm
  double phase_step_rad = 0.0;
  double frequency0_hz = 0.0;
  double frequency1_hz = 0.0;
  double theta0_rad = 0.0;  // φ₀ − mπ
  double sign = 1.0;        // (−1)^m
  double start = 0.0;
  double length = 1.0;
  SlicePiece slice;

  [[nodiscard]] double Theta(double u) const {
    return theta0_rad + HermitePhaseIncrement(phase_step_rad, frequency0_hz,
                                              frequency1_hz, interval_s, u);
  }
  [[nodiscard]] double Local(double u) const { return (u - start) / length; }
  [[nodiscard]] double Value(double u) const {
    const SinCosValue angle = SinCosRadians(Theta(u));
    return (sign * angle.cos) - HermiteValue(slice.s0, slice.s1, slice.slope0,
                                             slice.slope1, Local(u));
  }
  [[nodiscard]] double Slope(double u) const {
    const SinCosValue angle = SinCosRadians(Theta(u));
    return (-sign * angle.sin *
            HermitePhaseSlope(interval_s, phase_step_rad, frequency0_hz,
                              frequency1_hz, u)) -
           (HermiteValueSlope(slice.s0, slice.s1, slice.slope0, slice.slope1,
                              Local(u)) /
            length);
  }
  [[nodiscard]] double Curvature(double u) const {
    const SinCosValue angle = SinCosRadians(Theta(u));
    const double phase_slope = HermitePhaseSlope(
        interval_s, phase_step_rad, frequency0_hz, frequency1_hz, u);
    return (-sign * angle.cos * phase_slope * phase_slope) -
           (sign * angle.sin *
            HermitePhaseCurvature(interval_s, phase_step_rad, frequency0_hz,
                                  frequency1_hz, u)) -
           (HermiteValueCurvature(slice.s0, slice.s1, slice.slope0,
                                  slice.slope1, Local(u)) /
            (length * length));
  }
};

// How F behaves on a smooth piece.
enum class PieceShape {
  kMonotone,    // F′ has no zero: at most one edge
  kOneExtreme,  // F′ is strictly monotone: at most one zero, one extreme
  kUnresolved,  // neither can be shown
};

// The bounds of |sin θ| and |cos θ| for θ in [low, high].
struct TrigRange {
  double sin_lowest = 0.0;
  double sin_highest = 0.0;
  double cos_lowest = 0.0;
  double cos_highest = 0.0;
};

TrigRange TrigRangeOn(double low, double high) {
  const SinCosValue a = SinCosRadians(low);
  const SinCosValue b = SinCosRadians(high);
  const double turns_low = low / std::numbers::pi;
  const double turns_high = high / std::numbers::pi;
  // |sin| and |cos| are monotone between the zeros of sin and cos, so their
  // extremes lie at the ends or at those zeros.
  const bool sin_zero = std::floor(turns_high) >= std::ceil(turns_low);
  const bool cos_zero =
      std::floor(turns_high - 0.5) >= std::ceil(turns_low - 0.5);
  TrigRange range;
  range.sin_lowest =
      sin_zero ? 0.0 : std::min(std::abs(a.sin), std::abs(b.sin));
  range.sin_highest =
      cos_zero ? 1.0 : std::max(std::abs(a.sin), std::abs(b.sin));
  range.cos_lowest =
      cos_zero ? 0.0 : std::min(std::abs(a.cos), std::abs(b.cos));
  range.cos_highest =
      sin_zero ? 1.0 : std::max(std::abs(a.cos), std::abs(b.cos));
  return range;
}

// Classifies F on the piece from exact bounds of its terms (S7 note, "Past
// the carrier's peak"): φ_u is quadratic and φ_uu linear in u, s_u
// quadratic and s_uu linear on the piece, and θ increases, so
//   F′ ≠ 0       if  min|sin θ|·min φ_u > max|s_u|,
//   F″ ≠ 0       if  min|cos θ|·(min φ_u)² > max|sin θ|·max|φ_uu| + max|s_uu|.
PieceShape ClassifyPiece(const DifferencePiece& piece) {
  const double interval_s = piece.interval_s;
  const double low = piece.start;
  const double high = piece.start + piece.length;
  const QuadraticRange phase_slope = RangeOnInterval(
      HermiteValueSlopeCoefficients(0.0, piece.phase_step_rad,
                                    interval_s * kTwoPi * piece.frequency0_hz,
                                    interval_s * kTwoPi * piece.frequency1_hz),
      low, high);
  const double phase_curvature =
      std::max(std::abs(HermitePhaseCurvature(interval_s, piece.phase_step_rad,
                                              piece.frequency0_hz,
                                              piece.frequency1_hz, low)),
               std::abs(HermitePhaseCurvature(interval_s, piece.phase_step_rad,
                                              piece.frequency0_hz,
                                              piece.frequency1_hz, high)));
  const SlicePiece& s = piece.slice;
  const QuadraticRange slice_slope = RangeOnInterval(
      HermiteValueSlopeCoefficients(s.s0, s.s1, s.slope0, s.slope1), 0.0, 1.0);
  const double largest_slice_slope =
      std::max(std::abs(slice_slope.lowest), std::abs(slice_slope.highest)) /
      piece.length;
  const double largest_slice_curvature =
      std::max(
          std::abs(HermiteValueCurvature(s.s0, s.s1, s.slope0, s.slope1, 0.0)),
          std::abs(
              HermiteValueCurvature(s.s0, s.s1, s.slope0, s.slope1, 1.0))) /
      (piece.length * piece.length);
  const TrigRange trig = TrigRangeOn(piece.Theta(low), piece.Theta(high));
  if (trig.sin_lowest * phase_slope.lowest > largest_slice_slope) {
    return PieceShape::kMonotone;
  }
  if (trig.cos_lowest * phase_slope.lowest * phase_slope.lowest >
      (trig.sin_highest * phase_curvature) + largest_slice_curvature) {
    return PieceShape::kOneExtreme;
  }
  return PieceShape::kUnresolved;
}

int SignOf(double x) { return (x > 0.0) - (x < 0.0); }

// Whether the cut's state is the feature of half-cycle `zone`: a pit for an
// even zone (about a carrier maximum), a land for an odd one.
bool InFeatureOf(const ExtremeCutState& cut, std::int64_t zone) {
  return cut.in_pit == (zone % 2 == 0);
}

// Moves the cut's half-cycle on to `zone`, counting each half-cycle it
// leaves whose feature never formed. The state does not change on the way,
// so a half-cycle passed whole has its feature only if the state is it.
void AdvanceZone(ExtremeCutState* cut, std::int64_t zone) {
  while (cut->zone < zone) {
    if (!cut->zone_seen) {
      if (cut->zone % 2 == 0) {
        ++cut->vanished_pits;
      } else {
        ++cut->vanished_lands;
      }
    }
    ++cut->zone;
    cut->zone_seen = InFeatureOf(*cut, cut->zone);
  }
}

// Cuts the interval after D3 sample `index` (phase φ₀) by the sign of
// F = cos φ − s (S7 note, "Past the carrier's peak"): each smooth piece of
// s is split at the zero of F′, if it holds one, into parts on which F is
// monotone, and each part holds an edge where the cut's state changes
// across it. Each carrier half-cycle (φ within π/2 of mπ) whose pit or land
// the cut never enters is counted as vanished. Throws if a piece cannot be
// shown to be of one of the two shapes ClassifyPiece accepts.
void CutAcrossExtremes(double rate_hz, double interval_s, double phase0,
                       double phase_step_rad, double frequency0_hz,
                       double frequency1_hz, const SliceInterpolant& slice,
                       std::int64_t index, ExtremeCutState* cut,
                       RecordedEdgeBlock* output) {
  const double turns =
      std::round((phase0 + (0.5 * phase_step_rad)) / std::numbers::pi);
  DifferencePiece piece{
      .interval_s = interval_s,
      .phase_step_rad = phase_step_rad,
      .frequency0_hz = frequency0_hz,
      .frequency1_hz = frequency1_hz,
      .theta0_rad = phase0 - (turns * std::numbers::pi),
      .sign = std::fmod(turns, 2.0) == 0.0 ? 1.0 : -1.0,
  };
  // The half-cycle that holds φ(u): the multiple of π nearest it.
  const auto zone_at = [&](double u) {
    return static_cast<std::int64_t>(turns) +
           static_cast<std::int64_t>(
               std::round(piece.Theta(u) / std::numbers::pi));
  };
  struct Span {
    double start;
    double length;
    const SlicePiece* slice;
  };
  const std::array<Span, 2> spans = {
      Span{.start = 0.0, .length = slice.split, .slice = &slice.first},
      Span{.start = slice.split,
           .length = 1.0 - slice.split,
           .slice = &slice.second}};
  for (const Span& span : spans) {
    if (!(span.length > 0.0)) {
      continue;
    }
    piece.start = span.start;
    piece.length = span.length;
    piece.slice = *span.slice;
    const double end = span.start + span.length;
    // Split the piece at the zero of F′, if it holds one, into parts on
    // which F is monotone.
    std::array<double, 3> bounds = {span.start, end, end};
    std::size_t parts = 1;
    switch (ClassifyPiece(piece)) {
      case PieceShape::kMonotone:
        break;
      case PieceShape::kOneExtreme: {
        const int at_start = SignOf(piece.Slope(span.start));
        const int at_end = SignOf(piece.Slope(end));
        if (at_start != 0 && at_end != 0 && at_start != at_end) {
          // F′ is strictly monotone, increasing if it ends positive.
          const double orientation = at_end > 0 ? 1.0 : -1.0;
          bounds[1] = SolveIncreasing(
              [&](double u) { return orientation * piece.Slope(u); },
              [&](double u) { return orientation * piece.Curvature(u); },
              span.start, end);
          parts = 2;
        }
        break;
      }
      case PieceShape::kUnresolved:
        throw std::runtime_error(
            "recording_limiter: the slice level changes too fast for the "
            "carrier after D3 sample " +
            std::to_string(index) + " (S7 note, \"Past the carrier's peak\")");
    }
    for (std::size_t part = 0; part < parts; ++part) {
      const double low = bounds[part];
      const double high = bounds[part + 1];
      if (!(high > low)) {
        continue;
      }
      int direction = SignOf(piece.Slope(0.5 * (low + high)));
      if (direction == 0) {
        direction = SignOf(piece.Value(high) - piece.Value(low));
      }
      if (direction == 0) {
        continue;
      }
      // An edge exactly at `high` belongs to this part: the state there is
      // the one after it.
      const double at_high = piece.Value(high);
      const bool in_pit_after =
          at_high > 0.0 || (at_high == 0.0 && direction > 0);
      if (in_pit_after == cut->in_pit) {
        continue;
      }
      const double orientation = static_cast<double>(direction);
      const double u = SolveIncreasing(
          [&](double v) { return orientation * piece.Value(v); },
          [&](double v) { return orientation * piece.Slope(v); }, low, high);
      output->edges.push_back(
          RecordedEdge{.time_s = TimeAt(rate_hz, index, u),
                       .polarity = cut->in_pit ? EdgePolarity::kPitEnd
                                               : EdgePolarity::kPitStart});
      const std::int64_t zone = zone_at(u);
      AdvanceZone(cut, zone);
      cut->in_pit = in_pit_after;
      if (InFeatureOf(*cut, zone)) {
        cut->zone_seen = true;
      }
    }
  }
  AdvanceZone(cut, zone_at(1.0));
}

}  // namespace

RecordingLimiter::RecordingLimiter(const StandardTiming& timing)
    : rate_hz_(timing.modelling_rate_hz_value),
      interval_s_(1.0 / timing.modelling_rate_hz_value) {}

void RecordingLimiter::Process(const CarrierPhaseBlock& input,
                               RecordedEdgeBlock* output) {
  const double rate_hz = rate_hz_;
  const double interval_s = interval_s_;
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
      // The rule above numbers the edges correctly where the sample lies on
      // its edge's branch; otherwise the first interval that takes the
      // arccos solver renumbers them (CutInterval).
      const double phase_slope = kTwoPi * input.frequency_hz[i];
      const double slope = input.slice_slope_per_s[i];
      edge_index_valid_ =
          std::abs(slice) < 1.0 &&
          std::abs(slope) < phase_slope * std::sqrt(1.0 - (slice * slice));
      const SinCosValue angle =
          SinCosRadians(phase - (std::floor(phase / kTwoPi) * kTwoPi));
      const double difference = angle.cos - slice;
      const double difference_slope = (-angle.sin * phase_slope) - slope;
      cut_.in_pit =
          difference > 0.0 || (difference == 0.0 && difference_slope > 0.0);
      // The feature of the first half-cycle may lie before the run, so it
      // is not counted.
      cut_.zone = HalfCycleOf(phase);
      cut_.zone_seen = true;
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
  output->complete_until_s =
      started_ ? TimeAt(rate_hz, previous_index_, 0.0) : 0.0;
}

void RecordingLimiter::Finish(RecordedEdgeBlock* output) {
  const double rate_hz = rate_hz_;
  const double interval_s = interval_s_;
  output->edges.clear();
  output->complete_until_s =
      started_ ? TimeAt(rate_hz, previous_index_, 0.0) : 0.0;
}

void RecordingLimiter::CutInterval(double phase1_rad, double frequency1_hz,
                                   double slice1, double slice_slope1_per_s,
                                   const SliceBreak* slice_break,
                                   RecordedEdgeBlock* output) {
  const double rate_hz = rate_hz_;
  const double interval_s = interval_s_;
  const double phase0 = previous_phase_rad_;
  const double frequency0 = previous_frequency_hz_;
  const double step = phase1_rad - phase0;
  // Monotone interpolant: positive secant, end slopes within (0, 3]·secant.
  const double ratio0 = kTwoPi * frequency0 * interval_s / step;
  const double ratio1 = kTwoPi * frequency1_hz * interval_s / step;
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
    RenumberEdges(phase0, 0.0);
    // s ≡ 0 on the interval: the video-only crossings φ = (k + ½)π.
    while (TargetPhase(next_k_) <= phase1_rad) {
      const double u =
          SolveCrossing(interval_s, step, frequency0, frequency1_hz,
                        TargetPhase(next_k_) - phase0);
      // cos φ falls through zero at even k, ending the pit (cos φ > 0).
      const EdgePolarity polarity =
          (next_k_ % 2 == 0) ? EdgePolarity::kPitEnd : EdgePolarity::kPitStart;
      output->edges.push_back(RecordedEdge{
          .time_s = TimeAt(rate_hz, previous_index_, u), .polarity = polarity});
      ++next_k_;
    }
    return;
  }

  SliceInterpolant slice;
  if (slice_break == nullptr) {
    slice.first = {.s0 = previous_slice_,
                   .s1 = slice1,
                   .slope0 = previous_slice_slope_per_s_ * interval_s,
                   .slope1 = slice_slope1_per_s * interval_s};
  } else {
    // Split at the break: s is continuous there, s′ one-sided on each side.
    const double split = slice_break->fraction;
    slice.split = split;
    const double before = split * interval_s;
    slice.first = {.s0 = previous_slice_,
                   .s1 = slice_break->slice_level,
                   .slope0 = previous_slice_slope_per_s_ * before,
                   .slope1 = slice_break->slope_before_per_s * before};
    if (split < 1.0) {
      const double after = (1.0 - split) * interval_s;
      slice.second = {.s0 = slice_break->slice_level,
                      .s1 = slice1,
                      .slope0 = slice_break->slope_after_per_s * after,
                      .slope1 = slice_slope1_per_s * after};
    }
  }
  if (!BranchesAreMonotone(interval_s, step, frequency0, frequency1_hz,
                           slice)) {
    if (edge_index_valid_) {
      // An even next edge is a pit end, so the cut is in a pit. The
      // half-cycle about mπ has had its feature once its opening edge, m − 1,
      // is cut.
      cut_.in_pit = next_k_ % 2 == 0;
      cut_.zone = HalfCycleOf(phase0);
      cut_.zone_seen = next_k_ >= cut_.zone;
      edge_index_valid_ = false;
    }
    CutAcrossExtremes(rate_hz, interval_s, phase0, step, frequency0,
                      frequency1_hz, slice, previous_index_, &cut_, output);
    return;
  }
  RenumberEdges(phase0, previous_slice_);
  while (TargetPhaseAt(next_k_, slice1) <= phase1_rad) {
    const double base =
        (static_cast<double>(next_k_) * std::numbers::pi) - phase0;
    const double u = SolveSlicedCrossing(interval_s, step, frequency0,
                                         frequency1_hz, base, next_k_, slice);
    // cos φ falls through s at φ = 2πj + arccos s (even k), ending the pit.
    const EdgePolarity polarity =
        (next_k_ % 2 == 0) ? EdgePolarity::kPitEnd : EdgePolarity::kPitStart;
    output->edges.push_back(RecordedEdge{
        .time_s = TimeAt(rate_hz, previous_index_, u), .polarity = polarity});
    ++next_k_;
  }
}

void RecordingLimiter::RenumberEdges(double phase0_rad, double slice0) {
  if (edge_index_valid_) {
    return;
  }
  // The interval's start lies on its edge's branch (the caller has checked
  // the interval), so the startup rule numbers the next edge.
  next_k_ =
      static_cast<std::int64_t>(std::floor(phase0_rad / std::numbers::pi));
  while (TargetPhaseAt(next_k_, slice0) <= phase0_rad) {
    ++next_k_;
  }
  while (TargetPhaseAt(next_k_ - 1, slice0) > phase0_rad) {
    --next_k_;
  }
  // An even next edge is a pit end, so the cut is in a pit.
  if ((next_k_ % 2 == 0) != cut_.in_pit) {
    throw std::runtime_error(
        "recording_limiter: the edges after D3 sample " +
        std::to_string(previous_index_) +
        " do not continue the pits and lands cut before it (S7 note)");
  }
  // The half-cycle in progress: its feature vanished if the cut never
  // entered it and its closing edge is behind.
  if (!cut_.zone_seen && next_k_ > cut_.zone) {
    if (cut_.zone % 2 == 0) {
      ++cut_.vanished_pits;
    } else {
      ++cut_.vanished_lands;
    }
  }
  edge_index_valid_ = true;
}

}  // namespace ld_creator
