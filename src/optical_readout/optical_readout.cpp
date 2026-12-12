/*
 * File:        optical_readout.cpp
 * Module:      optical_readout
 * Purpose:     S11: the detector photocurrent as the spot scans the pits
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/optical_readout.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "ld_creator/dsp/parallel_for.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/readout_transfer.h"

namespace ld_creator {

namespace {

// The readout's DC gain G₀ = H(0): exactly 1 for the reference stripes.
double DcGainOf(const ReadoutTransferModel& model) {
  return model.IsReference() ? 1.0 : model(0.0).re;
}

}  // namespace

// µm → m.
constexpr double kMetresPerUm = 1e-6;

ReadoutTransferModel ReadoutModelFor(const ProjectConfig& config, int turns) {
  // The pit track's centre across the track, relative to the spot and
  // positive outward: the neighbours sit a pitch away, and a tracking
  // offset δ moves the spot by δ (S11 note, "Adjacent tracks").
  const double offset_m =
      ((static_cast<double>(turns) * config.disc_cutter.track_pitch_um) -
       config.playback_mechanics.tracking_offset_um) *
      kMetresPerUm;
  return {config.optical_readout.numerical_aperture,
          config.optical_readout.rim_intensity,
          PitCrossSectionFromConfig(config.disc_replicator),
          ReadoutAberration::FromConfig(config.playback_mechanics), offset_m};
}

namespace {

// The run's SurfaceNoise (S11 note, "Disc noise"): the disc's own noise at
// `cnr`, if set, and the rot's from `rot`, if any, built into `rot_noise`.
SurfaceNoise SurfaceNoiseWithRot(const ProjectConfig& config,
                                 const std::optional<double>& cnr,
                                 const EdgeResponseTable* kernel,
                                 const CuttingTrajectory* cutting,
                                 const RotMap* rot,
                                 std::optional<RotNoise>* rot_noise) {
  SurfaceNoise noise{
      .kernel = kernel,
      .scale =
          cnr ? std::sqrt(RoughnessDensity(*cnr) * kNoiseGridSpacingM) : 1.0,
      .seed = static_cast<std::uint64_t>(config.disc_replicator.seed),
      .base = cnr.has_value()};
  if (rot != nullptr && config.disc_replicator.defects) {
    rot_noise->emplace(rot, *cutting, noise.scale,
                       RotNoiseSeed(config.disc_replicator.defects->seed));
    noise.rot = &**rot_noise;
  }
  return noise;
}

}  // namespace

bool NeedsMultiTrackReadout(const ProjectConfig& config) {
  return config.optical_readout.adjacent_tracks == AdjacentTracks::kRecorded ||
         config.disc_replicator.noise_cnr_db.has_value() ||
         HasRot(config.disc_replicator);
}

double ReadoutContrastFor(const ProjectConfig& config) {
  if (const std::optional<PitCrossSection> pit =
          PitCrossSectionFromConfig(config.disc_replicator)) {
    return PitDepthContrast(pit->floor_phase_rad);
  }
  assert(config.optical_readout.hfmi.has_value());
  return PitContrast(config.optical_readout.hfmi.value_or(0.0),
                     config.optical_readout.numerical_aperture,
                     config.optical_readout.rim_intensity);
}

LinearOpticalReadout::LinearOpticalReadout(const OpticalReadoutConfig& config,
                                           const ISpotTrajectory* trajectory,
                                           ReadoutExtent extent)
    : contrast_(PitContrast(config.hfmi.value_or(0.0),
                            config.numerical_aperture, config.rim_intensity)),
      dc_gain_(1.0),
      response_(MakeReadoutEdgeResponse(config.numerical_aperture,
                                        config.rim_intensity)),
      renderer_(&response_, trajectory, contrast_, extent) {
  assert(config.hfmi.has_value());
}

LinearOpticalReadout::LinearOpticalReadout(
    const ReadoutTransferModel& model, double contrast,
    const ISpotTrajectory* trajectory, ReadoutExtent extent,
    const DefectReflectivity* reflectivity, unsigned int threads)
    : contrast_(contrast),
      dc_gain_(DcGainOf(model)),
      response_(MakeReadoutEdgeResponse(model)),
      renderer_(&response_, trajectory, contrast_, extent, dc_gain_,
                reflectivity, threads) {}

void LinearOpticalReadout::Process(const ScanBlock& input,
                                   ReadoutBlock* output) {
  renderer_.Process(input, &output->photocurrent);
  output->scan = input;
}

void LinearOpticalReadout::Finish(ReadoutBlock* output) {
  renderer_.Finish(&output->photocurrent);
  output->scan = ScanBlock{};
}

bool LinearOpticalReadout::Drain(ReadoutBlock* output) {
  output->scan = ScanBlock{};
  return renderer_.Drain(&output->photocurrent);
}

MultiTrackOpticalReadout::MultiTrackOpticalReadout(
    const ProjectConfig& config, const CuttingTrajectory* cutting,
    const ISpotTrajectory* trajectory, ReadoutExtent extent,
    const DefectReflectivity* reflectivity, unsigned int threads,
    const PlaybackSchedule* schedule, const RotMap* rot)
    : contrast_(ReadoutContrastFor(config)),
      renderer_(BuildTracks(config), cutting, trajectory, contrast_, extent,
                BuildNoise(config, cutting, rot), reflectivity, threads) {
  if (schedule != nullptr && schedule->HasTrackingSpans()) {
    renderer_.SetTracking(BuildTrackingNodes(config, *schedule, threads));
  }
}

LinearTrackingNodes MultiTrackOpticalReadout::BuildTrackingNodes(
    const ProjectConfig& config, const PlaybackSchedule& schedule,
    unsigned int threads) {
  LinearTrackingNodes nodes{
      .geometry = TrackingGeometryFor(config, schedule),
      // The mean level a static spot reads.
      .no_signal_level = 1.0 - (0.5 * contrast_ * dc_gain_)};
  const std::vector<int> turns = {0, -1, 1};
  // Every (node, track) model, offsets first, then focus errors.
  std::vector<ReadoutTransferModel> models;
  for (std::size_t i = 0; i < nodes.geometry.offset_grid.count; ++i) {
    const ProjectConfig node =
        OffsetNodeConfig(config, nodes.geometry.offset_grid.ValueAt(i));
    for (const int turn : turns) {
      models.push_back(ReadoutModelFor(node, turn));
    }
  }
  for (std::size_t i = 0; i < nodes.geometry.focus_grid.count; ++i) {
    const ProjectConfig node =
        FocusNodeConfig(config, nodes.geometry.focus_grid.ValueAt(i));
    for (const int turn : turns) {
      models.push_back(ReadoutModelFor(node, turn));
    }
  }
  node_responses_.resize(models.size());
  ParallelForInterleaved(
      threads, models.size(), [&](std::size_t /*worker*/, std::size_t k) {
        node_responses_[k] = std::make_unique<EdgeResponseTable>(
            MakeReadoutEdgeResponse(models[k]));
      });
  std::size_t k = 0;
  for (auto* grid : {&nodes.offset_nodes, &nodes.focus_nodes}) {
    const std::size_t count = grid == &nodes.offset_nodes
                                  ? nodes.geometry.offset_grid.count
                                  : nodes.geometry.focus_grid.count;
    for (std::size_t i = 0; i < count; ++i) {
      std::vector<ReadTrack> tracks;
      for (const int turn : turns) {
        tracks.push_back({.response = node_responses_[k].get(),
                          .turns = turn,
                          .dc_gain = DcGainOf(models[k])});
        ++k;
      }
      grid->push_back(std::move(tracks));
    }
  }
  return nodes;
}

