/*
 * File:        rf_sample_writer.h
 * Module:      rf_sample_writer
 * Purpose:     S14: writes captured RF codes as .ddd.flac or .s16 words
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include "ld_creator/diagnostics/byte_sink.h"
#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/project/project_config.h"
#include "ld_creator/project/sha256.h"

namespace ld_creator {

// The stored word for an RF code (S14 note):
//   domesday_duplicator: w = (c − 512)·64 for a 10-bit code c (DdD
//   capture-files.md; register S14.ddd_word);
//   ideal: w = c, a signed 16-bit code.
// Throws std::out_of_range for a code outside the profile's range.
std::int16_t RfWordForCode(CaptureProfile profile, std::int32_t code);

// Where S14's 16-bit words go: a file format. Both formats are given the
// same words, so they hold the same samples.
//
// Thread safety: one thread at a time.
class IRfWordSink {
 public:
  virtual ~IRfWordSink() = default;
  virtual void Write(std::span<const std::int16_t> words) = 0;
  // Ends the file and closes its byte sink; no Write() follows.
  virtual void Finish() = 0;
};

// Headerless little-endian signed 16-bit mono: ld-decode's .s16 input
// (register S14.format). Borrows `sink`.
class Signed16WordSink final : public IRfWordSink {
 public:
  explicit Signed16WordSink(IByteSink* sink);
  void Write(std::span<const std::int16_t> words) override;
  void Finish() override;

 private:
  IByteSink* sink_;
};

// What a .ddd.flac needs that the words do not carry.
struct DddFlacSettings {
  // The run's sample count. STREAMINFO is written before the samples and
  // is not patched afterwards (the byte sink streams), so it states the
  // count up front; Finish() throws std::logic_error if a different number
  // arrived.
  std::int64_t total_samples = 0;
  // libFLAC's encoder threads, capped at kMaximumFlacThreads. The file is
  // the same at any count.
  unsigned int threads = 1;
  // The ENCODER comment, e.g. "ld-creator 1a2b3c4".
  std::string encoder;
};

// The DomesdayDuplicator's capture file (register S14.format): native FLAC
// (not Ogg), mono, 16 bits, the rate field labelled 40 000 Hz because FLAC
// cannot state 40 MHz, compression level 8, and Vorbis comments giving the
// real rate. ld-decode reads it by its .flac ending. The STREAMINFO MD5 is
// left unset, as the stream is not seekable to patch it; the resolved
// project's rf_samples_sha256 covers the samples instead. Borrows `sink`.
//
// Thread safety: one thread at a time; libFLAC's own threads call back into
// `sink` one at a time, in order.
class DddFlacWordSink final : public IRfWordSink {
 public:
  DddFlacWordSink(const DddFlacSettings& settings, IByteSink* sink);
  ~DddFlacWordSink() override;
  DddFlacWordSink(const DddFlacWordSink&) = delete;
  DddFlacWordSink& operator=(const DddFlacWordSink&) = delete;
  DddFlacWordSink(DddFlacWordSink&&) = delete;
  DddFlacWordSink& operator=(DddFlacWordSink&&) = delete;

  void Write(std::span<const std::int16_t> words) override;
  void Finish() override;

 private:
  struct Encoder;
  std::unique_ptr<Encoder> encoder_;
};

// The word sink for `format`, writing to `sink`.
std::unique_ptr<IRfWordSink> MakeRfWordSink(OutputFormat format,
                                            const DddFlacSettings& settings,
                                            IByteSink* sink);

// S14 rf_sample_writer: D10 → 16-bit words → the output format. Hashes the
// words as little-endian bytes (the resolved project's rf_samples_sha256).
//
// Thread safety: one thread at a time. Ownership: borrows `sink`.
class RfSampleWriter final : public IRfSampleSink {
 public:
  RfSampleWriter(CaptureProfile profile, IRfWordSink* sink);

  void Write(const RfCodeBlock& block) override;
  void Finish() override;

  [[nodiscard]] std::int64_t SamplesWritten() const { return written_; }
  // SHA-256 of the words written, as an .s16 file's bytes.
  std::string SamplesSha256() { return samples_hash_.HexDigest(); }

 private:
  CaptureProfile profile_;
  IRfWordSink* sink_;
  std::int64_t written_ = 0;
  Sha256 samples_hash_;
};

}  // namespace ld_creator
