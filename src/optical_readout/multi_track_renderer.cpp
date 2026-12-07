/*
 * File:        multi_track_renderer.cpp
 * Module:      optical_readout
 * Purpose:     Renders the photocurrent from the followed track, its
 *              neighbours and the disc's surface noise
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/multi_track_renderer.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <utility>

#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"

namespace ld_creator {

namespace {

// As EdgeSumRenderer: covers rounding in the watermark's conversion.
constexpr double kWatermarkMarginM = 1.0e-9;

// p = ½ + d: d is +½ on a pit and −½ on land.
constexpr double kPatternMean = 0.5;

}  // namespace

MultiTrackRenderer::MultiTrackRenderer(std::vector<ReadTrack> tracks,
                                       const CuttingTrajectory* cutting,
                                       const ISpotTrajectory* trajectory,
                                       double contrast, ReadoutExtent extent,
                                       std::optional<SurfaceNoise> noise,
                                       const DefectReflectivity* reflectivity)
    : cutting_(cutting),
      trajectory_(trajectory),
      reflectivity_(reflectivity),
      contrast_(contrast),
      extent_(extent),
      has_noise_(noise.has_value()),
      noise_(noise.value_or(SurfaceNoise{})),
      noise_values_(noise_.seed) {
  assert(cutting_ != nullptr);
  assert(trajectory_ != nullptr);
  assert(!tracks.empty());
  for (const ReadTrack& track : tracks) {
    assert(track.response != nullptr);
    tracks_.push_back({.track = track});
    mean_term_ += kPatternMean * track.dc_gain;
  }
  assert(!has_noise_ || noise_.kernel != nullptr);
}

void MultiTrackRenderer::Accept(const ScanBlock& scan) {
  for (const PitEdge& edge : scan.edges) {
    if (!started_) {
      // As EdgeSumRenderer: the pattern before the first edge is the state
      // that edge leaves, and the record starts at arc length 0.
      const double first_state =
          edge.polarity == EdgePolarity::kPitEnd ? 1.0 : 0.0;
      steps_.push_back({.arc_length_m = std::min(0.0, edge.arc_length_m),
                        .delta = first_state - kPatternMean});
      pattern_ = first_state;
      started_ = true;
    }
    const double delta = edge.polarity == EdgePolarity::kPitStart ? 1.0 : -1.0;
    assert(steps_.empty() || edge.arc_length_m >= steps_.back().arc_length_m);
    steps_.push_back({.arc_length_m = edge.arc_length_m, .delta = delta});
    pattern_ += delta;
  }
  watermark_m_ =
      std::max(watermark_m_, trajectory_->ArcLengthAt(scan.complete_until_s));
}

void MultiTrackRenderer::Process(const ScanBlock& scan,
                                 PhotocurrentBlock* output) {
  Accept(scan);
  output->first_sample = next_sample_;
  output->level.clear();
  if (!started_) {
    return;
  }
  Render(std::min(watermark_m_, extent_.end_arc_length_m) - kWatermarkMarginM,
         output);
}

void MultiTrackRenderer::Finish(PhotocurrentBlock* output) {
  output->first_sample = next_sample_;
  output->level.clear();
  if (started_) {
    steps_.push_back({.arc_length_m = extent_.end_arc_length_m,
                      .delta = kPatternMean - pattern_});
  }
  Render(std::numeric_limits<double>::infinity(), output);
}

double MultiTrackRenderer::PositionOf(const TrackState& state,
                                      double spot_m) const {
  return state.track.turns == 0
             ? spot_m
             : cutting_->NeighbourArcLength(spot_m, state.track.turns);
}

void MultiTrackRenderer::Render(double limit_m, PhotocurrentBlock* output) {
  const bool limited = std::isfinite(limit_m);
  while (next_sample_ < extent_.sample_count) {
    const double tau = static_cast<double>(next_sample_) / kReadoutRateHz;
    const double spot = trajectory_->ArcLengthAt(tau);
    if (limited) {
      bool ready = true;
      for (const TrackState& state : tracks_) {
        ready = ready &&
                PositionOf(state, spot) + state.track.response->HalfWidth() <
                    limit_m;
      }
      if (!ready) {
        break;
      }
    }
    double level = 0.0;
    if (reflectivity_ == nullptr) {
      double sum = 0.0;
      for (TrackState& state : tracks_) {
        sum += TrackSum(&state, PositionOf(state, spot));
      }
      level = 1.0 - (contrast_ * (mean_term_ + sum));
      if (has_noise_) {
        level += NoiseAt(spot);
      }
    } else {
      const double kept = reflectivity_->At(spot);
      double sum = 0.0;
      for (TrackState& state : tracks_) {
        const double position = PositionOf(state, spot);
        const double amplitude =
            state.track.turns == 0
                ? kept
                : std::sqrt(kept * reflectivity_->At(position));
        sum += amplitude * ((kPatternMean * state.track.dc_gain) +
                            TrackSum(&state, position));
      }
      level = kept - (contrast_ * sum);
      if (has_noise_) {
        level += kept * NoiseAt(spot);
      }
    }
    output->level.push_back(level);
    ++next_sample_;
    DropUnusedSteps();
  }
}

double MultiTrackRenderer::TrackSum(TrackState* state, double position_m) {
  const EdgeResponseTable& response = *state->track.response;
  const double reach = response.HalfWidth();
  const auto end = first_step_ + static_cast<std::int64_t>(steps_.size());
  // Fold steps the window has passed into d_left.
  while (state->next < end) {
    const Step& step =
        steps_[static_cast<std::size_t>(state->next - first_step_)];
    if (step.arc_length_m > position_m - reach) {
      break;
    }
    state->left += step.delta;
    ++state->next;
  }
  double sum = response.Mass() * state->left;
  for (std::int64_t index = state->next; index < end; ++index) {
    const Step& step = steps_[static_cast<std::size_t>(index - first_step_)];
    const double offset = position_m - step.arc_length_m;
    if (offset <= -reach) {
      break;
    }
    sum += step.delta * response(offset);
  }
  return sum;
}

double MultiTrackRenderer::NoiseAt(double spot_m) {
  const EdgeResponseTable& kernel = *noise_.kernel;
  const double reach = kernel.HalfWidth();
  const auto low = static_cast<std::int64_t>(
      std::ceil((spot_m - reach) / kNoiseGridSpacingM));
  const auto high = static_cast<std::int64_t>(
      std::floor((spot_m + reach) / kNoiseGridSpacingM));
  if (grid_.empty()) {
    first_grid_ = low;
  }
  while (!grid_.empty() && first_grid_ < low) {
    grid_.pop_front();
    ++first_grid_;
  }
  if (grid_.empty()) {
    first_grid_ = low;
  }
  while (first_grid_ + static_cast<std::int64_t>(grid_.size()) <= high) {
    grid_.push_back(
        noise_values_(first_grid_ + static_cast<std::int64_t>(grid_.size())));
  }
  double sum = 0.0;
  for (std::int64_t j = low; j <= high; ++j) {
    sum += grid_[static_cast<std::size_t>(j - first_grid_)] *
           kernel.Slope(spot_m - (static_cast<double>(j) * kNoiseGridSpacingM));
  }
  return noise_.scale * sum;
}

void MultiTrackRenderer::DropUnusedSteps() {
  std::int64_t oldest = std::numeric_limits<std::int64_t>::max();
  for (const TrackState& state : tracks_) {
    oldest = std::min(oldest, state.next);
  }
  while (first_step_ < oldest && !steps_.empty()) {
    steps_.pop_front();
    ++first_step_;
  }
}

}  // namespace ld_creator
