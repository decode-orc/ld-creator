/*
 * File:        audio_sources.h
 * Module:      tests
 * Purpose:     In-memory DA1 sources and test tones for the audio stage tests
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <utility>
#include <vector>

#include "ld_creator/audio_input/audio_input.h"
#include "ntsc_constants.h"

namespace ld_creator::test {

// Delivers two channels of samples from WAV sample `first_sample` on, in
// blocks of `block_samples`.
class VectorAudioSource final : public IAudioSampleSource {
 public:
  VectorAudioSource(std::vector<double> channel_i,
                    std::vector<double> channel_ii, std::int64_t first_sample,
                    std::size_t block_samples)
      : channel_i_(std::move(channel_i)),
        channel_ii_(std::move(channel_ii)),
        first_sample_(first_sample),
        block_samples_(block_samples) {}

  bool ReadBlock(AudioSampleBlock* block) override {
    if (next_ >= channel_i_.size()) {
      return false;
    }
    const std::size_t end = std::min(channel_i_.size(), next_ + block_samples_);
    const auto from = static_cast<std::ptrdiff_t>(next_);
    const auto to = static_cast<std::ptrdiff_t>(end);
    block->first_sample = first_sample_ + static_cast<std::int64_t>(next_);
    block->channel_i.assign(channel_i_.begin() + from, channel_i_.begin() + to);
    block->channel_ii.assign(channel_ii_.begin() + from,
                             channel_ii_.begin() + to);
    next_ = end;
    return true;
  }

 private:
  std::vector<double> channel_i_;
  std::vector<double> channel_ii_;
  std::int64_t first_sample_;
  std::size_t block_samples_;
  std::size_t next_ = 0;
};

// Time of WAV sample m on a run from frame 0 (A1 note, "Sample times").
inline double SampleTime(std::int64_t sample) {
  return (ntsc::kStoredOriginSamples / ntsc::kSampleRateHz) +
         (static_cast<double>(sample) / 48000.0);
}

// x(t_m) for m = first … first + count − 1, rounded to a 24-bit code.
inline std::vector<double> SampledCodes(const std::function<double(double)>& x,
                                        std::int64_t first,
                                        std::int64_t count) {
  std::vector<double> samples;
  for (std::int64_t m = first; m < first + count; ++m) {
    samples.push_back(std::round(x(SampleTime(m)) * 8388608.0) / 8388608.0);
  }
  return samples;
}

// x(t_m) for m = first … first + count − 1 on a run from frame 0 of
// `timing`, t_m = o/4fsc + m/48 000 Hz, rounded to a 24-bit code.
inline std::vector<double> SampledCodesOn(
    const StandardTiming& timing, const std::function<double(double)>& x,
    std::int64_t first, std::int64_t count) {
  std::vector<double> samples;
  for (std::int64_t m = first; m < first + count; ++m) {
    const double t =
        timing.StoredOriginTimeS() + (static_cast<double>(m) / 48000.0);
    samples.push_back(std::round(x(t) * 8388608.0) / 8388608.0);
  }
  return samples;
}

// A sine of `amplitude` (fraction of full scale) at `frequency_hz`.
inline std::function<double(double)> Sine(double amplitude,
                                          double frequency_hz) {
  return [=](double t) {
    return amplitude * std::sin(2.0 * std::numbers::pi * frequency_hz * t);
  };
}

}  // namespace ld_creator::test
