/*
 * File:        phase_pit_renderer.h
 * Module:      optical_readout
 * Purpose:     S11 phase-pit readout: the photocurrent from the pit edges
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/complex_value.h"
#include "ld_creator/optical_readout/defect_reflectivity.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/spot_samples.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/pipeline/pit_edges.h"
#include "ld_creator/pipeline/sampled_signal.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"

namespace ld_creator {

// The phase-pit kernels' tables (register S11.phase_pit_rendering): spacing
// Per/8192 for the grid's period Per = kPhasePitGridPerUnit·λ/NA (7.7 nm at
// NA 0.40), integrated by Boole's rule on four sub-steps of an inverse FFT;
// window unchanged for 648 intervals (5.0 µm) and tapered by a raised cosine
// over the next 648.
inline constexpr std::size_t kPhasePitTableIntervalsPerPeriod = 8192;
inline constexpr std::size_t kPhasePitTableSubsteps = 4;
inline constexpr std::size_t kPhasePitWindowCoreIntervals = 648;
inline constexpr std::size_t kPhasePitWindowTaperIntervals = 648;

// The kernels' table and window. The model uses the defaults above; other
// values serve convergence studies only (scripts/phase_pit_convergence.cpp).
// The inverse FFT has kPhasePitTableSubsteps·intervals_per_period points (a
// power of two), and the window, 2·(core + taper) intervals, must fit in it.
struct PhasePitKernelSettings {
  std::size_t intervals_per_period = kPhasePitTableIntervalsPerPeriod;
  std::size_t window_core_intervals = kPhasePitWindowCoreIntervals;
  std::size_t window_taper_intervals = kPhasePitWindowTaperIntervals;
};

// The edge responses E_q(u) = ∫_{−W}^{u} k_q of several complex kernels on
// one table, read together: one position gives the cubic Hermite basis once
// for every kernel. Per node the table holds, for every kernel, the real and
// imaginary values and slopes as four runs of K doubles, so a read touches
// two contiguous blocks. Immutable after construction; safe to share
// between threads.
class ComplexEdgeResponseBank {
 public:
  // `kernels[q][j]` is kernel q at u = −W + j·h/kPhasePitTableSubsteps,
  // j = 0 … 2·kPhasePitTableSubsteps·N, already windowed to zero at ±W,
  // with W = N·h.
  ComplexEdgeResponseBank(const std::vector<std::vector<ComplexValue>>& kernels,
                          std::size_t intervals_per_side, double spacing);

  [[nodiscard]] std::size_t KernelCount() const { return count_; }
  [[nodiscard]] double HalfWidth() const { return half_width_; }
  // M_q = E_q(W) = ∫ k_q.
  [[nodiscard]] ComplexValue Mass(std::size_t q) const { return mass_[q]; }
  // E_q(u) for one kernel (tests and checks). O(1).
  [[nodiscard]] ComplexValue Response(std::size_t q, double u) const;
  // re[q] += delta·Re E_q(u) and im[q] += delta·Im E_q(u) for every kernel,
  // for −W < u < W. O(K).
  void Accumulate(double u, double delta, double* re, double* im) const;

 private:
  std::size_t count_;
  double half_width_;
  double spacing_;
  double inverse_spacing_;
  std::size_t last_interval_;
  std::vector<ComplexValue> mass_;
  // Node i's block at 4K·i: Re E, Im E, Re k, Im k, each K long.
  std::vector<double> table_;
};

// One track the phase-pit readout reads: kernel 0 of `bank` is the linear
// kernel h_k, and kernel q ≥ 1 is track k's part of mode mode_of[q]. `mean`
// is ½ times each kernel's transform at 0: the far field's reading of the
// pattern's mean ½ (S11 note, "Rendering").
struct PhasePitTrack {
  const ComplexEdgeResponseBank* bank = nullptr;
  std::vector<std::size_t> mode_of;
  std::vector<ComplexValue> mean;
  int turns = 0;
};

// Track k's kernels from the spectra: kernel 0 the linear kernel h_k, then
// track k's part of each kept mode. Each is the windowed inverse transform
// ℓ(u) = Δf·Σ_m L_m·e^{2πi·f_m·u} on the sub-steps (one inverse FFT of
// settings.intervals_per_period·kPhasePitTableSubsteps points, exact for
// the grid's period), windowed as above.
struct PhasePitTrackKernels {
  ComplexEdgeResponseBank bank;
  std::vector<std::size_t> mode_of;
  std::vector<ComplexValue> mean;
};
PhasePitTrackKernels MakePhasePitTrackKernels(
    const PhasePitSpectra& spectra, std::size_t track,
    const PhasePitKernelSettings& settings = {});

// The phase-pit readout of a spot off the track or out of focus (S11 note,
// "Loss of tracking"): per node of each grid of `geometry`, the tracks read
// (turns 0, −1, +1 about the nearest track, with the kernels of the node's
// joint modes) and its mode count, and the photocurrent with no signal.
// The banks the tracks point to must outlive the renderer.
struct PhasePitTrackingNodes {
  TrackingGeometry geometry;
  std::vector<std::vector<PhasePitTrack>> offset_nodes;
  std::vector<std::size_t> offset_mode_counts;
  std::vector<std::vector<PhasePitTrack>> focus_nodes;
  std::vector<std::size_t> focus_mode_counts;
  double no_signal_level = 0.0;
};

// The phase-pit photocurrent (S11 note, "Phase-pit readout"):
//
//   i(τ) = 1 + 2·Re[c·Σ_k u_k,0] + |c|²·Σ_j |Σ_k u_k,j|² + n(x_s(τ)),
//   u_k,q = mean_q + M_q·d_left,k + Σ_window Δ_i·E_q(X_k − x_i),
//
// with c = e^{iφ} − 1, X_k the arc length beside the spot on track k (the
// spot's own for the followed track, CuttingTrajectory::NeighbourArcLength
// for a neighbour), d the pit pattern about its mean as in EdgeSumRenderer
// (the record's ends padded with the mean), and n the surface noise as in
// MultiTrackRenderer.
//
// Streaming: a sample is produced once every edge up to max_k X_k + W is
// known; the rest in Finish(). Each sample is computed from the stored steps
// alone, so the ready samples are shared out over `threads` and the output
// depends on neither the block size nor the thread count. O(Σ_k edges in
// ±W × kernels of k) per sample.
//
// With the disc's defects (S11 note, "Disc defects"), track k keeps the
// reflectivity g_k = g(X_k) (DefectReflectivity): the land's field is
// attenuated in amplitude by √g₀ and track k's pit field by √g_k, so
//
//   i(τ) = g₀ + 2·Re[c·Σ_k √(g₀·g_k)·u_k,0]
//          + |c|²·Σ_j |Σ_k √g_k·u_k,j|² + g₀·n(x_s(τ)),
//
// which is g₀ times the defect-free sample when every g_k = g₀.
//
// Loss of tracking (SetTracking): as MultiTrackRenderer, a sample off the
// track or on the focus path reads the tracks about the nearest one with
// the two nodes about its offset or focus error, blended linearly.
//
// Ownership: borrows the banks, `cutting`, `trajectory`, the noise kernel
// and `reflectivity` (may be null: no defects), which must outlive the
// renderer. Thread safety: one thread calls Process and Finish; they use
// the worker threads internally.
class PhasePitRenderer {
 public:
  PhasePitRenderer(std::vector<PhasePitTrack> tracks, std::size_t mode_count,
                   ComplexValue contrast, const CuttingTrajectory* cutting,
                   const ISpotTrajectory* trajectory, ReadoutExtent extent,
                   std::optional<SurfaceNoise> noise, unsigned int threads,
                   const DefectReflectivity* reflectivity = nullptr);

  // Adds the readout of a spot off the track or out of focus. Before the
  // first Process().
  void SetTracking(PhasePitTrackingNodes tracking);

  void Process(const ScanBlock& scan, PhotocurrentBlock* output);
  void Finish(PhotocurrentBlock* output);
  // As EdgeSumRenderer::Drain.
  bool Drain(PhotocurrentBlock* output);

 private:
  struct Step {
    double arc_length_m;
    double delta;
    // d just after this step.
    double after;
  };
  // Per-thread work space: kernel and mode sums.
  struct Scratch {
    std::vector<double> re;
    std::vector<double> im;
    std::vector<double> mode_re;
    std::vector<double> mode_im;
  };

  // re[q] and im[q] of track `track` at `position_m`: M_q·d_left plus the
  // window's sum.
  void TrackSums(const PhasePitTrack& track, double position_m, double* re,
                 double* im) const;
  // The photocurrent without noise of `tracks` (with `mode_count` modes)
  // about track `turn`; `kept` is g at the nearest track.
  [[nodiscard]] double NodeLevel(const std::vector<PhasePitTrack>& tracks,
                                 std::size_t mode_count, std::int64_t turn,
                                 double spot_m, double kept,
                                 Scratch* scratch) const;
  // A sample placed off the track or on the focus path.
  [[nodiscard]] double TrackingSampleAt(const NodeSample& place, double spot_m,
                                        Scratch* scratch) const;
  [[nodiscard]] double ArcOnTurn(double spot_m, std::int64_t turns) const;
  // n(position_m) from the noise's sequence directly.
  // v_j of the surface noise's grid (SurfaceNoise): g_j, plus the rot's.
  [[nodiscard]] double NoiseValue(std::int64_t grid) const;
  [[nodiscard]] double NoiseFromSequence(double position_m) const;

  void Accept(const ScanBlock& scan);
  void Render(double limit_m, PhotocurrentBlock* output);
  [[nodiscard]] double PositionOf(const PhasePitTrack& track,
                                  double spot_m) const;
  // Index (absolute) of the first step beyond `position_m` − W.
  [[nodiscard]] std::int64_t WindowStart(double position_m) const;
  [[nodiscard]] double SampleAt(const double* positions, double spot_m,
                                const std::vector<double>& noise_values,
                                std::int64_t first_grid, double* re, double* im,
                                double* mode_re, double* mode_im) const;
  void DropUnusedSteps(std::int64_t keep_from);

  std::vector<PhasePitTrack> tracks_;
  std::size_t mode_count_;
  ComplexValue contrast_;
  double contrast_power_;
  const CuttingTrajectory* cutting_;
  const ISpotTrajectory* trajectory_;
  const DefectReflectivity* reflectivity_;
  ReadoutExtent extent_;
  double half_width_;
  std::size_t widest_bank_ = 0;
  bool has_noise_;
  SurfaceNoise noise_;
  GaussianSequence noise_values_;
  unsigned int threads_;
  // x_s at each readout sample.
  SpotSamples spot_samples_;
  std::vector<Step> steps_;
  // Absolute index of steps_.front(); d before it is `before_`.
  std::int64_t first_step_ = 0;
  double before_ = 0.0;
  // The pit pattern p after the latest step: its mean, ½ (d = 0), until
  // the record starts.
  double pattern_ = 0.5;
  bool started_ = false;
  double watermark_m_ = 0.0;
  std::int64_t next_sample_ = 0;
  // The limit of the latest Process() or Finish(), for Drain().
  double limit_m_ = 0.0;
  bool finished_ = false;
  // Loss of tracking, and the most modes any node has.
  std::optional<PhasePitTrackingNodes> tracking_;
  std::size_t widest_modes_ = 0;
};

}  // namespace ld_creator
