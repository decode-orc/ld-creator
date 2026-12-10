/*
 * File:        edge_sum_renderer.h
 * Module:      optical_readout
 * Purpose:     Renders a pit pattern seen through a line-spread kernel
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/optical_readout/defect_reflectivity.h"
#include "ld_creator/optical_readout/spot_samples.h"
#include "ld_creator/pipeline/pit_edges.h"
#include "ld_creator/pipeline/sampled_signal.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"

namespace ld_creator {

// What the readout renders: how many samples at Fr, and where the recorded
// area ends (S11 note, "Rendering").
struct ReadoutExtent {
  // Samples n = 0 … sample_count − 1 at τ = n / Fr.
  std::int64_t sample_count = 0;
  // Arc length of the cutting position at the end of the run. The record
  // begins at arc length 0.
  double end_arc_length_m = 0.0;
};

// i(τ) = 1 − m·[½·G₀ + ∫ k(x_s(τ) − x)·d(x) dx] for a linear readout with
// kernel k (S11 note, "Rendering"), where G₀ = H(0) is the readout's DC
// gain: 1 for pits read as stripes, less for a pit narrower than the spot
// (S11 note, "Pit cross-section"). d = p − ½ is the pit pattern about its
// mean: ±½ inside the record, 0 outside it. d steps by σ = ±1 at each pit
// edge, by p₀ − ½ at the start of the record (p₀ = 1 if the first edge ends
// a pit) and by ½ − p_end at its end. With E the edge response of k,
//
//   i(τ) = 1 − m·[½·G₀ + M·d_left + Σ_window Δ_j·E(x_s(τ) − x_j)],
//
// where the window holds the steps within ±W of the spot and d_left is d
// just before it. The kernel's tail beyond ±W is omitted; the S11 note
// bounds the error (the FM pattern has no content at the low spatial
// frequencies where the tail matters).
//
// Streaming: sample n is produced once every edge up to x_s(τ_n) + W is
// known, from the D7 arc-length watermark; the rest in Finish(). Block-size
// independent: a sample's value depends only on the steps, never on when it
// is produced. O(edges within ±W) per sample.
//
// Track jumps (S11 note, "Playback events"): a step is kept while any later
// sample can read it (ISpotTrajectory::LowestArcFrom), and d just after each
// step is kept with it, so a sample after a jump back finds its window by
// binary search and its d_left from the step before. A batch of samples
// ends at a jump, and one call renders at most kMaxSamplesPerRender
// samples; Drain() renders the rest.
//
// With the disc's defects (S11 note, "Disc defects") the sample is scaled
// by the reflectivity g(x_s(τ)) the track keeps there (DefectReflectivity).
//
// Ownership: borrows `response`, `trajectory` and `reflectivity` (may be
// null: no defects), which must outlive the renderer. Thread safety: one
// caller thread at a time.
class EdgeSumRenderer {
 public:
  EdgeSumRenderer(const EdgeResponseTable* response,
                  const ISpotTrajectory* trajectory, double contrast,
                  ReadoutExtent extent, double dc_gain = 1.0,
                  const DefectReflectivity* reflectivity = nullptr,
                  unsigned int threads = 1);

  void Process(const ScanBlock& scan, PhotocurrentBlock* output);
  void Finish(PhotocurrentBlock* output);
  // More samples that are ready, after Process() or Finish() reached
  // kMaxSamplesPerRender. Returns false when there are none.
  bool Drain(PhotocurrentBlock* output);

 private:
  struct Step {
    double arc_length_m;
    double delta;
    // d just after this step.
    double after;
  };

  void Accept(const ScanBlock& scan);
  // Renders the samples whose window lies below `limit_m`, up to a jump or
  // kMaxSamplesPerRender.
  void Render(double limit_m, PhotocurrentBlock* output);
  // The index of the first step beyond `position_m`.
  [[nodiscard]] std::size_t StepAfter(double position_m) const;
  // The sample at `spot_m`, whose window starts at window_[first].
  [[nodiscard]] double SampleAt(double spot_m, std::size_t first) const;

  const EdgeResponseTable* response_;
  const ISpotTrajectory* trajectory_;
  const DefectReflectivity* reflectivity_;
  double contrast_;
  ReadoutExtent extent_;
  double mean_term_;
  unsigned int threads_;
  // x_s at each readout sample.
  SpotSamples spot_samples_;
  // The steps a later sample can read; d before window_[0] is before_.
  std::vector<Step> window_;
  double before_ = 0.0;
  // The first window step of the latest sample, and its spot.
  std::size_t first_ = 0;
  double last_spot_ = 0.0;
  bool has_last_ = false;
  // Per batch: the ready samples' spots and the index of each one's first
  // window step.
  std::vector<double> spots_;
  std::vector<std::size_t> firsts_;
  // The limit of the latest Process() or Finish(), for Drain().
  double limit_m_ = 0.0;
  bool finished_ = false;
  // The pit pattern p after the latest step: its mean, ½ (d = 0), until
  // the record starts.
  double pattern_ = 0.5;
  bool started_ = false;
  double watermark_m_ = 0.0;
  std::int64_t next_sample_ = 0;
};

}  // namespace ld_creator
