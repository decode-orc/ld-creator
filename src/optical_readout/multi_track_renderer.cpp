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
#include <cstddef>
#include <limits>
#include <utility>

#include "ld_creator/dsp/parallel_for.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"

namespace ld_creator {

namespace {

// As EdgeSumRenderer: covers rounding in the watermark's conversion.
constexpr double kWatermarkMarginM = 1.0e-9;

// p = ½ + d: d is +½ on a pit and −½ on land.
constexpr double kPatternMean = 0.5;

// Below this many ready samples the worker threads are not started.
constexpr std::size_t kSamplesPerThreadMinimum = 4096;

}  // namespace

MultiTrackRenderer::MultiTrackRenderer(std::vector<ReadTrack> tracks,
                                       const CuttingTrajectory* cutting,
                                       const ISpotTrajectory* trajectory,
                                       double contrast, ReadoutExtent extent,
                                       std::optional<SurfaceNoise> noise,
                                       const DefectReflectivity* reflectivity,
                                       unsigned int threads)
    : cutting_(cutting),
      trajectory_(trajectory),
      reflectivity_(reflectivity),
      contrast_(contrast),
      extent_(extent),
      has_noise_(noise.has_value()),
      noise_(noise.value_or(SurfaceNoise{})),
      noise_values_(noise_.seed),
      threads_(std::max(threads, 1U)),
      spot_samples_(trajectory, extent.sample_count, threads) {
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
                        .delta = first_state - kPatternMean,
                        .after = first_state - kPatternMean});
      pattern_ = first_state;
      started_ = true;
    }
    const bool pit = edge.polarity == EdgePolarity::kPitStart;
    assert(steps_.empty() || edge.arc_length_m >= steps_.back().arc_length_m);
    // As EdgeSumRenderer: p after an edge is its polarity's.
    pattern_ = pit ? 1.0 : 0.0;
    steps_.push_back({.arc_length_m = edge.arc_length_m,
                      .delta = pit ? 1.0 : -1.0,
                      .after = pattern_ - kPatternMean});
  }
  watermark_m_ = std::max(watermark_m_, scan.complete_until_m);
}

void MultiTrackRenderer::Process(const ScanBlock& scan,
                                 PhotocurrentBlock* output) {
  Accept(scan);
  output->first_sample = next_sample_;
  output->level.clear();
  if (!started_) {
    return;
  }
  limit_m_ =
      std::min(watermark_m_, extent_.end_arc_length_m) - kWatermarkMarginM;
  Render(limit_m_, output);
}

void MultiTrackRenderer::Finish(PhotocurrentBlock* output) {
  output->first_sample = next_sample_;
  output->level.clear();
  if (started_) {
    steps_.push_back({.arc_length_m = extent_.end_arc_length_m,
                      .delta = kPatternMean - pattern_,
                      .after = 0.0});
  }
  finished_ = true;
  limit_m_ = std::numeric_limits<double>::infinity();
  Render(limit_m_, output);
}

bool MultiTrackRenderer::Drain(PhotocurrentBlock* output) {
  output->first_sample = next_sample_;
  output->level.clear();
  if (started_ || finished_) {
    Render(limit_m_, output);
  }
  return !output->level.empty();
}

double MultiTrackRenderer::PositionOf(const TrackState& state,
                                      double spot_m) const {
  return state.track.turns == 0
             ? spot_m
             : cutting_->NeighbourArcLength(spot_m, state.track.turns);
}

std::int64_t MultiTrackRenderer::StepAfter(double position_m) const {
  const auto it = std::upper_bound(
      steps_.begin(), steps_.end(), position_m,
      [](double value, const Step& step) { return value < step.arc_length_m; });
  return first_step_ + (it - steps_.begin());
}

double MultiTrackRenderer::LeftOf(std::int64_t index) const {
  return index > first_step_
             ? steps_[static_cast<std::size_t>(index - 1 - first_step_)].after
             : before_;
}