std::vector<ReadTrack> MultiTrackOpticalReadout::BuildTracks(
    const ProjectConfig& config) {
  std::vector<int> turns = {0};
  if (config.optical_readout.adjacent_tracks == AdjacentTracks::kRecorded) {
    turns = {0, -1, 1};
  }
  responses_.reserve(turns.size());
  std::vector<ReadTrack> tracks;
  for (const int turn : turns) {
    const ReadoutTransferModel model = ReadoutModelFor(config, turn);
    responses_.push_back(MakeReadoutEdgeResponse(model));
    const double gain = DcGainOf(model);
    dc_gain_ += gain;
    tracks.push_back(
        {.response = &responses_.back(), .turns = turn, .dc_gain = gain});
  }
  return tracks;
}

std::optional<SurfaceNoise> MultiTrackOpticalReadout::BuildNoise(
    const ProjectConfig& config, const CuttingTrajectory* cutting,
    const RotMap* rot) {
  const std::optional<double> cnr = config.disc_replicator.noise_cnr_db;
  if (!cnr && rot == nullptr) {
    return std::nullopt;
  }
  // Roughness is read by the spot as it is, whatever the pits' shape.
  const ReadoutTransferModel model(
      config.optical_readout.numerical_aperture,
      config.optical_readout.rim_intensity, std::nullopt,
      ReadoutAberration::FromConfig(config.playback_mechanics));
  noise_kernel_.emplace(MakeRoughnessKernel(model));
  return SurfaceNoiseWithRot(config, cnr, &*noise_kernel_, cutting, rot,
                             &rot_noise_);
}

