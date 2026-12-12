/*
 * File:        rot_noise.h
 * Module:      optical_readout
 * Purpose:     S11: the surface noise of the disc's laser rot, on the
 *              surface noise's grid
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/rot_map.h"
#include "ld_creator/dsp/counter_noise.h"

namespace ld_creator {

// The arc step of the rot's scale table: its local key changes by about
// 10⁻⁴ dB over it at 55 mm (0.204 dB/mm × the 0.48 µm the radius gains in
// 0.1 m of arc), 1.2·10⁻⁵ in amplitude, and less further out.
inline constexpr double kRotScaleStepM = 0.1;

// The rot's surface noise (S9 note, "Laser rot"; S11 note, "Disc noise"):
// a second roughness field, independent of the disc's own, read through the
// same kernel. On the surface noise's grid (kNoiseGridSpacingM), node j at
// arc length x_j = j·δ carries
//   v_j = w_j·g′_j,   w_j = c(r(x_j))/c_base inside a rotted span, else 0,
// with g′ = GaussianSequence(seed), c(r) = √(ρ(k(r))·δ) the scale the S9
// surface noise has at the rot's local key k(r) = RotMap::CnrDbAt(r), and
// c_base the scale the renderer multiplies by (the disc's own noise's, or 1
// without it). c is tabulated every kRotScaleStepM of arc over the map's
// interval and held within each step.
//
// Ownership: borrows `map`. Immutable; safe to share between threads.
class RotNoise {
 public:
  RotNoise(const RotMap* map, const CuttingTrajectory& cutting,
           double base_scale, std::uint64_t seed);

  // v_j. O(log spans).
  [[nodiscard]] double ValueAt(std::int64_t grid) const;

 private:
  const RotMap* map_;
  GaussianSequence values_;
  double from_m_ = 0.0;
  std::vector<double> weight_;
};

// The seed of the rot's noise for the defects' seed: a stream of its own,
// independent of the disc's surface noise. Pure function.
std::uint64_t RotNoiseSeed(std::int64_t defects_seed);

}  // namespace ld_creator
