/*
 * File:        audio_chain.cpp
 * Module:      pipeline
 * Purpose:     Builds S6 and the audio and EFM stages (A1–A4, E1–E2) feeding it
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
#include "ld_creator/standards/standard_timing.h"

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

std::unique_ptr<AudioInput> MakeRunAudioInput(IByteSource* wav,
                                              const PreparedRun& run) {
  const ProjectConfig& config = run.config;
  const StandardTiming& timing = TimingFor(run.standard);
  if (!config.audio_compressor.enabled) {
    return std::make_unique<AudioInput>(
        wav, run.audio_layout, timing, config.input.first_frame,
        run.frame_count, kAudioBlockSamples, kAudioContextSamples,
        kAudioContextSamples);
  }
  // A2 starts at rest at WAV sample 0 (A2 note, "Start") and looks W
  // samples beyond the last sample it emits.
  return std::make_unique<AudioInput>(
      wav, run.audio_layout, timing, config.input.first_frame, run.frame_count,
      kAudioBlockSamples,
      AudioSampleAtFrameStart(timing, config.input.first_frame),
      kAudioContextSamples + kAudioKernelHalfWidth);
}

std::unique_ptr<AudioCompressor> MakeAudioCompressor(
    const PreparedRun& run, IAudioSampleSource* source) {
  const ProjectConfig& config = run.config;
  if (!config.audio_compressor.enabled) {
    return nullptr;
  }
  // A2 emits what A1 would read without it: the run and its context.
  const StandardTiming& timing = TimingFor(run.standard);
  const std::int64_t first =
      AudioSampleAtFrameStart(timing, config.input.first_frame);
  const std::int64_t end = AudioSampleAtFrameStart(
      timing, config.input.first_frame + run.frame_count);
  return std::make_unique<AudioCompressor>(
      config.audio_compressor.mode, source,
      std::max<std::int64_t>(0, first - kAudioContextSamples),
      end + kAudioContextSamples, kAudioBlockSamples);
}

TappedEfmRunSource::TappedEfmRunSource(
    IEfmRunSource* source, std::vector<std::unique_ptr<EfmRunTapWriter>> taps)
    : source_(source), taps_(std::move(taps)) {
  assert(source_ != nullptr);
}

bool TappedEfmRunSource::ReadRuns(std::vector<EfmRun>* runs) {
  const bool more = source_->ReadRuns(runs);
  for (const auto& tap : taps_) {
    tap->Write(*runs);
  }
  return more;
}

void TappedEfmRunSource::Finish() {
  for (const auto& tap : taps_) {
    tap->Finish();
  }
  taps_.clear();
}

namespace {

TapIdentity IdentityOf(const TapConfig& tap, const char* stage,
                       const char* representation, const char* unit) {
  return TapIdentity{.stage = stage,
                     .representation = representation,
                     .unit = unit,
                     .first_frame = tap.first_frame,
                     .frame_count = tap.frame_count};
}

}  // namespace

RecordingSignalStages::RecordingSignalStages(const PreparedRun& run,
                                             IByteSourceFactory* sources,
                                             IByteSinkFactory* sinks) {
  const ProjectConfig& config = run.config;
  if (!config.HasAnalogueAudio() && !config.HasEfm()) {
    combiner_ = std::make_unique<PassThroughSignalCombiner>();
    return;
  }
  // The amplitudes setup solved, or the solve here for a run prepared
  // without it.
  RecordingAmplitudes amplitudes = run.amplitudes;
  if ((config.HasAnalogueAudio() && amplitudes.subcarrier == 0.0) ||
      (config.HasEfm() && amplitudes.efm == 0.0)) {
    const RecordingSignalCombinerConfig& combiner =
        config.recording_signal_combiner;
    const LaserVisionValues& values = LaserVisionValuesFor(run.standard);
    const double analogue_db = combiner.analogue_level_db.value_or(
        config.HasEfm() ? values.analogue_audio_level_with_efm_db
                        : values.analogue_audio_level_db);
    const std::optional<RecordingAmplitudes> solved = RecordingAmplitudesFor(
        ReferenceEfmStatisticsFor(run.standard),
        config.HasAnalogueAudio() ? std::optional<double>(analogue_db)
                                  : std::nullopt,
        config.HasEfm() ? std::optional<double>(combiner.efm_level_db)
                        : std::nullopt);
    if (!solved) {
      throw std::runtime_error(
          "recording_signal_combiner: analogue_level_db = " +
          FormatDouble(analogue_db) +
          " and efm_level_db = " + FormatDouble(combiner.efm_level_db) +
          " need a slice level beyond the level calibration "
          "(register S6.slice_limit)");
    }
    amplitudes = *solved;
  }
  if (config.HasAnalogueAudio()) {
    BuildAudio(run, sources, sinks);
  }
  if (config.HasEfm()) {
    BuildEfm(run, sources, sinks);
  }
  slice_peak_ = SlicePeakBound(amplitudes);
  combiner_ = std::make_unique<SliceLevelCombiner>(
      amplitudes, modulator_.get(), shaper_.get(),
      TimingFor(run.standard).modelling_rate_hz_value);
}

void RecordingSignalStages::BuildAudio(const PreparedRun& run,
                                       IByteSourceFactory* sources,
                                       IByteSinkFactory* sinks) {
  const ProjectConfig& config = run.config;
  const StandardTiming& timing = TimingFor(run.standard);
  const std::int64_t first_frame = config.input.first_frame;
  const std::int64_t frame_samples = timing.modelling_samples_per_frame;
  // A1, with the run's audio_input taps: WAV sample index m, at
  // t_m = (m − N(0)/D)/48 000 Hz (AudioPositionNumerator).
  const AudioPositionScale position_scale = AudioPositionScaleFor(timing);
  const SampleClock audio_clock{
      .rate_hz = static_cast<double>(kAudioSampleRateHz),
      .origin_samples = -static_cast<double>(AudioPositionNumerator(
                            position_scale, 0, first_frame)) /
                        static_cast<double>(position_scale.denominator)};
  std::vector<std::unique_ptr<SampledTapWriter>> input_taps;
  std::vector<std::unique_ptr<SampledTapWriter>> compressor_taps;
  std::vector<std::unique_ptr<SampledTapWriter>> modulator_taps;
  const SampleClock fm_clock{.rate_hz = timing.modelling_rate_hz_value,
                             .origin_samples = 0.0};
  for (const TapConfig& tap : config.taps) {
    if (tap.stage == "audio_input" || tap.stage == "audio_compressor") {
      auto& taps = tap.stage == "audio_input" ? input_taps : compressor_taps;
      taps.push_back(std::make_unique<SampledTapWriter>(
          sinks, tap.path,
          IdentityOf(
              tap,
              tap.stage == "audio_input" ? "audio_input" : "audio_compressor",
              "DA1", "full scale = 1"),
          audio_clock,
          AudioSampleAtFrameStart(timing, first_frame + tap.first_frame),
          AudioSampleAtFrameStart(
              timing, first_frame + tap.first_frame + tap.frame_count),
          ChannelNames()));
    } else if (tap.stage == "audio_subcarrier_modulator") {
      modulator_taps.push_back(std::make_unique<SampledTapWriter>(
          sinks, tap.path,
          IdentityOf(tap, "audio_subcarrier_modulator", "DA2", "Hz"), fm_clock,
          tap.first_frame * frame_samples,
          (tap.first_frame + tap.frame_count) * frame_samples, ChannelNames()));
    }
  }

  wav_ = sources->Open(run.audio_path);
  input_ = MakeRunAudioInput(wav_.get(), run);
  tapped_input_ =
      std::make_unique<TappedAudioSource>(input_.get(), std::move(input_taps));
  compressor_ = MakeAudioCompressor(run, tapped_input_.get());
  tapped_compressor_ = std::make_unique<TappedAudioSource>(
      compressor_ ? static_cast<IAudioSampleSource*>(compressor_.get())
                  : tapped_input_.get(),
      std::move(compressor_taps));
  pre_emphasis_ = std::make_unique<AudioPreEmphasis>(
      config.audio_pre_emphasis.t1_us / kMicrosecondsPerSecond,
      tapped_compressor_.get());
  const bool allow_over_deviation =
      std::find(config.allow_out_of_tolerance.begin(),
                config.allow_out_of_tolerance.end(),
                kOverDeviationKey) != config.allow_out_of_tolerance.end();
  modulator_ = std::make_unique<AudioSubcarrierModulator>(
      config.audio_subcarrier_modulator, timing, allow_over_deviation,
      first_frame, pre_emphasis_.get(), std::move(modulator_taps));
}

void RecordingSignalStages::BuildEfm(const PreparedRun& run,
                                     IByteSourceFactory* sources,
                                     IByteSinkFactory* sinks) {
  const ProjectConfig& config = run.config;
  const StandardTiming& timing = TimingFor(run.standard);
  const std::int64_t first_frame = config.input.first_frame;
  const std::int64_t frame_samples = timing.modelling_samples_per_frame;
  std::vector<std::unique_ptr<EfmRunTapWriter>> input_taps;
  std::vector<std::unique_ptr<SampledTapWriter>> shaper_taps;
  const SampleClock fm_clock{.rate_hz = timing.modelling_rate_hz_value,
                             .origin_samples = 0.0};
  for (const TapConfig& tap : config.taps) {
    if (tap.stage == "efm_input") {
      input_taps.push_back(std::make_unique<EfmRunTapWriter>(
          sinks, tap.path, IdentityOf(tap, "efm_input", "DE1", "channel bits"),
          timing, first_frame,
          static_cast<double>(tap.first_frame) / timing.frame_rate_hz_value,
          static_cast<double>(tap.first_frame + tap.frame_count) /
              timing.frame_rate_hz_value));
    } else if (tap.stage == "efm_signal_shaper") {
      shaper_taps.push_back(std::make_unique<SampledTapWriter>(
          sinks, tap.path, IdentityOf(tap, "efm_signal_shaper", "DE2", "e"),
          fm_clock, tap.first_frame * frame_samples,
          (tap.first_frame + tap.frame_count) * frame_samples));
    }
  }
  shaper_response_ =
      std::make_unique<EfmShaperResponse>(config.efm_signal_shaper);
  efm_ = sources->Open(config.input.efm_path.value_or(""));
  efm_input_ = std::make_unique<EfmInput>(
      efm_.get(), &run.efm_index, timing, first_frame, run.frame_count,
      kEfmLeadInTimeConstants * shaper_response_->SlowestTimeConstantS());
  tapped_efm_ = std::make_unique<TappedEfmRunSource>(efm_input_.get(),
                                                     std::move(input_taps));
  shaper_ = std::make_unique<EfmSignalShaper>(*shaper_response_, timing,
                                              first_frame, tapped_efm_.get(),
                                              std::move(shaper_taps));
}

void RecordingSignalStages::Finish() {
  if (tapped_input_) {
    tapped_input_->Finish();
    tapped_compressor_->Finish();
  }
  if (tapped_efm_) {
    tapped_efm_->Finish();
  }
}

}  // namespace ld_creator
