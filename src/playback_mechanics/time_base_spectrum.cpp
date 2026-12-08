/*
 * File:        time_base_spectrum.cpp
 * Module:      playback_mechanics
 * Purpose:     The seeded lines of the time-base wander
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/playback_mechanics/time_base_spectrum.h"

#include <cmath>
#include <cstdint>

#include "ld_creator/dsp/counter_noise.h"
#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

constexpr double kSecondsPerNs = 1e-9;
// SplitMix64's increment (Steele, Lea & Flood 2014), as counter_noise.cpp.
constexpr std::uint64_t kGamma = 0x9E3779B97F4A7C15ULL;
// The top 53 bits of a 64-bit word, scaled to [0, 1).
constexpr int kMantissaShift = 11;
constexpr double kTwoToMinus53 = 0x1.0p-53;
// Each line takes two draws: its frequency within the bin, then its phase.
constexpr int kDrawsPerLine = 2;

// Uniform in [0, 1) from draw `index` of the stream keyed by `key`.
double UniformDraw(std::uint64_t key, std::uint64_t index) {
  const std::uint64_t word = SplitMix64Mix(key + ((index + 1) * kGamma));
  return static_cast<double>(word >> kMantissaShift) * kTwoToMinus53;
}

}  // namespace

std::vector<WanderLine> WanderLines(const TimeBaseWanderConfig& wander) {
  std::vector<WanderLine> lines;
  if (wander.ns_rms == 0.0) {
    return lines;
  }
  const std::uint64_t key =
      SplitMix64Mix(static_cast<std::uint64_t>(wander.seed));
  const double log_low = PortableLog(wander.low_hz);
  const double log_step =
      (PortableLog(wander.high_hz) - log_low) / kWanderLineCount;
  double power = 0.0;
  lines.reserve(kWanderLineCount);
  for (int line = 0; line < kWanderLineCount; ++line) {
    const double lower = PortableExp(log_low + (line * log_step));
    const double upper = PortableExp(log_low + ((line + 1) * log_step));
    const auto draw = static_cast<std::uint64_t>(line) * kDrawsPerLine;
    const double hz = lower + (UniformDraw(key, draw) * (upper - lower));
    // a_i² ∝ S(f_i)·Δf_i with S ∝ f^−α.
    const double square =
        PortableExp(-wander.slope * PortableLog(hz)) * (upper - lower);
    power += 0.5 * square;
    lines.push_back({.hz = hz,
                     .amplitude_s = std::sqrt(square),
                     .phase_turns = UniformDraw(key, draw + 1)});
  }
  const double scale = wander.ns_rms * kSecondsPerNs / std::sqrt(power);
  for (WanderLine& line : lines) {
    line.amplitude_s *= scale;
  }
  return lines;
}

}  // namespace ld_creator
