/*
 * File:        video_rate_converter.cpp
 * Module:      video_rate_converter
 * Purpose:     S2: band-limited interpolation of 4fsc video to the modelling
 * rate
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/video_rate_converter/video_rate_converter.h"

#include <algorithm>
#include <cstddef>
#include <numeric>

#include "ld_creator/dsp/kaiser_window.h"
#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

constexpr auto kHalfWidth = static_cast<std::int64_t>(kInterpolatorHalfWidth);
constexpr std::int64_t kTaps = 2 * kHalfWidth;

constexpr double kPi = kTwoPi / 2.0;

std::int64_t FloorDivide(std::int64_t numerator, std::int64_t denominator) {
  std::int64_t quotient = numerator / denominator;
  if ((numerator % denominator != 0) &&
      ((numerator < 0) != (denominator < 0))) {
    --quotient;
  }
  return quotient;
}

// Index of the input sample at or before output sample m's position, and the
// remaining fraction's numerator (over the ratio's denominator).
struct OutputPosition {
  std::int64_t base_input = 0;
  std::int64_t fraction_numerator = 0;
};

OutputPosition PositionOf(const OutputPositionRatio& ratio,
                          std::int64_t output) {
  const std::int64_t numerator = (ratio.per_output * output) - ratio.offset;
  const std::int64_t base = FloorDivide(numerator, ratio.denominator);
  return {.base_input = base,
          .fraction_numerator = numerator - (base * ratio.denominator)};
}

// sinc(x) = sin(πx)/(πx), and sinc(0) = 1: a PAL output sample falls on an
// input sample (u_m whole for m ≡ 3 mod 6); an NTSC one never does.
double Sinc(double x) {
  if (x == 0.0) {
    return 1.0;
  }
  return SinTurns(0.5 * x) / (kPi * x);
}

}  // namespace

OutputPositionRatio OutputPositionRatioFor(const StandardTiming& timing) {
  // t_m = m / Fm and input sample n is at (n + o) / 4fsc, so u_m = m/M − o,
  // o = o_n/o_d in lowest terms. Over D = lcm(M, o_d):
  // u_m = ((D/M)·m − (D/o_d)·o_n)/D.
  const std::int64_t multiple = timing.modelling_rate_multiple;
  const Rational& origin = timing.stored_origin_samples;
  const std::int64_t denominator = std::lcm(multiple, origin.denominator);
  const OutputPositionRatio ratio{
      .per_output = denominator / multiple,
      .offset =
          CheckedMultiply(denominator / origin.denominator, origin.numerator),
      .denominator = denominator};
  // Headroom: the longest run's last output position.
  CheckedMultiply(
      ratio.per_output,
      CheckedMultiply(timing.modelling_samples_per_frame, kMaximumRunFrames));
  return ratio;
}

std::vector<InterpolatorPhase> InterpolatorPhases(
    const StandardTiming& timing) {
  const OutputPositionRatio ratio = OutputPositionRatioFor(timing);
  std::vector<InterpolatorPhase> phases(
      static_cast<std::size_t>(timing.modelling_rate_multiple));
  for (std::int64_t phase = 0; phase < timing.modelling_rate_multiple;
       ++phase) {
    const OutputPosition position = PositionOf(ratio, phase);
    const double fraction = static_cast<double>(position.fraction_numerator) /
                            static_cast<double>(ratio.denominator);
    InterpolatorPhase& weights = phases[static_cast<std::size_t>(phase)];
    double sum = 0.0;
    for (std::int64_t j = 0; j < kTaps; ++j) {
      // Distance from output position to input base − H + 1 + j.
      const double x = fraction + static_cast<double>(kHalfWidth - 1 - j);
      const double weight =
          Sinc(x) *
          KaiserWindow(x / static_cast<double>(kHalfWidth), kInterpolatorBeta);
      weights[static_cast<std::size_t>(j)] = weight;
      sum += weight;
    }
    for (double& weight : weights) {
      weight /= sum;
    }
  }
  return phases;
}

VideoRateConverter::VideoRateConverter(const StandardTiming& timing)
    : multiple_(timing.modelling_rate_multiple),
      position_(OutputPositionRatioFor(timing)),
      phases_(InterpolatorPhases(timing)) {}

void VideoRateConverter::Process(const IreSampleBlock& input,
                                 IreSampleBlock* output) {
  history_.insert(history_.end(), input.ire.begin(), input.ire.end());
  input_count_ += static_cast<std::int64_t>(input.ire.size());
  Emit(/*at_end=*/false, output);
}

void VideoRateConverter::Finish(IreSampleBlock* output) {
  Emit(/*at_end=*/true, output);
}

void VideoRateConverter::Emit(bool at_end, IreSampleBlock* output) {
  output->first_sample = next_output_;
  output->ire.clear();
  const std::int64_t output_end = multiple_ * input_count_;
  while (next_output_ < output_end) {
    const OutputPosition position = PositionOf(position_, next_output_);
    const std::int64_t first_input = position.base_input - kHalfWidth + 1;
    const std::int64_t last_input = position.base_input + kHalfWidth;
    if (!at_end && last_input >= input_count_) {
      break;
    }
    const InterpolatorPhase& weights =
        phases_[static_cast<std::size_t>(next_output_ % multiple_)];
    double sum = 0.0;
    if (first_input >= history_first_ && last_input < input_count_) {
      const double* samples =
          history_.data() +
          static_cast<std::ptrdiff_t>(first_input - history_first_);
      for (std::size_t j = 0; j < weights.size(); ++j) {
        sum += weights[j] * samples[j];
      }
    } else {
      // At either end of the run: samples outside it are 0 IRE.
      for (std::int64_t j = 0; j < kTaps; ++j) {
        const std::int64_t index = first_input + j;
        if (index >= 0 && index < input_count_) {
          sum += weights[static_cast<std::size_t>(j)] *
                 history_[static_cast<std::size_t>(index - history_first_)];
        }
      }
    }
    output->ire.push_back(sum);
    ++next_output_;
  }
  // Keep only what the next output sample needs.
  const std::int64_t keep_from = std::max<std::int64_t>(
      0, PositionOf(position_, next_output_).base_input - kHalfWidth + 1);
  if (keep_from > history_first_) {
    const std::int64_t drop = std::min<std::int64_t>(
        keep_from - history_first_, static_cast<std::int64_t>(history_.size()));
    history_.erase(history_.begin(),
                   history_.begin() + static_cast<std::ptrdiff_t>(drop));
    history_first_ += drop;
  }
}

}  // namespace ld_creator