namespace {

// The revolutions read: the followed track, and its neighbours when
// recorded.
std::vector<int> ReadTurns(const ProjectConfig& config) {
  if (config.optical_readout.adjacent_tracks == AdjacentTracks::kRecorded) {
    return {0, -1, 1};
  }
  return {0};
}

}  // namespace

PhasePitPupilField PhasePitFieldFor(const ProjectConfig& config) {
  const std::optional<PitCrossSection> pit =
      PitCrossSectionFromConfig(config.disc_replicator);
  assert(pit.has_value());
  std::vector<double> offsets;
  for (const int turn : ReadTurns(config)) {
    // As ReadoutModelFor: the track's centre relative to the spot.
    offsets.push_back(
        ((static_cast<double>(turn) * config.disc_cutter.track_pitch_um) -
         config.playback_mechanics.tracking_offset_um) *
        kMetresPerUm);
  }
  return {
      {.numerical_aperture = config.optical_readout.numerical_aperture,
       .rim_intensity = config.optical_readout.rim_intensity,
       .pit = pit.value_or(PitCrossSection{}),
       .aberration = ReadoutAberration::FromConfig(config.playback_mechanics)},
      offsets};
}

PhasePitOpticalReadout::PhasePitOpticalReadout(
    const ProjectConfig& config, const CuttingTrajectory* cutting,
    const ISpotTrajectory* trajectory, ReadoutExtent extent,
    unsigned int threads, const DefectReflectivity* reflectivity,
    const PlaybackSchedule* schedule, const RotMap* rot)
    : field_(PhasePitFieldFor(config)),
      spectra_(BuildPhasePitSpectra(field_, threads)),
      mean_level_(
          PhasePitPeriodicResponse(field_, kHfmiReferenceFrequencyPerM).mean),
      renderer_(BuildTracks(config), spectra_.modes.size(), spectra_.contrast,
                cutting, trajectory, extent, BuildNoise(config, cutting, rot),
                threads, reflectivity) {
  if (schedule != nullptr && schedule->HasTrackingSpans()) {
    renderer_.SetTracking(BuildTrackingNodes(config, *schedule, threads));
  }
}

