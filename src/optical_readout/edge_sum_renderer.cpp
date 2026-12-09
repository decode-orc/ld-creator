/*
 * File:        edge_sum_renderer.cpp
 * Module:      optical_readout
 * Purpose:     Renders a pit pattern seen through a line-spread kernel
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/edge_sum_renderer.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <limits>

#include "ld_creator/dsp/parallel_for.h"

namespace ld_creator {

namespace {

// A sample waits until the watermark is this far beyond its window. It
// covers rounding in the watermark's conversion from arc length to playback
// time and back (far below 1 nm), and costs only latency.
constexpr double kWatermarkMarginM = 1.0e-9;

// p = ½ + d: d is +½ on a pit and −½ on land.
constexpr double kPatternMean = 0.5;

// Below this many ready samples the worker threads are not started.
constexpr std::size_t kSamplesPerThreadMinimum = 4096;

}  // namespace

EdgeSumRenderer::EdgeSumRenderer(const EdgeResponseTable* response,
                                 const ISpotTrajectory* trajectory,
                                 double contrast, ReadoutExtent extent,
                                 double dc_gain,
                                 const DefectReflectivity* reflectivity,
                                 unsigned int threads)
    : response_(response),
      trajectory_(trajectory),
      reflectivity_(reflectivity),
      contrast_(contrast),
      extent_(extent),
      mean_term_(kPatternMean * dc_gain),
      threads_(std::max(threads, 1U)),
      spot_samples_(trajectory, extent.sample_count, threads) {
  assert(response_ != nullptr);
  assert(trajectory_ != nullptr);
}

void EdgeSumRenderer::Accept(const ScanBlock& scan) {
  for (const PitEdge& edge : scan.edges) {
    if (!started_) {
      // The pattern before the first edge is the state that edge leaves.
      const double first_state =
          edge.polarity == EdgePolarity::kPitEnd ? 1.0 : 0.0;
      // The record starts at arc length 0 (or at the first edge, if the
      // cutting exposure moves that edge before it).
      window_.push_back({.arc_length_m = std::min(0.0, edge.arc_length_m),
                         .delta = first_state - kPatternMean});
      pattern_ = first_state;
      started_ = true;
    }
    const double delta = edge.polarity == EdgePolarity::kPitStart ? 1.0 : -1.0;
    assert(window_.empty() || edge.arc_length_m >= window_.back().arc_length_m);
    window_.push_back({.arc_length_m = edge.arc_length_m, .delta = delta});
    pattern_ += delta;
  }
  watermark_m_ =
      std::max(watermark_m_, trajectory_->ArcLengthAt(scan.complete_until_s));
}

void EdgeSumRenderer::Process(const ScanBlock& scan,
                              PhotocurrentBlock* output) {
  Accept(scan);
  output->first_sample = next_sample_;
  output->level.clear();
  if (!started_) {
    return;
  }
  // Windows that reach the end of the record wait for Finish(), which adds
  // the closing step.
  Render(std::min(watermark_m_, extent_.end_arc_length_m) - kWatermarkMarginM,
         output);
}

void EdgeSumRenderer::Finish(PhotocurrentBlock* output) {
  output->first_sample = next_sample_;
  output->level.clear();
  if (started_) {
    window_.push_back({.arc_length_m = extent_.end_arc_length_m,
                       .delta = kPatternMean - pattern_});
  }
  // With no edges at all, d = 0 everywhere: the mean level.
  Render(std::numeric_limits<double>::infinity(), output);
}

void EdgeSumRenderer::Render(double limit_m, PhotocurrentBlock* output) {
  const double reach = response_->HalfWidth();
  // The ready samples in order, and the first step of each one's window: a
  // step leaves the window for good once a sample has passed it.
  spots_.clear();
  firsts_.clear();
  std::size_t first = window_first_;
  std::int64_t sample = next_sample_;
  while (sample < extent_.sample_count) {
    const double spot = spot_samples_.At(sample);
    if (!(spot + reach < limit_m)) {
      break;
    }
    while (first < window_.size() &&
           window_[first].arc_length_m <= spot - reach) {
      ++first;
    }
    spots_.push_back(spot);
    firsts_.push_back(first);
    ++sample;
  }
  const std::size_t count = spots_.size();
  if (count == 0) {
    return;
  }
  // d_left as each step passes, summed in the order the steps pass.
  folded_.resize(first - window_first_ + 1);
  folded_[0] = left_;
  for (std::size_t k = window_first_; k < first; ++k) {
    folded_[k - window_first_ + 1] =
        folded_[k - window_first_] + window_[k].delta;
  }
  const std::size_t offset = output->level.size();
  output->level.resize(offset + count);
  const unsigned int workers = count < kSamplesPerThreadMinimum ? 1U : threads_;
  ParallelForRanges(workers, count, [&](std::size_t begin, std::size_t end) {
    for (std::size_t n = begin; n < end; ++n) {
      output->level[offset + n] = SampleAt(spots_[n], firsts_[n]);
    }
  });
  next_sample_ = sample;
  left_ = folded_.back();
  window_first_ = first;
  // Drop the passed steps once they are half of those kept.
  if (window_first_ > window_.size() / 2) {
    window_.erase(window_.begin(),
                  window_.begin() + static_cast<std::ptrdiff_t>(window_first_));
    window_first_ = 0;
  }
}

double EdgeSumRenderer::SampleAt(double spot_m, std::size_t first) const {
  const EdgeResponseTable& response = *response_;
  const double reach = response.HalfWidth();
  double sum = response.Mass() * folded_[first - window_first_];
  for (std::size_t k = first; k < window_.size(); ++k) {
    const Step& step = window_[k];
    const double offset = spot_m - step.arc_length_m;
    if (offset <= -reach) {
      break;
    }
    sum += step.delta * response(offset);
  }
  const double level = 1.0 - (contrast_ * (mean_term_ + sum));
  return reflectivity_ == nullptr ? level : reflectivity_->At(spot_m) * level;
}

}  // namespace ld_creator
