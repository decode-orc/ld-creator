/*
 * File:        multi_track_renderer.h
 * Module:      optical_readout
 * Purpose:     Renders the photocurrent from the followed track, its
 *              neighbours and the disc's surface noise
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/counter_noise.h"
#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/optical_readout/defect_reflectivity.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/optical_readout/rot_noise.h"
#include "ld_creator/optical_readout/spot_samples.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/pipeline/pit_edges.h"
#include "ld_creator/pipeline/sampled_signal.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"

namespace ld_creator {

// One track the spot reads: the followed track (turns = 0) or a
// neighbour (turns = ∓1, inner and outer), with its edge kernel and DC
// gain G = H_k(0) (S11 note, "Adjacent tracks").
struct ReadTrack {
  const EdgeResponseTable* response = nullptr;
  int turns = 0;
  double dc_gain = 1.0;
};

// The disc's surface noise as the readout renders it (S11 note, "Disc
// noise"): n(x) = c·Σ_j v_j·k(x − j·δ) with v_j = g_j =
// GaussianSequence(seed)(j), δ = kNoiseGridSpacingM, c = √(ρ·δ) and k the
// roughness kernel, read through `kernel->Slope()`. With laser rot (S9
// note, "Laser rot"), v_j = b·g_j + RotNoise::ValueAt(j), with b = 1 when
// the disc has its own noise (`base`) and 0 without it, when c = 1.
struct SurfaceNoise {
  const EdgeResponseTable* kernel = nullptr;
  double scale = 0.0;
  std::uint64_t seed = 0;
  bool base = true;
  const RotNoise* rot = nullptr;
};

// The linear readout of a spot off the track or out of focus (S11 note,
// "Loss of tracking"): per node of each grid of `geometry`, the tracks read
// (turns 0, −1, +1 about the nearest track, each with its kernel at the
// node's offset or focus error), and the photocurrent with no signal.
// The tables the tracks point to must outlive the renderer.
struct LinearTrackingNodes {
  TrackingGeometry geometry;
  std::vector<std::vector<ReadTrack>> offset_nodes;
  std::vector<std::vector<ReadTrack>> focus_nodes;
  double no_signal_level = 0.0;
};

// The linear readout of several tracks with optional surface noise:
//
//   i(τ) = 1 − m·[½·Σ_k G_k + Σ_k (M_k·d_left,k + Σ_j Δ_j·E_k(X_k − x_j))]
//          + n(x_s(τ)),
//
// with X_k = x_s(τ) for the followed track and the arc length of the same
// disc angle on the neighbour (CuttingTrajectory::NeighbourArcLength)
// otherwise. Every track evaluates the same pit pattern d = p − ½ along the
// spiral, with the record's ends padded with its mean as in
// EdgeSumRenderer, so a neighbour outside the record adds only its mean.
// One buffer of steps is shared; it holds about two revolutions when both
// neighbours are read.
//
// Streaming: sample n is produced once every edge up to max_k X_k + W_k is
// known (one revolution ahead with the outer neighbour); the rest in
// Finish(). Block-size independent: a sample's value depends only on the
// steps and the noise's (seed, grid index), never on when it is produced.
// O(Σ_k edges within ±W_k + grid points within the noise window) per sample.
// The ready samples of a block are shared over `threads` workers
// (dsp/parallel_for.h), each summing in the order one thread would, so the
// output does not depend on their number.
//
// Track jumps (S11 note, "Playback events"): as EdgeSumRenderer, a step is
// kept while any track of a later sample can read it, d just after each
// step is kept with it, and a batch ends at a jump.
//
// With the disc's defects (S11 note, "Disc defects"), each track keeps the
// reflectivity g_k = g(X_k) (DefectReflectivity). The land's field is
// attenuated in amplitude by √g₀, as at the followed track, and track k's
// pit field by √g_k, so
//
//   i(τ) = g₀ − m·Σ_k √(g₀·g_k)·[½·G_k + M_k·d_left,k + Σ_j Δ_j·E_k(X_k − x_j)]
//          + g₀·n(x_s(τ)),
//
// which is g₀ times the defect-free sample when every g_k = g₀.
//
// Loss of tracking (S11 note, "Loss of tracking"; SetTracking): a sample
// that LinearTrackingNodes places off the track or on the focus path is
// read from the tracks j − 1, j, j + 1 about the nearest track j (their
// arc lengths CuttingTrajectory::NeighbourArcLength of x_s), with the
// kernels of the two nodes about its offset or focus error, and the two
// photocurrents blended linearly; its surface noise is that of track j at
// its own arc length. Each window is found by binary search. Beyond the
// focus limit the sample is the mean level alone.
//
// Ownership: borrows the tables, `cutting`, `trajectory` and
// `reflectivity` (may be null: no defects), which must outlive the
// renderer. Thread safety: one caller thread at a time.
class MultiTrackRenderer {
 public:
  MultiTrackRenderer(std::vector<ReadTrack> tracks,
                     const CuttingTrajectory* cutting,
                     const ISpotTrajectory* trajectory, double contrast,
                     ReadoutExtent extent, std::optional<SurfaceNoise> noise,
                     const DefectReflectivity* reflectivity = nullptr,
                     unsigned int threads = 1);

  // Adds the readout of a spot off the track or out of focus. Before the
  // first Process().
  void SetTracking(LinearTrackingNodes tracking);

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
  struct TrackState {
    ReadTrack track;
    // Absolute index of the first window step of the latest sample.
    std::int64_t next = 0;
  };

  void Accept(const ScanBlock& scan);
  void Render(double limit_m, PhotocurrentBlock* output);
  // Absolute index of the first step beyond `position_m`.
  [[nodiscard]] std::int64_t StepAfter(double position_m) const;
  // d before absolute step `index`.
  [[nodiscard]] double LeftOf(std::int64_t index) const;
  [[nodiscard]] double PositionOf(const TrackState& state, double spot_m) const;
  // Sample n of the block being rendered.
  [[nodiscard]] double SampleAt(std::size_t n) const;
  // Track t's edge sum at `position_m`, whose window starts at step `first`.
  [[nodiscard]] double TrackSum(std::size_t t, double position_m,
                                std::int64_t first) const;
  // The edge sum of `response` at `position_m`, window found by search.
  [[nodiscard]] double SumAt(const EdgeResponseTable& response,
                             double position_m) const;
  // n(spot_m) from the block's grid values.
  [[nodiscard]] double NoiseAt(double spot_m) const;
  // n(position_m) from the noise's sequence directly.
  // v_j of the surface noise's grid (SurfaceNoise): g_j, plus the rot's.
  [[nodiscard]] double NoiseValue(std::int64_t grid) const;
  [[nodiscard]] double NoiseFromSequence(double position_m) const;
  // A sample placed off the track or on the focus path.
  [[nodiscard]] double TrackingSampleAt(const NodeSample& place,
                                        double spot_m) const;
  // One node's photocurrent, without noise, about track `turn`; `kept` is
  // g at the nearest track.
  [[nodiscard]] double NodeLevel(const std::vector<ReadTrack>& tracks,
                                 std::int64_t turn, double spot_m,
                                 double kept) const;
  // The arc length beside the spot `turns` revolutions out.
  [[nodiscard]] double ArcOnTurn(double spot_m, std::int64_t turns) const;
  // Drops the steps before absolute index `keep`.
  void DropUnusedSteps(std::int64_t keep);

  std::vector<TrackState> tracks_;
  const CuttingTrajectory* cutting_;
  const ISpotTrajectory* trajectory_;
  const DefectReflectivity* reflectivity_;
  double contrast_;
  ReadoutExtent extent_;
  double mean_term_ = 0.0;
  double reach_ahead_m_ = 0.0;
  bool has_noise_;
  SurfaceNoise noise_;
  GaussianSequence noise_values_;

  std::deque<Step> steps_;
  // Absolute index of steps_.front(); d before it is before_.
  std::int64_t first_step_ = 0;
  double before_ = 0.0;
  // The followed track's spot at the latest sample.
  double last_spot_ = 0.0;
  bool has_last_ = false;
  // The limit of the latest Process() or Finish(), for Drain().
  double limit_m_ = 0.0;
  bool finished_ = false;
  // The pit pattern p after the latest step: its mean, ½ (d = 0), until
  // the record starts.
  double pattern_ = 0.5;
  bool started_ = false;
  double watermark_m_ = 0.0;
  std::int64_t next_sample_ = 0;

  unsigned int threads_;
  // x_s at each readout sample.
  SpotSamples spot_samples_;

  // Per batch: the ready samples' spots; each one's track positions and
  // the first step of each track's window (track_count per sample); and
  // the noise values g_j for j = first_grid_ … first_grid_ + size − 1.
  std::vector<double> spots_;
  std::vector<double> positions_;
  std::vector<std::int64_t> firsts_;
  std::vector<double> grid_;
  std::int64_t first_grid_ = 0;

  // Loss of tracking: the nodes, and each ready sample's place among them.
  std::optional<LinearTrackingNodes> tracking_;
  std::vector<NodeSample> places_;
};

}  // namespace ld_creator
