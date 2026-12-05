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
#include "memory_io.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

using test::Boundary;
using test::MakeStream;
using test::Stream;

std::string Check(const Stream& stream,
                  const StandardTiming& timing = NtscTiming()) {
  test::MemoryByteSource source(stream.bytes);
  return CheckEfmStream(timing, &source, stream.index);
}

// Every run placed from frame 0.
std::vector<EfmRun> PlaceAll(const Stream& stream,
                             const StandardTiming& timing = NtscTiming()) {
  EfmRunPlacer placer(timing, 0);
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
    EXPECT_EQ(EfmSamplesBefore(NtscTiming(), frame), samples) << frame;
    EXPECT_EQ(EfmFramesBefore(NtscTiming(), frame), samples / 6) << frame;
    const std::int64_t number = (frame % 100) + 1;
    const bool short_frame =
        number % 2 == 0 || number == 23 || number == 47 || number == 71;
    samples += short_frame ? 1471 : 1472;
  }
  EXPECT_EQ(EfmSamplesBefore(NtscTiming(), 100), 147147);
  // E1 note: frame 0 spans 245 EFM frames, and 200 frames span 49 049
  // (28 840 812 channel bits).
  EXPECT_EQ(EfmFramesBefore(NtscTiming(), 1), 245);
  EXPECT_EQ(EfmFramesBefore(NtscTiming(), 200), 49049);
  EXPECT_EQ(Boundary(200), 28840812);
}

TEST(EfmInputTest, BitTimesAreOnTheExactChannelClock) {
  const double origin = (57.0 / 90.0) / ntsc::kSampleRateHz;
  EXPECT_EQ(EfmBitTimeS(NtscTiming(), 0, 0), origin);
  // 50 video frames are exactly 7 210 203 channel bits.
  EXPECT_EQ(EfmBitTimeS(NtscTiming(), 7210203, 50), origin);
  EXPECT_NEAR(EfmBitTimeS(NtscTiming(), 4321800, 0), origin + 1.0, 1e-15);
  EXPECT_NEAR(EfmBitTimeS(NtscTiming(), 0, 30),
              origin - (30.0 * 1001.0 / 30000.0), 1e-15);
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
  // The last row ends exactly at its span's end (rule 5).
  std::int64_t total = 0;
  for (const std::byte value : stream.bytes) {
    total += static_cast<std::int64_t>(value);
  }
  EXPECT_EQ(total, Boundary(201));
}

TEST(EfmInputTest, ReportsALastRowThatDoesNotEndAtItsSpanEnd) {
  Stream stream = MakeStream(3);
  stream.bytes.pop_back();
  stream.index.rows[2].t_value_count -= 1;

  EXPECT_TRUE(Contains(Check(stream),
                       "frame 2: its t-values end at channel "
                       "bit"));
  EXPECT_TRUE(Contains(Check(stream), "the file's last row must end exactly"));
}

TEST(EfmInputTest, ReportsAFrameThatOverrunsOrFallsShortOfItsSpan) {
  Stream overrun = MakeStream(4);
  // Frame 1's t-values end 3–5 bits before its span's end; lengthening one
  // by 6 bits carries them past it.
  const EfmFrameRow& row1 = overrun.index.rows[1];
  std::int64_t at = row1.t_value_offset;
  while (static_cast<int>(overrun.bytes[at]) > 5) {
    ++at;
  }
  overrun.bytes[at] =
      static_cast<std::byte>(static_cast<int>(overrun.bytes[at]) + 6);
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
  // Rule 4: the gap's first frame holds the one closing t-value; the rest
  // of the gap is empty.
  EXPECT_EQ(stream.index.rows[3].t_value_count, 1);
  EXPECT_EQ(stream.index.rows[4].t_value_count, 0);

  const std::vector<EfmRun> runs = PlaceAll(stream);
  // The stretch ends exactly at 588·A_3 with an ordinary run; a level-0 run
  // spans the gap; the next stretch starts at 588·A_5 at +1.
  std::size_t gap = 0;
  while (runs[gap].level != 0) {
    ++gap;
  }
  EXPECT_EQ(runs[gap - 1].start_bit + runs[gap - 1].length_bits, Boundary(3));
  EXPECT_GE(runs[gap - 1].length_bits, 3);
  EXPECT_EQ(runs[gap].start_bit, Boundary(3));
  EXPECT_EQ(runs[gap].length_bits, Boundary(5) - Boundary(3));
  EXPECT_EQ(runs[gap + 1].start_bit, Boundary(5));
  EXPECT_EQ(runs[gap + 1].level, 1);
}

