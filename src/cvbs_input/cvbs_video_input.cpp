/*
 * File:        cvbs_video_input.cpp
 * Module:      cvbs_input
 * Purpose:     S1: reads .cvbs samples as IRE (NTSC) or mV (PAL) (D1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/cvbs_input/cvbs_video_input.h"

#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <vector>

namespace ld_creator {

namespace {

// CVBS spec, CVBS_U16_4FSC and CVBS_TPG21_4FSC: ×64 storage scale.
constexpr double kScale64 = 64.0;
// CVBS spec, CVBS_S16_4FSC: ×32 storage scale about blanking.
constexpr double kScale32 = 32.0;
// CVBS spec, CVBS_TPG21_4FSC: fixed conversion offset 508.
constexpr double kTpg21Offset = 508.0;
double TenBitValue(SampleEncoding encoding, double blanking_code,
                   std::uint16_t word) {
  const auto signed_word = static_cast<std::int16_t>(word);
  switch (encoding) {
    case SampleEncoding::kU10:
      // Signed 16-bit container holding the 10-bit value directly.
      return signed_word;
    case SampleEncoding::kU16:
      return static_cast<double>(word) / kScale64;
    case SampleEncoding::kS16:
      return static_cast<double>(signed_word) / kScale32 + blanking_code;
    case SampleEncoding::kTpg21:
      return static_cast<double>(signed_word) / kScale64 + kTpg21Offset;
  }
  return 0.0;
}

}  // namespace

void DecodeSampleWords(const StandardTiming& timing, SampleEncoding encoding,
                       std::span<const std::byte> bytes,
                       std::span<double> level) {
  assert(bytes.size() == level.size() * kBytesPerSampleWord);
  // The level unit per 10-bit code (registers S1.ire_scale and
  // S1.level_unit (PAL)).
  const double blanking = timing.blanking_code;
  const double level_per_code =
      timing.level_at_white / (timing.white_code - blanking);
  for (std::size_t index = 0; index < level.size(); ++index) {
    const auto low = static_cast<std::uint16_t>(bytes[2 * index]);
    const auto high = static_cast<std::uint16_t>(bytes[2 * index + 1]);
    const auto word = static_cast<std::uint16_t>(low | (high << 8));
    level[index] =
        (TenBitValue(encoding, blanking, word) - blanking) * level_per_code;
  }
}

FileByteSource::FileByteSource(const std::string& path)
    : path_(path), stream_(path, std::ios::binary) {
  if (!stream_) {
    throw std::runtime_error("cannot open input file " + path);
  }
  stream_.seekg(0, std::ios::end);
  size_ = static_cast<std::int64_t>(stream_.tellg());
}

std::int64_t FileByteSource::Size() const { return size_; }

void FileByteSource::Read(std::int64_t offset, std::span<std::byte> bytes) {
  stream_.clear();
  stream_.seekg(offset);
  stream_.read(reinterpret_cast<char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  if (stream_.gcount() != static_cast<std::streamsize>(bytes.size())) {
    throw std::runtime_error("short read from input file " + path_);
  }
}

FrameCountResult CountInputFrames(const StandardTiming& timing,
                                  const CvbsMetadata& metadata,
                                  std::int64_t file_bytes) {
  const std::int64_t kFrameBytes =
      timing.samples_per_frame * kBytesPerSampleWord;
  const std::int64_t whole_frames = file_bytes / kFrameBytes;
  const std::int64_t remainder = file_bytes % kFrameBytes;
  if (remainder != 0) {
    return {.frames = std::nullopt,
            .error = "input frame " + std::to_string(whole_frames) +
                     " is truncated: " + std::to_string(remainder) + " of " +
                     std::to_string(kFrameBytes) + " bytes present"};
  }
  if (metadata.number_of_sequential_frames &&
      *metadata.number_of_sequential_frames != whole_frames) {
    const std::int64_t declared = *metadata.number_of_sequential_frames;
    if (declared > whole_frames) {
      return {.frames = std::nullopt,
              .error = "input frame " + std::to_string(whole_frames) +
                       " is missing: the metadata declares " +
                       std::to_string(declared) + " frames, the file holds " +
                       std::to_string(whole_frames)};
    }
    return {.frames = std::nullopt,
            .error = "the input file holds " + std::to_string(whole_frames) +
                     " frames, but the metadata declares " +
                     std::to_string(declared)};
  }
  if (whole_frames == 0) {
    return {.frames = std::nullopt, .error = "the input file holds no frames"};
  }
  return {.frames = whole_frames, .error = {}};
}

CvbsVideoInput::CvbsVideoInput(IByteSource* source,
                               const StandardTiming& timing,
                               SampleEncoding encoding,
                               std::int64_t first_frame,
                               std::int64_t frame_count,
                               std::int64_t samples_per_block)
    : source_(source),
      timing_(&timing),
      encoding_(encoding),
      first_frame_(first_frame),
      frame_count_(frame_count),
      samples_per_block_(samples_per_block) {
  assert(source_ != nullptr);
  assert(first_frame_ >= 0 && frame_count_ >= 0);
  assert(samples_per_block_ >= 1);
}

VideoInputStream CvbsVideoInput::Stream() const {
  return VideoInputStream{
      .clock =
          SampleClock{.rate_hz = timing_->sample_rate_hz_value,
                      .origin_samples = timing_->stored_origin_samples_value},
      .frame_count = frame_count_};
}

bool CvbsVideoInput::ReadBlock(IreSampleBlock* block) {
  assert(block != nullptr);
  const std::int64_t frame_samples = timing_->samples_per_frame;
  const std::int64_t total_samples = frame_count_ * frame_samples;
  if (next_sample_ >= total_samples) {
    return false;
  }
  const std::int64_t sample_in_frame = next_sample_ % frame_samples;
  const std::int64_t samples =
      std::min(samples_per_block_, frame_samples - sample_in_frame);
  const std::int64_t offset =
      (first_frame_ * frame_samples + next_sample_) * kBytesPerSampleWord;
  if (offset + samples * kBytesPerSampleWord > source_->Size()) {
    throw std::runtime_error(
        "input frame " +
        std::to_string(first_frame_ + next_sample_ / frame_samples) +
        " is truncated");
  }

  std::vector<std::byte> bytes(
      static_cast<std::size_t>(samples * kBytesPerSampleWord));
  source_->Read(offset, bytes);
  block->first_sample = next_sample_;
  block->ire.assign(static_cast<std::size_t>(samples), 0.0);
  DecodeSampleWords(*timing_, encoding_, bytes, block->ire);
  next_sample_ += samples;
  return true;
}

}  // namespace ld_creator