PhasePitTrackingNodes PhasePitOpticalReadout::BuildTrackingNodes(
    const ProjectConfig& config, const PlaybackSchedule& schedule,
    unsigned int threads) {
  PhasePitTrackingNodes nodes{
      .geometry = TrackingGeometryFor(config, schedule),
      // The mean level the static spot reads (MeanLevel()).
      .no_signal_level = mean_level_};
  const std::vector<int> turns = ReadTurns(config);
  const ReadoutNodeGrid& offsets = nodes.geometry.offset_grid;
  const ReadoutNodeGrid& focus = nodes.geometry.focus_grid;
  const std::size_t count = offsets.count + focus.count;
  // Each node is built on one worker (its spectra single-threaded), so the
  // nodes, not the quadrature, are shared over the threads.
  std::vector<std::size_t> mode_counts(count);
  node_kernels_.resize(count * turns.size());
  ParallelForInterleaved(
      threads, count, [&](std::size_t /*worker*/, std::size_t i) {
        const ProjectConfig node =
            i < offsets.count
                ? OffsetNodeConfig(config, offsets.ValueAt(i))
                : FocusNodeConfig(config, focus.ValueAt(i - offsets.count));
        const PhasePitSpectra spectra =
            BuildPhasePitSpectra(PhasePitFieldFor(node), 1);
        mode_counts[i] = spectra.modes.size();
        for (std::size_t k = 0; k < turns.size(); ++k) {
          node_kernels_[(i * turns.size()) + k] =
              std::make_unique<PhasePitTrackKernels>(
                  MakePhasePitTrackKernels(spectra, k));
        }
      });
  for (std::size_t i = 0; i < count; ++i) {
    std::vector<PhasePitTrack> tracks;
    for (std::size_t k = 0; k < turns.size(); ++k) {
      const PhasePitTrackKernels& kernels =
          *node_kernels_[(i * turns.size()) + k];
      tracks.push_back({.bank = &kernels.bank,
                        .mode_of = kernels.mode_of,
                        .mean = kernels.mean,
                        .turns = turns[k]});
    }
    const bool offset = i < offsets.count;
    (offset ? nodes.offset_nodes : nodes.focus_nodes)
        .push_back(std::move(tracks));
    (offset ? nodes.offset_mode_counts : nodes.focus_mode_counts)
        .push_back(mode_counts[i]);
  }
  return nodes;
}

std::vector<PhasePitTrack> PhasePitOpticalReadout::BuildTracks(
    const ProjectConfig& config) {
  const std::vector<int> turns = ReadTurns(config);
  kernels_.reserve(turns.size());
  std::vector<PhasePitTrack> tracks;
  for (std::size_t k = 0; k < turns.size(); ++k) {
    kernels_.push_back(MakePhasePitTrackKernels(spectra_, k));
    const PhasePitTrackKernels& kernels = kernels_.back();
    tracks.push_back({.bank = &kernels.bank,
                      .mode_of = kernels.mode_of,
                      .mean = kernels.mean,
                      .turns = turns[k]});
  }
  return tracks;
}

std::optional<SurfaceNoise> PhasePitOpticalReadout::BuildNoise(
    const ProjectConfig& config, const CuttingTrajectory* cutting,
    const RotMap* rot) {
  const std::optional<double> cnr = config.disc_replicator.noise_cnr_db;
  if (!cnr && rot == nullptr) {
    return std::nullopt;
  }
  // As MultiTrackOpticalReadout: the roughness through the run's optics,
  // added to the photocurrent (S11 note, "Phase-pit readout").
  const ReadoutTransferModel model(
      config.optical_readout.numerical_aperture,
      config.optical_readout.rim_intensity, std::nullopt,
      ReadoutAberration::FromConfig(config.playback_mechanics));
  noise_kernel_.emplace(MakeRoughnessKernel(model));
  return SurfaceNoiseWithRot(config, cnr, &*noise_kernel_, cutting, rot,
                             &rot_noise_);
}

void PhasePitOpticalReadout::Process(const ScanBlock& input,
                                     ReadoutBlock* output) {
  renderer_.Process(input, &output->photocurrent);
  output->scan = input;
}

void PhasePitOpticalReadout::Finish(ReadoutBlock* output) {
  renderer_.Finish(&output->photocurrent);
  output->scan = ScanBlock{};
}

bool PhasePitOpticalReadout::Drain(ReadoutBlock* output) {
  output->scan = ScanBlock{};
  return renderer_.Drain(&output->photocurrent);
}

void MultiTrackOpticalReadout::Process(const ScanBlock& input,
                                       ReadoutBlock* output) {
  renderer_.Process(input, &output->photocurrent);
  output->scan = input;
}

void MultiTrackOpticalReadout::Finish(ReadoutBlock* output) {
  renderer_.Finish(&output->photocurrent);
  output->scan = ScanBlock{};
}

bool MultiTrackOpticalReadout::Drain(ReadoutBlock* output) {
  output->scan = ScanBlock{};
  return renderer_.Drain(&output->photocurrent);
}

}  // namespace ld_creator
