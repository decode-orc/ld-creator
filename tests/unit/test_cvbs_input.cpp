/*
 * File:        test_cvbs_input.cpp
 * Module:      cvbs_input
 * Purpose:     Unit tests for S1: encodings to IRE, frame counting, blocks
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "ld_creator/cvbs_input/cvbs_metadata.h"
#include "ld_creator/cvbs_input/cvbs_video_input.h"
#include "ld_creator/standards/standard_timing.h"
#include "memory_io.h"

namespace ld_creator {
namespace {

constexpr double kTolerance = 1e-9;

const StandardTiming& Ntsc() { return TimingFor(VideoStandard::kNtsc); }
const StandardTiming& Pal() { return TimingFor(VideoStandard::kPal); }

// Decodes stored words with `encoding` to the standard's unit (IRE by
// default).
std::vector<double> Decode(SampleEncoding encoding,
                           const std::vector<std::uint16_t>& words,
                           const StandardTiming& timing = Ntsc()) {
  const std::vector<std::byte> bytes = test::WordsToBytes(words);
  std::vector<double> level(words.size());
  DecodeSampleWords(timing, encoding, bytes, level);
  return level;
}

// Stored word for 10-bit value v in each encoding (CVBS spec).
std::uint16_t Word(SampleEncoding encoding, int v) {
  switch (encoding) {
    case SampleEncoding::kU10:
      return static_cast<std::uint16_t>(static_cast<std::int16_t>(v));
    case SampleEncoding::kU16:
      return static_cast<std::uint16_t>(v * 64);
    case SampleEncoding::kS16:
      return static_cast<std::uint16_t>(
          static_cast<std::int16_t>((v - 240) * 32));
    case SampleEncoding::kTpg21:
      return static_cast<std::uint16_t>(
          static_cast<std::int16_t>((v - 508) * 64));
  }
  return 0;
}

TEST(CvbsInputTest, MapsSyncBlankingBlackAndWhiteToIreInEveryEncoding) {
  for (const SampleEncoding encoding :
       {SampleEncoding::kU10, SampleEncoding::kU16, SampleEncoding::kS16,
        SampleEncoding::kTpg21}) {
    const std::vector<double> ire =
        Decode(encoding, {Word(encoding, 16), Word(encoding, 240),
                          Word(encoding, 282), Word(encoding, 800)});
    EXPECT_NEAR(ire[0], -40.0, kTolerance);
    EXPECT_NEAR(ire[1], 0.0, kTolerance);
    EXPECT_NEAR(ire[2], 7.5, kTolerance);
    EXPECT_NEAR(ire[3], 100.0, kTolerance);
  }
}

TEST(CvbsInputTest, KeepsValuesBelowSyncTipWithTheirSign) {
  // CVBS_S16_4FSC carries the LaserVision VBI burst below code 0: here
  // 10-bit value −100, about −60.7 IRE.
  const std::vector<double> s16 = Decode(
      SampleEncoding::kS16,
      {static_cast<std::uint16_t>(static_cast<std::int16_t>(-340 * 32))});
  EXPECT_NEAR(s16[0], -340.0 / 5.6, kTolerance);

  const std::vector<double> u10 =
      Decode(SampleEncoding::kU10,
             {static_cast<std::uint16_t>(static_cast<std::int16_t>(-20))});
  EXPECT_NEAR(u10[0], (-20.0 - 240.0) / 5.6, kTolerance);
}

TEST(CvbsInputTest, AcceptsNtscCompositeStableInputInEachEncoding) {
  CvbsMetadata metadata{.preset = "NTSC",
                        .sample_encoding_preset = "CVBS_TPG21_4FSC",
                        .signal_state_preset = "STANDARD_STABLE_UNLOCKED",
                        .signal_type = "composite"};
  const InputFormatResult result = CheckCompositeInput(metadata);

  if (!result.encoding.has_value() || !result.standard.has_value()) {
    FAIL() << result.error;
  }
  EXPECT_EQ(result.encoding.value(), SampleEncoding::kTpg21);
  EXPECT_EQ(result.standard.value(), VideoStandard::kNtsc);
}

TEST(CvbsInputTest, DetectsTheStandardFromThePreset) {
  CvbsMetadata metadata{.preset = "PAL",
                        .sample_encoding_preset = "CVBS_S16_4FSC",
                        .signal_state_preset = "STANDARD_STABLE_LOCKED",
                        .signal_type = "composite"};
  const InputFormatResult pal = CheckCompositeInput(metadata);
  if (!pal.standard.has_value() || !pal.encoding.has_value()) {
    FAIL() << pal.error;
  }
  EXPECT_EQ(pal.standard.value(), VideoStandard::kPal);
  EXPECT_EQ(pal.encoding.value(), SampleEncoding::kS16);

  metadata.preset = "NTSC";
  EXPECT_EQ(CheckCompositeInput(metadata).standard, VideoStandard::kNtsc);
}

TEST(CvbsInputTest, AcceptsPalOnlyInTheEncodingsThatStoreThePilotBurst) {
  // PAL parity plan Task 3.1: U10 and S16 store the §9.1.2 pilot trough
  // (−600 mV, code −248); U16 and TPG21 clip it at sync.
  CvbsMetadata metadata{.preset = "PAL",
                        .sample_encoding_preset = "CVBS_U10_4FSC",
                        .signal_state_preset = "STANDARD_STABLE_UNLOCKED",
                        .signal_type = "composite"};
  EXPECT_EQ(CheckCompositeInput(metadata).encoding, SampleEncoding::kU10);
  metadata.sample_encoding_preset = "CVBS_S16_4FSC";
  EXPECT_EQ(CheckCompositeInput(metadata).encoding, SampleEncoding::kS16);
  for (const char* clipping : {"CVBS_U16_4FSC", "CVBS_TPG21_4FSC"}) {
    metadata.sample_encoding_preset = clipping;
    const InputFormatResult result = CheckCompositeInput(metadata);
    EXPECT_FALSE(result.encoding.has_value()) << clipping;
    EXPECT_FALSE(result.standard.has_value()) << clipping;
    EXPECT_NE(result.error.find(clipping), std::string::npos);
    EXPECT_NE(result.error.find("IEC 60856 §9.1.2 pilot burst"),
              std::string::npos);
    EXPECT_NE(result.error.find("CVBS_U10_4FSC or CVBS_S16_4FSC"),
              std::string::npos);
  }
  // NTSC keeps all four.
  metadata.preset = "NTSC";
  metadata.sample_encoding_preset = "CVBS_U16_4FSC";
  EXPECT_EQ(CheckCompositeInput(metadata).encoding, SampleEncoding::kU16);
}

TEST(CvbsInputTest, RejectsPalMAndSecamPresets) {
  CvbsMetadata metadata{.preset = "PAL_M",
                        .sample_encoding_preset = "CVBS_S16_4FSC",
                        .signal_state_preset = "STANDARD_STABLE_LOCKED",
                        .signal_type = "composite"};
  EXPECT_NE(CheckCompositeInput(metadata).error.find(
                "'PAL_M'; it must be NTSC or PAL"),
            std::string::npos);
}

TEST(CvbsInputTest, RejectsInputThatIsNotComposite4fscStable) {
  const CvbsMetadata good{.preset = "NTSC",
                          .sample_encoding_preset = "CVBS_U10_4FSC",
                          .signal_state_preset = "STANDARD_STABLE_LOCKED",
                          .signal_type = "composite"};
  if (!CheckCompositeInput(good).encoding.has_value()) {
    FAIL();
  }

  CvbsMetadata secam = good;
  secam.preset = "SECAM";
  const InputFormatResult unknown = CheckCompositeInput(secam);
  EXPECT_FALSE(unknown.standard.has_value());
  EXPECT_NE(unknown.error.find("'SECAM'; it must be NTSC or PAL"),
            std::string::npos);

  CvbsMetadata yc = good;
  yc.signal_type = "yc";
  EXPECT_NE(CheckCompositeInput(yc).error.find("composite"), std::string::npos);

  CvbsMetadata raw = good;
  raw.signal_state_preset = "STANDARD_RAW";
  EXPECT_NE(CheckCompositeInput(raw).error.find("STANDARD_RAW"),
            std::string::npos);

  CvbsMetadata encoding = good;
  encoding.sample_encoding_preset = "RAW_S16_40M";
  EXPECT_NE(CheckCompositeInput(encoding).error.find("RAW_S16_40M"),
            std::string::npos);
}

TEST(CvbsInputTest, DerivesMetadataPathFromVideoPath) {
  EXPECT_EQ(MetadataPathFor("/m/disc.cvbs"), "/m/disc.meta");
}

TEST(CvbsInputTest, CountsWholeFramesAndReportsATruncatedFrame) {
  const std::int64_t kFrameBytes = Ntsc().samples_per_frame * 2;
  const CvbsMetadata unknown_count;

  EXPECT_EQ(CountInputFrames(Ntsc(), unknown_count, 3 * kFrameBytes).frames, 3);

  const FrameCountResult truncated =
      CountInputFrames(Ntsc(), unknown_count, 3 * kFrameBytes + 10);
  EXPECT_FALSE(truncated.frames.has_value());
  EXPECT_NE(truncated.error.find("input frame 3 is truncated"),
            std::string::npos);
}

TEST(CvbsInputTest, CountsPalFramesOf709379Samples) {
  const CvbsMetadata unknown_count;
  constexpr std::int64_t kPalFrameBytes = std::int64_t{709'379} * 2;
  EXPECT_EQ(CountInputFrames(Pal(), unknown_count, 2 * kPalFrameBytes).frames,
            2);
  // An NTSC frame size is not a whole number of PAL frames.
  EXPECT_FALSE(
      CountInputFrames(Pal(), unknown_count, 3 * Ntsc().samples_per_frame * 2)
          .frames.has_value());
}

TEST(CvbsInputTest, DecodesPalCodesToMillivolts) {
  // EBU Tech. 3280-E codes: sync 4, blanking 256, white 844; 25/21 mV per
  // code (register S1.level_unit (PAL)).
  const std::vector<double> mv =
      Decode(SampleEncoding::kU10, {4, 256, 844}, Pal());
  EXPECT_NEAR(mv[0], -300.0, kTolerance);
  EXPECT_NEAR(mv[1], 0.0, kTolerance);
  EXPECT_NEAR(mv[2], 700.0, kTolerance);
  // S16 stores 32 × (v − 256): the PAL pilot trough, code −248, below 0.
  const std::vector<double> trough =
      Decode(SampleEncoding::kS16,
             {static_cast<std::uint16_t>(static_cast<std::int16_t>(-504 * 32))},
             Pal());
  EXPECT_NEAR(trough[0], -600.0, kTolerance);
}

TEST(CvbsInputTest, DecodesEveryPalReferenceLevelInBothAcceptedEncodings) {
  // PAL parity plan Task 3.1 (S1 note, PAL): sync tip, blanking, white,
  // peak and the pilot trough, to 10⁻⁹ mV, in U10 and S16 (32·(v − 256)).
  const std::vector<int> codes = {4, 256, 844, 1019, -248};
  const std::vector<double> expected = {-300.0, 0.0, 700.0, 908.0 + 1.0 / 3.0,
                                        -600.0};
  std::vector<std::uint16_t> u10;
  std::vector<std::uint16_t> s16;
  for (const int code : codes) {
    u10.push_back(static_cast<std::uint16_t>(static_cast<std::int16_t>(code)));
    s16.push_back(static_cast<std::uint16_t>(
        static_cast<std::int16_t>((code - 256) * 32)));
  }
  const std::vector<double> from_u10 = Decode(SampleEncoding::kU10, u10, Pal());
  const std::vector<double> from_s16 = Decode(SampleEncoding::kS16, s16, Pal());
  for (std::size_t i = 0; i < codes.size(); ++i) {
    EXPECT_NEAR(from_u10[i], expected[i], kTolerance) << codes[i];
    EXPECT_NEAR(from_s16[i], expected[i], kTolerance) << codes[i];
  }
}

TEST(CvbsInputTest, PlacesPalSampleZeroHalfASampleAfterZeroH) {
  // CVBS spec PAL preset: 0H of frame line 1 lies midway between two
  // samples, so stored sample n is at (n + ½)/4fsc, 4fsc = 17 734 475 Hz.
  std::vector<std::uint16_t> words(709'379, 256);
  test::MemoryByteSource source(test::WordsToBytes(words));
  const CvbsVideoInput input(&source, Pal(), SampleEncoding::kU10, 0, 1, 1135);
  const VideoInputStream stream = input.Stream();
  EXPECT_EQ(stream.clock.rate_hz, 17'734'475.0);
  EXPECT_EQ(stream.clock.origin_samples, 0.5);
  EXPECT_NEAR(Pal().StoredOriginTimeS(), 0.5 / 17'734'475.0, 1e-20);
}

TEST(CvbsInputTest, PalSamplesAreTheSameForBlocksThatSplitLinesAndFrames) {
  // S1 note, PAL verification: block sizes 1, 1135, 1136, 709 379 and
  // 709 380 give the same D1 over two frames (a ramp that differs at every
  // sample, so a misplaced block shows).
  const std::int64_t frame = Pal().samples_per_frame;
  std::vector<std::uint16_t> words(static_cast<std::size_t>(2 * frame));
  for (std::size_t i = 0; i < words.size(); ++i) {
    words[i] = static_cast<std::uint16_t>(4 + (i % 1000));
  }
  test::MemoryByteSource source(test::WordsToBytes(words));
  const auto read = [&source](std::int64_t block_samples) {
    CvbsVideoInput input(&source, Pal(), SampleEncoding::kU10, 0, 2,
                         block_samples);
    std::vector<double> samples;
    IreSampleBlock block;
    while (input.ReadBlock(&block)) {
      EXPECT_EQ(block.first_sample, static_cast<std::int64_t>(samples.size()));
      samples.insert(samples.end(), block.ire.begin(), block.ire.end());
    }
    return samples;
  };
  const std::vector<double> reference = read(1135);
  ASSERT_EQ(reference.size(), static_cast<std::size_t>(2 * frame));
  for (const std::int64_t size :
       {std::int64_t{1}, std::int64_t{1136}, frame, frame + 1}) {
    EXPECT_EQ(read(size), reference) << size;
  }
}

TEST(CvbsInputTest, ReportsDisagreementWithDeclaredFrameCount) {
  const std::int64_t kFrameBytes = Ntsc().samples_per_frame * 2;
  CvbsMetadata metadata;
  metadata.number_of_sequential_frames = 4;

  EXPECT_NE(CountInputFrames(Ntsc(), metadata, 3 * kFrameBytes)
                .error.find("input frame 3 is missing"),
            std::string::npos);
  EXPECT_FALSE(
      CountInputFrames(Ntsc(), metadata, 5 * kFrameBytes).frames.has_value());
  EXPECT_EQ(CountInputFrames(Ntsc(), metadata, 4 * kFrameBytes).frames, 4);
}

// Reads frames 1 and 2 of a three-frame file in blocks of `block_samples`,
// and checks that the blocks are contiguous, never cross a frame boundary,
// and decode the white marker at the first sample of frame 2 of the file
// (frame 1 of the run). Returns the block sizes.
std::vector<std::int64_t> ReadTwoFrames(const StandardTiming& timing,
                                        std::int64_t block_samples) {
  const std::int64_t frame = timing.samples_per_frame;
  std::vector<std::uint16_t> words(
      static_cast<std::size_t>(3 * frame),
      static_cast<std::uint16_t>(timing.blanking_code));
  words[static_cast<std::size_t>(2 * frame)] =
      static_cast<std::uint16_t>(timing.white_code);
  test::MemoryByteSource source(test::WordsToBytes(words));
  CvbsVideoInput input(&source, timing, SampleEncoding::kU10, 1, 2,
                       block_samples);

  const VideoInputStream stream = input.Stream();
  EXPECT_EQ(stream.frame_count, 2);
  EXPECT_EQ(stream.clock.rate_hz, timing.sample_rate_hz_value);
  EXPECT_EQ(stream.clock.origin_samples, timing.stored_origin_samples_value);

  IreSampleBlock block;
  std::int64_t next = 0;
  std::vector<std::int64_t> sizes;
  double marker = 0.0;
  while (input.ReadBlock(&block)) {
    EXPECT_EQ(block.first_sample, next);
    const std::int64_t end =
        block.first_sample + static_cast<std::int64_t>(block.ire.size());
    // A frame boundary is never inside a block.
    EXPECT_LE(end - (block.first_sample / frame) * frame, frame);
    if (block.first_sample == frame) {
      marker = block.ire[0];
    }
    sizes.push_back(static_cast<std::int64_t>(block.ire.size()));
    next = end;
  }
  EXPECT_EQ(next, 2 * frame);
  EXPECT_NEAR(marker, timing.level_at_white, kTolerance);
  return sizes;
}

TEST(CvbsInputTest, ProducesBlocksThatSplitLinesButNeverCrossAFrame) {
  // 477 750 = 4 × 100 000 + 77 750: blocks end mid-line (910 does not
  // divide 100 000), and each frame's last block is short.
  const std::vector<std::int64_t> ntsc = ReadTwoFrames(Ntsc(), 100'000);
  ASSERT_EQ(ntsc.size(), 10U);
  EXPECT_EQ(ntsc[0], 100'000);
  EXPECT_EQ(ntsc[4], 77'750);
  EXPECT_EQ(ntsc[9], 77'750);
  // Line-sized blocks reproduce the line-aligned reading: 15 × 35 lines.
  const std::vector<std::int64_t> lines =
      ReadTwoFrames(Ntsc(), std::int64_t{35} * 910);
  EXPECT_EQ(lines.size(), 30U);
  // PAL: 709 379 = 7 × 100 003 + 9 358, no whole lines at all.
  const std::vector<std::int64_t> pal = ReadTwoFrames(Pal(), 100'003);
  ASSERT_EQ(pal.size(), 16U);
  EXPECT_EQ(pal[7], 9'358);
  EXPECT_EQ(pal[15], 9'358);
  // A block larger than a frame is cut at the frame.
  const std::vector<std::int64_t> whole = ReadTwoFrames(Pal(), 1'000'000);
  EXPECT_EQ(whole, (std::vector<std::int64_t>{709'379, 709'379}));
}

TEST(CvbsInputTest, ReportsTruncatedFrameWhileReading) {
  std::vector<std::uint16_t> words(
      static_cast<std::size_t>(Ntsc().samples_per_frame) + 100, 240);
  test::MemoryByteSource source(test::WordsToBytes(words));
  CvbsVideoInput input(&source, Ntsc(), SampleEncoding::kU10, 0, 2,
                       std::int64_t{525} * 910);
  IreSampleBlock block;

  EXPECT_TRUE(input.ReadBlock(&block));
  try {
    input.ReadBlock(&block);
    FAIL() << "expected a truncated-frame error";
  } catch (const std::runtime_error& error) {
    EXPECT_NE(std::string(error.what()).find("input frame 1 is truncated"),
              std::string::npos);
  }
}

}  // namespace
}  // namespace ld_creator