TEST(EfmInputTest, AcceptsAOneFrameGapAndAGapAtTheStart) {
  const Stream one_frame = MakeStream(6, {2});
  EXPECT_EQ(Check(one_frame), "");
  const std::vector<EfmRun> runs = PlaceAll(one_frame);
  std::size_t gap = 0;
  while (runs[gap].level != 0) {
    ++gap;
  }
  EXPECT_EQ(runs[gap].start_bit, Boundary(2));
  EXPECT_EQ(runs[gap].length_bits, Boundary(3) - Boundary(2));

  // A gap at the start has no run to close: its rows are all empty.
  const Stream leading = MakeStream(5, {0, 1});
  EXPECT_EQ(leading.index.rows[0].t_value_count, 0);
  EXPECT_EQ(leading.index.rows[1].t_value_count, 0);
  EXPECT_EQ(Check(leading), "");
  EXPECT_EQ(PlaceAll(leading).front().start_bit, Boundary(2));
}

TEST(EfmInputTest, ReportsAGapWhoseFirstFrameDoesNotCloseTheStream) {
  // Rows 3 and 4 both empty: nothing closes the run in progress.
  Stream unclosed = MakeStream(6, {3, 4});
  unclosed.bytes.erase(unclosed.bytes.begin() +
                       unclosed.index.rows[3].t_value_offset);
  unclosed.index.rows[3].t_value_count = 0;
  for (std::size_t later = 4; later < unclosed.index.rows.size(); ++later) {
    unclosed.index.rows[later].t_value_offset -= 1;
  }
  EXPECT_TRUE(Contains(Check(unclosed),
                       "frame 3 has no t-values, but the stream before it was "
                       "not closed"));

  // A closing t-value that misses 588·A_3: row 3 is then an ordinary row
  // that ends far short of its span.
  Stream missed = MakeStream(6, {3, 4});
  auto& closing = missed.bytes[missed.index.rows[3].t_value_offset];
  closing = static_cast<std::byte>(static_cast<int>(closing) + 1);
  EXPECT_TRUE(
      Contains(Check(missed), "frame 3: its t-values end at channel bit"));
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
                              std::int64_t count, double lead_in_s = 0.0,
                              const StandardTiming& timing = NtscTiming()) {
  test::MemoryByteSource source(stream.bytes);
  EfmInput input(&source, &stream.index, timing, first, count, lead_in_s);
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
      if (EfmBitTimeS(NtscTiming(), run.start_bit, first) < end &&
          EfmBitTimeS(NtscTiming(), run.start_bit + run.length_bits, first) >
              0.0) {
        expected.push_back(run);
      }
    }
    const std::vector<EfmRun> runs = ReadInput(stream, first, count);
    EXPECT_EQ(runs, expected) << first;
    ASSERT_FALSE(runs.empty()) << first;
    if (first != 0 && first != 7) {
      // A continuous stretch covers t = 0: the first run spans it. (From
      // frame 0, bit 0 is at the first stored sample, 44 ns after t = 0.)
      EXPECT_LE(EfmBitTimeS(NtscTiming(), runs.front().start_bit, first), 0.0)
          << first;
    }
  }
}

// The lead-in E2 starts from (E2 note, "Before the run"): the runs that
// overlap [−lead-in, T_run), reaching back across frames, but not past a
// gap, which has no runs.
TEST(EfmInputTest, GivesTheRunsOfTheLeadInBeforeTheRun) {
  const Stream stream = MakeStream(12, {6});
  const std::vector<EfmRun> placed = PlaceAll(stream);
  for (const double lead_in_s : {3e-3, 0.05}) {
    for (const std::int64_t first : {0, 1, 3, 7, 9}) {
      const std::int64_t count = 2;
      const double end = static_cast<double>(count) / ntsc::kFrameRateHz;
      std::vector<EfmRun> expected;
      for (const EfmRun& run : placed) {
        if (EfmBitTimeS(NtscTiming(), run.start_bit, first) < end &&
            EfmBitTimeS(NtscTiming(), run.start_bit + run.length_bits, first) >
                -lead_in_s) {
          expected.push_back(run);
        }
      }
      EXPECT_EQ(ReadInput(stream, first, count, lead_in_s), expected)
          << first << ", " << lead_in_s;
    }
  }
}

// --- PAL (IEC 60856 Amendment 2 13.2; E1 note, PAL). ----------------------

