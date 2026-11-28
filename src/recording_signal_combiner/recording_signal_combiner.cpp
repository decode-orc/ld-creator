/*
 * File:        recording_signal_combiner.cpp
 * Module:      recording_signal_combiner
 * Purpose:     S6: slice level for audio and EFM pulse-width modulation
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"

#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/project/number_format.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

// Points per period of each phase in the level quadrature (S6 note).
constexpr std::size_t kQuadraturePoints = 512;
// cos θ_j = cos θ_{512−j}, so the rule needs j = 0 … 256, with weight 1 at
// both ends and 2 between.
constexpr std::size_t kDistinctPoints = (kQuadraturePoints / 2) + 1;

// ln 10, for 10^x = e^{x·ln 10}.
constexpr double kLn10 = 2.302585092994046;
constexpr double kDecibelsPerLog = 20.0;

// False position stops when the bracket is this small relative to a, far
// below the 10⁻⁶ the register quotes.
constexpr double kAmplitudeTolerance = 1e-14;
constexpr int kMaximumSolveIterations = 200;

struct QuadratureNode {
  double cosine = 0.0;
  double weight = 0.0;
};

const std::array<QuadratureNode, kDistinctPoints>& QuadratureNodes() {
  static const std::array<QuadratureNode, kDistinctPoints> nodes = [] {
    std::array<QuadratureNode, kDistinctPoints> built{};
    for (std::size_t index = 0; index < kDistinctPoints; ++index) {
      const bool end = index == 0 || index + 1 == kDistinctPoints;
      built[index] = {
          .cosine = CosTurns(static_cast<double>(index) /
                             static_cast<double>(kQuadraturePoints)),
          .weight = end ? 1.0 : 2.0};
    }
    return built;
  }();
  return nodes;
}

double PortableAsin(double x) {
  return PortableAtan(x / std::sqrt(1.0 - (x * x)));
}

// β₁(a) / (2·E[√(1 − s²)]), the level as an amplitude ratio.
double LevelRatio(double amplitude) {
  const auto& nodes = QuadratureNodes();
  double fundamental = 0.0;
  double carrier = 0.0;
  for (const QuadratureNode& first : nodes) {
    for (const QuadratureNode& second : nodes) {
      const double weight = first.weight * second.weight;
      const double x = amplitude * (first.cosine + second.cosine);
      fundamental += weight * PortableAsin(x) * first.cosine;
      carrier += weight * std::sqrt(1.0 - (x * x));
    }
  }
  // β₁ = 2·E[·]; both expectations share the 512² normalisation.
  return (2.0 * fundamental) / (2.0 * carrier);
}

}  // namespace

double AnalogueSubcarrierLevelDb(double amplitude) {
  assert(amplitude > 0.0 && amplitude < 0.5);
  return kDecibelsPerLog * PortableLog(LevelRatio(amplitude)) / kLn10;
}

double MaximumAnalogueSubcarrierLevelDb() {
  static const double level = AnalogueSubcarrierLevelDb(kSliceLevelLimit / 2.0);
  return level;
}

std::optional<double> AnalogueSubcarrierAmplitude(double level_db) {
  const double target = PortableExp(level_db * kLn10 / kDecibelsPerLog);
  double high = kSliceLevelLimit / 2.0;
  double high_error = LevelRatio(high) - target;
  if (high_error < 0.0) {
    return std::nullopt;
  }
  double low = 0.0;
  double low_error = -target;
  // False position with the Illinois modification: when the same end is
  // kept twice in a row, its error is halved, so the bracket closes from
  // both sides.
  int last_moved = 0;
  double estimate = high;
  for (int iteration = 0; iteration < kMaximumSolveIterations &&
                          high - low > kAmplitudeTolerance * high;
       ++iteration) {
    estimate =
        ((low * high_error) - (high * low_error)) / (high_error - low_error);
    const double error = LevelRatio(estimate) - target;
    if (error == 0.0) {
      break;
    }
    if (error > 0.0) {
      high = estimate;
      high_error = error;
      if (last_moved > 0) {
        low_error *= 0.5;
      }
      last_moved = 1;
    } else {
      low = estimate;
      low_error = error;
      if (last_moved < 0) {
        high_error *= 0.5;
      }
      last_moved = -1;
    }
  }
  return estimate;
}

void PassThroughSignalCombiner::Process(const CarrierPhaseBlock& input,
                                        CarrierPhaseBlock* output) {
  *output = input;
}

void PassThroughSignalCombiner::Finish(CarrierPhaseBlock* output) {
  *output = CarrierPhaseBlock{};
}

AudioSignalCombiner::AudioSignalCombiner(double subcarrier_amplitude,
                                         IAudioSubcarrierSource* audio)
    : amplitude_(subcarrier_amplitude), audio_(audio) {
  assert(audio_ != nullptr);
}

void AudioSignalCombiner::Process(const CarrierPhaseBlock& input,
                                  CarrierPhaseBlock* output) {
  const std::size_t size = input.phase_rad.size();
  assert(input.frequency_hz.size() == size);
  output->first_sample = input.first_sample;
  output->phase_rad = input.phase_rad;
  output->frequency_hz = input.frequency_hz;
  output->slice_level.resize(size);
  output->slice_slope_per_s.resize(size);
  if (size == 0) {
    return;
  }
  audio_->Render(input.first_sample, static_cast<std::int64_t>(size),
                 &subcarriers_);
  for (std::size_t index = 0; index < size; ++index) {
    const SinCosValue first = SinCosTurns(subcarriers_.phase_i_turns[index]);
    const SinCosValue second = SinCosTurns(subcarriers_.phase_ii_turns[index]);
    const double slice = -amplitude_ * (first.cos + second.cos);
    if (!(std::abs(slice) < kSliceLevelLimit)) {
      const std::int64_t sample =
          input.first_sample + static_cast<std::int64_t>(index);
      throw std::runtime_error(
          "recording_signal_combiner: the slice level reaches " +
          FormatDouble(slice) + " at t = " +
          FormatDouble(static_cast<double>(sample) / kModellingRateHz) +
          " s; |s| must stay below 0.95 (register S6.slice_limit)");
    }
    output->slice_level[index] = slice;
    output->slice_slope_per_s[index] =
        amplitude_ * kTwoPi *
        ((subcarriers_.frequency_i_hz[index] * first.sin) +
         (subcarriers_.frequency_ii_hz[index] * second.sin));
  }
}

void AudioSignalCombiner::Finish(CarrierPhaseBlock* output) {
  *output = CarrierPhaseBlock{};
  audio_->Finish();
}

}  // namespace ld_creator
