/*
 * File:        test_audio_input.cpp
 * Module:      audio_input
 * Purpose:     Unit tests for the channel-pair WAV reader (A1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ld_creator/audio_input/audio_input.h"
#include "memory_io.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

void Append(std::vector<std::byte>* bytes, const std::string& text) {
  for (const char c : text) {
    bytes->push_back(static_cast<std::byte>(c));
  }
}

void AppendLe(std::vector<std::byte>* bytes, std::uint64_t value, int size) {
  for (int index = 0; index < size; ++index) {
    bytes->push_back(static_cast<std::byte>((value >> (8 * index)) & 0xFF));
  }
}

void PutLe32(std::vector<std::byte>* bytes, std::size_t at,
             std::uint32_t value) {
  for (std::size_t index = 0; index < 4; ++index) {
    (*bytes)[at + index] =
        static_cast<std::byte>((value >> (8 * index)) & 0xFF);
  }
}

// The fields of a WAV to build; the defaults are the CVBS spec's format.
struct WavSpec {
  bool rf64 = false;
  bool junk = false;
  bool trailing_list = false;
  std::uint16_t format_tag = 1;
  std::uint16_t channels = 2;
  std::uint32_t rate = 48000;
  std::uint16_t bits = 24;
  std::uint32_t fmt_size = 16;
  bool data_before_fmt = false;
  // RF64 only: a ds64 sample count that disagrees, when set.
  std::int64_t ds64_sample_count_offset = 0;
};

// A WAV holding `codes` as (channel I, channel II) 24-bit pairs.
std::vector<std::byte> Wav(const std::vector<std::int32_t>& codes,
                           const WavSpec& spec = {}) {
  std::vector<std::byte> data;
  for (const std::int32_t code : codes) {
    AppendLe(&data, static_cast<std::uint32_t>(code) & 0xFFFFFF, 3);
  }
  std::vector<std::byte> fmt;
  Append(&fmt, "fmt ");
  AppendLe(&fmt, spec.fmt_size, 4);
  AppendLe(&fmt, spec.format_tag, 2);
  AppendLe(&fmt, spec.channels, 2);
  AppendLe(&fmt, spec.rate, 4);
  const std::uint32_t align = spec.channels * spec.bits / 8;
  AppendLe(&fmt, static_cast<std::uint64_t>(spec.rate) * align, 4);
  AppendLe(&fmt, align, 2);
  AppendLe(&fmt, spec.bits, 2);
  for (std::uint32_t extra = 16; extra < spec.fmt_size; ++extra) {
    fmt.push_back(std::byte{0});
  }
  std::vector<std::byte> data_chunk;
  Append(&data_chunk, "data");
  AppendLe(&data_chunk, spec.rf64 ? 0xFFFFFFFFU : data.size(), 4);
  data_chunk.insert(data_chunk.end(), data.begin(), data.end());

  std::vector<std::byte> wav;
  Append(&wav, spec.rf64 ? "RF64" : "RIFF");
  AppendLe(&wav, 0, 4);
  Append(&wav, "WAVE");
  std::size_t ds64_at = 0;
  if (spec.rf64) {
    Append(&wav, "ds64");
    AppendLe(&wav, 28, 4);
    ds64_at = wav.size();
    AppendLe(&wav, 0, 8);
    AppendLe(&wav, data.size(), 8);
    AppendLe(&wav, (data.size() / 6) + spec.ds64_sample_count_offset, 8);
    AppendLe(&wav, 0, 4);
  }
  if (spec.junk) {
    Append(&wav, "JUNK");
    AppendLe(&wav, 3, 4);  // odd: padded to 4
    wav.insert(wav.end(), 4, std::byte{0});
  }
  if (spec.data_before_fmt) {
    wav.insert(wav.end(), data_chunk.begin(), data_chunk.end());
    wav.insert(wav.end(), fmt.begin(), fmt.end());
  } else {
    wav.insert(wav.end(), fmt.begin(), fmt.end());
    wav.insert(wav.end(), data_chunk.begin(), data_chunk.end());
  }
  if (spec.trailing_list) {
    Append(&wav, "LIST");
    AppendLe(&wav, 4, 4);
    Append(&wav, "INFO");
  }
  const std::uint64_t riff_size = wav.size() - 8;
  if (spec.rf64) {
    PutLe32(&wav, 4, 0xFFFFFFFFU);
    for (std::size_t index = 0; index < 8; ++index) {
      wav[ds64_at + index] =
          static_cast<std::byte>((riff_size >> (8 * index)) & 0xFF);
    }
  } else {
    PutLe32(&wav, 4, static_cast<std::uint32_t>(riff_size));
  }
  return wav;
}

WavLayoutResult Layout(const std::vector<std::byte>& bytes) {
  test::MemoryByteSource source(bytes);
  return ReadWavLayout(&source);
}

TEST(AudioInputTest, ReadsTheLayoutOfARiffWav) {
  const WavLayoutResult result = Layout(Wav({1, 2, 3, 4, 5, 6}));

  ASSERT_TRUE(result.layout.has_value()) << result.error;
  const WavLayout layout = result.layout.value_or(WavLayout{});
  EXPECT_EQ(layout.container, WavContainer::kRiff);
  EXPECT_EQ(layout.data_offset, 44);
  EXPECT_EQ(layout.sample_count, 3);
}

TEST(AudioInputTest, ReadsTheSizesOfAnRf64WavFromItsDs64Chunk) {
  const WavLayoutResult result =
      Layout(Wav({1, 2, 3, 4}, {.rf64 = true, .junk = false}));

  ASSERT_TRUE(result.layout.has_value()) << result.error;
  const WavLayout layout = result.layout.value_or(WavLayout{});
  EXPECT_EQ(layout.container, WavContainer::kRf64);
  EXPECT_EQ(layout.sample_count, 2);
  EXPECT_EQ(layout.data_offset, 12 + 36 + 24 + 8);
}

TEST(AudioInputTest, SkipsJunkAndTrailingChunks) {
  const WavLayoutResult result =
      Layout(Wav({1, 2}, {.junk = true, .trailing_list = true}));

  ASSERT_TRUE(result.layout.has_value()) << result.error;
  const WavLayout layout = result.layout.value_or(WavLayout{});
  EXPECT_EQ(layout.data_offset, 12 + 12 + 24 + 8);
  EXPECT_EQ(layout.sample_count, 1);
}

TEST(AudioInputTest, RejectsWavsOutsideTheCvbsSpecFormat) {
  const std::vector<std::int32_t> codes = {1, 2};
  const struct {
    WavSpec spec;
    const char* fragment;
  } cases[] = {
      {{.rate = 44100}, "is sampled at 44100 Hz"},
      {{.channels = 1}, "has 1 channels"},
      {{.bits = 16}, "16-bit samples"},
      {{.format_tag = 3}, "is not PCM (format tag 3)"},
      {{.fmt_size = 18}, "no extended fmt chunks"},
      {{.data_before_fmt = true}, "data chunk before the fmt chunk"},
      {{.rf64 = true, .ds64_sample_count_offset = 1},
       "ds64 sample count that disagrees"},
  };
  for (const auto& test : cases) {
    const WavLayoutResult result = Layout(Wav(codes, test.spec));
    EXPECT_FALSE(result.layout.has_value()) << test.fragment;
    EXPECT_NE(result.error.find(test.fragment), std::string::npos)
        << result.error;
  }
}

TEST(AudioInputTest, RejectsATruncatedDataChunk) {
  std::vector<std::byte> wav = Wav({1, 2, 3, 4});
  wav.resize(wav.size() - 1);
  PutLe32(&wav, 4, static_cast<std::uint32_t>(wav.size() - 8));

  const WavLayoutResult result = Layout(wav);

  EXPECT_NE(result.error.find("is truncated"), std::string::npos)
      << result.error;
}

TEST(AudioInputTest, RejectsARiffSizeThatDisagreesWithTheFile) {
  std::vector<std::byte> wav = Wav({1, 2});
  wav.push_back(std::byte{0});

  EXPECT_NE(Layout(wav).error.find("RIFF chunk size"), std::string::npos);
}

TEST(AudioInputTest, RejectsFilesThatAreNotWavs) {
  std::vector<std::byte> text;
  Append(&text, "not a wav file at all");

  EXPECT_NE(Layout(text).error.find("is not a RIFF or RF64 file"),
            std::string::npos);
}

TEST(AudioInputTest, MapsEachCodeToCodeOverTwoToTheTwentyThree) {
  std::vector<std::byte> bytes;
  for (const std::int32_t code : {-8388608, 8388607, 0, 1, -1, 4194304}) {
    AppendLe(&bytes, static_cast<std::uint32_t>(code) & 0xFFFFFF, 3);
  }
  std::vector<double> channel_i(3);
  std::vector<double> channel_ii(3);

  DecodeAudioSampleFrames(bytes, channel_i, channel_ii);

  EXPECT_EQ(channel_i[0], -1.0);
  EXPECT_EQ(channel_ii[0], 8388607.0 / 8388608.0);
  EXPECT_EQ(channel_i[1], 0.0);
  EXPECT_EQ(channel_ii[1], 1.0 / 8388608.0);
  EXPECT_EQ(channel_i[2], -1.0 / 8388608.0);
  EXPECT_EQ(channel_ii[2], 0.5);
}

TEST(AudioInputTest, FrameOffsetsMatchTheCvbsSpecSequence) {
  // CVBS spec, "Synchronous Audio": 1602, 1601, 1602, 1601, 1602.
  const std::int64_t expected[] = {0,    1602,  3203,  4805,  6406, 8008,
                                   9610, 11211, 12813, 14414, 16016};
  for (std::int64_t frame = 0; frame <= 10; ++frame) {
    EXPECT_EQ(AudioSamplesBefore(NtscTiming(), frame), expected[frame])
        << frame;
  }
  EXPECT_EQ(AudioSamplesBefore(NtscTiming(), 60), 96096);
}

TEST(AudioInputTest, FirstSampleOfAFrameIsTheFirstAtOrAfterItsStart) {
  // ⌈8008·n/5⌉: 3203.2 and 6406.4 round up past offset(2) and offset(4).
  const std::int64_t expected[] = {0,    1602, 3204,  4805,  6407,
                                   8008, 9610, 11212, 12813, 14415};
  for (std::int64_t frame = 0; frame < 10; ++frame) {
    EXPECT_EQ(AudioSampleAtFrameStart(NtscTiming(), frame), expected[frame])
        << frame;
  }
}

TEST(AudioInputTest, SampleTimesFollowTheSynchronousClock) {
  const double origin = (57.0 / 90.0) / ntsc::kSampleRateHz;
  // 8008·F/5 written out for F = 0 … 9.
  const double frame_start[] = {0.0,    1601.6, 3203.2,  4804.8,  6406.4,
                                8008.0, 9609.6, 11211.2, 12812.8, 14414.4};
  for (std::int64_t frame = 0; frame < 10; ++frame) {
    for (const std::int64_t sample :
         {AudioSamplesBefore(NtscTiming(), frame),
          AudioSampleAtFrameStart(NtscTiming(), frame), std::int64_t{123456}}) {
      const double expected =
          origin +
          ((static_cast<double>(sample) - frame_start[frame]) / 48000.0);
      EXPECT_NEAR(AudioSampleTimeS(NtscTiming(), sample, frame), expected,
                  1e-15)
          << frame << " " << sample;
    }
    // The run's first sample is at or after t = 0, and the one before it
    // is not.
    EXPECT_GE(
        AudioSampleTimeS(NtscTiming(),
                         AudioSampleAtFrameStart(NtscTiming(), frame), frame),
        0.0);
    if (frame > 0) {
      EXPECT_LT(AudioSampleTimeS(
                    NtscTiming(),
                    AudioSampleAtFrameStart(NtscTiming(), frame) - 1, frame),
                0.0);
    }
  }
}

TEST(AudioInputTest, AcceptsAWavOfOffsetNSamples) {
  EXPECT_EQ(CheckAudioSampleCount(NtscTiming(), 96096, 0, 60, 60), "");
  EXPECT_EQ(CheckAudioSampleCount(NtscTiming(), 96096, 7, 50, 60), "");
}

TEST(AudioInputTest, NamesTheFirstShortFrame) {
  // 4805 samples cover frames 0–2; frame 3 needs samples up to 6406.
  const std::string error =
      CheckAudioSampleCount(NtscTiming(), 4805 + 10, 0, 5, 5);

  EXPECT_NE(error.find("frame 3 is short: it needs samples up to 6406"),
            std::string::npos)
      << error;
}

TEST(AudioInputTest, RejectsAWavWhoseLengthIsNotTheVideosFrameCount) {
  const std::string error =
      CheckAudioSampleCount(NtscTiming(), 96096 + 1, 0, 60, 60);

  EXPECT_NE(error.find("the CVBS spec requires offset(60) = 96096"),
            std::string::npos)
      << error;
}

TEST(AudioInputTest, ReadsTheRunsSamplesInBlocks) {
  // Five frames of codes 0, 1, 2, …: channel I = n, channel II = −n.
  std::vector<std::int32_t> codes;
  for (std::int32_t sample = 0; sample < 8008; ++sample) {
    codes.push_back(sample);
    codes.push_back(-sample);
  }
  const std::vector<std::byte> wav = Wav(codes);
  test::MemoryByteSource source(wav);
  const WavLayoutResult read = ReadWavLayout(&source);
  ASSERT_TRUE(read.layout.has_value());
  const WavLayout layout = read.layout.value_or(WavLayout{});

  AudioInput input(&source, layout, NtscTiming(), 2, 2, 1000, 0, 0);
  EXPECT_EQ(input.FirstSample(), 3204);
  EXPECT_EQ(input.EndSample(), 6407);
  AudioSampleBlock block;
  std::int64_t expected = input.FirstSample();
  std::int64_t blocks = 0;
  while (input.ReadBlock(&block)) {
    ++blocks;
    EXPECT_EQ(block.first_sample, expected);
    for (std::size_t index = 0; index < block.channel_i.size(); ++index) {
      const auto sample = static_cast<double>(expected);
      EXPECT_EQ(block.channel_i[index], sample / 8388608.0);
      EXPECT_EQ(block.channel_ii[index], -sample / 8388608.0);
      ++expected;
    }
  }
  EXPECT_EQ(expected, 6407);
  EXPECT_EQ(blocks, 4);
}

TEST(AudioInputTest, ReadsZeroPastTheEndOfTheFile) {
  // Two frames: offset(2) = 3203 samples, but the run's samples end at
  // ⌈8008·2/5⌉ = 3204.
  std::vector<std::int32_t> codes(std::size_t{2} * 3203, 1000);
  const std::vector<std::byte> wav = Wav(codes);
  test::MemoryByteSource source(wav);
  const WavLayoutResult read = ReadWavLayout(&source);
  ASSERT_TRUE(read.layout.has_value());
  const WavLayout layout = read.layout.value_or(WavLayout{});
  ASSERT_EQ(CheckAudioSampleCount(NtscTiming(), layout.sample_count, 0, 2, 2),
            "");

  AudioInput input(&source, layout, NtscTiming(), 0, 2, 4096, 0, 0);
  AudioSampleBlock block;
  ASSERT_TRUE(input.ReadBlock(&block));
  ASSERT_EQ(block.channel_i.size(), 3204U);
  EXPECT_EQ(block.channel_i[3202], 1000.0 / 8388608.0);
  EXPECT_EQ(block.channel_i[3203], 0.0);
  EXPECT_EQ(block.channel_ii[3203], 0.0);
  EXPECT_FALSE(input.ReadBlock(&block));
}

TEST(AudioInputTest, ReadsTheFilesSamplesOnEitherSideOfTheRun) {
  // Five frames of codes 0, 1, 2, …; a run of frames 2–3 with 21 samples of
  // context reads the file's samples 3183 … 6427.
  std::vector<std::int32_t> codes;
  for (std::int32_t sample = 0; sample < 8008; ++sample) {
    codes.push_back(sample);
    codes.push_back(-sample);
  }
  const std::vector<std::byte> wav = Wav(codes);
  test::MemoryByteSource source(wav);
  const WavLayoutResult read = ReadWavLayout(&source);
  ASSERT_TRUE(read.layout.has_value());

  AudioInput input(&source, read.layout.value_or(WavLayout{}), NtscTiming(), 2,
                   2, 4096, kAudioContextSamples, kAudioContextSamples);
  EXPECT_EQ(input.ReadBegin(), 3204 - 21);
  EXPECT_EQ(input.ReadEnd(), 6407 + 21);
  AudioSampleBlock block;
  ASSERT_TRUE(input.ReadBlock(&block));
  EXPECT_EQ(block.first_sample, 3183);
  ASSERT_EQ(block.channel_i.size(), 6428U - 3183U);
  EXPECT_EQ(block.channel_i.front(), 3183.0 / 8388608.0);
  EXPECT_EQ(block.channel_i.back(), 6427.0 / 8388608.0);
  EXPECT_FALSE(input.ReadBlock(&block));
}

TEST(AudioInputTest, ReadsNoContextBeforeTheFirstSample) {
  std::vector<std::int32_t> codes(std::size_t{2} * 3203, 7);
  const std::vector<std::byte> wav = Wav(codes);
  test::MemoryByteSource source(wav);
  const WavLayoutResult read = ReadWavLayout(&source);
  ASSERT_TRUE(read.layout.has_value());

  AudioInput input(&source, read.layout.value_or(WavLayout{}), NtscTiming(), 0,
                   2, 4096, kAudioContextSamples, kAudioContextSamples);
  EXPECT_EQ(input.ReadBegin(), 0);
  AudioSampleBlock block;
  ASSERT_TRUE(input.ReadBlock(&block));
  // 3203 stored samples, then 0 to sample 3204 + 21.
  ASSERT_EQ(block.channel_i.size(), 3225U);
  EXPECT_EQ(block.channel_i[3202], 7.0 / 8388608.0);
  EXPECT_EQ(block.channel_i[3203], 0.0);
  EXPECT_EQ(block.channel_i[3224], 0.0);
}

// PAL parity plan Task 4.1: 1920 samples in every PAL frame (CVBS spec,
// "Synchronous Audio"), so every frame starts on a sample.
TEST(AudioInputTest, PalFramesHoldNineteenHundredAndTwentySamples) {
  for (const std::int64_t frame : {0, 1, 2, 3, 4, 5, 7, 90'000, 120'225}) {
    EXPECT_EQ(AudioSamplesBefore(PalTiming(), frame), 1920 * frame) << frame;
    EXPECT_EQ(AudioSampleAtFrameStart(PalTiming(), frame), 1920 * frame)
        << frame;
  }
}

// A1 note, PAL: t_m = (1/2)/4fsc + (m − 1920F)/48 000 Hz, with the origin
// 960/709 379 of an audio sample after 0H. The run's first sample, 1920F,
// is the first at or after t = 0.
TEST(AudioInputTest, PalSampleTimesFollowTheSynchronousClock) {
  const double origin = 0.5 / 17'734'475.0;
  EXPECT_DOUBLE_EQ(origin * 48000.0, 960.0 / 709'379.0);
  for (const std::int64_t frame : {0, 1, 90'000}) {
    for (const std::int64_t offset : {-21, -1, 0, 1, 1919, 1920, 123'456}) {
      const std::int64_t sample = (1920 * frame) + offset;
      if (sample < 0) {
        continue;
      }
      const double expected = origin + (static_cast<double>(offset) / 48000.0);
      EXPECT_NEAR(AudioSampleTimeS(PalTiming(), sample, frame), expected, 1e-15)
          << frame << " " << sample;
    }
    const std::int64_t first = AudioSampleAtFrameStart(PalTiming(), frame);
    EXPECT_EQ(first, 1920 * frame);
    EXPECT_GT(AudioSampleTimeS(PalTiming(), first, frame), 0.0);
    if (frame > 0) {
      EXPECT_LT(AudioSampleTimeS(PalTiming(), first - 1, frame), 0.0);
    }
  }
}

TEST(AudioInputTest, AcceptsAPalWavOfNineteenHundredAndTwentyPerFrame) {
  EXPECT_EQ(CheckAudioSampleCount(PalTiming(), 13'440, 0, 7, 7), "");
  EXPECT_EQ(CheckAudioSampleCount(PalTiming(), 13'440, 2, 4, 7), "");
}

TEST(AudioInputTest, NamesThePalFrameAShortWavLeavesShort) {
  // 5000 samples cover PAL frames 0 and 1; frame 2 needs samples up to
  // 5760.
  const std::string error = CheckAudioSampleCount(PalTiming(), 5000, 0, 5, 5);

  EXPECT_NE(error.find("frame 2 is short: it needs samples up to 5760"),
            std::string::npos)
      << error;
}

TEST(AudioInputTest, RejectsAPalWavWhoseLengthIsNotTheVideosFrameCount) {
  // The NTSC length of 7 frames, 11 211, is not 7 × 1920 = 13 440.
  const std::string error = CheckAudioSampleCount(PalTiming(), 13'441, 0, 7, 7);

  EXPECT_NE(error.find("the CVBS spec requires offset(7) = 13440"),
            std::string::npos)
      << error;
}

// A1 note, PAL, "Context beyond the run": 21 samples on each side, as NTSC,
// taken from the file and never before sample 0.
TEST(AudioInputTest, ReadsThePalFilesSamplesOnEitherSideOfTheRun) {
  // Five PAL frames of codes 0, 1, 2, …; a run of frames 2–3 is samples
  // 3840 … 7679, and with its context 3819 … 7700.
  std::vector<std::int32_t> codes;
  for (std::int32_t sample = 0; sample < 5 * 1920; ++sample) {
    codes.push_back(sample);
    codes.push_back(-sample);
  }
  const std::vector<std::byte> wav = Wav(codes);
  test::MemoryByteSource source(wav);
  const WavLayoutResult read = ReadWavLayout(&source);
  ASSERT_TRUE(read.layout.has_value());

  AudioInput input(&source, read.layout.value_or(WavLayout{}), PalTiming(), 2,
                   2, 4096, kAudioContextSamples, kAudioContextSamples);
  EXPECT_EQ(input.FirstSample(), 3840);
  EXPECT_EQ(input.EndSample(), 7680);
  EXPECT_EQ(input.ReadBegin(), 3840 - 21);
  EXPECT_EQ(input.ReadEnd(), 7680 + 21);
  AudioSampleBlock block;
  ASSERT_TRUE(input.ReadBlock(&block));
  EXPECT_EQ(block.first_sample, 3819);
  ASSERT_EQ(block.channel_i.size(), 7701U - 3819U);
  EXPECT_EQ(block.channel_i.front(), 3819.0 / 8388608.0);
  EXPECT_EQ(block.channel_ii.back(), -7700.0 / 8388608.0);
  EXPECT_FALSE(input.ReadBlock(&block));

  // From frame 0, nothing before sample 0.
  test::MemoryByteSource again(wav);
  AudioInput start(&again, read.layout.value_or(WavLayout{}), PalTiming(), 0, 1,
                   4096, kAudioContextSamples, kAudioContextSamples);
  EXPECT_EQ(start.ReadBegin(), 0);
  EXPECT_EQ(start.ReadEnd(), 1920 + 21);
}

TEST(AudioInputTest, NamesTheWavBesideTheVideo) {
  EXPECT_EQ(AudioPathFor("/m/disc.cvbs", 3), "/m/disc_audio_3.wav");
}

}  // namespace
}  // namespace ld_creator