// Fs = 1764/625 fH: 1764 samples, 294 EFM frames and 172 872 channel bits in
// every PAL frame, so A_k = 294k exactly, with no sequence.
TEST(EfmInputTest, PalFramesHoldTwoHundredAndNinetyFourEfmFrames) {
  for (const std::int64_t frame :
       {std::int64_t{0}, std::int64_t{1}, std::int64_t{2}, std::int64_t{99},
        std::int64_t{100}, std::int64_t{120'225}, kMaximumRunFrames}) {
    EXPECT_EQ(EfmSamplesBefore(PalTiming(), frame), 1764 * frame) << frame;
    EXPECT_EQ(EfmFramesBefore(PalTiming(), frame), 294 * frame) << frame;
    EXPECT_EQ(test::Boundary(frame, PalTiming()), 172'872 * frame) << frame;
  }
  EXPECT_EQ(PalTiming().efm_bits_per_frame, MakeRational(172'872, 1));
}

// Bit 0 is at the PAL origin, ½ of a 4fsc sample after 0H, and a frame is
// exactly 172 872 bits on the 4 321 800 bit/s clock.
TEST(EfmInputTest, PalBitTimesAreOnTheExactChannelClock) {
  const double origin = 0.5 / 17'734'475.0;
  EXPECT_EQ(EfmBitTimeS(PalTiming(), 0, 0), origin);
  for (const std::int64_t frame :
       {std::int64_t{1}, std::int64_t{25}, std::int64_t{120'225}}) {
    EXPECT_EQ(EfmBitTimeS(PalTiming(), 172'872 * frame, frame), origin)
        << frame;
  }
  EXPECT_NEAR(EfmBitTimeS(PalTiming(), 4'321'800, 0), origin + 1.0, 1e-15);
  EXPECT_NEAR(EfmBitTimeS(PalTiming(), 0, 30), origin - (30.0 / 25.0), 1e-15);
}

// A stream that follows the contract on the PAL spans passes the checks, and
// its t-values sum to the PAL span: 172 872 bits a frame (rule 5).
TEST(EfmInputTest, PalStreamMeetsItsSpansExactly) {
  const Stream stream = MakeStream(30, {}, PalTiming());
  EXPECT_EQ(Check(stream, PalTiming()), "");
  std::int64_t total = 0;
  for (const std::byte value : stream.bytes) {
    total += static_cast<std::int64_t>(value);
  }
  EXPECT_EQ(total, 30 * 172'872);
  // Every row ends within the last 11 bits of its span (rule 3).
  std::int64_t position = 0;
  for (const EfmFrameRow& row : stream.index.rows) {
    for (std::int64_t index = row.t_value_offset;
         index < row.t_value_offset + row.t_value_count; ++index) {
      position += static_cast<std::int64_t>(stream.bytes[index]);
    }
    const std::int64_t end = 172'872 * (row.frame_id + 1);
    EXPECT_LE(position, end) << row.frame_id;
    EXPECT_GE(position, end - 11) << row.frame_id;
  }
  // On the NTSC spans the same rows are misplaced from frame 0 on.
  EXPECT_TRUE(Contains(Check(stream), "frame 0: its t-values end at"));
}

// Rule 4 on the PAL spans: the gap's first frame closes the stretch at
// 172 872·g, and the stream restarts at the span of the frame after it.
TEST(EfmInputTest, PalRestartsAfterFramesWithNoTValues) {
  const Stream stream = MakeStream(9, {3, 4}, PalTiming());
  ASSERT_EQ(Check(stream, PalTiming()), "");
  const std::vector<EfmRun> runs = PlaceAll(stream, PalTiming());
  std::size_t gap = 0;
  while (runs[gap].level != 0) {
    ++gap;
  }
  EXPECT_EQ(runs[gap - 1].start_bit + runs[gap - 1].length_bits, 3 * 172'872);
  EXPECT_EQ(runs[gap].start_bit, 3 * 172'872);
  EXPECT_EQ(runs[gap].length_bits, 2 * 172'872);
  EXPECT_EQ(runs[gap + 1].start_bit, 5 * 172'872);
  EXPECT_EQ(runs[gap + 1].level, 1);
}

// Run placement across frames and after a gap, with and without E2's
// lead-in: the runs that overlap [−lead-in, T_run) on the PAL clock.
TEST(EfmInputTest, PalGivesTheRunsThatOverlapTheRun) {
  const Stream stream = MakeStream(12, {6}, PalTiming());
  const std::vector<EfmRun> placed = PlaceAll(stream, PalTiming());
  for (const double lead_in_s : {0.0, 3e-3, 0.05}) {
    for (const std::int64_t first : {0, 1, 3, 6, 7, 9}) {
      const std::int64_t count = 2;
      const double end = static_cast<double>(count) / 25.0;
      std::vector<EfmRun> expected;
      for (const EfmRun& run : placed) {
        if (EfmBitTimeS(PalTiming(), run.start_bit, first) < end &&
            EfmBitTimeS(PalTiming(), run.start_bit + run.length_bits, first) >
                -lead_in_s) {
          expected.push_back(run);
        }
      }
      const std::vector<EfmRun> runs =
          ReadInput(stream, first, count, lead_in_s, PalTiming());
      EXPECT_EQ(runs, expected) << first << ", " << lead_in_s;
      ASSERT_FALSE(runs.empty()) << first;
    }
  }
}

}  // namespace
}  // namespace ld_creator
