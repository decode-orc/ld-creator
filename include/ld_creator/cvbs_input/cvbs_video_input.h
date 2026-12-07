/*
 * File:        cvbs_video_input.h
 * Module:      cvbs_input
 * Purpose:     S1: reads .cvbs samples as IRE (NTSC) or mV (PAL) (D1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "ld_creator/cvbs_input/cvbs_metadata.h"
#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// Bytes per stored sample word in every 4fsc encoding (CVBS spec).
inline constexpr std::int64_t kBytesPerSampleWord = 2;

// Decodes little-endian stored words to the standard's level unit (S1 note,
// "Decoding to the 10-bit domain" and "Conversion to IRE"):
//   v = w (U10), w/64 (U16), w/32 + blanking (S16), w/64 + 508 (TPG21);
//   level = L_white·(v − blanking)/(white − blanking),
// with the standard's codes and L_white (NTSC: 240, 800, 100 IRE; PAL: 256,
// 844, 700 mV). Values outside 0–1023 are carried through, not clamped.
// `bytes` holds 2·level.size() bytes. Pure function. O(n).
void DecodeSampleWords(const StandardTiming& timing, SampleEncoding encoding,
                       std::span<const std::byte> bytes,
                       std::span<double> level);

// Random access to the bytes of the .cvbs file. Injected for unit tests.
class IByteSource {
 public:
  virtual ~IByteSource() = default;
  [[nodiscard]] virtual std::int64_t Size() const = 0;
  // Reads exactly bytes.size() bytes at `offset`. Throws std::runtime_error
  // on a short read.
  virtual void Read(std::int64_t offset, std::span<std::byte> bytes) = 0;
};

// A file opened for reading.
class FileByteSource final : public IByteSource {
 public:
  // Throws std::runtime_error if the file cannot be opened.
  explicit FileByteSource(const std::string& path);
  [[nodiscard]] std::int64_t Size() const override;
  void Read(std::int64_t offset, std::span<std::byte> bytes) override;

 private:
  std::string path_;
  std::ifstream stream_;
  std::int64_t size_ = 0;
};

struct FrameCountResult {
  std::optional<std::int64_t> frames;
  std::string error;
};

// The number of whole frames of the standard's size in a file of
// `file_bytes` bytes. A partial final frame, or a count that disagrees with
// the metadata's number_of_sequential_frames, is an error naming the frame.
FrameCountResult CountInputFrames(const StandardTiming& timing,
                                  const CvbsMetadata& metadata,
                                  std::int64_t file_bytes);

// S1 cvbs_input. Reads `frame_count` frames from `first_frame` and produces
// D1: the standard's level unit at 4fsc, sample n at t = (n + o)/4fsc with
// the standard's stored origin o (NTSC 57/90, PAL ½), t = 0 at 0H of frame
// line 1 of the first frame read. Each block holds `samples_per_block`
// samples, fewer at the end of a frame, so blocks never cross a frame
// boundary; they need not hold whole lines (a PAL line is not a whole
// number of samples).
//
// Thread safety: one thread at a time. Ownership: borrows `source` and
// `timing`.
class CvbsVideoInput final : public ICvbsInput {
 public:
  CvbsVideoInput(IByteSource* source, const StandardTiming& timing,
                 SampleEncoding encoding, std::int64_t first_frame,
                 std::int64_t frame_count, std::int64_t samples_per_block);

  [[nodiscard]] VideoInputStream Stream() const override;
  bool ReadBlock(IreSampleBlock* block) override;

 private:
  IByteSource* source_;
  const StandardTiming* timing_;
  SampleEncoding encoding_;
  std::int64_t first_frame_;
  std::int64_t frame_count_;
  std::int64_t samples_per_block_;
  // Next sample to read, counted from sample 0 of the first frame read.
  std::int64_t next_sample_ = 0;
};

}  // namespace ld_creator
