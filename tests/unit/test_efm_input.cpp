/*
 * File:        test_efm_input.cpp
 * Module:      efm_input
 * Purpose:     Unit tests for the EFM frame index and run placement (E1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "audio_efm_fixtures.h"
#include "ld_creator/efm_input/efm_index.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/standards/ntsc_timing.h"
#include "memory_io.h"

namespace ld_creator {
namespace {

using test::Boundary;
using test::MakeStream;
using test::Stream;

std::string Check(const Stream& stream) {
  test::MemoryByteSource source(stream.bytes);
  return CheckEfmStream(&source, stream.index);
}

// Every run placed from frame 0.
std::vector<EfmRun> PlaceAll(const Stream& stream) {
  EfmRunPlacer placer(0);
  std::vector<EfmRun> runs;
  for (const EfmFrameRow& row : stream.index.rows) {
    const std::span<const std::byte> bytes(
        stream.bytes.data() + row.t_value_offset,
        static_cast<std::size_t>(row.t_value_count));
    EXPECT_EQ(placer.AddFrame(row.frame_id, bytes, row.t_value_offset, &runs),
              "");
  }
  EXPECT_EQ(placer.Finish(), "");
  return runs;
}

bool Contains(const std::string& text, const std::string& fragment) {
  return text.find(fragment) != std::string::npos;
}

TEST(EfmInputTest, FrameSpansFollowTheFortyFourKilohertzSequence) {
  std::int64_t samples = 0;
  for (std::int64_t frame = 0; frame <= 200; ++frame) {
    EXPECT_EQ(EfmSamplesBefore(frame), samples) << frame;
    EXPECT_EQ(EfmFramesBefore(frame), samples / 6) << frame;
    const std::int64_t number = (frame % 100) + 1;
    const bool short_frame =
        number % 2 == 0 || number == 23 || number == 47 || number == 71;
    samples += short_frame ? 1471 : 1472;
  }
  EXPECT_EQ(EfmSamplesBefore(100), 147147);
  // E1 note: frame 0 spans 245 EFM frames, and 200 frames span 49 049
  // (28 840 812 channel bits).
  EXPECT_EQ(EfmFramesBefore(1), 245);
  EXPECT_EQ(EfmFramesBefore(200), 49049);
  EXPECT_EQ(Boundary(200), 28840812);
}

TEST(EfmInputTest, BitTimesAreOnTheExactChannelClock) {
  const double origin = (57.0 / 90.0) / ntsc::kSampleRateHz;
  EXPECT_EQ(EfmBitTimeS(0, 0), origin);
  // 50 video frames are exactly 7 210 203 channel bits.
  EXPECT_EQ(EfmBitTimeS(7210203, 50), origin);
  EXPECT_NEAR(EfmBitTimeS(4321800, 0), origin + 1.0, 1e-15);
  EXPECT_NEAR(EfmBitTimeS(0, 30), origin - (30.0 * 1001.0 / 30000.0), 1e-15);
}

TEST(EfmInputTest, AcceptsAnIndexThatFollowsTheExtensionRules) {
  const Stream stream = MakeStream(5, {2});

  EXPECT_EQ(CheckEfmIndex(stream.index, 1, 5,
                          static_cast<std::int64_t>(stream.bytes.size())),
            "");
}

TEST(EfmInputTest, ReportsEachBrokenIndexRule) {
  const Stream stream = MakeStream(4);
  const auto size = static_cast<std::int64_t>(stream.bytes.size());

  EfmIndex version = stream.index;
  version.user_version = 0;
  EXPECT_TRUE(Contains(CheckEfmIndex(version, 1, 4, size), "user_version 0"));

  EXPECT_TRUE(Contains(CheckEfmIndex(stream.index, 2, 4, size),
                       "row for frame 0 has cvbs_file_id 1; the video's "
                       ".meta has cvbs_file_id 2"));

  EfmIndex missing = stream.index;
  missing.rows.erase(missing.rows.begin() + 1);
  EXPECT_TRUE(
      Contains(CheckEfmIndex(missing, 1, 4, size), "has no row for frame 1"));

  EfmIndex offset = stream.index;
  offset.rows[2].t_value_offset += 1;
  EXPECT_TRUE(Contains(CheckEfmIndex(offset, 1, 4, size),
                       "row for frame 2 has t_value_offset"));

  EXPECT_TRUE(Contains(CheckEfmIndex(stream.index, 1, 5, size),
                       "has rows for 4 frames; the video has 5"));
  EXPECT_TRUE(Contains(CheckEfmIndex(stream.index, 1, 4, size + 1),
                       "but the .efm holds"));
}

TEST(EfmInputTest, MeetsTheTwoHundredFrameBudgetExactly) {
  const Stream stream = MakeStream(201);

  EXPECT_EQ(Check(stream), "");
  // Frame 199's t-values end within the last 11 bits before 28 840 812.
  const EfmFrameRow& row = stream.index.rows[199];
  std::int64_t position = 0;
  for (std::int64_t index = 0; index < row.t_value_offset + row.t_value_count;
       ++index) {
    position += static_cast<std::int64_t>(stream.bytes[index]);
  }
  EXPECT_LE(position, 28840812 - 1);
  EXPECT_GE(position, 28840812 - 11);
}

TEST(EfmInputTest, ReportsAFrameThatOverrunsOrFallsShortOfItsSpan) {
  Stream overrun = MakeStream(4);
  // Frame 1's t-values end within 3 bits of its span's end; lengthening
  // one by 3 bits carries them past it.
  const EfmFrameRow& row1 = overrun.index.rows[1];
  std::int64_t at = row1.t_value_offset;
  while (static_cast<int>(overrun.bytes[at]) > 8) {
    ++at;
  }
  overrun.bytes[at] =
      static_cast<std::byte>(static_cast<int>(overrun.bytes[at]) + 3);
  const std::string error = Check(overrun);
  EXPECT_TRUE(Contains(error, "frame 1: its t-values end at channel bit"))
      << error;
  EXPECT_TRUE(Contains(error, "past the end of its span")) << error;

  // Dropping four t-values (at least 12 bits) leaves frame 2 short.
  Stream short_frame = MakeStream(4);
  const EfmFrameRow row2 = short_frame.index.rows[2];
  const auto row_end =
      short_frame.bytes.begin() + row2.t_value_offset + row2.t_value_count;
  short_frame.bytes.erase(row_end - 4, row_end);
  short_frame.index.rows[2].t_value_count -= 4;
  short_frame.index.rows[3].t_value_offset -= 4;
  EXPECT_TRUE(Contains(Check(short_frame),
                       "frame 2: its t-values end at "
                       "channel bit"));
  EXPECT_TRUE(Contains(Check(short_frame), "more than 11 bits before"));
}

TEST(EfmInputTest, ReportsDoubtAndRunLengthsOutsideT3ToT11) {
  Stream doubt = MakeStream(3);
  doubt.bytes[100] = static_cast<std::byte>(0x10 | 5);
  EXPECT_TRUE(Contains(Check(doubt),
                       "frame 0: the t-value at byte 100 has "
                       "doubt 1"));

  Stream long_run = MakeStream(3);
  const std::int64_t at = long_run.index.rows[1].t_value_offset + 7;
  long_run.bytes[at] = static_cast<std::byte>(12);
  EXPECT_TRUE(Contains(Check(long_run), "frame 1: the t-value at byte " +
                                            std::to_string(at) +
                                            " is 12, outside T3–T11"));

  Stream short_run = MakeStream(3);
  short_run.bytes[5] = static_cast<std::byte>(2);
  EXPECT_TRUE(Contains(Check(short_run), "is 2, outside T3–T11"));
}

TEST(EfmInputTest, RestartsAfterFramesWithNoTValues) {
  const Stream stream = MakeStream(8, {3, 4});
  ASSERT_EQ(Check(stream), "");

  const std::vector<EfmRun> runs = PlaceAll(stream);
  // The stretch before the gap ends exactly at 588·A_3, its last run cut
  // short; a level-0 run spans the gap; the next stretch starts at 588·A_5
  // at +1.
  std::size_t gap = 0;
  while (runs[gap].level != 0) {
    ++gap;
  }
  EXPECT_EQ(runs[gap - 1].start_bit + runs[gap - 1].length_bits, Boundary(3));
  EXPECT_GE(runs[gap - 1].length_bits, 1);
  EXPECT_EQ(runs[gap].start_bit, Boundary(3));
  EXPECT_EQ(runs[gap].length_bits, Boundary(5) - Boundary(3));
  EXPECT_EQ(runs[gap + 1].start_bit, Boundary(5));
  EXPECT_EQ(runs[gap + 1].level, 1);
}

TEST(EfmInputTest, ReportsAStretchThatDoesNotEndAtTheGap) {
  Stream stream = MakeStream(5, {3});
  // Drop the cut run before the gap: frame 2 now ends short of 588·A_3.
  const EfmFrameRow& row = stream.index.rows[2];
  stream.bytes.erase(stream.bytes.begin() + row.t_value_offset +
                     row.t_value_count - 1);
  stream.index.rows[2].t_value_count -= 1;
  for (std::size_t later = 3; later < stream.index.rows.size(); ++later) {
    stream.index.rows[later].t_value_offset -= 1;
  }

  EXPECT_TRUE(Contains(Check(stream),
                       "before frame 3, which has no "
                       "t-values, it must end at"));
}

TEST(EfmInputTest, AlternatesThePolarityAcrossAStretch) {
  const std::vector<EfmRun> runs = PlaceAll(MakeStream(3));

  ASSERT_FALSE(runs.empty());
  EXPECT_EQ(runs[0].start_bit, 0);
  EXPECT_EQ(runs[0].level, 1);
  for (std::size_t index = 1; index < runs.size(); ++index) {
    EXPECT_EQ(runs[index].level, -runs[index - 1].level);
    EXPECT_EQ(runs[index].start_bit,
              runs[index - 1].start_bit + runs[index - 1].length_bits);
  }
}

// The runs EfmInput gives for a run of `count` frames from `first`.
std::vector<EfmRun> ReadInput(const Stream& stream, std::int64_t first,
                              std::int64_t count) {
  test::MemoryByteSource source(stream.bytes);
  EfmInput input(&source, &stream.index, first, count);
  std::vector<EfmRun> all;
  std::vector<EfmRun> runs;
  while (input.ReadRuns(&runs)) {
    all.insert(all.end(), runs.begin(), runs.end());
  }
  return all;
}

TEST(EfmInputTest, GivesTheRunsThatOverlapTheRunFromAnyFirstFrame) {
  const Stream stream = MakeStream(12, {6});
  const std::vector<EfmRun> placed = PlaceAll(stream);
  for (const std::int64_t first : {0, 1, 3, 6, 7, 9}) {
    const std::int64_t count = 2;
    const double end = static_cast<double>(count) / ntsc::kFrameRateHz;
    std::vector<EfmRun> expected;
    for (const EfmRun& run : placed) {
      if (EfmBitTimeS(run.start_bit, first) < end &&
          EfmBitTimeS(run.start_bit + run.length_bits, first) > 0.0) {
        expected.push_back(run);
      }
    }
    const std::vector<EfmRun> runs = ReadInput(stream, first, count);
    EXPECT_EQ(runs, expected) << first;
    ASSERT_FALSE(runs.empty()) << first;
    if (first != 0 && first != 7) {
      // A continuous stretch covers t = 0: the first run spans it. (From
      // frame 0, bit 0 is at the first stored sample, 44 ns after t = 0.)
      EXPECT_LE(EfmBitTimeS(runs.front().start_bit, first), 0.0) << first;
    }
  }
}

}  // namespace
}  // namespace ld_creator
