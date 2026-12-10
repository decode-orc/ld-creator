/*
 * File:        rf_sample_writer.cpp
 * Module:      rf_sample_writer
 * Purpose:     S14: writes captured RF codes as .ddd.flac or .s16 words
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/rf_sample_writer/rf_sample_writer.h"

#include <cassert>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace ld_creator {

namespace {

// DomesdayDuplicator capture-files.md: 10-bit ADC codes 0–1023, centred on
// 512 and scaled by 64 in the 16-bit word (register S14.ddd_word).
constexpr std::int32_t kDddMaximumCode = 1023;
constexpr std::int32_t kDddCentreCode = 512;
constexpr std::int32_t kDddWordScale = 64;

// The 16-bit word is written little-endian, low byte first (register
// S14.format).
constexpr std::uint16_t kLowByteMask = 0xFF;
constexpr unsigned kByteBits = 8;

}  // namespace

std::int16_t RfWordForCode(CaptureProfile profile, std::int32_t code) {
  if (profile == CaptureProfile::kDomesdayDuplicator) {
    if (code < 0 || code > kDddMaximumCode) {
      throw std::out_of_range("RF code " + std::to_string(code) +
                              " is outside the 10-bit range 0–1023");
    }
    return static_cast<std::int16_t>((code - kDddCentreCode) * kDddWordScale);
  }
  if (code < std::numeric_limits<std::int16_t>::min() ||
      code > std::numeric_limits<std::int16_t>::max()) {
    throw std::out_of_range("RF code " + std::to_string(code) +
                            " is outside the signed 16-bit range");
  }
  return static_cast<std::int16_t>(code);
}

Signed16WordSink::Signed16WordSink(IByteSink* sink) : sink_(sink) {
  assert(sink_ != nullptr);
}

void Signed16WordSink::Write(std::span<const std::int16_t> words) {
  std::vector<std::byte> bytes;
  bytes.reserve(words.size() * 2);
  for (const std::int16_t value : words) {
    const auto word = static_cast<std::uint16_t>(value);
    bytes.push_back(static_cast<std::byte>(word & kLowByteMask));
    bytes.push_back(static_cast<std::byte>(word >> kByteBits));
  }
  sink_->Write(bytes);
}

void Signed16WordSink::Finish() { sink_->Close(); }

std::unique_ptr<IRfWordSink> MakeRfWordSink(OutputFormat format,
                                            const DddFlacSettings& settings,
                                            IByteSink* sink) {
  if (format == OutputFormat::kDddFlac) {
    return std::make_unique<DddFlacWordSink>(settings, sink);
  }
  return std::make_unique<Signed16WordSink>(sink);
}

RfSampleWriter::RfSampleWriter(CaptureProfile profile, IRfWordSink* sink)
    : profile_(profile), sink_(sink) {
  assert(sink_ != nullptr);
}

void RfSampleWriter::Write(const RfCodeBlock& block) {
  if (block.first_sample != written_) {
    throw std::logic_error("RF block starts at sample " +
                           std::to_string(block.first_sample) + ", expected " +
                           std::to_string(written_));
  }
  std::vector<std::int16_t> words;
  words.reserve(block.codes.size());
  std::vector<std::byte> bytes;
  bytes.reserve(block.codes.size() * 2);
  for (const std::int32_t code : block.codes) {
    const std::int16_t value = RfWordForCode(profile_, code);
    words.push_back(value);
    const auto word = static_cast<std::uint16_t>(value);
    bytes.push_back(static_cast<std::byte>(word & kLowByteMask));
    bytes.push_back(static_cast<std::byte>(word >> kByteBits));
  }
  samples_hash_.Update(bytes);
  sink_->Write(words);
  written_ += static_cast<std::int64_t>(block.codes.size());
}

void RfSampleWriter::Finish() { sink_->Finish(); }

}  // namespace ld_creator
