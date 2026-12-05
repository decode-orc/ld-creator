/*
 * File:        audio_subcarrier_modulator.cpp
 * Module:      audio_subcarrier_modulator
 * Purpose:     A4: phases of the IEC 60857/60856 8 line-locked audio
 * subcarriers
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "ld_creator/project/number_format.h"

namespace ld_creator {

namespace {

constexpr double kHzPerKhz = 1000.0;
// IEC 60857-1986 8 and IEC 60856-1986 8: the subcarriers are given in
// quarters of fH.
constexpr std::int64_t kQuartersPerLine = 4;

std::int64_t FloorDivide(std::int64_t numerator, std::int64_t denominator) {
  std::int64_t quotient = numerator / denominator;
  if ((numerator % denominator != 0) &&
      ((numerator < 0) != (denominator < 0))) {
    --quotient;
  }
  return quotient;
}

const char* ChannelName(int channel) { return channel == 1 ? "I" : "II"; }

}  // namespace

SubcarrierCycleRatio SubcarrierCyclesPerModellingSample(
    const StandardTiming& timing, std::int64_t quarter_lines) {
  // f_c/Fm = (q/4)·fH/Fm, in lowest terms.
  const Rational ratio =
      Divide(Multiply(MakeRational(quarter_lines, kQuartersPerLine),
                      timing.line_frequency_hz),
             timing.modelling_rate_hz);
  // Headroom: n·numerator at the longest run's last sample.
  CheckedMultiply(
      ratio.numerator,
      CheckedMultiply(timing.modelling_samples_per_frame, kMaximumRunFrames));
  return {.numerator = ratio.numerator, .denominator = ratio.denominator};
}

double SubcarrierFrequencyHz(const StandardTiming& timing,
                             std::int64_t quarter_lines) {
  return Multiply(MakeRational(quarter_lines, kQuartersPerLine),
                  timing.line_frequency_hz)
      .Value();
}

AudioSubcarrierModulator::AudioSubcarrierModulator(
    const AudioSubcarrierModulatorConfig& config, const StandardTiming& timing,
    bool allow_over_deviation, std::int64_t first_frame,
    AudioPreEmphasis* pre_emphasis,
    std::vector<std::unique_ptr<SampledTapWriter>> taps)
    : standard_(timing.standard),
      modelling_rate_hz_(timing.modelling_rate_hz_value),
      modelling_samples_per_frame_(timing.modelling_samples_per_frame),
      peak_limit_hz_(
          LaserVisionValuesFor(timing.standard).audio_peak_deviation_limit_hz),
      position_scale_(AudioPositionScaleFor(timing)),
      sign_(config.polarity == AudioPolarity::kPositive ? 1.0 : -1.0),
      deviation_hz_(config.deviation_khz_at_full_scale * kHzPerKhz),
      allow_over_deviation_(allow_over_deviation),
      first_frame_(first_frame),
      pre_emphasis_(pre_emphasis),
      taps_(std::move(taps)),
      ratio_i_(SubcarrierCyclesPerModellingSample(
          timing, timing.audio_channel_i_quarter_lines)),
      ratio_ii_(SubcarrierCyclesPerModellingSample(
          timing, timing.audio_channel_ii_quarter_lines)),
      frequency_i_hz_(
          SubcarrierFrequencyHz(timing, timing.audio_channel_i_quarter_lines)),
      frequency_ii_hz_(SubcarrierFrequencyHz(
          timing, timing.audio_channel_ii_quarter_lines)) {
  assert(pre_emphasis_ != nullptr);
}

void AudioSubcarrierModulator::Render(std::int64_t first_sample,
                                      std::int64_t count,
                                      SubcarrierPhaseBlock* block) {
  assert(first_sample == next_sample_);
  assert(count >= 0);
  const auto size = static_cast<std::size_t>(count);
  block->first_sample = first_sample;
  block->phase_i_turns.resize(size);
  block->frequency_i_hz.resize(size);
  block->phase_ii_turns.resize(size);
  block->frequency_ii_hz.resize(size);
  if (!taps_.empty()) {
    tap_samples_.resize(2 * size);
  }
  const auto check = [this](double deviation_hz, int channel,
                            std::int64_t sample) {
    if (allow_over_deviation_ || std::abs(deviation_hz) < peak_limit_hz_) {
      return;
    }
    const std::int64_t frame =
        first_frame_ + (sample / modelling_samples_per_frame_);
    throw std::runtime_error(
        std::string("audio_subcarrier_modulator: channel ") +
        ChannelName(channel) + " deviates by " +
        FormatDouble(std::abs(deviation_hz) / kHzPerKhz) + " kHz at t = " +
        FormatDouble(static_cast<double>(sample) / modelling_rate_hz_) +
        " s (frame " + std::to_string(frame) + "), beyond the " +
        LaserVisionStandardName(standard_) + " §8.1 limit of ±" +
        FormatDouble(peak_limit_hz_ / kHzPerKhz) +
        " kHz (list "
        "audio_subcarrier_modulator.deviation_khz_at_full_scale in "
        "allow_out_of_tolerance to allow it)");
  };
  for (std::size_t index = 0; index < size; ++index) {
    const std::int64_t sample = first_sample + static_cast<std::int64_t>(index);
    const PreEmphasisedPair value = pre_emphasis_->At(AudioPositionOf(
        position_scale_,
        AudioPositionNumerator(position_scale_, sample, first_frame_)));
    if (sample == 0) {
      origin_i_s_ = value.channel_i.integral_s;
      origin_ii_s_ = value.channel_ii.integral_s;
    }
    const double deviation_i =
        sign_ * deviation_hz_ * value.channel_i.deviation;
    const double deviation_ii =
        sign_ * deviation_hz_ * value.channel_ii.deviation;
    check(deviation_i, 1, sample);
    check(deviation_ii, 2, sample);
    const auto phase = [&](const SubcarrierCycleRatio& ratio, double integral_s,
                           double origin_s) {
      const double carrier =
          static_cast<double>((ratio.numerator * sample) % ratio.denominator) /
          static_cast<double>(ratio.denominator);
      const double turns =
          carrier + (sign_ * deviation_hz_ * (integral_s - origin_s));
      return turns - std::floor(turns);
    };
    block->phase_i_turns[index] =
        phase(ratio_i_, value.channel_i.integral_s, origin_i_s_);
    block->phase_ii_turns[index] =
        phase(ratio_ii_, value.channel_ii.integral_s, origin_ii_s_);
    block->frequency_i_hz[index] = frequency_i_hz_ + deviation_i;
    block->frequency_ii_hz[index] = frequency_ii_hz_ + deviation_ii;
    if (!taps_.empty()) {
      tap_samples_[2 * index] = deviation_i;
      tap_samples_[(2 * index) + 1] = deviation_ii;
    }
  }
  for (const auto& tap : taps_) {
    tap->Write(first_sample, tap_samples_);
  }
  next_sample_ += count;
}

void AudioSubcarrierModulator::Finish() {
  for (const auto& tap : taps_) {
    tap->Finish();
  }
}

AudioDeviationPeak ScanAudioDeviation(const StandardTiming& timing,
                                      IAudioSampleSource* source, double t1_s,
                                      double deviation_hz_at_full_scale,
                                      std::int64_t first_frame,
                                      std::int64_t frame_count) {
  constexpr std::int64_t kPoints = kDeviationScanPointsPerSample;
  const AudioPositionScale scale = AudioPositionScaleFor(timing);
  const double peak_limit_hz =
      LaserVisionValuesFor(timing.standard).audio_peak_deviation_limit_hz;
  AudioPreEmphasis pre_emphasis(t1_s, source);
  // Grid point g is at u = g/16; the run is u_0 ≤ u < u_end, i.e.
  // 16·N(0) ≤ g·D < 16·N(end) with u = N/D (AudioPositionNumerator).
  const std::int64_t begin_numerator =
      AudioPositionNumerator(scale, 0, first_frame);
  const std::int64_t end_numerator = AudioPositionNumerator(
      scale, frame_count * timing.modelling_samples_per_frame, first_frame);
  const std::int64_t first_point = -FloorDivide(
      CheckedMultiply(-kPoints, begin_numerator), scale.denominator);
  const std::int64_t end_point =
      -FloorDivide(CheckedMultiply(-kPoints, end_numerator), scale.denominator);
  // File frame G starts at N = frame_step·G − scale·origin (the position of
  // its first Fm sample; NTSC 8008·G·D/5 − 22·57), so point g is in frame
  // ⌊(g·D + 16·scale·origin) / (16·frame_step)⌋.
  const std::int64_t frame_step = scale.frame_step;
  const std::int64_t frame_offset = scale.scale * scale.origin;

  AudioDeviationPeak peak;
  for (std::int64_t point = first_point; point < end_point; ++point) {
    const AudioPosition position{
        .interval = FloorDivide(point, kPoints),
        .z = (static_cast<double>(point -
                                  (FloorDivide(point, kPoints) * kPoints)) *
              (2.0 / static_cast<double>(kPoints))) -
             1.0};
    double y_i = 0.0;
    double y_ii = 0.0;
    pre_emphasis.DeviationAt(position, &y_i, &y_ii);
    const double deviation_i = std::abs(deviation_hz_at_full_scale * y_i);
    const double deviation_ii = std::abs(deviation_hz_at_full_scale * y_ii);
    if (deviation_i > peak.peak_hz) {
      peak.peak_hz = deviation_i;
      peak.peak_channel = 1;
    }
    if (deviation_ii > peak.peak_hz) {
      peak.peak_hz = deviation_ii;
      peak.peak_channel = 2;
    }
    if (!peak.first_frame_beyond_limit &&
        std::max(deviation_i, deviation_ii) >= peak_limit_hz) {
      peak.first_frame_beyond_limit =
          FloorDivide((point * scale.denominator) + (kPoints * frame_offset),
                      kPoints * frame_step);
    }
  }
  return peak;
}

}  // namespace ld_creator
