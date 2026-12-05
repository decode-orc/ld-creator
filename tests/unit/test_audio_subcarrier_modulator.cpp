/*
 * File:        test_audio_subcarrier_modulator.cpp
 * Module:      tests
 * Purpose:     Unit tests for A4, the audio subcarrier modulator
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio_sources.h"
#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/standards/iec_60856.h"
#include "ld_creator/standards/iec_60857.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"
#include "sinusoid_fit.h"

namespace ld_creator {
namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kT1 = 75e-6;

AudioSubcarrierModulatorConfig Config(
    AudioPolarity polarity = AudioPolarity::kPositive) {
  AudioSubcarrierModulatorConfig config;
  config.polarity = polarity;
  return config;
}

// A3 and A4 over `samples` 48 kHz samples of each channel from sample 0.
struct Modulator {
  Modulator(const std::vector<double>& channel_i,
            const std::vector<double>& channel_ii,
            const AudioSubcarrierModulatorConfig& config, bool allow = false,
            std::size_t block = 4096,
            const StandardTiming& timing = NtscTiming())
      : source(channel_i, channel_ii, 0, block),
        pre_emphasis(kT1, &source),
        modulator(config, timing, allow, 0, &pre_emphasis, {}) {}
  test::VectorAudioSource source;
  AudioPreEmphasis pre_emphasis;
  AudioSubcarrierModulator modulator;
};

TEST(AudioSubcarrierModulatorTest, CarrierFrequenciesAreExactMultiplesOfFh) {
  const SubcarrierCycleRatio first = SubcarrierCyclesPerModellingSample(
      NtscTiming(), iec60857::kAudioChannelIQuarterLines);
  const SubcarrierCycleRatio second = SubcarrierCyclesPerModellingSample(
      NtscTiming(), iec60857::kAudioChannelIIQuarterLines);
  EXPECT_EQ(first.numerator, 3);
  EXPECT_EQ(first.denominator, 112);
  EXPECT_EQ(second.numerator, 11);
  EXPECT_EQ(second.denominator, 336);
  EXPECT_EQ(SubcarrierFrequencyHz(NtscTiming(),
                                  iec60857::kAudioChannelIIQuarterLines),
            2'812'500.0);
  EXPECT_NEAR(
      SubcarrierFrequencyHz(NtscTiming(), iec60857::kAudioChannelIQuarterLines),
      146.25 * 4.5e6 / 286.0, 1e-8);
}

TEST(AudioSubcarrierModulatorTest, SilenceGivesTheExactCarrierTerm) {
  Modulator silent(std::vector<double>(100, 0.0), std::vector<double>(100, 0.0),
                   Config());
  SubcarrierPhaseBlock block;
  silent.modulator.Render(0, 1001, &block);
  for (std::int64_t n = 0; n <= 1000; ++n) {
    const auto index = static_cast<std::size_t>(n);
    EXPECT_EQ(block.phase_i_turns[index],
              static_cast<double>((3 * n) % 112) / 112.0);
    EXPECT_EQ(block.phase_ii_turns[index],
              static_cast<double>((11 * n) % 336) / 336.0);
    EXPECT_NEAR(block.frequency_i_hz[index], 146.25 * 4.5e6 / 286.0, 0.01);
    EXPECT_NEAR(block.frequency_ii_hz[index], 2'812'500.0, 0.01);
  }
}

TEST(AudioSubcarrierModulatorTest, ConstantInputDeviatesByKdTimesItsValue) {
  const double x = 3000000.0 / 8388608.0;
  for (const AudioPolarity polarity :
       {AudioPolarity::kPositive, AudioPolarity::kNegative}) {
    Modulator constant(std::vector<double>(200, x),
                       std::vector<double>(200, -x), Config(polarity));
    SubcarrierPhaseBlock block;
    constant.modulator.Render(0, 100'000, &block);
    const double sign = polarity == AudioPolarity::kPositive ? 1.0 : -1.0;
    EXPECT_NEAR(block.frequency_i_hz[50'000] -
                    SubcarrierFrequencyHz(NtscTiming(),
                                          iec60857::kAudioChannelIQuarterLines),
                sign * 100e3 * x, 1e-6);
    EXPECT_NEAR(block.frequency_ii_hz[50'000] - 2'812'500.0, -sign * 100e3 * x,
                1e-6);
  }
}

// Plan Task 3.1: the deviation, measured from θ′, follows |1 + jωt₁| and
// its phase to 0.01 dB and 0.1° from 20 Hz to 20 kHz, on the Fm grid of
// `timing` with channel I at `quarter_lines`/4·fH.
void ExpectThePreEmphasisResponse(const StandardTiming& timing,
                                  std::int64_t quarter_lines) {
  const double rate = timing.modelling_rate_hz_value;
  for (const double frequency :
       {20.0, 100.0, 1000.0, 2122.0, 5000.0, 10000.0, 15000.0, 20000.0}) {
    const double amplitude = 0.1;
    // Whole periods covering at least 2 ms, after a 1 ms lead-in.
    const double periods = std::max(1.0, std::round(0.002 * frequency));
    const double window_s = periods / frequency;
    const auto samples =
        static_cast<std::int64_t>((window_s + 0.003) * 48000.0) + 50;
    const std::vector<double> tone = test::SampledCodesOn(
        timing, test::Sine(amplitude, frequency), 0, samples);
    Modulator modulator(tone, tone, Config(), false, 4096, timing);
    const auto start = static_cast<std::int64_t>(0.001 * rate);
    const auto count = static_cast<std::int64_t>(window_s * rate);
    std::vector<double> deviation;
    std::vector<double> times;
    const double carrier = SubcarrierFrequencyHz(timing, quarter_lines);
    constexpr std::int64_t kChunk = 70'000;
    SubcarrierPhaseBlock block;
    for (std::int64_t first = 0; first < start + count; first += kChunk) {
      const std::int64_t size = std::min(kChunk, start + count - first);
      modulator.modulator.Render(first, size, &block);
      for (std::int64_t n = std::max(first, start); n < first + size; ++n) {
        if (n % 7 == 0) {
          deviation.push_back(
              block.frequency_i_hz[static_cast<std::size_t>(n - first)] -
              carrier);
          times.push_back(static_cast<double>(n) / rate);
        }
      }
    }
    const test::SinusoidFit fit =
        test::FitSinusoid(deviation, times, frequency);
    // x = A·sin ωt = A·cos(ωt − π/2), so y = A·|H|·cos(ωt − π/2 + arg H).
    const double omega = 2.0 * kPi * frequency;
    const double expected_db =
        20.0 * std::log10(100e3 * amplitude * std::hypot(1.0, omega * kT1));
    const double expected_phase = (kPi / 2.0) - std::atan(omega * kT1);
    EXPECT_NEAR(20.0 * std::log10(fit.amplitude), expected_db, 0.01)
        << frequency;
    double phase_error = fit.phase_rad - expected_phase;
    phase_error = std::remainder(phase_error, 2.0 * kPi);
    EXPECT_NEAR(phase_error * 180.0 / kPi, 0.0, 0.1) << frequency;
  }
}

TEST(AudioSubcarrierModulatorTest, DeviationFollowsThePreEmphasisResponse) {
  ExpectThePreEmphasisResponse(NtscTiming(),
                               iec60857::kAudioChannelIQuarterLines);
}

// PAL parity plan Task 4.2: the same response at PAL Fm (A3 note, PAL,
// "Verification").
TEST(AudioSubcarrierModulatorTest, PalDeviationFollowsThePreEmphasisResponse) {
  ExpectThePreEmphasisResponse(PalTiming(),
                               iec60856::kAudioChannelIQuarterLines);
}

TEST(AudioSubcarrierModulatorTest, FullScaleToneAtOneKilohertzPeaksAt110Khz) {
  const std::vector<double> tone =
      test::SampledCodes(test::Sine(8388607.0 / 8388608.0, 1000.0), 0, 600);
  Modulator modulator(tone, tone, Config());
  SubcarrierPhaseBlock block;
  const auto count = static_cast<std::int64_t>(0.008 * kModellingRateHz);
  modulator.modulator.Render(0, count, &block);
  double peak = 0.0;
  const double carrier =
      SubcarrierFrequencyHz(NtscTiming(), iec60857::kAudioChannelIQuarterLines);
  for (std::int64_t n = count / 4; n < count; ++n) {
    peak = std::max(
        peak,
        std::abs(block.frequency_i_hz[static_cast<std::size_t>(n)] - carrier));
  }
  const double expected = 100e3 * std::hypot(1.0, 2.0 * kPi * 1000.0 * kT1);
  EXPECT_NEAR(peak, expected, 2e-5 * expected);
}

TEST(AudioSubcarrierModulatorTest, StopsOnDeviationBeyondTheSection81Limit) {
  // Full scale at 2.0 kHz peaks at 136 kHz; at 2.6 kHz, at 158 kHz.
  const auto run = [](double frequency, bool allow) {
    const std::vector<double> tone =
        test::SampledCodes(test::Sine(0.999, frequency), 0, 600);
    Modulator modulator(tone, std::vector<double>(600, 0.0), Config(), allow);
    SubcarrierPhaseBlock block;
    modulator.modulator.Render(
        0, static_cast<std::int64_t>(0.006 * kModellingRateHz), &block);
  };
  EXPECT_NO_THROW(run(2000.0, false));
  EXPECT_NO_THROW(run(2600.0, true));
  try {
    run(2600.0, false);
    FAIL() << "expected the §8.1 error";
  } catch (const std::runtime_error& error) {
    const std::string message = error.what();
    EXPECT_NE(message.find("channel I deviates by"), std::string::npos)
        << message;
    EXPECT_NE(message.find("(frame 0)"), std::string::npos) << message;
    EXPECT_NE(message.find("§8.1"), std::string::npos) << message;
  }
}

TEST(AudioSubcarrierModulatorTest, OutputDoesNotDependOnTheBlockSplit) {
  const std::vector<double> tone_i =
      test::SampledCodes(test::Sine(0.7, 997.0), 0, 400);
  const std::vector<double> tone_ii =
      test::SampledCodes(test::Sine(0.3, 6011.0), 0, 400);
  const std::int64_t total = 600'000;
  const auto render = [&](std::int64_t block, std::size_t source_block) {
    Modulator modulator(tone_i, tone_ii, Config(), false, source_block);
    SubcarrierPhaseBlock all;
    SubcarrierPhaseBlock part;
    for (std::int64_t first = 0; first < total; first += block) {
      modulator.modulator.Render(first, std::min(block, total - first), &part);
      all.phase_i_turns.insert(all.phase_i_turns.end(),
                               part.phase_i_turns.begin(),
                               part.phase_i_turns.end());
      all.frequency_ii_hz.insert(all.frequency_ii_hz.end(),
                                 part.frequency_ii_hz.begin(),
                                 part.frequency_ii_hz.end());
    }
    return all;
  };
  const SubcarrierPhaseBlock whole = render(total, 400);
  for (const std::int64_t block : {1, 7, 4096}) {
    const SubcarrierPhaseBlock split = render(block, 7);
    EXPECT_EQ(split.phase_i_turns, whole.phase_i_turns) << block;
    EXPECT_EQ(split.frequency_ii_hz, whole.frequency_ii_hz) << block;
  }
}

TEST(AudioSubcarrierModulatorTest, ScanReportsThePeakAndTheFirstFrameBeyond) {
  // Silence, then from sample 4900 (in frame 3, which starts at sample
  // 4805) a full-scale 3 kHz tone starting at phase 0, whose onset alone
  // stays below the limit.
  const double onset_s = test::SampleTime(4900);
  const std::vector<double> codes = test::SampledCodes(
      [onset_s](double t) {
        return t < onset_s
                   ? 0.0
                   : 0.999 * std::sin(2.0 * kPi * 3000.0 * (t - onset_s));
      },
      0, 9610);
  test::VectorAudioSource loud(codes, std::vector<double>(9610, 0.0), 0, 512);
  const AudioDeviationPeak peak =
      ScanAudioDeviation(NtscTiming(), &loud, kT1, 100e3, 0, 5);
  const double expected = 99.9e3 * std::hypot(1.0, 2.0 * kPi * 3000.0 * kT1);
  // The onset of the tone overshoots the steady peak.
  EXPECT_GT(peak.peak_hz, 0.995 * expected);
  EXPECT_EQ(peak.peak_channel, 1);
  ASSERT_TRUE(peak.first_frame_beyond_limit.has_value());
  EXPECT_EQ(peak.first_frame_beyond_limit.value_or(-1), 3);

  // A steady tone: the run (frames 1–3) sees the tone on both sides, so no
  // onset.
  test::VectorAudioSource quiet(
      test::SampledCodes(test::Sine(0.5, 1000.0), 0, 9610),
      std::vector<double>(9610, 0.0), 0, 512);
  const AudioDeviationPeak calm =
      ScanAudioDeviation(NtscTiming(), &quiet, kT1, 100e3, 1, 3);
  EXPECT_NEAR(calm.peak_hz, 50e3 * std::hypot(1.0, 2.0 * kPi * 1000.0 * kT1),
              60.0);
  EXPECT_FALSE(calm.first_frame_beyond_limit.has_value());
}

TEST(AudioSubcarrierModulatorTest, ScanCoversOnlyTheRunsTimes) {
  // A loud burst in frame 1 only: a run of frames 2–4 does not see it.
  std::vector<double> codes(9610, 0.0);
  const std::vector<double> burst =
      test::SampledCodes(test::Sine(0.999, 5000.0), 1602, 1000);
  std::copy(burst.begin(), burst.end(), codes.begin() + 1602);
  test::VectorAudioSource before(codes, codes, 0, 512);
  EXPECT_TRUE(ScanAudioDeviation(NtscTiming(), &before, kT1, 100e3, 0, 5)
                  .first_frame_beyond_limit.has_value());
  test::VectorAudioSource after(codes, codes, 0, 512);
  const AudioDeviationPeak later =
      ScanAudioDeviation(NtscTiming(), &after, kT1, 100e3, 2, 3);
  EXPECT_FALSE(later.first_frame_beyond_limit.has_value());
  EXPECT_LT(later.peak_hz, 1.0);
}

// PAL parity plan Task 4.2; A4 note, PAL, "Exact carrier term": f_c =
// (q/4)·fH with q = 175 and 273, so f_c/Fm = 109 375/17 025 096 and
// 56 875/5 675 032 in lowest terms, and f_c is exact in hertz.
TEST(AudioSubcarrierModulatorTest, PalCarrierFrequenciesAreExactRationals) {
  const SubcarrierCycleRatio first = SubcarrierCyclesPerModellingSample(
      PalTiming(), iec60856::kAudioChannelIQuarterLines);
  const SubcarrierCycleRatio second = SubcarrierCyclesPerModellingSample(
      PalTiming(), iec60856::kAudioChannelIIQuarterLines);
  EXPECT_EQ(first.numerator, 109'375);
  EXPECT_EQ(first.denominator, 17'025'096);
  EXPECT_EQ(second.numerator, 56'875);
  EXPECT_EQ(second.denominator, 5'675'032);
  // 43.75 × 15 625 and 68.25 × 15 625, both exact in binary.
  EXPECT_EQ(
      SubcarrierFrequencyHz(PalTiming(), iec60856::kAudioChannelIQuarterLines),
      683'593.75);
  EXPECT_EQ(
      SubcarrierFrequencyHz(PalTiming(), iec60856::kAudioChannelIIQuarterLines),
      1'066'406.25);
  // f_c/Fm · Fm = f_c: 109 375 · 106 406 850 = 683 593.75 · 17 025 096.
  EXPECT_EQ(std::int64_t{109'375} * 106'406'850 * 4,
            std::int64_t{2'734'375} * 17'025'096);
  EXPECT_EQ(std::int64_t{56'875} * 106'406'850 * 4,
            std::int64_t{4'265'625} * 5'675'032);
}

// PAL parity plan Task 4.2: with silence, the phase after 10⁷ Fm samples
// is the closed form (a·n mod b)/b exactly, on both channels.
TEST(AudioSubcarrierModulatorTest, PalSilenceGivesTheExactCarrierTerm) {
  Modulator silent(std::vector<double>(100, 0.0), std::vector<double>(100, 0.0),
                   Config(), false, 4096, PalTiming());
  constexpr std::int64_t kLast = 10'000'000;
  constexpr std::int64_t kChunk = 1'000'000;
  SubcarrierPhaseBlock block;
  std::int64_t checked = 0;
  for (std::int64_t first = 0; first <= kLast; first += kChunk) {
    const std::int64_t count = std::min(kChunk, kLast + 1 - first);
    silent.modulator.Render(first, count, &block);
    for (std::int64_t n = first; n < first + count; n += 997) {
      const auto index = static_cast<std::size_t>(n - first);
      ASSERT_EQ(block.phase_i_turns[index],
                static_cast<double>((109'375 * n) % 17'025'096) / 17'025'096.0)
          << n;
      ASSERT_EQ(block.phase_ii_turns[index],
                static_cast<double>((56'875 * n) % 5'675'032) / 5'675'032.0)
          << n;
      ++checked;
    }
  }
  ASSERT_EQ(block.first_sample +
                static_cast<std::int64_t>(block.phase_i_turns.size()) - 1,
            kLast);
  EXPECT_EQ(block.phase_i_turns.back(),
            static_cast<double>((109'375 * kLast) % 17'025'096) / 17'025'096.0);
  EXPECT_EQ(block.phase_ii_turns.back(),
            static_cast<double>((56'875 * kLast) % 5'675'032) / 5'675'032.0);
  EXPECT_EQ(block.frequency_i_hz.back(), 683'593.75);
  EXPECT_EQ(block.frequency_ii_hz.back(), 1'066'406.25);
  EXPECT_GT(checked, 10'000);
}

// PAL parity plan Task 4.2; A4 note, PAL, "int64 headroom": at the last Fm
// sample of the longest PAL side, 4809 s, a·n stays in int64 and gives the
// carrier term a 128-bit product gives.
TEST(AudioSubcarrierModulatorTest, PalCarrierTermHasHeadroomOnTheLongestSide) {
  constexpr std::int64_t kLast = (106'406'850 * std::int64_t{4809}) - 1;
  for (const std::int64_t quarter_lines :
       {iec60856::kAudioChannelIQuarterLines,
        iec60856::kAudioChannelIIQuarterLines}) {
    const SubcarrierCycleRatio ratio =
        SubcarrierCyclesPerModellingSample(PalTiming(), quarter_lines);
    const std::int64_t product = CheckedMultiply(ratio.numerator, kLast);
    const __int128 wide = __int128{ratio.numerator} * kLast;
    EXPECT_TRUE(wide == __int128{product});
    EXPECT_TRUE(__int128{product % ratio.denominator} ==
                wide % ratio.denominator);
    // A factor of more than 160 below 2⁶³ (A4 note: 165 and 317).
    EXPECT_LT(product, INT64_MAX / 160);
  }
}

// PAL parity plan Task 4.2: a ±150 kHz overrun is refused, citing
// IEC 60856 8.1, unless allowed.
TEST(AudioSubcarrierModulatorTest, PalStopsOnDeviationBeyondTheSection81Limit) {
  const auto run = [](double frequency, bool allow) {
    const std::vector<double> tone =
        test::SampledCodesOn(PalTiming(), test::Sine(0.999, frequency), 0, 600);
    Modulator modulator(tone, std::vector<double>(600, 0.0), Config(), allow,
                        4096, PalTiming());
    SubcarrierPhaseBlock block;
    modulator.modulator.Render(
        0,
        static_cast<std::int64_t>(0.006 * PalTiming().modelling_rate_hz_value),
        &block);
  };
  EXPECT_NO_THROW(run(2000.0, false));
  EXPECT_NO_THROW(run(2600.0, true));
  try {
    run(2600.0, false);
    FAIL() << "expected the §8.1 error";
  } catch (const std::runtime_error& error) {
    const std::string message = error.what();
    EXPECT_NE(message.find("channel I deviates by"), std::string::npos)
        << message;
    EXPECT_NE(message.find("(frame 0)"), std::string::npos) << message;
    EXPECT_NE(message.find("IEC 60856 §8.1 limit of ±150 kHz"),
              std::string::npos)
        << message;
  }
}

// A4 note, PAL, "The §8.1 scan at PAL": grid point g/16 is in file frame
// ⌊(709 379·g + 15 360)/21 792 122 880⌋. A full-scale 3 kHz tone that
// starts 95 samples into frame 3 (frames start every 1920 samples) is
// first beyond the limit in frame 3; one that starts 200 samples before
// frame 3, in frame 2.
TEST(AudioSubcarrierModulatorTest, PalScanNamesTheFrameOfTheFirstOverrun) {
  constexpr std::int64_t kFiveFrames = 5 * std::int64_t{1920};
  const auto first_frame_beyond = [](std::int64_t onset_sample,
                                     std::int64_t run_first,
                                     std::int64_t run_frames) {
    const double onset_s = PalTiming().StoredOriginTimeS() +
                           (static_cast<double>(onset_sample) / 48000.0);
    const std::vector<double> codes = test::SampledCodesOn(
        PalTiming(),
        [onset_s](double t) {
          return t < onset_s
                     ? 0.0
                     : 0.999 * std::sin(2.0 * kPi * 3000.0 * (t - onset_s));
        },
        0, kFiveFrames);
    test::VectorAudioSource source(
        codes, std::vector<double>(static_cast<std::size_t>(kFiveFrames), 0.0),
        0, 512);
    return ScanAudioDeviation(PalTiming(), &source, kT1, 100e3, run_first,
                              run_frames)
        .first_frame_beyond_limit;
  };
  EXPECT_EQ(first_frame_beyond((3 * 1920) + 95, 0, 5).value_or(-1), 3);
  EXPECT_EQ(first_frame_beyond((3 * 1920) - 200, 0, 5).value_or(-1), 2);
  // A run of frames 0–1 ends before either onset.
  EXPECT_FALSE(first_frame_beyond((3 * 1920) - 200, 0, 2).has_value());
  // A run of frames 1–2 sees the second onset, in frame 2.
  EXPECT_EQ(first_frame_beyond((3 * 1920) - 200, 1, 2).value_or(-1), 2);
}

}  // namespace
}  // namespace ld_creator
