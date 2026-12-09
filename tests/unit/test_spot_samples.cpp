/*
 * File:        test_spot_samples.cpp
 * Module:      tests
 * Purpose:     Unit tests for the readout samples' spot positions
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/spot_samples.h"
#include "ld_creator/playback_mechanics/playback_mechanics.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

PlaybackMechanicsConfig Spectrum() {
  PlaybackMechanicsConfig config;
  config.eccentricity_um = 45.0;
  config.time_base.rotation_harmonics = {
      {.order = 1, .us_pp = 0.2, .us_pp_per_mm = 0.0, .phase_deg = 0.0}};
  config.time_base.wander = {.ns_rms = 20.0, .seed = 3};
  return config;
}

// Every value is the trajectory's own ArcLengthAt of the sample's time,
// bit for bit, whatever the thread count and the order of reads: forward
// one at a time, across the end of a run, back into an earlier run, and
// up to the last sample.
TEST(SpotSamplesTest, ValuesAreTheTrajectorysForAnyThreadsAndReadOrder) {
  const CuttingTrajectory cutting({.format = DiscFormat::kCav,
                                   .start_radius_mm = 55.0,
                                   .track_pitch_um = 1.6667,
                                   .linear_velocity_m_s = std::nullopt},
                                  NtscTiming());
  const ImpairedSpotTrajectory trajectory(cutting, Spectrum());
  constexpr std::int64_t kRun = SpotSamples::kSamplesAhead;
  const std::int64_t count = (2 * kRun) + 1234;
  const std::vector<std::int64_t> reads = {
      0,         1,   2, kRun - 1, kRun, kRun + 1, 5, kRun + 7, (2 * kRun) + 3,
      count - 1, kRun};
  for (const unsigned int threads : {1U, 3U, 8U}) {
    SpotSamples samples(&trajectory, count, threads);
    for (const std::int64_t n : reads) {
      const double tau = static_cast<double>(n) / kReadoutRateHz;
      EXPECT_EQ(samples.At(n), trajectory.ArcLengthAt(tau))
          << "threads " << threads << ", sample " << n;
    }
  }
}

}  // namespace
}  // namespace ld_creator
