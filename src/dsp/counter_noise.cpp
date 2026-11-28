/*
 * File:        counter_noise.cpp
 * Module:      dsp
 * Purpose:     Seeded Gaussian noise addressed by sample or grid index
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/dsp/counter_noise.h"

#include <cmath>

#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

// SplitMix64's increment, the odd integer nearest 2⁶⁴/φ.
constexpr std::uint64_t kGoldenGamma = 0x9E3779B97F4A7C15ULL;

// 2⁻⁵³: a 53-bit integer times this is a double in [0, 1), exactly.
constexpr double kUnitScale = 1.0 / 9007199254740992.0;
constexpr unsigned kDropBits = 11;

// SplitMix64's finaliser, mix64 (Steele, Lea & Flood 2014; the
// "Mix13" variant of Stafford's 2011 bit mixers): three xor-shifts and two
// odd multipliers.
constexpr unsigned kMixShift1 = 30;
constexpr std::uint64_t kMixMultiplier1 = 0xBF58476D1CE4E5B9ULL;
constexpr unsigned kMixShift2 = 27;
constexpr std::uint64_t kMixMultiplier2 = 0x94D049BB133111EBULL;
constexpr unsigned kMixShift3 = 31;

}  // namespace

std::uint64_t SplitMix64Mix(std::uint64_t state) {
  std::uint64_t z = state;
  z = (z ^ (z >> kMixShift1)) * kMixMultiplier1;
  z = (z ^ (z >> kMixShift2)) * kMixMultiplier2;
  return z ^ (z >> kMixShift3);
}

GaussianSequence::GaussianSequence(std::uint64_t seed)
    : key_(SplitMix64Mix(seed)) {}

double GaussianSequence::operator()(std::int64_t index) const {
  // Unsigned arithmetic wraps modulo 2⁶⁴, as the generator's state does.
  const auto position = static_cast<std::uint64_t>(index) * 2U;
  const std::uint64_t a =
      SplitMix64Mix(key_ + ((position + 1U) * kGoldenGamma));
  const std::uint64_t b =
      SplitMix64Mix(key_ + ((position + 2U) * kGoldenGamma));
  const double u1 = static_cast<double>((a >> kDropBits) + 1U) * kUnitScale;
  const double u2 = static_cast<double>(b >> kDropBits) * kUnitScale;
  // Box–Muller (1958): √(−2 ln u₁)·cos(2π u₂) is standard normal.
  return std::sqrt(-2.0 * PortableLog(u1)) * CosTurns(u2);
}

}  // namespace ld_creator
