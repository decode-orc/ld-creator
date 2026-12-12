/*
 * File:        test_playback_truth.cpp
 * Module:      tests
 * Purpose:     Unit tests for the played sequence of a run with playback
 *              events
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/pipeline/playback_truth.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "memory_io.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

// PAL: 20 ms fields, 800 000 RF samples each at 40 MHz.
constexpr std::int64_t kFieldSamples = 800'000;

CuttingTrajectory PalCav() {
  return {{.format = DiscFormat::kCav,
           .start_radius_mm = 55.0,
           .track_pitch_um = 1.6667,
           .linear_velocity_m_s = std::nullopt},
          PalTiming()};
}

// Frame 2 shown three times: back one track at playback fields 2 and 4.
PlaybackSchedule StillFrame() {
  const PlaybackConfig playback{.start_frame = 2,
                                .field_count = 6,
                                .jumps = {{.kind = TrackJumpKind::kCommanded,
                                           .field = 2,
                                           .tracks = -1,
                                           .repeat = 1,
                                           .every_fields = 2}}};
  return {playback, PalCav(), PalTiming()};
}

// An unintended jump one track out, 30 ms into a playback from frame 0.
PlaybackSchedule MidFieldSkip() {
  const PlaybackConfig playback{
      .field_count = 4,
      .jumps = {
          {.kind = TrackJumpKind::kUnintended, .time_s = 0.03, .tracks = 1}}};
  return {playback, PalCav(), PalTiming()};
}

TEST(PlayedFieldsTest, StillFrameRepeatsWholeFieldsOfOneFrame) {
  const std::vector<PlayedField> fields =
      PlayedFields(StillFrame(), PalTiming(), 100);
  ASSERT_EQ(fields.size(), 6U);
  for (std::size_t k = 0; k < fields.size(); ++k) {
    EXPECT_EQ(fields[k].frame, 102);
    EXPECT_EQ(fields[k].field, static_cast<int>(k % 2) + 1);
    EXPECT_TRUE(fields[k].whole);
    EXPECT_EQ(fields[k].first_rf_sample,
              static_cast<std::int64_t>(k) * kFieldSamples);
    EXPECT_EQ(fields[k].end_rf_sample,
              static_cast<std::int64_t>(k + 1) * kFieldSamples);
  }
}

TEST(PlayedFieldsTest, MidFieldSpliceLeavesTwoPartialFields) {
  const std::vector<PlayedField> fields =
      PlayedFields(MidFieldSkip(), PalTiming(), 0);
  ASSERT_EQ(fields.size(), 5U);
  // Frame 0 whole, then half its second field; then the second half of
  // frame 1's second field and frame 2 whole.
  EXPECT_TRUE(fields[0].whole);
  EXPECT_EQ(fields[1].frame, 0);
  EXPECT_EQ(fields[1].field, 2);
  EXPECT_FALSE(fields[1].whole);
  EXPECT_EQ(fields[1].end_rf_sample, 3 * kFieldSamples / 2);
  EXPECT_EQ(fields[2].frame, 1);
  EXPECT_EQ(fields[2].field, 2);
  EXPECT_FALSE(fields[2].whole);
  EXPECT_EQ(fields[2].first_rf_sample, 3 * kFieldSamples / 2);
  EXPECT_EQ(fields[2].end_rf_sample, 2 * kFieldSamples);
  EXPECT_EQ(fields[3].frame, 2);
  EXPECT_EQ(fields[3].field, 1);
  EXPECT_TRUE(fields[3].whole);
  EXPECT_EQ(fields[4].end_rf_sample, 4 * kFieldSamples);
}

TEST(PlaybackSplicesTest, CavJumpKeepsTheLineAndItsTime) {
  const std::vector<PlaybackSplice> splices =
      PlaybackSplices(MidFieldSkip(), PalTiming(), 7);
  ASSERT_EQ(splices.size(), 1U);
  const PlaybackSplice& splice = splices[0];
  EXPECT_EQ(splice.rf_sample, 3 * kFieldSamples / 2);
  EXPECT_FALSE(splice.commanded);
  EXPECT_EQ(splice.tracks, 1);
  EXPECT_EQ(splice.from.frame, 7);
  EXPECT_EQ(splice.to.frame, 8);
  EXPECT_EQ(splice.from.field, 2);
  EXPECT_EQ(splice.to.field, 2);
  // 30 ms into the frame: 468.75 lines of 64 µs.
  EXPECT_EQ(splice.from.line, 469);
  EXPECT_EQ(splice.to.line, 469);
  EXPECT_NEAR(splice.from.line_time_s, 48e-6, 1e-12);
  EXPECT_NEAR(splice.to.line_time_s, 48e-6, 1e-12);
}

TEST(PlaybackSplicesTest, CommandedJumpsAreAtFieldStarts) {
  const std::vector<PlaybackSplice> splices =
      PlaybackSplices(StillFrame(), PalTiming(), 0);
  ASSERT_EQ(splices.size(), 2U);
  for (std::size_t k = 0; k < splices.size(); ++k) {
    EXPECT_TRUE(splices[k].commanded);
    EXPECT_EQ(splices[k].tracks, -1);
    EXPECT_EQ(splices[k].rf_sample,
              static_cast<std::int64_t>(2 * (k + 1)) * kFieldSamples);
    // From the end of frame 2 back to its start.
    EXPECT_EQ(splices[k].from.frame, 3);
    EXPECT_EQ(splices[k].from.line, 1);
    EXPECT_EQ(splices[k].to.frame, 2);
    EXPECT_EQ(splices[k].to.line, 1);
  }
}

TEST(PlayedDropoutsTest, ADropoutReadThreeTimesHasThreeRows) {
  const std::vector<RunDropout> disc{
      {.start_s = 0.085, .end_s = 0.086, .depth = 0.5, .defect = 3}};
  const std::vector<RunDropout> played = PlayedDropouts(disc, StillFrame());
  ASSERT_EQ(played.size(), 3U);
  for (std::size_t k = 0; k < played.size(); ++k) {
    const double read_s = 0.04 * static_cast<double>(k);
    EXPECT_NEAR(played[k].start_s, read_s + 0.005, 1e-12);
    EXPECT_NEAR(played[k].end_s, read_s + 0.006, 1e-12);
    EXPECT_EQ(played[k].defect, 3U);
    EXPECT_EQ(played[k].depth, 0.5);
  }
}

TEST(PlayedDropoutsTest, ForwardJumpDropsTheSkippedSpanAndClipsAtTheSplice) {
  const std::vector<RunDropout> disc{
      {.start_s = 0.025, .end_s = 0.035},   // Across the jump's start.
      {.start_s = 0.045, .end_s = 0.05},    // Jumped over.
      {.start_s = 0.075, .end_s = 0.076}};  // Read after the jump.
  const std::vector<RunDropout> played = PlayedDropouts(disc, MidFieldSkip());
  ASSERT_EQ(played.size(), 2U);
  EXPECT_NEAR(played[0].start_s, 0.025, 1e-12);
  EXPECT_NEAR(played[0].end_s, 0.03, 1e-12);
  EXPECT_NEAR(played[1].start_s, 0.035, 1e-12);
  EXPECT_NEAR(played[1].end_s, 0.036, 1e-12);
}

// A WAV whose sample frame n holds n in both channels.
std::vector<std::byte> NumberedSamples(std::int64_t count) {
  std::vector<std::byte> bytes;
  for (std::int64_t n = 0; n < count; ++n) {
    for (int channel = 0; channel < 2; ++channel) {
      for (int k = 0; k < 3; ++k) {
        bytes.push_back(static_cast<std::byte>((n >> (8 * k)) & 0xFF));
      }
    }
  }
  return bytes;
}

std::int64_t SampleNumber(const std::vector<std::byte>& wav,
                          std::int64_t sample) {
  constexpr std::int64_t kHeaderBytes = 44;
  std::int64_t value = 0;
  for (int k = 0; k < 3; ++k) {
    value |= static_cast<std::int64_t>(wav[static_cast<std::size_t>(
                 kHeaderBytes + (sample * kAudioBytesPerSampleFrame) + k)])
             << (8 * k);
  }
  return value;
}

TEST(PlayedAudioTest, StillFrameRepeatsTheFramesSamples) {
  PreparedRun run;
  run.standard = VideoStandard::kPal;
  run.config.input.first_frame = 0;
  run.audio_layout = {.data_offset = 0, .sample_count = 20'000};
  test::MemoryByteSource source(NumberedSamples(20'000));
  test::MemorySinkFactory sinks;
  std::unique_ptr<IByteSink> sink = sinks.Create("played.wav");
  WritePlayedAudio(run, StillFrame(), &source, sink.get());
  const std::vector<std::byte>& wav = sinks.files.at("played.wav");
  // 120 ms at 48 kHz.
  ASSERT_EQ(wav.size(), 44U + (5760U * 6U));
  // PAL frames hold 1920 samples; frame 2 starts at sample 3840.
  for (const std::int64_t m : {10, 500, 1900}) {
    EXPECT_EQ(SampleNumber(wav, m), 3840 + m);
    EXPECT_EQ(SampleNumber(wav, m + 1920), 3840 + m);
    EXPECT_EQ(SampleNumber(wav, m + 3840), 3840 + m);
  }
}

TEST(PlayedAudioTest, BeyondTheWavIsSilence) {
  PreparedRun run;
  run.standard = VideoStandard::kPal;
  run.audio_layout = {.data_offset = 0, .sample_count = 4000};
  test::MemoryByteSource source(NumberedSamples(4000));
  test::MemorySinkFactory sinks;
  std::unique_ptr<IByteSink> sink = sinks.Create("played.wav");
  WritePlayedAudio(run, StillFrame(), &source, sink.get());
  const std::vector<std::byte>& wav = sinks.files.at("played.wav");
  EXPECT_EQ(SampleNumber(wav, 100), 3940);
  EXPECT_EQ(SampleNumber(wav, 1000), 0);
}

// EFM runs from the datum: t-values 3, 4, …, 11, 3, … at alternating
// levels, with a gap of level 0 over [gap_first, gap_end) when it is not
// empty. Given a thousand runs at a time.
class CyclingRuns final : public IEfmRunSource {
 public:
  explicit CyclingRuns(std::int64_t end_bit, std::int64_t gap_first = 0,
                       std::int64_t gap_end = 0) {
    std::int64_t bit = 0;
    std::int8_t level = 1;
    std::int64_t k = 0;
    while (bit < end_bit) {
      if (gap_end > gap_first && bit >= gap_first && bit < gap_end) {
        runs_.push_back(
            {.start_bit = bit, .length_bits = gap_end - bit, .level = 0});
        bit = gap_end;
        continue;
      }
      const std::int64_t t = kEfmShortestRun + (k++ % 9);
      runs_.push_back({.start_bit = bit, .length_bits = t, .level = level});
      bit += t;
      level = static_cast<std::int8_t>(-level);
    }
  }

  bool ReadRuns(std::vector<EfmRun>* runs) override {
    constexpr std::size_t kBatch = 1000;
    runs->clear();
    if (next_ >= runs_.size()) {
      return false;
    }
    const std::size_t end = std::min(runs_.size(), next_ + kBatch);
    runs->assign(runs_.begin() + static_cast<std::ptrdiff_t>(next_),
                 runs_.begin() + static_cast<std::ptrdiff_t>(end));
    next_ = end;
    return true;
  }

  // The t-values of the level ±1 runs wholly within `span`.
  [[nodiscard]] std::vector<std::byte> Within(const EfmBitSpan& span) const {
    std::vector<std::byte> t_values;
    for (const EfmRun& run : runs_) {
      if (run.level != 0 && run.start_bit >= span.first_bit &&
          run.start_bit + run.length_bits <= span.end_bit) {
        t_values.push_back(static_cast<std::byte>(run.length_bits));
      }
    }
    return t_values;
  }

 private:
  std::vector<EfmRun> runs_;
  std::size_t next_ = 0;
};

std::vector<std::byte> Slice(const std::vector<std::byte>& file,
                             const PlayedEfmSegment& segment) {
  return {file.begin() + static_cast<std::ptrdiff_t>(segment.first_t_value),
          file.begin() + static_cast<std::ptrdiff_t>(segment.end_t_value)};
}

// PAL: 172 872 channel bits per frame (E1.frame_samples_44k).
constexpr std::int64_t kPalBitsPerFrame = 172'872;

TEST(PlayedEfmTest, StillFrameReadsOneFramesBitsThreeTimes) {
  const std::vector<EfmBitSpan> bits =
      PlayedEfmBits(StillFrame(), PalTiming(), 0);
  ASSERT_EQ(bits.size(), 3U);
  for (const EfmBitSpan& span : bits) {
    EXPECT_EQ(span, bits[0]);
    EXPECT_NEAR(static_cast<double>(span.end_bit - span.first_bit),
                static_cast<double>(kPalBitsPerFrame), 1.0);
  }
  // Frame 2's span starts two frames from the datum, near the origin.
  EXPECT_NEAR(static_cast<double>(bits[0].first_bit),
              static_cast<double>(2 * kPalBitsPerFrame), 200.0);
}

TEST(PlayedEfmTest, StillFrameRepeatsTheFramesTValues) {
  const std::vector<EfmBitSpan> bits =
      PlayedEfmBits(StillFrame(), PalTiming(), 0);
  CyclingRuns runs(5 * kPalBitsPerFrame);
  test::MemorySinkFactory sinks;
  std::unique_ptr<IByteSink> sink = sinks.Create("played.efm");
  const std::vector<PlayedEfmSegment> played =
      WritePlayedEfm(bits, &runs, sink.get());
  const std::vector<std::byte>& file = sinks.files.at("played.efm");
  ASSERT_EQ(played.size(), 3U);
  const std::vector<std::byte> expected = runs.Within(bits[0]);
  // About 172 872 / 7 runs in a frame.
  EXPECT_GT(expected.size(), 24'000U);
  for (const PlayedEfmSegment& segment : played) {
    EXPECT_EQ(Slice(file, segment), expected);
    EXPECT_EQ(segment.runs, played[0].runs);
    EXPECT_GE(segment.runs.first_bit, bits[0].first_bit);
    EXPECT_LE(segment.runs.end_bit, bits[0].end_bit);
  }
  EXPECT_EQ(file.size(), 3 * expected.size());
}

TEST(PlayedEfmTest, ForwardJumpRemovesTheSkippedSpan) {
  const std::vector<EfmBitSpan> bits =
      PlayedEfmBits(MidFieldSkip(), PalTiming(), 0);
  ASSERT_EQ(bits.size(), 2U);
  // One track on CAV is one frame: the read resumes 40 ms of bits later.
  EXPECT_NEAR(static_cast<double>(bits[1].first_bit - bits[0].end_bit),
              static_cast<double>(kPalBitsPerFrame), 1.0);
  CyclingRuns runs(6 * kPalBitsPerFrame);
  test::MemorySinkFactory sinks;
  std::unique_ptr<IByteSink> sink = sinks.Create("played.efm");
  const std::vector<PlayedEfmSegment> played =
      WritePlayedEfm(bits, &runs, sink.get());
  const std::vector<std::byte>& file = sinks.files.at("played.efm");
  ASSERT_EQ(played.size(), 2U);
  EXPECT_EQ(played[0].first_t_value, 0);
  EXPECT_EQ(played[1].first_t_value, played[0].end_t_value);
  EXPECT_EQ(Slice(file, played[0]), runs.Within(bits[0]));
  EXPECT_EQ(Slice(file, played[1]), runs.Within(bits[1]));
  EXPECT_EQ(file.size(),
            runs.Within(bits[0]).size() + runs.Within(bits[1]).size());
  // The runs either side of the splice are cut, so are not in the file.
  EXPECT_LE(played[0].runs.end_bit, bits[0].end_bit);
  EXPECT_GE(played[1].runs.first_bit, bits[1].first_bit);
}

TEST(PlayedEfmTest, AGapHasNoTValues) {
  const std::vector<EfmBitSpan> bits = {{.first_bit = 100, .end_bit = 400}};
  CyclingRuns runs(1000, 200, 300);
  test::MemorySinkFactory sinks;
  std::unique_ptr<IByteSink> sink = sinks.Create("played.efm");
  const std::vector<PlayedEfmSegment> played =
      WritePlayedEfm(bits, &runs, sink.get());
  const std::vector<std::byte>& file = sinks.files.at("played.efm");
  EXPECT_EQ(file, runs.Within(bits[0]));
  for (const std::byte t_value : file) {
    EXPECT_GE(static_cast<int>(t_value), kEfmShortestRun);
    EXPECT_LE(static_cast<int>(t_value), kEfmLongestRun);
  }
  EXPECT_EQ(played[0].end_t_value, static_cast<std::int64_t>(file.size()));
}

// A start-up from 12 µm out of focus at 4 µm/ms, then a 20 ms run-up.
PlaybackSchedule StartUp(double focus_start_um) {
  const PlaybackConfig playback{
      .field_count = 6,
      .start_up = StartUpConfig{.speed_fraction = 0.3,
                                .focus_start_um = focus_start_um,
                                .focus_rate_um_per_ms = 4.0,
                                .run_up_ms = 20.0}};
  return {playback, PalCav(), PalTiming()};
}

TEST(PlaybackDisturbancesTest, ARunWithoutLossOfTrackingHasNone) {
  EXPECT_FALSE(HasPlaybackDisturbances(StillFrame()));
  EXPECT_TRUE(PlaybackDisturbances(StillFrame(), 10e-6, 0.0).empty());
  EXPECT_TRUE(NoSignalDropouts(StillFrame(), 10e-6, 0.0).empty());
}

TEST(PlaybackDisturbancesTest, StartUpListsEachStageByStart) {
  const PlaybackSchedule schedule = StartUp(12.0);
  ASSERT_TRUE(HasPlaybackDisturbances(schedule));
  const std::vector<PlaybackDisturbance> spans =
      PlaybackDisturbances(schedule, 10e-6, 0.0);
  ASSERT_EQ(spans.size(), 5U);
  const std::vector<std::string> kinds = {"focus", "no_signal", "run_up",
                                          "open_loop", "settling"};
  for (std::size_t k = 0; k < kinds.size(); ++k) {
    EXPECT_EQ(spans[k].kind, kinds[k]) << k;
  }
  // 12 µm at 4 µm/ms: 3 ms of focus path, the first 0.5 ms beyond 10 µm.
  EXPECT_NEAR(spans[0].end_s, 0.003, 1e-15);
  EXPECT_EQ(spans[1].first_rf_sample, 0);
  EXPECT_EQ(spans[1].end_rf_sample, 20'000);
  EXPECT_NEAR(spans[2].start_s, 0.003, 1e-15);
  EXPECT_NEAR(spans[2].end_s, 0.023, 1e-15);
  EXPECT_EQ(spans[3].start_s, spans[2].start_s);
  EXPECT_EQ(spans[3].end_s, spans[2].end_s);
  EXPECT_EQ(spans[4].start_s, spans[3].end_s);
  EXPECT_EQ(spans[3].end_rf_sample, 920'000);
}

TEST(PlaybackDisturbancesTest, NoSignalIsAFullDepthDropoutWhileBeyondTheLimit) {
  // With a static focus error of −1 µm, −12 µm more is 3 µm beyond the
  // 10 µm limit: 0.75 ms.
  const std::vector<RunDropout> dropouts =
      NoSignalDropouts(StartUp(-12.0), 10e-6, -1e-6);
  ASSERT_EQ(dropouts.size(), 1U);
  EXPECT_EQ(dropouts[0].start_s, 0.0);
  EXPECT_NEAR(dropouts[0].end_s, 0.00075, 1e-15);
  EXPECT_EQ(dropouts[0].depth, 1.0);
  EXPECT_EQ(dropouts[0].defect, kNoSignalDefect);
  // Within the limit throughout: none.
  EXPECT_TRUE(NoSignalDropouts(StartUp(8.0), 10e-6, 0.0).empty());
}

TEST(PlaybackDisturbancesTest, FieldsTouchedByACrossingAreNotOnTrack) {
  const PlaybackConfig playback{.field_count = 10,
                                .jumps = {{.kind = TrackJumpKind::kCommanded,
                                           .field = 2,
                                           .tracks = 1,
                                           .crossing_us = 500.0,
                                           .residual_um = 0.1}}};
  const PlaybackSchedule schedule(playback, PalCav(), PalTiming());
  const std::vector<PlayedField> fields =
      PlayedFields(schedule, PalTiming(), 0);
  // The settling from 0.1 µm lasts about 80 ms after landing at 40.5 ms.
  const double settled_s = schedule.TrackingSpans().back().end_s;
  ASSERT_GT(settled_s, 0.1);
  ASSERT_LT(settled_s, 0.2);
  for (const PlayedField& field : fields) {
    const double begin = static_cast<double>(field.first_rf_sample) / 40e6;
    const double end = static_cast<double>(field.end_rf_sample) / 40e6;
    EXPECT_EQ(field.on_track, end <= 0.04 || begin >= settled_s) << begin;
  }
  const std::vector<PlaybackSplice> splices =
      PlaybackSplices(schedule, PalTiming(), 0);
  ASSERT_EQ(splices.size(), 1U);
  EXPECT_NEAR(splices[0].playback_time_s, 0.0405, 1e-15);
  EXPECT_FALSE(splices[0].loop_closed);
}

TEST(PlaybackDisturbancesTest, OpenLoopEndsInALoopClosedSplice) {
  const PlaybackConfig playback{
      .field_count = 10, .open_loop = {{.time_s = 0.05, .duration_ms = 90.0}}};
  const PlaybackSchedule schedule(playback, PalCav(), PalTiming());
  const std::vector<PlaybackSplice> splices =
      PlaybackSplices(schedule, PalTiming(), 0);
  ASSERT_EQ(splices.size(), 1U);
  EXPECT_TRUE(splices[0].loop_closed);
  EXPECT_FALSE(splices[0].commanded);
  EXPECT_EQ(splices[0].tracks, -2);
  EXPECT_EQ(splices[0].rf_sample, 5'600'000);
}

}  // namespace
}  // namespace ld_creator
