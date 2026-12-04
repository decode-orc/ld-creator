/*
 * File:        audio_input.cpp
 * Module:      audio_input
 * Purpose:     A1: reads a 48 kHz channel-pair WAV as channels I and II (DA1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/audio_input/audio_input.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <exception>
#include <string_view>

namespace ld_creator {

namespace {

// RIFF (and EBU Tech 3306 RF64): a 4-byte identifier, a 4-byte size, and
// "WAVE"; each chunk is an identifier and a 32-bit little-endian size,
// padded to an even length.
constexpr std::int64_t kRiffHeaderBytes = 12;
constexpr std::int64_t kChunkHeaderBytes = 8;
constexpr std::int64_t kRiffSizeExcludedBytes = 8;
// EBU Tech 3306: a 32-bit size of 0xFFFFFFFF defers to the ds64 chunk, which
// holds the 64-bit RIFF size, data size and sample count, then a 32-bit
// table length.
constexpr std::uint32_t kDeferredSize = 0xFFFFFFFFU;
constexpr std::int64_t kDs64MinimumBytes = 28;
constexpr std::size_t kDs64RiffSizeAt = 0;
constexpr std::size_t kDs64DataSizeAt = 8;
constexpr std::size_t kDs64SampleCountAt = 16;
constexpr std::size_t kDs64TableLengthAt = 24;
// CVBS spec: a 16-byte fmt chunk (no extension), PCM format tag 1.
constexpr std::int64_t kFmtChunkBytes = 16;
constexpr std::uint16_t kPcmFormatTag = 1;
// WAVEFORMATEX field offsets within the fmt chunk.
constexpr std::size_t kFmtFormatTagAt = 0;
constexpr std::size_t kFmtChannelsAt = 2;
constexpr std::size_t kFmtSampleRateAt = 4;
constexpr std::size_t kFmtByteRateAt = 8;
constexpr std::size_t kFmtBlockAlignAt = 12;
constexpr std::size_t kFmtBitsPerSampleAt = 14;
constexpr std::int64_t kBitsPerByte = 8;

std::uint32_t Le32(std::span<const std::byte> bytes, std::size_t at) {
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < 4; ++index) {
    value |= static_cast<std::uint32_t>(bytes[at + index])
             << (kBitsPerByte * index);
  }
  return value;
}

std::uint16_t Le16(std::span<const std::byte> bytes, std::size_t at) {
  return static_cast<std::uint16_t>(
      static_cast<std::uint16_t>(bytes[at]) |
      (static_cast<std::uint16_t>(bytes[at + 1]) << kBitsPerByte));
}

std::uint64_t Le64(std::span<const std::byte> bytes, std::size_t at) {
  return static_cast<std::uint64_t>(Le32(bytes, at)) |
         (static_cast<std::uint64_t>(Le32(bytes, at + 4)) << 32U);
}

bool IdIs(std::span<const std::byte> bytes, std::size_t at,
          std::string_view id) {
  return std::memcmp(bytes.data() + at, id.data(), id.size()) == 0;
}

WavLayoutResult Failure(const std::string& message) {
  return WavLayoutResult{.layout = std::nullopt, .error = message};
}

}  // namespace

WavLayoutResult ReadWavLayout(IByteSource* source) {
  assert(source != nullptr);
  const std::int64_t file_bytes = source->Size();
  std::array<std::byte, kRiffHeaderBytes> header{};
  if (file_bytes < kRiffHeaderBytes) {
    return Failure("is too short to be a WAV file");
  }
  try {
    source->Read(0, header);
  } catch (const std::exception& error) {
    return Failure(error.what());
  }
  WavLayout layout;
  if (IdIs(header, 0, "RF64")) {
    layout.container = WavContainer::kRf64;
  } else if (!IdIs(header, 0, "RIFF")) {
    return Failure("is not a RIFF or RF64 file");
  }
  if (!IdIs(header, kChunkHeaderBytes, "WAVE")) {
    return Failure("is not a WAVE file");
  }
  const bool rf64 = layout.container == WavContainer::kRf64;
  std::uint64_t riff_size = Le32(header, 4);
  // Set from the ds64 chunk, which an RF64 file has first.
  std::uint64_t ds64_data_size = 0;
  std::uint64_t ds64_sample_count = 0;
  bool have_fmt = false;

  std::int64_t offset = kRiffHeaderBytes;
  std::vector<std::byte> chunk;
  std::array<std::byte, kChunkHeaderBytes> chunk_header{};
  while (true) {
    if (offset + kChunkHeaderBytes > file_bytes) {
      return Failure("has no data chunk");
    }
    try {
      source->Read(offset, chunk_header);
    } catch (const std::exception& error) {
      return Failure(error.what());
    }
    const std::uint32_t size32 = Le32(chunk_header, 4);
    const std::int64_t body = offset + kChunkHeaderBytes;
    const bool first_chunk = offset == kRiffHeaderBytes;
    if (rf64 && first_chunk != IdIs(chunk_header, 0, "ds64")) {
      return Failure("is RF64 but its first chunk is not ds64 (EBU Tech 3306)");
    }
    const auto read_body = [&](std::int64_t bytes) {
      if (body + bytes > file_bytes) {
        return false;
      }
      chunk.resize(static_cast<std::size_t>(bytes));
      source->Read(body, chunk);
      return true;
    };

    if (IdIs(chunk_header, 0, "data")) {
      if (!have_fmt) {
        return Failure("has its data chunk before the fmt chunk");
      }
      std::uint64_t data_size = size32;
      if (rf64) {
        if (size32 != kDeferredSize) {
          return Failure("is RF64 but its data chunk size is not 0xFFFFFFFF");
        }
        data_size = ds64_data_size;
      }
      if (data_size % kAudioBytesPerSampleFrame != 0) {
        return Failure(
            "has a data chunk that is not a whole number of "
            "24-bit stereo sample frames");
      }
      if (static_cast<std::uint64_t>(file_bytes - body) < data_size) {
        return Failure(
            "is truncated: its data chunk runs past the end of "
            "the file");
      }
      layout.data_offset = body;
      layout.sample_count =
          static_cast<std::int64_t>(data_size / kAudioBytesPerSampleFrame);
      if (rf64 && ds64_sample_count !=
                      static_cast<std::uint64_t>(layout.sample_count)) {
        return Failure(
            "has a ds64 sample count that disagrees with its data "
            "chunk size");
      }
      if (riff_size + kRiffSizeExcludedBytes !=
          static_cast<std::uint64_t>(file_bytes)) {
        return Failure(std::string(rf64 ? "has a ds64 RIFF size"
                                        : "has a RIFF chunk size") +
                       " that disagrees with the file's size");
      }
      return WavLayoutResult{.layout = layout, .error = {}};
    }

    std::int64_t size = size32;
    try {
      if (IdIs(chunk_header, 0, "ds64") && first_chunk && rf64) {
        if (size < kDs64MinimumBytes || !read_body(kDs64MinimumBytes)) {
          return Failure("has a truncated ds64 chunk");
        }
        if (Le32(header, 4) != kDeferredSize) {
          return Failure("is RF64 but its RIFF size is not 0xFFFFFFFF");
        }
        riff_size = Le64(chunk, kDs64RiffSizeAt);
        ds64_data_size = Le64(chunk, kDs64DataSizeAt);
        ds64_sample_count = Le64(chunk, kDs64SampleCountAt);
        if (Le32(chunk, kDs64TableLengthAt) != 0) {
          return Failure("has a ds64 table length other than 0 (CVBS spec)");
        }
      } else if (IdIs(chunk_header, 0, "fmt ")) {
        if (size != kFmtChunkBytes || !read_body(kFmtChunkBytes)) {
          return Failure(
              "has an fmt chunk that is not the 16-byte PCM form "
              "(no extended fmt chunks, CVBS spec)");
        }
        if (Le16(chunk, kFmtFormatTagAt) != kPcmFormatTag) {
          return Failure("is not PCM (format tag " +
                         std::to_string(Le16(chunk, kFmtFormatTagAt)) + ")");
        }
        if (Le16(chunk, kFmtChannelsAt) != kAudioChannels) {
          return Failure("has " + std::to_string(Le16(chunk, kFmtChannelsAt)) +
                         " channels; a channel pair has 2");
        }
        if (Le32(chunk, kFmtSampleRateAt) != kAudioSampleRateHz) {
          return Failure("is sampled at " +
                         std::to_string(Le32(chunk, kFmtSampleRateAt)) +
                         " Hz; the CVBS spec requires 48000 Hz");
        }
        if (Le16(chunk, kFmtBitsPerSampleAt) != kAudioBitsPerSample ||
            Le16(chunk, kFmtBlockAlignAt) != kAudioBytesPerSampleFrame ||
            Le32(chunk, kFmtByteRateAt) !=
                kAudioSampleRateHz * kAudioBytesPerSampleFrame) {
          return Failure("has " +
                         std::to_string(Le16(chunk, kFmtBitsPerSampleAt)) +
                         "-bit samples (block align " +
                         std::to_string(Le16(chunk, kFmtBlockAlignAt)) +
                         "); the CVBS spec requires 24-bit");
        }
        have_fmt = true;
      }
    } catch (const std::exception& error) {
      return Failure(error.what());
    }
    if (size32 == kDeferredSize && rf64) {
      return Failure("has a chunk other than data with a deferred size");
    }
    // Chunks are padded to an even length.
    offset = body + size + (size % 2);
  }
}

std::string AudioPathFor(const std::string& video_path, std::int64_t pair) {
  const std::string suffix = ".cvbs";
  std::string base = video_path;
  if (base.size() >= suffix.size() &&
      base.compare(base.size() - suffix.size(), suffix.size(), suffix) == 0) {
    base.resize(base.size() - suffix.size());
  }
  return base + "_audio_" + std::to_string(pair) + ".wav";
}

std::int64_t AudioSamplesBefore(const StandardTiming& timing,
                                std::int64_t frame) {
  assert(frame >= 0);
  // A·n/S rounded to the nearest sample: the CVBS spec's NTSC offsets 0,
  // 1602, 3203, 4805, 6406 within each 5-frame sequence, and 1920·n on PAL.
  const std::int64_t samples = timing.audio_samples_per_sequence;
  const std::int64_t frames = timing.audio_frames_per_sequence;
  return ((2 * samples * frame) + frames) / (2 * frames);
}

std::string CheckAudioSampleCount(const StandardTiming& timing,
                                  std::int64_t sample_count,
                                  std::int64_t first_frame,
                                  std::int64_t frame_count,
                                  std::int64_t file_frame_count) {
  const std::int64_t run_end = first_frame + frame_count;
  if (sample_count < AudioSamplesBefore(timing, run_end)) {
    // The first frame whose samples are not all present.
    std::int64_t frame = first_frame;
    while (AudioSamplesBefore(timing, frame + 1) <= sample_count) {
      ++frame;
    }
    return "holds " + std::to_string(sample_count) + " samples, so frame " +
           std::to_string(frame) + " is short: it needs samples up to " +
           std::to_string(AudioSamplesBefore(timing, frame + 1));
  }
  const std::int64_t expected = AudioSamplesBefore(timing, file_frame_count);
  if (sample_count != expected) {
    return "holds " + std::to_string(sample_count) +
           " samples; the CVBS spec requires offset(" +
           std::to_string(file_frame_count) +
           ") = " + std::to_string(expected) + " for the video's " +
           std::to_string(file_frame_count) + " frames";
  }
  return {};
}

std::int64_t AudioSampleAtFrameStart(const StandardTiming& timing,
                                     std::int64_t frame) {
  assert(frame >= 0);
  const std::int64_t frames = timing.audio_frames_per_sequence;
  return ((timing.audio_samples_per_sequence * frame) + frames - 1) / frames;
}

double AudioSampleTimeS(const StandardTiming& timing, std::int64_t sample,
                        std::int64_t first_frame) {
  // S × 48 000 Hz: the denominator of (m − A·F/S)/48 000 (NTSC 5 × 48 000).
  const std::int64_t frames = timing.audio_frames_per_sequence;
  const double scaled_sample_rate_hz =
      static_cast<double>(frames * kAudioSampleRateHz);
  const std::int64_t numerator =
      (frames * sample) - (timing.audio_samples_per_sequence * first_frame);
  return timing.StoredOriginTimeS() +
         (static_cast<double>(numerator) / scaled_sample_rate_hz);
}

void DecodeAudioSampleFrames(std::span<const std::byte> bytes,
                             std::span<double> channel_i,
                             std::span<double> channel_ii) {
  assert(channel_i.size() == channel_ii.size());
  assert(bytes.size() == channel_i.size() * static_cast<std::size_t>(
                                                kAudioBytesPerSampleFrame));
  constexpr std::size_t kBytesPerSample = 3;
  // Sign extension of a 24-bit two's-complement code.
  constexpr std::int32_t kSignBit = 1 << 23;
  constexpr std::int32_t kCodeModulus = 1 << 24;
  const auto sample = [&bytes](std::size_t at) {
    const std::int32_t code =
        static_cast<std::int32_t>(bytes[at]) |
        (static_cast<std::int32_t>(bytes[at + 1]) << kBitsPerByte) |
        (static_cast<std::int32_t>(bytes[at + 2]) << (2 * kBitsPerByte));
    return static_cast<double>(code >= kSignBit ? code - kCodeModulus : code) /
           kAudioFullScaleCodes;
  };
  for (std::size_t index = 0; index < channel_i.size(); ++index) {
    const std::size_t at =
        index * static_cast<std::size_t>(kAudioBytesPerSampleFrame);
    channel_i[index] = sample(at);
    channel_ii[index] = sample(at + kBytesPerSample);
  }
}

AudioInput::AudioInput(IByteSource* source, const WavLayout& layout,
                       const StandardTiming& timing, std::int64_t first_frame,
                       std::int64_t frame_count, std::int64_t block_samples,
                       std::int64_t context_before, std::int64_t context_after)
    : source_(source),
      layout_(layout),
      first_sample_(AudioSampleAtFrameStart(timing, first_frame)),
      end_sample_(AudioSampleAtFrameStart(timing, first_frame + frame_count)),
      read_begin_(std::max<std::int64_t>(0, first_sample_ - context_before)),
      read_end_(end_sample_ + context_after),
      block_samples_(block_samples),
      next_sample_(read_begin_) {
  assert(source_ != nullptr);
  assert(block_samples_ > 0);
  assert(context_before >= 0);
  assert(context_after >= 0);
  // At most the one sample past a file of offset(N) samples (see above).
  assert(end_sample_ <= layout_.sample_count + 1);
}

bool AudioInput::ReadBlock(AudioSampleBlock* block) {
  assert(block != nullptr);
  if (next_sample_ >= read_end_) {
    return false;
  }
  const std::int64_t count = std::min(block_samples_, read_end_ - next_sample_);
  const auto size = static_cast<std::size_t>(count);
  // Samples past the end of the file are 0 (register A1.outside_run).
  const auto stored = static_cast<std::size_t>(
      std::clamp<std::int64_t>(layout_.sample_count - next_sample_, 0, count));
  buffer_.resize(stored * static_cast<std::size_t>(kAudioBytesPerSampleFrame));
  if (stored > 0) {
    source_->Read(
        layout_.data_offset + (next_sample_ * kAudioBytesPerSampleFrame),
        buffer_);
  }
  block->first_sample = next_sample_;
  block->channel_i.assign(size, 0.0);
  block->channel_ii.assign(size, 0.0);
  DecodeAudioSampleFrames(buffer_,
                          std::span<double>(block->channel_i).first(stored),
                          std::span<double>(block->channel_ii).first(stored));
  next_sample_ += count;
  return true;
}

}  // namespace ld_creator
