/*
 * File:        optical_readout.h
 * Module:      optical_readout
 * Purpose:     S11: the detector photocurrent as the spot scans the pits
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/optical_readout/defect_reflectivity.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/phase_pit_renderer.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/optical_readout/rot_noise.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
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
// and thread-count independent: the samples are shared over `threads`
// workers. Ownership: borrows `trajectory`. Thread safety: one caller
// thread at a time.
class LinearOpticalReadout final : public IOpticalReadout {
 public:
  // `config.hfmi` must be set (the validator fills it).
  LinearOpticalReadout(const OpticalReadoutConfig& config,
                       const ISpotTrajectory* trajectory, ReadoutExtent extent);

  // Any transfer model, with contrast m, and the disc's defects'
  // reflectivity (null: none; borrowed).
  LinearOpticalReadout(const ReadoutTransferModel& model, double contrast,
                       const ISpotTrajectory* trajectory, ReadoutExtent extent,
                       const DefectReflectivity* reflectivity = nullptr,
                       unsigned int threads = 1);

  void Process(const ScanBlock& input, ReadoutBlock* output) override;
  void Finish(ReadoutBlock* output) override;
  bool Drain(ReadoutBlock* output) override;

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
// 0.1–0.5 s each). Block-size and thread-count independent: the samples
// are shared over `threads` workers. Ownership: borrows `cutting` and
// `trajectory`. Thread safety: one caller thread at a time.
//
// With a `schedule` whose spot leaves the track or the focus (S11 note,
// "Loss of tracking"), it also builds three kernels at every node of the
// geometry's grids (TrackingGeometryFor), shared over `threads`.
class MultiTrackOpticalReadout final : public IOpticalReadout {
 public:
  // `config` must be valid, with NeedsMultiTrackReadout() true.
  // `reflectivity`: the disc's defects (null: none; borrowed). `schedule`:
  // the playback (null: none; borrowed). `rot`: the disc's laser rot (null:
  // none; borrowed).
  MultiTrackOpticalReadout(const ProjectConfig& config,
                           const CuttingTrajectory* cutting,
                           const ISpotTrajectory* trajectory,
                           ReadoutExtent extent,
                           const DefectReflectivity* reflectivity = nullptr,
                           unsigned int threads = 1,
                           const PlaybackSchedule* schedule = nullptr,
                           const RotMap* rot = nullptr);

  void Process(const ScanBlock& input, ReadoutBlock* output) override;
  void Finish(ReadoutBlock* output) override;
  bool Drain(ReadoutBlock* output) override;

  [[nodiscard]] double Contrast() const { return contrast_; }
  [[nodiscard]] double DcGain() const { return dc_gain_; }

 private:
  // Builds responses_ and noise_kernel_, and returns the tracks to read.
  std::vector<ReadTrack> BuildTracks(const ProjectConfig& config);
  // The disc's surface noise and its rot's (`rot`: the run's rot map, null
  // without rot; borrowed), with `cutting` for the rot's radius.
  std::optional<SurfaceNoise> BuildNoise(const ProjectConfig& config,
                                         const CuttingTrajectory* cutting,
                                         const RotMap* rot);
  // Builds node_responses_ and the nodes' tracks.
  LinearTrackingNodes BuildTrackingNodes(const ProjectConfig& config,
                                         const PlaybackSchedule& schedule,
                                         unsigned int threads);

  double contrast_;
  double dc_gain_ = 0.0;
  // Fixed once built: the renderer holds pointers into them.
  std::vector<EdgeResponseTable> responses_;
  std::optional<EdgeResponseTable> noise_kernel_;
  std::optional<RotNoise> rot_noise_;
  std::vector<std::unique_ptr<EdgeResponseTable>> node_responses_;
  MultiTrackRenderer renderer_;
};

// The phase-pit field for a project: its optics, pit geometry, focus and
// tilt, and the tracks it reads (the followed track, and its neighbours
// with adjacent_tracks: recorded), each centred one pitch away less the
// tracking offset. `config` must have pit geometry.
PhasePitPupilField PhasePitFieldFor(const ProjectConfig& config);

// S11 optical_readout, phase-pit model (S11 note, "Phase-pit readout"):
// D7 → D8 rendered by PhasePitRenderer from the project's spectra, with the
// neighbouring tracks read jointly when recorded and the surface noise added
// as in MultiTrackOpticalReadout.
//
// Construction builds the spectra and kernels (a few seconds, shared over
// `threads`). Block-size and thread-count independent. Ownership: borrows
// `cutting` and `trajectory`. Thread safety: one thread at a time.
class PhasePitOpticalReadout final : public IOpticalReadout {
 public:
  // `config` must be valid, with the phase-pit model. `reflectivity`: the
  // disc's defects (null: none; borrowed). `schedule`: the playback (null:
  // none; borrowed); with a spot that leaves the track or the focus, the
  // spectra and kernels are also built at every node of its geometry (S11
  // note, "Loss of tracking").
  PhasePitOpticalReadout(const ProjectConfig& config,
                         const CuttingTrajectory* cutting,
                         const ISpotTrajectory* trajectory,
                         ReadoutExtent extent, unsigned int threads,
                         const DefectReflectivity* reflectivity = nullptr,
                         const PlaybackSchedule* schedule = nullptr,
                         const RotMap* rot = nullptr);

  void Process(const ScanBlock& input, ReadoutBlock* output) override;
  void Finish(ReadoutBlock* output) override;
  bool Drain(ReadoutBlock* output) override;

  // The photocurrent's mean for S13 (register S13.capture_mean): that of
  // 50 %-duty trains at 802 pits/mm on every track read.
  [[nodiscard]] double MeanLevel() const { return mean_level_; }
  [[nodiscard]] const PhasePitSpectra& Spectra() const { return spectra_; }

 private:
  std::vector<PhasePitTrack> BuildTracks(const ProjectConfig& config);
  // The disc's surface noise and its rot's (`rot`: the run's rot map, null
  // without rot; borrowed), with `cutting` for the rot's radius.
  std::optional<SurfaceNoise> BuildNoise(const ProjectConfig& config,
                                         const CuttingTrajectory* cutting,
                                         const RotMap* rot);
  // Builds node_kernels_ and the nodes' tracks.
  PhasePitTrackingNodes BuildTrackingNodes(const ProjectConfig& config,
                                           const PlaybackSchedule& schedule,
                                           unsigned int threads);

  PhasePitPupilField field_;
  PhasePitSpectra spectra_;
  double mean_level_;
  // Fixed once built: the renderer holds pointers into them.
  std::vector<PhasePitTrackKernels> kernels_;
  std::optional<EdgeResponseTable> noise_kernel_;
  std::optional<RotNoise> rot_noise_;
  std::vector<std::unique_ptr<PhasePitTrackKernels>> node_kernels_;
  PhasePitRenderer renderer_;
};

}  // namespace ld_creator
