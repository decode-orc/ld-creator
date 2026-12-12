/*
 * File:        phase_pit_renderer.cpp
 * Module:      optical_readout
 * Purpose:     S11 phase-pit readout: the photocurrent from the pit edges
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/phase_pit_renderer.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

#include "ld_creator/dsp/fft.h"
#include "ld_creator/dsp/parallel_for.h"
#include "ld_creator/dsp/portable_math.h"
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

// Boole's rule on four sub-steps of width h: (2h/45)(7, 32, 12, 32, 7).
constexpr double kBooleOuter = 7.0;
constexpr double kBooleInner = 32.0;
constexpr double kBooleCentre = 12.0;
constexpr double kBooleScale = 2.0 / 45.0;

}  // namespace

ComplexEdgeResponseBank::ComplexEdgeResponseBank(
    const std::vector<std::vector<ComplexValue>>& kernels,
    std::size_t intervals_per_side, double spacing)
    : count_(kernels.size()),
      half_width_(static_cast<double>(intervals_per_side) * spacing),
      spacing_(spacing),
      inverse_spacing_(1.0 / spacing),
      last_interval_(2 * intervals_per_side),
      mass_(kernels.size()) {
  static_assert(kPhasePitTableSubsteps == 4, "Boole's rule needs 4 sub-steps");
  const std::size_t samples = (kPhasePitTableSubsteps * last_interval_) + 1;
  for (const std::vector<ComplexValue>& kernel : kernels) {
    if (kernel.size() != samples) {
      throw std::invalid_argument(
          "ComplexEdgeResponseBank: wrong sample count");
    }
  }
  const std::size_t block = 4 * count_;
  table_.assign((last_interval_ + 1) * block, 0.0);
  const double sub = spacing_ / static_cast<double>(kPhasePitTableSubsteps);
  for (std::size_t q = 0; q < count_; ++q) {
    const std::vector<ComplexValue>& k = kernels[q];
    ComplexValue value;
    for (std::size_t i = 0; i <= last_interval_; ++i) {
      double* node = table_.data() + (i * block);
      const ComplexValue slope = k[kPhasePitTableSubsteps * i];
      node[q] = value.re;
      node[count_ + q] = value.im;
      node[(2 * count_) + q] = slope.re;
      node[(3 * count_) + q] = slope.im;
      if (i == last_interval_) {
        break;
      }
      const std::size_t j = kPhasePitTableSubsteps * i;
      const ComplexValue sum = (kBooleOuter * (k[j] + k[j + 4])) +
                               (kBooleInner * (k[j + 1] + k[j + 3])) +
                               (kBooleCentre * k[j + 2]);
      value = value + ((kBooleScale * sub) * sum);
    }
    mass_[q] = value;
  }
}

ComplexValue ComplexEdgeResponseBank::Response(std::size_t q, double u) const {
  if (u <= -half_width_) {
    return {};
  }
  if (u >= half_width_) {
    return mass_[q];
  }
  // Kernel q alone: Accumulate's basis on one kernel's entries.
  const double position = (u + half_width_) * inverse_spacing_;
  std::size_t index = static_cast<std::size_t>(position);
  if (index >= last_interval_) {
    index = last_interval_ - 1;
  }
  const double f = position - static_cast<double>(index);
  const double g = 1.0 - f;
  const double h00 = (1.0 + 2.0 * f) * g * g;
  const double h01 = f * f * (3.0 - 2.0 * f);
  const double h10 = spacing_ * f * g * g;
  const double h11 = spacing_ * (-f * f * g);
  const std::size_t k = count_;
  const double* a = table_.data() + (index * 4 * k);
  const double* b = a + (4 * k);
  return {.re = ((h00 * a[q]) + (h01 * b[q])) +
                ((h10 * a[(2 * k) + q]) + (h11 * b[(2 * k) + q])),
          .im = ((h00 * a[k + q]) + (h01 * b[k + q])) +
                ((h10 * a[(3 * k) + q]) + (h11 * b[(3 * k) + q]))};
}

void ComplexEdgeResponseBank::Accumulate(double u, double delta, double* re,
                                         double* im) const {
  const double position = (u + half_width_) * inverse_spacing_;
  std::size_t index = static_cast<std::size_t>(position);
  if (index >= last_interval_) {
    index = last_interval_ - 1;
  }
  const double f = position - static_cast<double>(index);
  const double g = 1.0 - f;
  // Hermite basis on [0, 1], with the slopes' basis scaled by h, times Δ.
  const double h00 = delta * (1.0 + 2.0 * f) * g * g;
  const double h01 = delta * f * f * (3.0 - 2.0 * f);
  const double h10 = delta * spacing_ * f * g * g;
  const double h11 = delta * spacing_ * (-f * f * g);
  const std::size_t k = count_;
  const double* a = table_.data() + (index * 4 * k);
  const double* b = a + (4 * k);
  for (std::size_t q = 0; q < k; ++q) {
    re[q] += ((h00 * a[q]) + (h01 * b[q])) +
             ((h10 * a[(2 * k) + q]) + (h11 * b[(2 * k) + q]));
    im[q] += ((h00 * a[k + q]) + (h01 * b[k + q])) +
             ((h10 * a[(3 * k) + q]) + (h11 * b[(3 * k) + q]));
  }
}

PhasePitTrackKernels MakePhasePitTrackKernels(
    const PhasePitSpectra& spectra, std::size_t track,
    const PhasePitKernelSettings& settings) {
  const std::size_t points =
      settings.intervals_per_period * kPhasePitTableSubsteps;
  const std::size_t core = settings.window_core_intervals;
  const std::size_t taper = settings.window_taper_intervals;
  const std::size_t per_side = core + taper;
  if (2 * per_side >= settings.intervals_per_period || taper == 0) {
    throw std::invalid_argument(
        "MakePhasePitTrackKernels: window does not fit the period");
  }
  const std::int64_t reach = static_cast<std::int64_t>(per_side) *
                             static_cast<std::int64_t>(kPhasePitTableSubsteps);
  const double period = 1.0 / spectra.spacing_per_m;
  const double spacing =
      period / static_cast<double>(settings.intervals_per_period);
  const std::size_t centre = (spectra.linear[track].size() - 1) / 2;

  std::vector<const std::vector<ComplexValue>*> transforms = {
      &spectra.linear[track]};
  std::vector<std::size_t> mode_of = {0};
  for (std::size_t j = 0; j < spectra.modes.size(); ++j) {
    if (spectra.mode_on_track[j][track]) {
      transforms.push_back(&spectra.modes[j][track]);
      mode_of.push_back(j);
    }
  }
  std::vector<std::vector<ComplexValue>> kernels;
  std::vector<ComplexValue> mean;
  for (const std::vector<ComplexValue>* transform : transforms) {
    std::vector<ComplexValue> values(points);
    for (std::size_t m = 0; m < transform->size(); ++m) {
      const auto bin =
          static_cast<std::int64_t>(m) - static_cast<std::int64_t>(centre);
      values[static_cast<std::size_t>(
          (bin + static_cast<std::int64_t>(points)) %
          static_cast<std::int64_t>(points))] = (*transform)[m];
    }
    FastFourierTransform(&values, true);
    std::vector<ComplexValue> kernel;
    kernel.reserve(static_cast<std::size_t>((2 * reach) + 1));
    for (std::int64_t j = -reach; j <= reach; ++j) {
      const double intervals = static_cast<double>(std::abs(j)) /
                               static_cast<double>(kPhasePitTableSubsteps);
      double window = 1.0;
      if (intervals > static_cast<double>(core)) {
        const double into = (intervals - static_cast<double>(core)) /
                            static_cast<double>(taper);
        // Raised cosine: ½(1 + cos πs), s = 0 … 1.
        window = into >= 1.0 ? 0.0 : 0.5 * (1.0 + CosTurns(0.5 * into));
      }
      const ComplexValue sample = values[static_cast<std::size_t>(
          (j + static_cast<std::int64_t>(points)) %
          static_cast<std::int64_t>(points))];
      kernel.push_back((window * spectra.spacing_per_m) * sample);
    }
    kernels.push_back(std::move(kernel));
    mean.push_back(0.5 * (*transform)[centre]);
  }
  return {.bank = ComplexEdgeResponseBank(kernels, per_side, spacing),
          .mode_of = std::move(mode_of),
          .mean = std::move(mean)};
}

PhasePitRenderer::PhasePitRenderer(
    std::vector<PhasePitTrack> tracks, std::size_t mode_count,
    ComplexValue contrast, const CuttingTrajectory* cutting,
    const ISpotTrajectory* trajectory, ReadoutExtent extent,
    std::optional<SurfaceNoise> noise, unsigned int threads,
    const DefectReflectivity* reflectivity)
    : tracks_(std::move(tracks)),
      mode_count_(mode_count),
      contrast_(contrast),
      contrast_power_((contrast.re * contrast.re) +
                      (contrast.im * contrast.im)),
      cutting_(cutting),
      trajectory_(trajectory),
      reflectivity_(reflectivity),
      extent_(extent),
      half_width_(0.0),
      has_noise_(noise.has_value()),
      noise_(noise.value_or(SurfaceNoise{})),
      noise_values_(noise_.seed),
      threads_(std::max(threads, 1U)),
      spot_samples_(trajectory, extent.sample_count, threads) {
  assert(cutting_ != nullptr);
  assert(trajectory_ != nullptr);
  assert(!tracks_.empty());
  for (const PhasePitTrack& track : tracks_) {
    assert(track.bank != nullptr);
    assert(track.mode_of.size() == track.bank->KernelCount());
    assert(track.mean.size() == track.bank->KernelCount());
    // Every track's window is the same (WindowStart relies on it).
    assert(half_width_ == 0.0 || half_width_ == track.bank->HalfWidth());
    half_width_ = track.bank->HalfWidth();
    widest_bank_ = std::max(widest_bank_, track.bank->KernelCount());
  }
  assert(!has_noise_ || noise_.kernel != nullptr);
}

void PhasePitRenderer::Accept(const ScanBlock& scan) {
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

void PhasePitRenderer::Process(const ScanBlock& scan,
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

void PhasePitRenderer::Finish(PhotocurrentBlock* output) {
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

bool PhasePitRenderer::Drain(PhotocurrentBlock* output) {
  output->first_sample = next_sample_;
  output->level.clear();
  if (started_ || finished_) {
    Render(limit_m_, output);
  }
  return !output->level.empty();
}

double PhasePitRenderer::PositionOf(const PhasePitTrack& track,
                                    double spot_m) const {
  return track.turns == 0 ? spot_m
                          : cutting_->NeighbourArcLength(spot_m, track.turns);
}

std::int64_t PhasePitRenderer::WindowStart(double position_m) const {
  const double edge = position_m - half_width_;
  // Steps at or before the window's left edge are folded into d_left.
  const auto it = std::upper_bound(
      steps_.begin(), steps_.end(), edge,
      [](double value, const Step& step) { return value < step.arc_length_m; });
  return first_step_ + (it - steps_.begin());
}

void PhasePitRenderer::TrackSums(const PhasePitTrack& track, double position_m,
                                 double* re, double* im) const {
  const ComplexEdgeResponseBank& bank = *track.bank;
  const std::size_t kernels = bank.KernelCount();
  const auto end = first_step_ + static_cast<std::int64_t>(steps_.size());
  const std::int64_t start = WindowStart(position_m);
  const double left =
      start > first_step_
          ? steps_[static_cast<std::size_t>(start - 1 - first_step_)].after
          : before_;
  for (std::size_t q = 0; q < kernels; ++q) {
    const ComplexValue mass = bank.Mass(q);
    re[q] = mass.re * left;
    im[q] = mass.im * left;
  }
  for (std::int64_t index = start; index < end; ++index) {
    const Step& step = steps_[static_cast<std::size_t>(index - first_step_)];
    const double offset = position_m - step.arc_length_m;
    if (offset <= -bank.HalfWidth()) {
      break;
    }
    bank.Accumulate(offset, step.delta, re, im);
  }
}

void PhasePitRenderer::SetTracking(PhasePitTrackingNodes tracking) {
  assert(tracking.geometry.schedule != nullptr);
  for (const auto* nodes : {&tracking.offset_nodes, &tracking.focus_nodes}) {
    for (const std::vector<PhasePitTrack>& tracks : *nodes) {
      for (const PhasePitTrack& track : tracks) {
        assert(track.bank != nullptr);
        // Every window is the same (WindowStart relies on it).
        assert(track.bank->HalfWidth() == half_width_);
        widest_bank_ = std::max(widest_bank_, track.bank->KernelCount());
      }
    }
  }
  for (const auto* counts :
       {&tracking.offset_mode_counts, &tracking.focus_mode_counts}) {
    for (const std::size_t count : *counts) {
      widest_modes_ = std::max(widest_modes_, count);
    }
  }
  tracking_.emplace(std::move(tracking));
}

double PhasePitRenderer::ArcOnTurn(double spot_m, std::int64_t turns) const {
  return turns == 0
             ? spot_m
             : cutting_->NeighbourArcLength(spot_m, static_cast<int>(turns));
}

double PhasePitRenderer::NodeLevel(const std::vector<PhasePitTrack>& tracks,
                                   std::size_t mode_count, std::int64_t turn,
                                   double spot_m, double kept,
                                   Scratch* scratch) const {
  double* re = scratch->re.data();
  double* im = scratch->im.data();
  double* mode_re = scratch->mode_re.data();
  double* mode_im = scratch->mode_im.data();
  for (std::size_t j = 0; j < mode_count; ++j) {
    mode_re[j] = 0.0;
    mode_im[j] = 0.0;
  }
  const double land_amplitude = std::sqrt(kept);
  ComplexValue linear;
  for (const PhasePitTrack& track : tracks) {
    const double position = ArcOnTurn(spot_m, turn + track.turns);
    TrackSums(track, position, re, im);
    // Track t's pit field, attenuated by √g_t.
    const double amplitude = reflectivity_ == nullptr || track.turns == 0
                                 ? land_amplitude
                                 : std::sqrt(reflectivity_->At(position));
    const double cross = land_amplitude * amplitude;
    linear.re += cross * (track.mean[0].re + re[0]);
    linear.im += cross * (track.mean[0].im + im[0]);
    for (std::size_t q = 1; q < track.bank->KernelCount(); ++q) {
      const std::size_t j = track.mode_of[q];
      mode_re[j] += amplitude * (track.mean[q].re + re[q]);
      mode_im[j] += amplitude * (track.mean[q].im + im[q]);
    }
  }
  double bilinear = 0.0;
  for (std::size_t j = 0; j < mode_count; ++j) {
    bilinear += (mode_re[j] * mode_re[j]) + (mode_im[j] * mode_im[j]);
  }
  return kept + (2.0 * (contrast_ * linear).re) + (contrast_power_ * bilinear);
}

double PhasePitRenderer::TrackingSampleAt(const NodeSample& place,
                                          double spot_m,
                                          Scratch* scratch) const {
  if (!tracking_) {
    return 0.0;  // Not reached: only placed samples come here.
  }
  const PhasePitTrackingNodes& tracking = *tracking_;
  if (place.kind == NodeSample::Kind::kNoSignal) {
    return tracking.no_signal_level;
  }
  const bool offset = place.kind == NodeSample::Kind::kOffset;
  const std::vector<std::vector<PhasePitTrack>>& nodes =
      offset ? tracking.offset_nodes : tracking.focus_nodes;
  const std::vector<std::size_t>& modes =
      offset ? tracking.offset_mode_counts : tracking.focus_mode_counts;
  const double centre = ArcOnTurn(spot_m, place.turn);
  const double kept =
      reflectivity_ == nullptr ? 1.0 : reflectivity_->At(centre);
  double level = NodeLevel(nodes[place.node], modes[place.node], place.turn,
                           spot_m, kept, scratch);
  if (place.weight != 0.0) {
    const std::size_t above = place.node + 1;
    level = ((1.0 - place.weight) * level) +
            (place.weight * NodeLevel(nodes[above], modes[above], place.turn,
                                      spot_m, kept, scratch));
  }
  if (has_noise_) {
    level += kept * NoiseFromSequence(centre);
  }
  return level;
}

double PhasePitRenderer::NoiseValue(std::int64_t grid) const {
  if (noise_.rot == nullptr) {
    return noise_values_(grid);
  }
  const double own = noise_.base ? noise_values_(grid) : 0.0;
  return own + noise_.rot->ValueAt(grid);
}

double PhasePitRenderer::NoiseFromSequence(double position_m) const {
  const EdgeResponseTable& kernel = *noise_.kernel;
  const double reach = kernel.HalfWidth();
  const auto low = static_cast<std::int64_t>(
      std::ceil((position_m - reach) / kNoiseGridSpacingM));
  const auto high = static_cast<std::int64_t>(
      std::floor((position_m + reach) / kNoiseGridSpacingM));
  double sum = 0.0;
  for (std::int64_t j = low; j <= high; ++j) {
    sum += NoiseValue(j) * kernel.Slope(position_m - (static_cast<double>(j) *
                                                      kNoiseGridSpacingM));
  }
  return noise_.scale * sum;
}

double PhasePitRenderer::SampleAt(const double* positions, double spot_m,
                                  const std::vector<double>& noise_values,
                                  std::int64_t first_grid, double* re,
                                  double* im, double* mode_re,
                                  double* mode_im) const {
  ComplexValue linear;
  for (std::size_t j = 0; j < mode_count_; ++j) {
    mode_re[j] = 0.0;
    mode_im[j] = 0.0;
  }
  // The reflectivity the followed track keeps (1 without defects), and the
  // amplitude of the land's field, √g₀.
  const double kept =
      reflectivity_ == nullptr ? 1.0 : reflectivity_->At(spot_m);
  const double land_amplitude = std::sqrt(kept);
  for (std::size_t t = 0; t < tracks_.size(); ++t) {
    const PhasePitTrack& track = tracks_[t];
    const std::size_t kernels = track.bank->KernelCount();
    const double position = positions[t];
    TrackSums(track, position, re, im);
    if (reflectivity_ == nullptr) {
      linear = linear + track.mean[0] + ComplexValue{.re = re[0], .im = im[0]};
      for (std::size_t q = 1; q < kernels; ++q) {
        const std::size_t j = track.mode_of[q];
        mode_re[j] += track.mean[q].re + re[q];
        mode_im[j] += track.mean[q].im + im[q];
      }
      continue;
    }
    // Track t's pit field, attenuated by √g_t.
    const double amplitude = track.turns == 0
                                 ? land_amplitude
                                 : std::sqrt(reflectivity_->At(position));
    const double cross = land_amplitude * amplitude;
    linear.re += cross * (track.mean[0].re + re[0]);
    linear.im += cross * (track.mean[0].im + im[0]);
    for (std::size_t q = 1; q < kernels; ++q) {
      const std::size_t j = track.mode_of[q];
      mode_re[j] += amplitude * (track.mean[q].re + re[q]);
      mode_im[j] += amplitude * (track.mean[q].im + im[q]);
    }
  }
  double bilinear = 0.0;
  for (std::size_t j = 0; j < mode_count_; ++j) {
    bilinear += (mode_re[j] * mode_re[j]) + (mode_im[j] * mode_im[j]);
  }
  double level =
      kept + (2.0 * (contrast_ * linear).re) + (contrast_power_ * bilinear);
  if (has_noise_) {
    // As MultiTrackRenderer::NoiseAt.
    const EdgeResponseTable& kernel = *noise_.kernel;
    const double reach = kernel.HalfWidth();
    const auto low = static_cast<std::int64_t>(
        std::ceil((spot_m - reach) / kNoiseGridSpacingM));
    const auto high = static_cast<std::int64_t>(
        std::floor((spot_m + reach) / kNoiseGridSpacingM));
    double sum = 0.0;
    for (std::int64_t j = low; j <= high; ++j) {
      sum +=
          noise_values[static_cast<std::size_t>(j - first_grid)] *
          kernel.Slope(spot_m - (static_cast<double>(j) * kNoiseGridSpacingM));
    }
    level += kept * (noise_.scale * sum);
  }
  return level;
}

void PhasePitRenderer::Render(double limit_m, PhotocurrentBlock* output) {
  const bool limited = std::isfinite(limit_m);
  const std::size_t track_count = tracks_.size();
  // The ready samples' spot and track positions, in order.
  std::vector<double> spots;
  std::vector<double> positions;
  std::vector<NodeSample> places;
  std::int64_t sample = next_sample_;
  double previous = 0.0;
  while (sample < extent_.sample_count && spots.size() < kMaxSamplesPerRender) {
    const double spot = spot_samples_.At(sample);
    if (!spots.empty() &&
        (spot < previous || spot - previous > kTrackJumpStepM)) {
      // A track jump starts a new batch: the noise grid spans one read.
      break;
    }
    bool ready = true;
    const std::size_t base = positions.size();
    for (const PhasePitTrack& track : tracks_) {
      const double position = PositionOf(track, spot);
      positions.push_back(position);
      ready = ready && (!limited || position + half_width_ < limit_m);
    }
    NodeSample place;
    if (tracking_) {
      place = tracking_->geometry.Locate(static_cast<double>(sample) /
                                         kReadoutRateHz);
      // Off the track, the outermost track read is the nearest one's outer
      // neighbour.
      ready =
          ready && (!limited || place.kind != NodeSample::Kind::kOffset ||
                    ArcOnTurn(spot, place.turn + 1) + half_width_ < limit_m);
    }
    if (!ready) {
      positions.resize(base);
      break;
    }
    spots.push_back(spot);
    places.push_back(place);
    previous = spot;
    ++sample;
  }
  const std::size_t count = spots.size();
  if (count == 0) {
    return;
  }

  // The surface noise's grid values for every sample of the batch.
  std::vector<double> noise_values;
  std::int64_t first_grid = 0;
  if (has_noise_) {
    const double reach = noise_.kernel->HalfWidth();
    first_grid = static_cast<std::int64_t>(
        std::ceil((spots.front() - reach) / kNoiseGridSpacingM));
    const auto last_grid = static_cast<std::int64_t>(
        std::floor((spots.back() + reach) / kNoiseGridSpacingM));
    noise_values.resize(static_cast<std::size_t>(
        std::max<std::int64_t>(0, last_grid - first_grid + 1)));
    ParallelForRanges(
        threads_, noise_values.size(), [&](std::size_t first, std::size_t end) {
          for (std::size_t j = first; j < end; ++j) {
            noise_values[j] =
                NoiseValue(first_grid + static_cast<std::int64_t>(j));
          }
        });
  }

  const std::size_t offset = output->level.size();
  output->level.resize(offset + count);
  const unsigned int workers = count < kSamplesPerThreadMinimum ? 1U : threads_;
  const std::size_t modes =
      std::max({mode_count_, widest_modes_, std::size_t{1}});
  ParallelForRanges(workers, count, [&](std::size_t first, std::size_t end) {
    Scratch scratch{.re = std::vector<double>(widest_bank_),
                    .im = std::vector<double>(widest_bank_),
                    .mode_re = std::vector<double>(modes),
                    .mode_im = std::vector<double>(modes)};
    for (std::size_t n = first; n < end; ++n) {
      if (tracking_ && places[n].kind != NodeSample::Kind::kStatic) {
        output->level[offset + n] =
            TrackingSampleAt(places[n], spots[n], &scratch);
        continue;
      }
      output->level[offset + n] =
          SampleAt(positions.data() + (n * track_count), spots[n], noise_values,
                   first_grid, scratch.re.data(), scratch.im.data(),
                   scratch.mode_re.data(), scratch.mode_im.data());
    }
  });
  next_sample_ += static_cast<std::int64_t>(count);

  // Keep the step before the earliest window any later sample can need:
  // the latest sample's, or a later read's after a jump back.
  std::int64_t keep = std::numeric_limits<std::int64_t>::max();
  const double* last = positions.data() + ((count - 1) * track_count);
  for (std::size_t t = 0; t < track_count; ++t) {
    keep = std::min(keep, WindowStart(last[t]) - 1);
  }
  if (next_sample_ < extent_.sample_count) {
    const double lowest = trajectory_->LowestArcFrom(
        static_cast<double>(next_sample_) / kReadoutRateHz);
    for (const PhasePitTrack& track : tracks_) {
      keep = std::min(keep, WindowStart(PositionOf(track, lowest)) - 1);
    }
    if (tracking_) {
      // A later read off the track may reach further in.
      const std::int64_t turn = tracking_->geometry.schedule->LowestTurnFrom(
          static_cast<double>(next_sample_) / kReadoutRateHz);
      keep = std::min(keep, WindowStart(ArcOnTurn(lowest, turn)) - 1);
    }
  }
  DropUnusedSteps(keep);
}

void PhasePitRenderer::DropUnusedSteps(std::int64_t keep_from) {
  const std::int64_t drop = keep_from - first_step_;
  if (drop <= 0 || static_cast<std::size_t>(drop) < steps_.size() / 2) {
    return;
  }
  before_ = steps_[static_cast<std::size_t>(drop - 1)].after;
  steps_.erase(steps_.begin(), steps_.begin() + drop);
  first_step_ += drop;
}

}  // namespace ld_creator
