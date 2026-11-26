/*
 * File:        disc_cutter.h
 * Module:      disc_cutter
 * Purpose:     S8: places recorded edges on the spiral as cut pit edges
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <deque>
#include <limits>
#include <memory>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// The exposure of the resist along the track centre, normalised so that a
// long laser-on interval gives 1 (S8 note, "Cutting exposure"):
//
//   E(u) = Σ_j σ_j·Φ((u − x_j)/s) + E₀
//
// for laser edges at arc lengths x_j (σ = +1 laser on, −1 off), a Gaussian
// cutting spot of standard deviation s = FWHM/(2√(2 ln 2)) and Φ the
// standard normal distribution function. Φ is replaced by its step beyond
// ±kExposureReachSigmas·s, where 1 − Φ < 7e-16, and tabulated inside it as
// the edge response of the Gaussian at about kExposureTableSpacingM. Its
// Hermite interpolation error, (h/s)⁴·max|φ‴|/384 of the long-pit
// exposure, is 1.4e-11 at 0.6 µm FWHM and 1.8e-8 at the smallest allowed
// spot, 0.1 µm, which moves a crossing by under 2e-15 m (S8 note).
inline constexpr double kExposureReachSigmas = 8.0;
inline constexpr double kExposureTableSpacingM = 2.0e-9;

// S8 disc_cutter: D4 → D5. Each recorded edge at time t_k becomes a laser
// edge at arc length x(t_k) and radius r(t_k) on the cutting trajectory.
//
// With exposure_model perfect_step (the ideal setting) every laser edge is
// a pit edge. With gaussian_spot the pit is where E(u) exceeds the
// threshold: each laser edge k gives the crossing of E with the threshold
// between the midpoints to its neighbours, in the direction of its
// polarity, or no edge if E does not cross there (a pit or land too short
// to develop; it then vanishes with its partner). The crossing is found
// by Newton's method in the bracket, starting from the crossing of an
// isolated edge (x + s·Φ⁻¹(threshold) for a pit start), with bisection
// when a step leaves the bracket, to 1e-15 m.
//
// O(1) per edge (O(edges within the reach) with gaussian_spot). Block-size
// independent: an edge is resolved only once every laser edge that can
// affect it is known. Thread safety: one thread at a time.
class DiscCutter final : public IDiscCutter {
 public:
  explicit DiscCutter(const DiscCutterConfig& config);

  void Process(const RecordedEdgeBlock& input, PitEdgeBlock* output) override;
  void Finish(PitEdgeBlock* output) override;

  // The cutting trajectory x(t), r(t), which S10 needs (S8 note,
  // "Input/output contract").
  [[nodiscard]] const CuttingTrajectory& Trajectory() const {
    return trajectory_;
  }

 private:
  struct LaserEdge {
    double arc_length_m;
    double sign;
  };

  // Resolves pending laser edges whose neighbourhood is complete up to
  // `known_until_m`; all of them when `final`.
  void Resolve(double known_until_m, bool final, PitEdgeBlock* output);
  [[nodiscard]] double Exposure(double u) const;
  [[nodiscard]] double ExposureSlope(double u) const;
  [[nodiscard]] double Crossing(double low, double high, double start,
                                bool rising) const;
  void Emit(double arc_length_m, EdgePolarity polarity, PitEdgeBlock* output);

  CuttingTrajectory trajectory_;
  ExposureModel model_;
  double sigma_m_;
  double reach_m_;
  double threshold_;
  // gaussian_spot: Φ((u − x)/s) as a table in u − x, and the offset of an
  // isolated rising edge's crossing, s·Φ⁻¹(threshold).
  std::unique_ptr<EdgeResponseTable> cdf_;
  double rising_offset_m_ = 0.0;
  double complete_until_m_ = 0.0;

  // gaussian_spot state. `laser_` holds laser edges from the first that
  // can still reach a pending crossing; `next_` indexes the first pending
  // one. `base_` is the laser state before laser_.front().
  std::deque<LaserEdge> laser_;
  std::size_t next_ = 0;
  double base_ = 0.0;
  bool started_ = false;
  double previous_arc_m_ = -std::numeric_limits<double>::infinity();
  bool have_output_ = false;
  EdgePolarity last_polarity_ = EdgePolarity::kPitEnd;
};

}  // namespace ld_creator
