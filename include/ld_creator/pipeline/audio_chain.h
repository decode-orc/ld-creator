/*
 * File:        audio_chain.h
 * Module:      pipeline
 * Purpose:     Builds S6 and the audio and EFM stages (A1–A4, E1–E2) feeding it
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "ld_creator/audio_compressor/audio_compressor.h"
#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/diagnostics/tap_writer.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/efm_signal_shaper/efm_signal_shaper.h"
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

// A1 for a run: the run's samples with kAudioContextSamples on each side,
// or, with A2 enabled, from WAV sample 0 to W samples beyond that, since
// the compressor starts at rest at sample 0 and interpolates ahead.
std::unique_ptr<AudioInput> MakeRunAudioInput(IByteSource* wav,
                                              const PreparedRun& run);

// A2 for a run, emitting the samples A1 would without it; null when
// audio_compressor.enabled is false.
std::unique_ptr<AudioCompressor> MakeAudioCompressor(
    const PreparedRun& run, IAudioSampleSource* source);

// Writes the DE1 runs passing from `source` to the efm_input taps, then
// hands them on.
//
// Thread safety: one thread at a time. Ownership: borrows `source`; owns
// the writers.
class TappedEfmRunSource final : public IEfmRunSource {
 public:
  TappedEfmRunSource(IEfmRunSource* source,
                     std::vector<std::unique_ptr<EfmRunTapWriter>> taps);

  bool ReadRuns(std::vector<EfmRun>* runs) override;
  // Finishes the taps; once, after the last ReadRuns().
  void Finish();

 private:
  IEfmRunSource* source_;
  std::vector<std::unique_ptr<EfmRunTapWriter>> taps_;
};

// The recording signal combiner (S6) of a run and the stages behind it.
// With input.audio_pair: A1 reads the WAV with its context, A2 compresses
// it when enabled, A3 pre-emphasises it and A4 modulates the subcarriers. With
// input.efm_path: E1 places the t-values, from kEfmLeadInTimeConstants slowest
// time constants before the run, and E2 shapes them. S6 pulls DA2 and DE2 for
// each D3 block. With neither, S6 is the pass-through.
//
// Thread safety: the stages run on S6's thread. Ownership: owns every stage
// and the byte sources; borrows the factories during construction.
class RecordingSignalStages {
 public:
  // Throws std::runtime_error if an input cannot be opened or the levels
  // are beyond the level calibration (validation rejects both first).
  RecordingSignalStages(const PreparedRun& run, IByteSourceFactory* sources,
                        IByteSinkFactory* sinks);

  IRecordingSignalCombiner* Combiner() { return combiner_.get(); }

  // A bound on |s| (SlicePeakBound): 0 for video only.
  [[nodiscard]] double SlicePeak() const { return slice_peak_; }

  // Finishes the audio_input and efm_input taps. Call once the chain has
  // closed.
  void Finish();

 private:
  void BuildAudio(const PreparedRun& run, IByteSourceFactory* sources,
                  IByteSinkFactory* sinks);
  void BuildEfm(const PreparedRun& run, IByteSourceFactory* sources,
                IByteSinkFactory* sinks);

  std::unique_ptr<IByteSource> wav_;
  std::unique_ptr<AudioInput> input_;
  std::unique_ptr<TappedAudioSource> tapped_input_;
  std::unique_ptr<AudioCompressor> compressor_;
  std::unique_ptr<TappedAudioSource> tapped_compressor_;
  std::unique_ptr<AudioPreEmphasis> pre_emphasis_;
  std::unique_ptr<AudioSubcarrierModulator> modulator_;
  std::unique_ptr<IByteSource> efm_;
  std::unique_ptr<EfmInput> efm_input_;
  std::unique_ptr<TappedEfmRunSource> tapped_efm_;
  std::unique_ptr<EfmShaperResponse> shaper_response_;
  std::unique_ptr<EfmSignalShaper> shaper_;
  std::unique_ptr<IRecordingSignalCombiner> combiner_;
  double slice_peak_ = 0.0;
};

}  // namespace ld_creator
