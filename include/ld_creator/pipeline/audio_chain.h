/*
 * File:        audio_chain.h
 * Module:      pipeline
 * Purpose:     Builds S6 and the analogue audio stages (A1, A3, A4) feeding it
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/diagnostics/tap_writer.h"
#include "ld_creator/pipeline/run_setup.h"
#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"

namespace ld_creator {

// DA1 blocks read in 48 kHz samples: about 85 ms. Affects memory and speed
// only.
inline constexpr std::int64_t kAudioBlockSamples = 4096;

// Writes the DA1 blocks passing from `source` to the audio_input taps (two
// channels, I and II, as fractions of full scale), then hands them on.
//
// Thread safety: one thread at a time. Ownership: borrows `source`; owns
// the writers.
class TappedAudioSource final : public IAudioSampleSource {
 public:
  TappedAudioSource(IAudioSampleSource* source,
                    std::vector<std::unique_ptr<SampledTapWriter>> taps);

  bool ReadBlock(AudioSampleBlock* block) override;
  // Finishes the taps; once, after the last ReadBlock().
  void Finish();

 private:
  IAudioSampleSource* source_;
  std::vector<std::unique_ptr<SampledTapWriter>> taps_;
  std::vector<double> interleaved_;
};

// The recording signal combiner (S6) of a run and, with input.audio_pair,
// the analogue audio stages behind it: A1 reads the WAV with its context,
// A3 pre-emphasises it, A4 modulates the subcarriers, and S6 pulls DA2 for
// each D3 block. Without audio, S6 is the pass-through.
//
// Thread safety: the stages run on S6's thread. Ownership: owns every stage
// and the WAV's byte source; borrows the factories during construction.
class RecordingSignalStages {
 public:
  // Throws std::runtime_error if the WAV cannot be opened or the analogue
  // level is beyond the S6 limit (validation rejects both first).
  RecordingSignalStages(const PreparedRun& run, IByteSourceFactory* sources,
                        IByteSinkFactory* sinks);

  IRecordingSignalCombiner* Combiner() { return combiner_.get(); }

  // A bound on |s|: 2·a_A with analogue audio, 0 without.
  [[nodiscard]] double SlicePeak() const { return slice_peak_; }

  // Finishes the audio_input taps. Call once the chain has closed.
  void Finish();

 private:
  std::unique_ptr<IByteSource> wav_;
  std::unique_ptr<AudioInput> input_;
  std::unique_ptr<TappedAudioSource> tapped_input_;
  std::unique_ptr<AudioPreEmphasis> pre_emphasis_;
  std::unique_ptr<AudioSubcarrierModulator> modulator_;
  std::unique_ptr<IRecordingSignalCombiner> combiner_;
  double slice_peak_ = 0.0;
};

}  // namespace ld_creator
