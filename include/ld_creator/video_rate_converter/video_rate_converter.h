/*
 * File:        video_rate_converter.h
 * Module:      video_rate_converter
 * Purpose:     S2: band-limited interpolation of 4fsc video to the modelling
 * rate
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// The modelling rate Fm = 6 × 4fsc is the standard's
// (StandardTiming::modelling_rate_hz; register S2.modelling_rate): NTSC
// 945/11 MHz ≈ 85.909 MHz, PAL 106.40685 MHz. The reason for the value is
// in docs-tech/user/disc-model/s02-video-rate-converter.md: cubic Hermite
// interpolation of the carrier phase at this rate keeps the S7 edge-time
// error inside its budget for any video the 4fsc input can carry.

// Interpolation kernel (register S2.kernel): a Kaiser-windowed sinc whose
// cut-off is the input Nyquist frequency 2fsc,
//   k(x) = sinc(x) · w(x / kInterpolatorHalfWidth, kInterpolatorBeta),
// x in input sample periods. The window spans ±20 input samples, so each
// output sample is a weighted sum of 40 input samples.
inline constexpr std::size_t kInterpolatorHalfWidth = 20;
inline constexpr double kInterpolatorBeta = 9.0;

// Output sample m's position in input samples, u_m = m/M − o for Fm = M ×
// 4fsc and the stored origin o = o_n/o_d in lowest terms, as the exact
// ratio
//   u_m = (per_output·m − offset)/denominator,  denominator = lcm(M, o_d):
// NTSC (5m − 19)/30 (= (15m − 57)/90, o = 19/30), PAL (m − 3)/6.
struct OutputPositionRatio {
  std::int64_t per_output = 0;
  std::int64_t offset = 0;
  std::int64_t denominator = 1;
};
OutputPositionRatio OutputPositionRatioFor(const StandardTiming& timing);

// The interpolation weights for output samples m ≡ phase (mod M): weight j
// applies to input sample floor(u_m) − kInterpolatorHalfWidth + 1 + j, where
// u_m is output sample m's position in input samples. Each phase's weights
// are divided by their sum, so the DC gain is 1 to rounding.
using InterpolatorPhase = std::array<double, 2 * kInterpolatorHalfWidth>;
std::vector<InterpolatorPhase> InterpolatorPhases(const StandardTiming& timing);

// S2 video_rate_converter: D1 (level at 4fsc, origin o) → D2 (level at Fm,
// origin 0). Output sample m is x(m / Fm), where x is the band-limited
// signal of the input samples; the input is taken as blanking (0) outside
// the run. The output has exactly M = 6 samples per input sample, so a run
// of F frames gives M × samples_per_frame × F samples.
//
// O(40) multiply-adds per output sample. Block-size independent. Thread
// safety: one thread at a time. Copies what it needs from `timing`.
class VideoRateConverter final : public IVideoRateConverter {
 public:
  explicit VideoRateConverter(const StandardTiming& timing);

  void Process(const IreSampleBlock& input, IreSampleBlock* output) override;
  void Finish(IreSampleBlock* output) override;

 private:
  // Emits every output sample whose inputs have all arrived, or, at the
  // end, every remaining output sample.
  void Emit(bool at_end, IreSampleBlock* output);

  std::int64_t multiple_;
  OutputPositionRatio position_;
  std::vector<InterpolatorPhase> phases_;
  // Input samples from stream index history_first_ onwards.
  std::vector<double> history_;
  std::int64_t history_first_ = 0;
  // Input samples received so far.
  std::int64_t input_count_ = 0;
  // Next output sample to emit.
  std::int64_t next_output_ = 0;
};

}  // namespace ld_creator
