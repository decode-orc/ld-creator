/*
 * File:        disc_cutter.h
 * Module:      disc_cutter
 * Purpose:     S8: places recorded edges on the spiral as cut pit edges
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <limits>
#include <memory>
#include <vector>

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

// The aperture corrector's strength k at track speed v (S8 note, "Aperture
// corrector"): the cosine equaliser 1 − 2k·cos 2πfτ has the log-slope of
// the inverse Gaussian MTF exp(2π²s²f²/v²) at its crossover f_c = 1/(4τ),
//
//   k = 4π·s²·f_c²/v²,
//
// with s the spot's standard deviation.
[[nodiscard]] double ApertureCorrectorStrength(double spot_fwhm_um,
                                               double delay_ns,
                                               double speed_m_s);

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
// With aperture_corrector cosine the laser drive P(x) (1 on, 0 off) is
// first equalised about the half-power bias and clipped at zero,
//
//   P_eq(x) = max(0, P(x) − k·(P(x − d) + P(x + d) − 1)),   d = τ·v,
//
// so that E_eq(u) = E(u) − k·(E(u − d) + E(u + d) − 1) + k·C(u), where C
// is the blurred indicator of the clipped set {P(x) = 0, P(x ± d) = 1}.
// d and k are taken at the track speed of the laser edge being resolved.
//
// O(1) per edge (O(edges within the reach) with gaussian_spot). Block-size
// independent: an edge is resolved only once every laser edge that can
// affect it is known. With gaussian_spot the crossings resolvable in one
// call are found on up to `threads` threads: each reads only the laser
// edges and the state its serial turn would see, so the edges do not
// depend on the thread count. Thread safety: one thread at a time.
class DiscCutter final : public IDiscCutter {
 public:
  DiscCutter(const DiscCutterConfig& config, const StandardTiming& timing,
             unsigned int threads);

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
    // The track speed at the edge (aperture corrector only).
    double speed_m_s;
  };

  // What the exposure of one laser edge's bracket reads: the laser edges
  // from `front` on, the laser state `base` before them, and the corrector's
  // d and k at that edge's speed (d = 0, k = 0 without it).
  struct Window {
    std::size_t front;
    double base;
    double tap_m;
    double strength;
  };

  // One laser edge to resolve: its window and bracket, and the result.
  struct Pending {
    Window window;
    std::size_t edge;
    double low;
    double high;
    bool crosses = false;
    double crossing_m = 0.0;
  };

  // Resolves pending laser edges whose neighbourhood is complete up to
  // `known_until_m`; all of them when `final`.
  void Resolve(double known_until_m, bool final, PitEdgeBlock* output);
  // Finds whether and where E crosses the threshold in one bracket.
  void Solve(Pending* pending) const;
  [[nodiscard]] double Exposure(const Window& window, double u) const;
  // E(u) and E'(u) together, as Exposure and its slope would give them.
  void ExposureAndSlope(const Window& window, double u, double* value,
                        double* slope) const;
  // The uncorrected exposure of the laser drive and its slope.
  [[nodiscard]] double DriveExposure(const Window& window, double u) const;
  [[nodiscard]] double DriveExposureSlope(const Window& window, double u) const;
  // The laser drive P(x).
  [[nodiscard]] double LaserState(const Window& window, double x) const;
  // C(u) and C'(u) of the clipped set, within the reach of u.
  void ClippedExposure(const Window& window, double u, double* value,
                       double* slope) const;
  [[nodiscard]] double Crossing(const Window& window, double low, double high,
                                double start, bool rising) const;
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
  // Aperture corrector: τ and the spot's FWHM.
  bool corrector_ = false;
  double corrector_delay_s_ = 0.0;
  double spot_fwhm_um_ = 0.0;
  unsigned int threads_;

  // gaussian_spot state. `laser_` holds laser edges from the first that
  // can still reach a pending crossing, from `front_` on (the ones before
  // it are dropped at the end of each call); `next_` indexes the first
  // pending one. `base_` is the laser state before laser_[front_].
  std::vector<LaserEdge> laser_;
  std::size_t front_ = 0;
  std::size_t next_ = 0;
  double base_ = 0.0;
  std::vector<Pending> pending_;
  bool started_ = false;
  double previous_arc_m_ = -std::numeric_limits<double>::infinity();
  bool have_output_ = false;
  EdgePolarity last_polarity_ = EdgePolarity::kPitEnd;
};

}  // namespace ld_creator
