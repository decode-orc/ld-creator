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
#include <optional>
#include <vector>

#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"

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

bool NeedsMultiTrackReadout(const ProjectConfig& config) {
  return config.optical_readout.adjacent_tracks == AdjacentTracks::kRecorded ||
         config.disc_replicator.noise_cnr_db.has_value();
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

LinearOpticalReadout::LinearOpticalReadout(const ReadoutTransferModel& model,
                                           double contrast,
                                           const ISpotTrajectory* trajectory,
                                           ReadoutExtent extent)
    : contrast_(contrast),
      dc_gain_(DcGainOf(model)),
      response_(MakeReadoutEdgeResponse(model)),
      renderer_(&response_, trajectory, contrast_, extent, dc_gain_) {}

void LinearOpticalReadout::Process(const ScanBlock& input,
                                   ReadoutBlock* output) {
  renderer_.Process(input, &output->photocurrent);
  output->scan = input;
}

void LinearOpticalReadout::Finish(ReadoutBlock* output) {
  renderer_.Finish(&output->photocurrent);
  output->scan = ScanBlock{};
}

MultiTrackOpticalReadout::MultiTrackOpticalReadout(
    const ProjectConfig& config, const CuttingTrajectory* cutting,
    const ISpotTrajectory* trajectory, ReadoutExtent extent)
    : contrast_(ReadoutContrastFor(config)),
      renderer_(BuildTracks(config), cutting, trajectory, contrast_, extent,
                BuildNoise(config)) {}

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
    const ProjectConfig& config) {
  const std::optional<double> cnr = config.disc_replicator.noise_cnr_db;
  if (!cnr) {
    return std::nullopt;
  }
  // Roughness is read by the spot as it is, whatever the pits' shape.
  const ReadoutTransferModel model(
      config.optical_readout.numerical_aperture,
      config.optical_readout.rim_intensity, std::nullopt,
      ReadoutAberration::FromConfig(config.playback_mechanics));
  noise_kernel_.emplace(MakeRoughnessKernel(model));
  return SurfaceNoise{
      .kernel = &*noise_kernel_,
      .scale = std::sqrt(RoughnessDensity(*cnr) * kNoiseGridSpacingM),
      .seed = static_cast<std::uint64_t>(config.disc_replicator.seed)};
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

}  // namespace ld_creator
