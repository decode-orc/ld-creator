/*
 * File:        audio_input.h
 * Module:      audio_input
 * Purpose:     A1: reads a 48 kHz channel-pair WAV as channels I and II (DA1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ld_creator/cvbs_input/cvbs_video_input.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// CVBS spec, audio data: 48 000 Hz, synchronous to video (register
// A1.sample_rate).
inline constexpr std::int64_t kAudioSampleRateHz = 48'000;
// CVBS spec, audio data: 2 channels of 24-bit samples, 6 bytes per sample
// frame.
inline constexpr std::int64_t kAudioChannels = 2;
inline constexpr std::int64_t kAudioBitsPerSample = 24;
inline constexpr std::int64_t kAudioBytesPerSampleFrame = 6;
// CVBS spec, "Synchronous Audio": the samples per frame are the standard's
// (StandardTiming::audio_samples_per_sequence): 8008 every 5 NTSC frames,
// 1920 every PAL frame.
// A1 note, "Normalisation": full scale ±2²³ codes = ±1.0 (register
// A1.full_scale).
inline constexpr double kAudioFullScaleCodes = 8'388'608.0;

// The two containers the CVBS spec permits.
enum class WavContainer { kRiff, kRf64 };

// Where the samples of a channel-pair WAV lie.
struct WavLayout {
  WavContainer container = WavContainer::kRiff;
  // Byte offset of the first sample in the file.
  std::int64_t data_offset = 0;
  // Sample frames (one sample per channel) in the data chunk.
  std::int64_t sample_count = 0;
};

struct WavLayoutResult {
  std::optional<WavLayout> layout;
  std::string error;
};

// Reads the header of a channel-pair WAV (CVBS spec, "WAV File Format"):
// RIFF or RF64 (EBU Tech 3306, with its ds64 chunk), a 16-byte PCM fmt chunk
// with 2 channels, 48 000 Hz and 24 bits, and a data chunk that holds whole
// sample frames within the file. Other chunks (JUNK, LIST, …) are skipped.
// Returns an error naming the field that breaks the format.
//
// Thread safety: as `source`. Reads only the chunk headers.
WavLayoutResult ReadWavLayout(IByteSource* source);

// The WAV of channel pair `pair` for a .cvbs path: <base>_audio_<pair>.wav
// (CVBS spec, "File naming").
std::string AudioPathFor(const std::string& video_path, std::int64_t pair);

// CVBS spec, "Synchronous Audio": offset(n), the samples before stored frame
// n. NTSC: 8008·⌊n/5⌋ plus 0, 1602, 3203, 4805 or 6406 for n mod 5 (8008·n/5
// to the nearest sample); PAL: 1920·n. n ≥ 0.
std::int64_t AudioSamplesBefore(const StandardTiming& timing,
                                std::int64_t frame);

// Checks that a WAV of `sample_count` samples belongs to a recording of
// `file_frame_count` frames: it must hold offset(file_frame_count) samples
// (CVBS spec), and so every sample of the run's frames. Returns an error
// naming the first short frame, or an empty string.
std::string CheckAudioSampleCount(const StandardTiming& timing,
                                  std::int64_t sample_count,
                                  std::int64_t first_frame,
                                  std::int64_t frame_count,
                                  std::int64_t file_frame_count);

// The first WAV sample at or after the start of stored frame n, ⌈A·n/S⌉.
// NTSC (⌈8008·n/5⌉): offset(n) for n mod 5 = 0, 1 and 3, and offset(n) + 1
// for n mod 5 = 2 and 4, where offset(n) lies 0.2 or 0.4 of a sample period
// before the frame starts (8008·n/5 − offset(n) = 0, −0.4, +0.2, −0.2,
// +0.4 for n mod 5 = 0 … 4). PAL: 1920·n = offset(n).
std::int64_t AudioSampleAtFrameStart(const StandardTiming& timing,
                                     std::int64_t frame);

// A1 note, "Sample times": the time of WAV sample m on a run from frame F,
//   t_m = o/4fsc + (m − A·F/S) / 48 000 Hz,
// with o the stored origin and t = 0 at 0H of frame line 1 of frame F
// (NTSC: (57/90)/4fsc + (m − 8008·F/5)/48 000 Hz). The numerator S·m − A·F
// is formed exactly, so the time is rounded twice: in the division and in
// the sum.
double AudioSampleTimeS(const StandardTiming& timing, std::int64_t sample,
                        std::int64_t first_frame);

// Decodes interleaved little-endian 24-bit two's-complement sample frames to
// x = code / 2²³ (A1 note, "Normalisation"); the first channel is channel I,
// the second channel II. `bytes` holds 6·channel_i.size() bytes, and the two
// outputs have the same size. Exact. Pure function. O(n).
void DecodeAudioSampleFrames(std::span<const std::byte> bytes,
                             std::span<double> channel_i,
                             std::span<double> channel_ii);

// DA1: channels I and II as fractions of full scale, at 48 kHz. Sample k of
// the block is WAV sample first_sample + k, at AudioSampleTimeS().
struct AudioSampleBlock {
  std::int64_t first_sample = 0;
  std::vector<double> channel_i;
  std::vector<double> channel_ii;
};

// A stream of DA1 blocks, consecutive and in order. Implemented by A1 and by
// the audio_input tap; injected into A3 for unit tests.
class IAudioSampleSource {
 public:
  virtual ~IAudioSampleSource() = default;
  // Fills `block` with the next samples; returns false at the end.
  virtual bool ReadBlock(AudioSampleBlock* block) = 0;
};

// Samples A1 reads beyond each end of the run, so that the A3 interpolation
// kernel (half-width 20 samples) sees the programme on both sides of the
// run rather than a step to 0 (register A1.outside_run). One more than the
// half-width covers the offset of the first video sample after 0H, 0.0021
// of an audio sample on NTSC and 0.001353 (960/709 379) on PAL; any offset
// in (0, 1) needs the same 21 (A1 note, PAL).
inline constexpr std::int64_t kAudioContextSamples = 21;

// A1 audio_input. The run's samples are [⌈A·F/S⌉, ⌈A·(F + N)/S⌉) for a run
// of N frames from F: exactly the samples with 0 ≤ t_m < T_run (A1 note,
// "Extent"). NTSC, [⌈8008F/5⌉, ⌈8008(F + N)/5⌉): the first stored video
// sample lies 0.0021 of an audio sample period after 0H, less than the
// 0.2-sample steps of 8008·F/5. PAL, [1920F, 1920(F + N)): every frame
// starts on a sample.
// It reads `context_before` more before the run and `context_after` more
// after it, taken from the file where it has them (never before sample 0);
// samples past the end of the file are 0 (register A1.outside_run). A2
// reads from sample 0 (A2 note, "Start"). Blocks hold `block_samples`
// (fewer at the end).
//
// Thread safety: one thread at a time. Ownership: borrows `source`.
class AudioInput final : public IAudioSampleSource {
 public:
  // `layout` must come from ReadWavLayout(source), and the WAV must have
  // passed CheckAudioSampleCount().
  AudioInput(IByteSource* source, const WavLayout& layout,
             const StandardTiming& timing, std::int64_t first_frame,
             std::int64_t frame_count, std::int64_t block_samples,
             std::int64_t context_before, std::int64_t context_after);

  // The first and one-past-last WAV sample of the run.
  [[nodiscard]] std::int64_t FirstSample() const { return first_sample_; }
  [[nodiscard]] std::int64_t EndSample() const { return end_sample_; }
  // The first and one-past-last WAV sample read, with the context.
  [[nodiscard]] std::int64_t ReadBegin() const { return read_begin_; }
  [[nodiscard]] std::int64_t ReadEnd() const { return read_end_; }

  // Throws std::runtime_error on a short read.
  bool ReadBlock(AudioSampleBlock* block) override;

 private:
  IByteSource* source_;
  WavLayout layout_;
  std::int64_t first_sample_;
  std::int64_t end_sample_;
  std::int64_t read_begin_;
  std::int64_t read_end_;
  std::int64_t block_samples_;
  std::int64_t next_sample_;
  std::vector<std::byte> buffer_;
};

}  // namespace ld_creator
