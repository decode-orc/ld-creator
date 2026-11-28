/*
 * File:        audio_subcarrier_modulator.cpp
 * Module:      audio_subcarrier_modulator
 * Purpose:     A4: phases of the IEC 60857 8 line-locked audio FM subcarriers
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
#include "ld_creator/standards/iec_60857.h"
#include "ld_creator/standards/ntsc_timing.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

constexpr double kHzPerKhz = 1000.0;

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
    std::int64_t quarter_lines) {
  // Fm = 6·910 fH, so f_c/Fm = (q/4)/(6·910).
  const std::int64_t denominator = iec60857::kQuartersPerLine *
                                   kModellingRateMultiple *
                                   ntsc::kSamplesPerLine;
  const std::int64_t divisor = std::gcd(quarter_lines, denominator);
  return {.numerator = quarter_lines / divisor,
          .denominator = denominator / divisor};
}

double SubcarrierFrequencyHz(std::int64_t quarter_lines) {
  return static_cast<double>(quarter_lines * ntsc::kLineFrequencyNumeratorHz) /
         static_cast<double>(iec60857::kQuartersPerLine *
                             ntsc::kLineFrequencyDenominator);
}

AudioSubcarrierModulator::AudioSubcarrierModulator(
    const AudioSubcarrierModulatorConfig& config, bool allow_over_deviation,
    std::int64_t first_frame, AudioPreEmphasis* pre_emphasis,
    std::vector<std::unique_ptr<SampledTapWriter>> taps)
    : sign_(config.polarity == AudioPolarity::kPositive ? 1.0 : -1.0),
      deviation_hz_(config.deviation_khz_at_full_scale * kHzPerKhz),
      allow_over_deviation_(allow_over_deviation),
      first_frame_(first_frame),
      pre_emphasis_(pre_emphasis),
      taps_(std::move(taps)),
      ratio_i_(SubcarrierCyclesPerModellingSample(
          iec60857::kAudioChannelIQuarterLines)),
      ratio_ii_(SubcarrierCyclesPerModellingSample(
          iec60857::kAudioChannelIIQuarterLines)),
      frequency_i_hz_(
          SubcarrierFrequencyHz(iec60857::kAudioChannelIQuarterLines)),
      frequency_ii_hz_(
          SubcarrierFrequencyHz(iec60857::kAudioChannelIIQuarterLines)) {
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
    if (allow_over_deviation_ ||
        std::abs(deviation_hz) < iec60857::kAudioPeakDeviationLimitHz) {
      return;
    }
    const std::int64_t frame =
        first_frame_ + (sample / kModellingSamplesPerFrame);
    throw std::runtime_error(
        std::string("audio_subcarrier_modulator: channel ") +
        ChannelName(channel) + " deviates by " +
        FormatDouble(std::abs(deviation_hz) / kHzPerKhz) + " kHz at t = " +
        FormatDouble(static_cast<double>(sample) / kModellingRateHz) +
        " s (frame " + std::to_string(frame) +
        "), beyond the IEC 60857 §8.1 limit of ±150 kHz (list "
        "audio_subcarrier_modulator.deviation_khz_at_full_scale in "
        "allow_out_of_tolerance to allow it)");
  };
  for (std::size_t index = 0; index < size; ++index) {
    const std::int64_t sample = first_sample + static_cast<std::int64_t>(index);
    const PreEmphasisedPair value = pre_emphasis_->At(
        AudioPositionOf(AudioPositionNumerator(sample, first_frame_)));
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

AudioDeviationPeak ScanAudioDeviation(IAudioSampleSource* source, double t1_s,
                                      double deviation_hz_at_full_scale,
                                      std::int64_t first_frame,
                                      std::int64_t frame_count) {
  constexpr std::int64_t kPoints = kDeviationScanPointsPerSample;
  AudioPreEmphasis pre_emphasis(t1_s, source);
  // Grid point g is at u = g/16; the run is u_0 ≤ u < u_end, i.e.
  // 16·N(0) ≤ g·D < 16·N(end) with u = N/D (AudioPositionNumerator).
  const std::int64_t begin_numerator = AudioPositionNumerator(0, first_frame);
  const std::int64_t end_numerator = AudioPositionNumerator(
      frame_count * kModellingSamplesPerFrame, first_frame);
  const std::int64_t first_point =
      -FloorDivide(-kPoints * begin_numerator, kAudioPositionDenominator);
  const std::int64_t end_point =
      -FloorDivide(-kPoints * end_numerator, kAudioPositionDenominator);
  // File frame G starts at N = 8008·G·D/5 − 22·57 (the position of its
  // first Fm sample), so point g is in frame
  // ⌊(g·D + 16·22·57) / (16·8008·D/5)⌋.
  const std::int64_t frame_step =
      kAudioSamplesPerSequence *
      (kAudioPositionDenominator / kAudioFramesPerSequence);
  const std::int64_t frame_offset = kAudioPositionScale * kFmPositionOrigin;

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
        std::max(deviation_i, deviation_ii) >=
            iec60857::kAudioPeakDeviationLimitHz) {
      peak.first_frame_beyond_limit = FloorDivide(
          (point * kAudioPositionDenominator) + (kPoints * frame_offset),
          kPoints * frame_step);
    }
  }
  return peak;
}

}  // namespace ld_creator
