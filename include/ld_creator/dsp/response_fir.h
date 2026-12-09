/*
 * File:        response_fir.h
 * Module:      dsp
 * Purpose:     FIR filters designed from continuous responses, and their
 *              streaming application
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "ld_creator/dsp/complex_value.h"

namespace ld_creator {

// y[n] = Σₖ taps[k]·x[n − first_index − k].
struct FirFilter {
  std::vector<double> taps;
  std::int64_t first_index = 0;

  // Σₖ taps[k]·e^(−2πi·f·(first_index + k)/rate). O(taps).
  [[nodiscard]] ComplexValue ResponseAt(double frequency_hz,
                                        double rate_hz) const;
};

// How a continuous response is realised as an FIR at `rate_hz`: sampled at
// `transform_length` frequencies across the rate, tapered to zero between
// `taper_start_hz` and `taper_end_hz` by SmoothStepDown (so the periodic
// response is smooth and the impulse response decays fast), and
// inverse-transformed; taps are kept over the shortest span outside which
// Σ|h| is below `truncation_fraction` of the total.
//
// Default realisation (registers S12.profile_realisation,
// S13.filter_realisation, S13.filter_truncation): 2^15 response samples and
// a truncation of 1e-9 of Σ|h|; the accuracy they achieve is in those rows
// and the S12 and S13 notes.
inline constexpr std::size_t kDefaultFirTransformLength = std::size_t{1} << 15U;
inline constexpr double kDefaultFirTruncationFraction = 1e-9;

struct ResponseFirDesign {
  double rate_hz = 0.0;
  double taper_start_hz = 0.0;
  double taper_end_hz = 0.0;
  std::size_t transform_length = kDefaultFirTransformLength;
  double truncation_fraction = kDefaultFirTruncationFraction;
};

// Designs the FIR. `response(f)` is called for f = 0 … rate/2.
FirFilter DesignResponseFir(const std::function<ComplexValue(double)>& response,
                            const ResponseFirDesign& design);

// Applies an FIR to a stream that starts at sample 0, with x = 0 before it
// and after Finish(): every output depends only on the input samples, never
// on how they were split into blocks or over how many threads. The outputs
// of a block are shared over `threads` workers (parallel_for.h), each
// summed in the order one thread would. O(taps) per sample; keeps the input
// the filter still needs. Thread safety: one caller thread at a time.
class StreamingFir {
 public:
  explicit StreamingFir(FirFilter filter, unsigned int threads = 1);

  // Appends `input` and appends to `*output` every y[n] that is now final.
  void Process(std::span<const double> input, std::vector<double>* output);

  // Appends the remaining outputs, up to as many as were input.
  void Finish(std::vector<double>* output);

 private:
  void Emit(std::int64_t available_until, std::vector<double>* output);
  [[nodiscard]] double OutputAt(std::int64_t n) const;

  FirFilter filter_;
  unsigned int threads_;
  // x[history_first_ …], with x = 0 before 0.
  std::vector<double> history_;
  std::int64_t history_first_ = 0;
  std::int64_t received_ = 0;
  std::int64_t next_ = 0;
};

}  // namespace ld_creator
