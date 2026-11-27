/*
 * File:        optical_readout.h
 * Module:      optical_readout
 * Purpose:     S11: the detector photocurrent as the spot scans the pits
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// The readout's transfer model for a project: the configured optics, the
// pressed pit's cross-section (S9), the focus and tilt (S10) and the
// tracking offset (S10), for the track `turns` revolutions out from the one
// the spot follows (0: that track; ∓1: its inner and outer neighbours, at
// ∓ one track pitch).
ReadoutTransferModel ReadoutModelFor(const ProjectConfig& config,
                                     int turns = 0);

// Whether the project needs MultiTrackOpticalReadout: the neighbouring
// tracks recorded (crosstalk) or the disc's surface noise.
bool NeedsMultiTrackReadout(const ProjectConfig& config);

// The pit contrast m for a project (S11 note): from the configured HFMI
// for pits read as stripes, or from the pit depth with disc_replicator
// geometry (S9 note).
double ReadoutContrastFor(const ProjectConfig& config);

// S11 optical_readout, linear model: D7 → D8 at Fr = 80 MHz,
//   i(τ) = 1 − m·[½·G₀ + Σ σ_k·ESF(x_s(τ) − x_k)]
// rendered as in EdgeSumRenderer with the readout kernel
// (MakeReadoutEdgeResponse) and m from the configured HFMI or pit depth
// (S11 note). The D7 block is passed on with D8 for S12.
//
// Construction builds the edge-response table (about 0.1 s). Block-size
// independent. Ownership: borrows `trajectory`. Thread safety: one thread
// at a time.
class LinearOpticalReadout final : public IOpticalReadout {
 public:
  // `config.hfmi` must be set (the validator fills it).
  LinearOpticalReadout(const OpticalReadoutConfig& config,
                       const ISpotTrajectory* trajectory, ReadoutExtent extent);

  // Any transfer model, with contrast m.
  LinearOpticalReadout(const ReadoutTransferModel& model, double contrast,
                       const ISpotTrajectory* trajectory, ReadoutExtent extent);

  void Process(const ScanBlock& input, ReadoutBlock* output) override;
  void Finish(ReadoutBlock* output) override;

  [[nodiscard]] double Contrast() const { return contrast_; }
  [[nodiscard]] const EdgeResponseTable& Response() const { return response_; }
  [[nodiscard]] double DcGain() const { return dc_gain_; }

 private:
  double contrast_;
  double dc_gain_;
  EdgeResponseTable response_;
  EdgeSumRenderer renderer_;
};

// S11 optical_readout with the neighbouring tracks or the surface noise
// (S11 note, "Adjacent tracks" and "Disc noise"): D7 → D8 rendered by
// MultiTrackRenderer, with one edge kernel per track read and the
// roughness kernel. The DC gain is the sum of the tracks' G = H_k(0), so
// the capture's mean (S13) includes the neighbours' mean.
//
// Construction builds up to three kernels and the roughness kernel (about
// 0.1–0.5 s each). Block-size independent. Ownership: borrows `cutting` and
// `trajectory`. Thread safety: one thread at a time.
class MultiTrackOpticalReadout final : public IOpticalReadout {
 public:
  // `config` must be valid, with NeedsMultiTrackReadout() true.
  MultiTrackOpticalReadout(const ProjectConfig& config,
                           const CuttingTrajectory* cutting,
                           const ISpotTrajectory* trajectory,
                           ReadoutExtent extent);

  void Process(const ScanBlock& input, ReadoutBlock* output) override;
  void Finish(ReadoutBlock* output) override;

  [[nodiscard]] double Contrast() const { return contrast_; }
  [[nodiscard]] double DcGain() const { return dc_gain_; }

 private:
  // Builds responses_ and noise_kernel_, and returns the tracks to read.
  std::vector<ReadTrack> BuildTracks(const ProjectConfig& config);
  std::optional<SurfaceNoise> BuildNoise(const ProjectConfig& config);

  double contrast_;
  double dc_gain_ = 0.0;
  // Fixed once built: the renderer holds pointers into them.
  std::vector<EdgeResponseTable> responses_;
  std::optional<EdgeResponseTable> noise_kernel_;
  MultiTrackRenderer renderer_;
};

}  // namespace ld_creator
