/*
 * File:        spot_samples.cpp
 * Module:      optical_readout
 * Purpose:     The spot's arc length at each readout sample, computed ahead
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/spot_samples.h"

#include <algorithm>
#include <cassert>
#include <cstddef>

#include "ld_creator/dsp/parallel_for.h"
#include "ld_creator/optical_readout/readout_kernel.h"

namespace ld_creator {

SpotSamples::SpotSamples(const ISpotTrajectory* trajectory,
                         std::int64_t sample_count, unsigned int threads)
    : trajectory_(trajectory),
      sample_count_(sample_count),
      threads_(std::max(threads, 1U)) {}

double SpotSamples::At(std::int64_t n) {
  assert(n >= 0 && n < sample_count_);
  const auto held = static_cast<std::int64_t>(values_.size());
  if (n < first_ || n >= first_ + held) {
    first_ = n;
    values_.resize(
        static_cast<std::size_t>(std::min(kSamplesAhead, sample_count_ - n)));
    ParallelForRanges(
        threads_, values_.size(), [&](std::size_t first, std::size_t end) {
          for (std::size_t k = first; k < end; ++k) {
            const double tau =
                static_cast<double>(first_ + static_cast<std::int64_t>(k)) /
                kReadoutRateHz;
            values_[k] = trajectory_->ArcLengthAt(tau);
          }
        });
  }
  return values_[static_cast<std::size_t>(n - first_)];
}

}  // namespace ld_creator
