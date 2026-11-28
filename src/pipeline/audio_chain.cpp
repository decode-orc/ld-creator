/*
 * File:        audio_chain.cpp
 * Module:      pipeline
 * Purpose:     Builds S6 and the analogue audio stages (A1, A3, A4) feeding it
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/pipeline/audio_chain.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "ld_creator/project/number_format.h"
#include "ld_creator/standards/iec_60857.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

constexpr double kMicrosecondsPerSecond = 1e6;
constexpr const char* kOverDeviationKey =
    "audio_subcarrier_modulator.deviation_khz_at_full_scale";

std::vector<std::string> ChannelNames() { return {"I", "II"}; }

}  // namespace

TappedAudioSource::TappedAudioSource(
    IAudioSampleSource* source,
    std::vector<std::unique_ptr<SampledTapWriter>> taps)
    : source_(source), taps_(std::move(taps)) {
  assert(source_ != nullptr);
}

bool TappedAudioSource::ReadBlock(AudioSampleBlock* block) {
  if (!source_->ReadBlock(block)) {
    return false;
  }
  if (!taps_.empty()) {
    const std::size_t size = block->channel_i.size();
    interleaved_.resize(2 * size);
    for (std::size_t index = 0; index < size; ++index) {
      interleaved_[2 * index] = block->channel_i[index];
      interleaved_[(2 * index) + 1] = block->channel_ii[index];
    }
    for (const auto& tap : taps_) {
      tap->Write(block->first_sample, interleaved_);
    }
  }
  return true;
}

void TappedAudioSource::Finish() {
  for (const auto& tap : taps_) {
    tap->Finish();
  }
  taps_.clear();
}

RecordingSignalStages::RecordingSignalStages(const PreparedRun& run,
                                             IByteSourceFactory* sources,
                                             IByteSinkFactory* sinks) {
  const ProjectConfig& config = run.config;
  if (!config.HasAnalogueAudio()) {
    combiner_ = std::make_unique<PassThroughSignalCombiner>();
    return;
  }
  const std::int64_t first_frame = config.input.first_frame;
  const auto tap_identity = [](const TapConfig& tap, const char* stage,
                               const char* representation, const char* unit) {
    return TapIdentity{.stage = stage,
                       .representation = representation,
                       .unit = unit,
                       .first_frame = tap.first_frame,
                       .frame_count = tap.frame_count};
  };

  // A1, with the run's audio_input taps: WAV sample index m, at
  // t_m = (m − N(0)/D)/48 000 Hz (AudioPositionNumerator).
  const SampleClock audio_clock{
      .rate_hz = static_cast<double>(kAudioSampleRateHz),
      .origin_samples =
          -static_cast<double>(AudioPositionNumerator(0, first_frame)) /
          static_cast<double>(kAudioPositionDenominator)};
  std::vector<std::unique_ptr<SampledTapWriter>> input_taps;
  std::vector<std::unique_ptr<SampledTapWriter>> modulator_taps;
  const SampleClock fm_clock{.rate_hz = kModellingRateHz,
                             .origin_samples = 0.0};
  for (const TapConfig& tap : config.taps) {
    if (tap.stage == "audio_input") {
      input_taps.push_back(std::make_unique<SampledTapWriter>(
          sinks, tap.path,
          tap_identity(tap, "audio_input", "DA1", "full scale = 1"),
          audio_clock, AudioSampleAtFrameStart(first_frame + tap.first_frame),
          AudioSampleAtFrameStart(first_frame + tap.first_frame +
                                  tap.frame_count),
          ChannelNames()));
    } else if (tap.stage == "audio_subcarrier_modulator") {
      modulator_taps.push_back(std::make_unique<SampledTapWriter>(
          sinks, tap.path,
          tap_identity(tap, "audio_subcarrier_modulator", "DA2", "Hz"),
          fm_clock, tap.first_frame * kModellingSamplesPerFrame,
          (tap.first_frame + tap.frame_count) * kModellingSamplesPerFrame,
          ChannelNames()));
    }
  }

  wav_ = sources->Open(run.audio_path);
  input_ = std::make_unique<AudioInput>(
      wav_.get(), run.audio_layout, first_frame, run.frame_count,
      kAudioBlockSamples, kAudioContextSamples);
  tapped_input_ =
      std::make_unique<TappedAudioSource>(input_.get(), std::move(input_taps));
  pre_emphasis_ = std::make_unique<AudioPreEmphasis>(
      config.audio_pre_emphasis.t1_us / kMicrosecondsPerSecond,
      tapped_input_.get());
  const bool allow_over_deviation =
      std::find(config.allow_out_of_tolerance.begin(),
                config.allow_out_of_tolerance.end(),
                kOverDeviationKey) != config.allow_out_of_tolerance.end();
  modulator_ = std::make_unique<AudioSubcarrierModulator>(
      config.audio_subcarrier_modulator, allow_over_deviation, first_frame,
      pre_emphasis_.get(), std::move(modulator_taps));

  const double level_db =
      config.recording_signal_combiner.analogue_level_db.value_or(
          iec60857::kAnalogueAudioLevelDb);
  const std::optional<double> amplitude = AnalogueSubcarrierAmplitude(level_db);
  if (!amplitude) {
    throw std::runtime_error("recording_signal_combiner.analogue_level_db = " +
                             FormatDouble(level_db) +
                             " needs a slice level beyond the S6 limit");
  }
  slice_peak_ = 2.0 * *amplitude;
  combiner_ =
      std::make_unique<AudioSignalCombiner>(*amplitude, modulator_.get());
}

void RecordingSignalStages::Finish() {
  if (tapped_input_) {
    tapped_input_->Finish();
  }
}

}  // namespace ld_creator