void MultiTrackRenderer::Render(double limit_m, PhotocurrentBlock* output) {
  const bool limited = std::isfinite(limit_m);
  const std::size_t track_count = tracks_.size();
  const auto end = first_step_ + static_cast<std::int64_t>(steps_.size());
  // The ready samples in order, and the first step of each track's window
  // at each.
  spots_.clear();
  positions_.clear();
  firsts_.clear();
  std::vector<std::int64_t> next(track_count);
  for (std::size_t t = 0; t < track_count; ++t) {
    next[t] = tracks_[t].next;
  }
  double previous = last_spot_;
  bool has_previous = has_last_;
  std::int64_t sample = next_sample_;
  while (sample < extent_.sample_count &&
         spots_.size() < kMaxSamplesPerRender) {
    const double spot = spot_samples_.At(sample);
    const bool jump =
        has_previous && (spot < previous || spot - previous > kTrackJumpStepM);
    if (jump && !spots_.empty()) {
      // A track jump starts a new batch.
      break;
    }
    const std::size_t base = positions_.size();
    bool ready = true;
    for (const TrackState& state : tracks_) {
      const double position = PositionOf(state, spot);
      positions_.push_back(position);
      ready = ready && (!limited ||
                        position + state.track.response->HalfWidth() < limit_m);
    }
    if (!ready) {
      positions_.resize(base);
      break;
    }
    for (std::size_t t = 0; t < track_count; ++t) {
      const double reach = tracks_[t].track.response->HalfWidth();
      if (jump) {
        // The window is found anew after a jump.
        next[t] = StepAfter(positions_[base + t] - reach);
      }
      while (next[t] < end &&
             steps_[static_cast<std::size_t>(next[t] - first_step_)]
                     .arc_length_m <= positions_[base + t] - reach) {
        ++next[t];
      }
      firsts_.push_back(next[t]);
    }
    spots_.push_back(spot);
    previous = spot;
    has_previous = true;
    ++sample;
  }
  const std::size_t count = spots_.size();
  if (count == 0) {
    return;
  }
  // The noise's grid values over the block's windows.
  if (has_noise_) {
    const double reach = noise_.kernel->HalfWidth();
    const auto [lowest, highest] =
        std::minmax_element(spots_.begin(), spots_.end());
    first_grid_ = static_cast<std::int64_t>(
        std::ceil((*lowest - reach) / kNoiseGridSpacingM));
    const auto last_grid = static_cast<std::int64_t>(
        std::floor((*highest + reach) / kNoiseGridSpacingM));
    grid_.resize(static_cast<std::size_t>(
        std::max<std::int64_t>(0, last_grid - first_grid_ + 1)));
    ParallelForRanges(
        threads_, grid_.size(), [&](std::size_t first, std::size_t stop) {
          for (std::size_t j = first; j < stop; ++j) {
            grid_[j] =
                noise_values_(first_grid_ + static_cast<std::int64_t>(j));
          }
        });
  }
  const std::size_t offset = output->level.size();
  output->level.resize(offset + count);
  const unsigned int workers = count < kSamplesPerThreadMinimum ? 1U : threads_;
  ParallelForRanges(workers, count, [&](std::size_t first, std::size_t stop) {
    for (std::size_t n = first; n < stop; ++n) {
      output->level[offset + n] = SampleAt(n);
    }
  });
  next_sample_ = sample;
  last_spot_ = previous;
  has_last_ = true;
  std::int64_t keep = std::numeric_limits<std::int64_t>::max();
  for (std::size_t t = 0; t < track_count; ++t) {
    tracks_[t].next = next[t];
    keep = std::min(keep, next[t]);
  }
  // Every step a later sample can read stays.
  if (next_sample_ < extent_.sample_count) {
    const double lowest = trajectory_->LowestArcFrom(
        static_cast<double>(next_sample_) / kReadoutRateHz);
    for (const TrackState& state : tracks_) {
      keep = std::min(keep, StepAfter(PositionOf(state, lowest) -
                                      state.track.response->HalfWidth()));
    }
  }
  DropUnusedSteps(keep);
}

double MultiTrackRenderer::SampleAt(std::size_t n) const {
  const std::size_t track_count = tracks_.size();
  const double spot = spots_[n];
  const double* positions = positions_.data() + (n * track_count);
  const std::int64_t* firsts = firsts_.data() + (n * track_count);
  if (reflectivity_ == nullptr) {
    double sum = 0.0;
    for (std::size_t t = 0; t < track_count; ++t) {
      sum += TrackSum(t, positions[t], firsts[t]);
    }
    double level = 1.0 - (contrast_ * (mean_term_ + sum));
    if (has_noise_) {
      level += NoiseAt(spot);
    }
    return level;
  }
  const double kept = reflectivity_->At(spot);
  double sum = 0.0;
  for (std::size_t t = 0; t < track_count; ++t) {
    const TrackState& state = tracks_[t];
    const double position = positions[t];
    const double amplitude =
        state.track.turns == 0 ? kept
                               : std::sqrt(kept * reflectivity_->At(position));
    sum += amplitude * ((kPatternMean * state.track.dc_gain) +
                        TrackSum(t, position, firsts[t]));
  }
  double level = kept - (contrast_ * sum);
  if (has_noise_) {
    level += kept * NoiseAt(spot);
  }
  return level;
}

double MultiTrackRenderer::TrackSum(std::size_t t, double position_m,
                                    std::int64_t first) const {
  const TrackState& state = tracks_[t];
  const EdgeResponseTable& response = *state.track.response;
  const double reach = response.HalfWidth();
  const auto end = first_step_ + static_cast<std::int64_t>(steps_.size());
  double sum = response.Mass() * LeftOf(first);
  for (std::int64_t index = first; index < end; ++index) {
    const Step& step = steps_[static_cast<std::size_t>(index - first_step_)];
    const double offset = position_m - step.arc_length_m;
    if (offset <= -reach) {
      break;
    }
    sum += step.delta * response(offset);
  }
  return sum;
}

double MultiTrackRenderer::NoiseAt(double spot_m) const {
  const EdgeResponseTable& kernel = *noise_.kernel;
  const double reach = kernel.HalfWidth();
  const auto low = static_cast<std::int64_t>(
      std::ceil((spot_m - reach) / kNoiseGridSpacingM));
  const auto high = static_cast<std::int64_t>(
      std::floor((spot_m + reach) / kNoiseGridSpacingM));
  double sum = 0.0;
  for (std::int64_t j = low; j <= high; ++j) {
    sum += grid_[static_cast<std::size_t>(j - first_grid_)] *
           kernel.Slope(spot_m - (static_cast<double>(j) * kNoiseGridSpacingM));
  }
  return noise_.scale * sum;
}

void MultiTrackRenderer::DropUnusedSteps(std::int64_t keep) {
  while (first_step_ < keep && !steps_.empty()) {
    before_ = steps_.front().after;
    steps_.pop_front();
    ++first_step_;
  }
}

}  // namespace ld_creator
