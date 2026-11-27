/*
 * File:        counter_noise.h
 * Module:      dsp
 * Purpose:     Seeded Gaussian noise addressed by sample or grid index
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>

namespace ld_creator {

// The SplitMix64 output function (Steele, Lea & Flood, "Fast splittable
// pseudorandom number generators", OOPSLA 2014): the 64-bit finaliser
// applied to the generator's state. Pure function.
std::uint64_t SplitMix64Mix(std::uint64_t state);

// A sequence of independent standard normal values, addressed by index
// rather than drawn in order, so a value depends only on (seed, index):
// never on block size, thread count or the order of evaluation (HLD §2.3;
// plan Phase 9).
//
// Value k uses the SplitMix64 stream with its state advanced to positions
// 2k + 1 and 2k + 2: with γ = 0x9E3779B97F4A7C15 and key = Mix(seed),
//   a = Mix(key + (2k + 1)·γ),  b = Mix(key + (2k + 2)·γ)  (mod 2⁶⁴),
//   u₁ = (⌊a / 2¹¹⌋ + 1)·2⁻⁵³ ∈ (0, 1],  u₂ = ⌊b / 2¹¹⌋·2⁻⁵³ ∈ [0, 1),
//   n_k = √(−2 ln u₁) · cos(2π u₂)   (Box–Muller).
// The logarithm and cosine are the portable ones (portable_math.h), so the
// value is the same on every host. Negative indices are valid (two's
// complement). Immutable; safe to share between threads.
class GaussianSequence {
 public:
  explicit GaussianSequence(std::uint64_t seed);

  [[nodiscard]] double operator()(std::int64_t index) const;

 private:
  std::uint64_t key_;
};

}  // namespace ld_creator
