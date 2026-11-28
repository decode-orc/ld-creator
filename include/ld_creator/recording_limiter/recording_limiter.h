/*
 * File:        recording_limiter.h
 * Module:      recording_limiter
 * Purpose:     S7: pit-edge times where the limited carrier changes level
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>

#include "ld_creator/pipeline/stage_interfaces.h"

namespace ld_creator {

// The largest ratio of an end slope of the φ interpolant to its secant for
// which a cubic Hermite segment is monotone (Fritsch and Carlson 1980). The
// limiter requires both end slopes in (0, 3] × secant, so each target phase
// is crossed exactly once in an interval (S7 note, "Root finding").
inline constexpr double kMonotoneSlopeRatio = 3.0;

// Newton iterations allowed per edge before the solver stops (S7 note). The
// near-linear interpolant converges in 3 or 4; the cap only bounds the
// bisection fallback, which halves the bracket each step.
inline constexpr int kMaximumEdgeIterations = 64;

// S7 recording_limiter: D3 → D4. An ideal limiter cuts a pit while
// cos φ(t) > s(t) (register S7.pit_polarity). The edges are the solutions
// of φ(t) = kπ + α_k(s(t)), α_k = arccos s for even k (a pit end) and
// arccos(−s) for odd k (a pit start). With s ≡ 0 they are φ(t_k) =
// (k + ½)π.
//
// Each edge is solved on the cubic Hermite interpolants of φ (S5 note) and
// of s (from s and s′) between D3 samples, by Newton's method inside the
// bracket [0, 1] of the interval, falling back to bisection when a Newton
// step leaves it. An interval that holds a slice break (an EFM transition)
// interpolates s separately on each side of it. An interval where s and s′
// are 0 at both ends, with no break, is solved exactly as the video-only
// cut. The edge-time error bound is in the S7
// note.
//
// Throws std::runtime_error if φ does not increase monotonically across an
// interval, or if s changes so fast that an edge might be crossed twice
// (|s′|/√(1 − s²) not below φ′ on the interval).
//
// O(1) per sample plus O(1) per edge. Block-size independent. Thread safety:
// one thread at a time.
class RecordingLimiter final : public IRecordingLimiter {
 public:
  void Process(const CarrierPhaseBlock& input,
               RecordedEdgeBlock* output) override;
  void Finish(RecordedEdgeBlock* output) override;

 private:
  // Cuts the interval from the previous sample to this one; `slice_break`
  // is the break inside it, or null.
  void CutInterval(double phase1_rad, double frequency1_hz, double slice1,
                   double slice_slope1_per_s, const SliceBreak* slice_break,
                   RecordedEdgeBlock* output);

  bool started_ = false;
  // The previous D3 sample: the start of the next interval.
  std::int64_t previous_index_ = 0;
  double previous_phase_rad_ = 0.0;
  double previous_frequency_hz_ = 0.0;
  double previous_slice_ = 0.0;
  double previous_slice_slope_per_s_ = 0.0;
  // The next edge is edge next_k_.
  std::int64_t next_k_ = 0;
};

}  // namespace ld_creator
