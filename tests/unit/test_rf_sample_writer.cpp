/*
 * File:        test_rf_sample_writer.cpp
 * Module:      rf_sample_writer
 * Purpose:     Unit tests for the S14 code-to-word mapping and file formats
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "flac_samples.h"
#include "ld_creator/project/project_config.h"
#include "ld_creator/project/sha256.h"
#include "ld_creator/rf_sample_writer/rf_sample_writer.h"
#include "memory_io.h"

namespace ld_creator {
namespace {

TEST(RfSampleWriterTest, MapsDomesdayDuplicatorCodesLikeACapture) {
  EXPECT_EQ(RfWordForCode(CaptureProfile::kDomesdayDuplicator, 0), -32768);
  EXPECT_EQ(RfWordForCode(CaptureProfile::kDomesdayDuplicator, 512), 0);
  EXPECT_EQ(RfWordForCode(CaptureProfile::kDomesdayDuplicator, 1023), 32704);
}

TEST(RfSampleWriterTest, PassesIdealCodesThrough) {
  EXPECT_EQ(RfWordForCode(CaptureProfile::kIdeal, -32768), -32768);
  EXPECT_EQ(RfWordForCode(CaptureProfile::kIdeal, 1234), 1234);
}

TEST(RfSampleWriterTest, RejectsCodesOutsideTheProfileRange) {
  EXPECT_THROW(RfWordForCode(CaptureProfile::kDomesdayDuplicator, 1024),
               std::out_of_range);
  EXPECT_THROW(RfWordForCode(CaptureProfile::kDomesdayDuplicator, -1),
               std::out_of_range);
  EXPECT_THROW(RfWordForCode(CaptureProfile::kIdeal, 40000), std::out_of_range);
}

// Ten-bit capture codes with the spread of an RF: a carrier with a
// pseudo-random wobble, so the FLAC encoder has real work.
std::vector<std::int32_t> CaptureCodes(std::size_t count) {
  constexpr std::int32_t kCentre = 512;
  constexpr std::int32_t kSwing = 300;
  constexpr std::uint32_t kMultiplier = 1664525U;
  constexpr std::uint32_t kIncrement = 1013904223U;
  constexpr int kPeriod = 7;
  constexpr std::uint32_t kNoiseMask = 31;
  std::vector<std::int32_t> codes(count);
  std::uint32_t state = 1;
  for (std::size_t i = 0; i < count; ++i) {
    state = (state * kMultiplier) + kIncrement;
    const int phase = static_cast<int>(i % kPeriod) - (kPeriod / 2);
    codes[i] = kCentre + (phase * kSwing / kPeriod) +
               static_cast<std::int32_t>((state >> 16U) & kNoiseMask);
  }
  return codes;
}

// Writes `codes` through S14 in blocks of `block` samples.
std::vector<std::byte> WriteRf(OutputFormat format,
                               const std::vector<std::int32_t>& codes,
                               std::size_t block, unsigned int threads,
                               std::string* samples_sha256 = nullptr) {
  test::MemorySinkFactory factory;
  const auto sink = factory.Create("/rf");
  const auto words =
      MakeRfWordSink(format,
                     {.total_samples = static_cast<std::int64_t>(codes.size()),
                      .threads = threads,
                      .encoder = "ld-creator test"},
                     sink.get());
  RfSampleWriter writer(CaptureProfile::kDomesdayDuplicator, words.get());
  for (std::size_t start = 0; start < codes.size(); start += block) {
    const std::size_t end = std::min(codes.size(), start + block);
    writer.Write({.first_sample = static_cast<std::int64_t>(start),
                  .codes = std::vector<std::int32_t>(
                      codes.begin() + static_cast<std::ptrdiff_t>(start),
                      codes.begin() + static_cast<std::ptrdiff_t>(end))});
  }
  writer.Finish();
  if (samples_sha256 != nullptr) {
    *samples_sha256 = writer.SamplesSha256();
  }
  return factory.files.at("/rf");
}

std::vector<std::int16_t> Words(const std::vector<std::int32_t>& codes) {
  std::vector<std::int16_t> words;
  words.reserve(codes.size());
  for (const std::int32_t code : codes) {
    words.push_back(RfWordForCode(CaptureProfile::kDomesdayDuplicator, code));
  }
  return words;
}

TEST(RfSampleWriterTest, WritesLittleEndianWordsWithNoHeader) {
  test::MemorySinkFactory factory;
  const auto sink = factory.Create("/rf.s16");
  Signed16WordSink words(sink.get());
  RfSampleWriter writer(CaptureProfile::kDomesdayDuplicator, &words);

  writer.Write({.first_sample = 0, .codes = {0, 513}});
  writer.Write({.first_sample = 2, .codes = {1023}});
  writer.Finish();

  const std::vector<std::byte>& bytes = factory.files.at("/rf.s16");
  ASSERT_EQ(bytes.size(), 6U);
  // −32768 = 0x8000; 64 = 0x0040; 32704 = 0x7FC0.
  EXPECT_EQ(bytes[0], std::byte{0x00});
  EXPECT_EQ(bytes[1], std::byte{0x80});
  EXPECT_EQ(bytes[2], std::byte{0x40});
  EXPECT_EQ(bytes[3], std::byte{0x00});
  EXPECT_EQ(bytes[4], std::byte{0xC0});
  EXPECT_EQ(bytes[5], std::byte{0x7F});
  EXPECT_EQ(writer.SamplesWritten(), 3);
}

TEST(RfSampleWriterTest, RejectsABlockThatLeavesAGap) {
  test::MemorySinkFactory factory;
  const auto sink = factory.Create("/rf.s16");
  Signed16WordSink words(sink.get());
  RfSampleWriter writer(CaptureProfile::kIdeal, &words);

  EXPECT_THROW(writer.Write({.first_sample = 5, .codes = {1}}),
               std::logic_error);
}

TEST(RfSampleWriterTest,
     DddFlacDecodesToTheS16WordsAtAnyBlockSizeAndThreadCount) {
  const std::vector<std::int32_t> codes = CaptureCodes(100'000);
  const std::vector<std::int16_t> expected = Words(codes);
  for (const std::size_t block :
       {std::size_t{1000}, std::size_t{4096}, std::size_t{65'536}}) {
    for (const unsigned int threads : {1U, 3U, 8U}) {
      const test::DecodedFlac decoded = test::DecodeFlac(
          WriteRf(OutputFormat::kDddFlac, codes, block, threads));
      EXPECT_EQ(decoded.samples, expected)
          << "block " << block << ", threads " << threads;
    }
  }
}

TEST(RfSampleWriterTest, DddFlacFileIsTheSameAtAnyBlockSizeAndThreadCount) {
  const std::vector<std::int32_t> codes = CaptureCodes(100'000);
  const std::vector<std::byte> reference =
      WriteRf(OutputFormat::kDddFlac, codes, 4096, 1);
  EXPECT_EQ(WriteRf(OutputFormat::kDddFlac, codes, 1000, 8), reference);
  EXPECT_EQ(WriteRf(OutputFormat::kDddFlac, codes, 65'536, 3), reference);
}

TEST(RfSampleWriterTest,
     DddFlacIsANativeFlacLabelledAsTheDomesdayDuplicatorDoes) {
  const std::vector<std::int32_t> codes = CaptureCodes(10'000);
  const std::vector<std::byte> bytes =
      WriteRf(OutputFormat::kDddFlac, codes, 4096, 1);
  ASSERT_GE(bytes.size(), 4U);
  EXPECT_EQ(std::string(reinterpret_cast<const char*>(bytes.data()), 4),
            "fLaC");
  const test::DecodedFlac decoded = test::DecodeFlac(bytes);
  EXPECT_EQ(decoded.sample_rate, 40'000U);
  EXPECT_EQ(decoded.channels, 1U);
  EXPECT_EQ(decoded.bits_per_sample, 16U);
  EXPECT_EQ(decoded.total_samples, codes.size());
  EXPECT_EQ(decoded.comments.at("DDD_SAMPLE_RATE_HZ"), "40000000");
  EXPECT_EQ(decoded.comments.at("DDD_DECIMATION"), "1");
  EXPECT_EQ(decoded.comments.at("ENCODER"), "ld-creator test");
}

TEST(RfSampleWriterTest, SamplesHashIsTheS16FileHashInEitherFormat) {
  const std::vector<std::int32_t> codes = CaptureCodes(20'000);
  std::string flac_samples;
  std::string s16_samples;
  WriteRf(OutputFormat::kDddFlac, codes, 4096, 1, &flac_samples);
  const std::vector<std::byte> s16 =
      WriteRf(OutputFormat::kSigned16, codes, 4096, 1, &s16_samples);
  Sha256 file_hash;
  file_hash.Update(s16);
  EXPECT_EQ(s16_samples, file_hash.HexDigest());
  EXPECT_EQ(flac_samples, s16_samples);
}

TEST(RfSampleWriterTest, DddFlacRejectsASampleCountOtherThanTheOneStated) {
  test::MemorySinkFactory factory;
  const auto sink = factory.Create("/rf.ddd.flac");
  DddFlacWordSink words({.total_samples = 3, .threads = 1, .encoder = "t"},
                        sink.get());
  const std::vector<std::int16_t> two = {1, 2};
  words.Write(two);
  EXPECT_THROW(words.Finish(), std::logic_error);
}

TEST(RfSampleWriterTest, NamesTheRunOutputsFromTheRfPathWithoutItsSuffix) {
  EXPECT_EQ(RfPathStem("/out/disc.ddd.flac"), "/out/disc");
  EXPECT_EQ(RfPathStem("/out/disc.s16"), "/out/disc");
  EXPECT_EQ(RfPathStem("/out/disc.flac"), "/out/disc.flac");
  EXPECT_EQ(RfFileSuffix(OutputFormat::kDddFlac), std::string(".ddd.flac"));
  EXPECT_EQ(RfFileSuffix(OutputFormat::kSigned16), std::string(".s16"));
}

}  // namespace
}  // namespace ld_creator
