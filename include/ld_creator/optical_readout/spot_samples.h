/*
 * File:        spot_samples.h
 * Module:      optical_readout
 * Purpose:     The spot's arc length at each readout sample, computed ahead
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <vector>

#include "ld_creator/playback_mechanics/spot_trajectory.h"

namespace ld_creator {

// x_s(n / 80 MHz) for the readout samples n of [0, sample_count), for a
// renderer that reads them in increasing n. A read outside the samples
// held computes the run of kSamplesAhead samples from n at once, over
// `threads` threads, and keeps it for later reads, so a renderer that
// reads one sample at a time still spreads the trajectory's cost
// (O(H + W) per sample with a time-base spectrum; S10) over the threads.
// Each value is ArcLengthAt of the sample's time, the same call made one
// sample at a time: the result does not depend on the thread count or
// on the order of reads.
//
// Thread safety: one thread at a time; the trajectory may be shared.
class SpotSamples {
 public:
  SpotSamples(const ISpotTrajectory* trajectory, std::int64_t sample_count,
              unsigned int threads);

  // x_s at sample n, for 0 ≤ n < sample_count.
  [[nodiscard]] double At(std::int64_t n);

  // The samples computed together on a miss.
  static constexpr std::int64_t kSamplesAhead = 65536;

 private:
  const ISpotTrajectory* trajectory_;
  std::int64_t sample_count_;
  unsigned int threads_;
  std::int64_t first_ = 0;
  std::vector<double> values_;
};

}  // namespace ld_creator
