/*
 * File:        defect_reflectivity.h
 * Module:      optical_readout
 * Purpose:     S11: the reflectivity loss of the disc's defects along the
 *              spiral
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/disc_replicator/rot_map.h"
#include "ld_creator/dsp/edge_response_table.h"

namespace ld_creator {

// The reflectivity a track keeps under the disc's defects (D2; S11 note,
// "Disc defects"):
//
//   g(x) = Π_j (1 − δ_j·w_j(x)),
//
// over the reflectivity-loss crossings j of the spiral, x the arc length
// on it. w_j = m_j ⊛ h_j is the crossing's indicator m_j = 1 on [a_j, b_j]
// smoothed along the track:
//   spot or scratch: w = Ĥ(x − a) − Ĥ(x − b), Ĥ the readout kernel's edge
//     response over its mass (the spot's line spread, MakeReadoutEdgeResponse
//     at the configured NA and rim intensity);
//   defocused: w = F(x − a) − F(x − b), F the distribution of the footprint
//     disc of radius R projected on the track,
//     F(u) = ½ + (ũ·√(1 − ũ²) + asin ũ)/π, ũ = u/R clipped to [−1, 1],
//     whose 10–90 % rise is 1.374·R.
// The product keeps overlapping defects' loss within [0, 1]. Away from
// every crossing g = 1 exactly.
//
// Laser rot's carrier loss (S9 note, "Laser rot"), when added, is one more
// factor 1 − δ(x)·w_rot(x): w_rot the rot spans smoothed by the spot's line
// spread as a spot crossing (summed over the spans in reach, at most 1), and
// δ = 1 − 10^(−L/20), L the map's LossDbAt at the spiral's radius there,
// tabulated every kRotLossStepM of arc and interpolated linearly.
//
// Construction builds the kernel table (about 0.1 s). Immutable; safe to
// share between threads. O(log n + crossings in reach) per call.
class DefectReflectivity {
 public:
  DefectReflectivity(const DefectMap& map, double numerical_aperture,
                     double rim_intensity);

  // g at arc length `arc_m`.
  [[nodiscard]] double At(double arc_m) const;

  // Adds `rot`'s carrier loss over its spans. `rot` must outlive this.
  // O((ToM − FromM)/kRotLossStepM) for the δ table.
  void AddRot(const RotMap& rot, const CuttingTrajectory& cutting);

  // True when no crossing has a reflectivity loss and no rot loss is added.
  [[nodiscard]] bool Empty() const {
    return entries_.empty() && rot_ == nullptr;
  }

 private:
  struct Entry {
    double reach_start_m;
    double reach_end_m;
    double start_m;
    double end_m;
    double depth;
    // 0 for the spot's line spread, else the footprint radius.
    double footprint_radius_m;
  };

  [[nodiscard]] double Weight(const Entry& entry, double arc_m) const;
  [[nodiscard]] double RotKept(double arc_m) const;

  EdgeResponseTable spread_;
  double inverse_mass_;
  // By reach_start_m, with the running maximum of reach_end_m.
  std::vector<Entry> entries_;
  std::vector<double> running_end_m_;
  // Rot: its map, and δ every kRotLossStepM from the map's FromM.
  const RotMap* rot_ = nullptr;
  std::vector<double> rot_delta_;
};

// The arc step of the rot loss's δ table: about 0.3 turn at 55 mm, over
// which the loss changes by about 10⁻⁵ dB.
inline constexpr double kRotLossStepM = 0.1;

}  // namespace ld_creator
