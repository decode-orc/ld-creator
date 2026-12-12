/*
 * File:        rot_noise.cpp
 * Module:      optical_readout
 * Purpose:     S11: the surface noise of the disc's laser rot, on the
 *              surface noise's grid
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/rot_noise.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "ld_creator/optical_readout/readout_noise.h"

namespace ld_creator {

namespace {

// Distinguishes the rot's noise stream from the defects' draws.
constexpr std::uint64_t kRotNoiseStream = 0x526F744E6F697365ULL;

}  // namespace

std::uint64_t RotNoiseSeed(std::int64_t defects_seed) {
  return SplitMix64Mix(static_cast<std::uint64_t>(defects_seed) ^
                       kRotNoiseStream);
}

RotNoise::RotNoise(const RotMap* map, const CuttingTrajectory& cutting,
                   double base_scale, std::uint64_t seed)
    : map_(map), values_(seed), from_m_(map->FromM()) {
  const double span_m = std::max(0.0, map->ToM() - map->FromM());
  const auto steps =
      static_cast<std::size_t>(std::floor(span_m / kRotScaleStepM)) + 1;
  weight_.reserve(steps);
  for (std::size_t i = 0; i < steps; ++i) {
    const double arc_m = std::max(
        0.0, from_m_ + ((static_cast<double>(i) + 0.5) * kRotScaleStepM));
    const double radius_m =
        cutting.RadiusAt(cutting.TimeAtArcLength(std::min(arc_m, map->ToM())));
    const double scale = std::sqrt(RoughnessDensity(map->CnrDbAt(radius_m)) *
                                   kNoiseGridSpacingM);
    weight_.push_back(scale / base_scale);
  }
}

double RotNoise::ValueAt(std::int64_t grid) const {
  const double arc_m = static_cast<double>(grid) * kNoiseGridSpacingM;
  if (weight_.empty() || !map_->Contains(arc_m)) {
    return 0.0;
  }
  const auto step = static_cast<std::ptrdiff_t>(
      std::floor((arc_m - from_m_) / kRotScaleStepM));
  const auto index = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(
      step, 0, static_cast<std::ptrdiff_t>(weight_.size()) - 1));
  return weight_[index] * values_(grid);
}

}  // namespace ld_creator
