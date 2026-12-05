/*
 * File:        test_audio_compressor.cpp
 * Module:      tests
 * Purpose:     Unit tests for A2, the IEC 60857/60856 Appendix B CX compressor
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "audio_efm_fixtures.h"
#include "audio_sources.h"
#include "ld_creator/audio_compressor/audio_compressor.h"
#include "ld_creator/standards/iec_60856.h"
#include "ld_creator/standards/iec_60857.h"
#include "memory_io.h"
#include "ntsc_constants.h"
#include "sinusoid_fit.h"

namespace ld_creator {
namespace {

// The control path's grid: 8 steps per 48 kHz sample.
constexpr double kStepS = 1.0 / (48000.0 * 8.0);
// IEC 60857-1986 Appendix B, B2: each time constant and the 500 Hz cut-off
// to ±5 %.
constexpr double kTolerance = 0.05;
constexpr double kKnee = 0.08;
// 0.26 and 0.52 of V_CR = 0.4.
constexpr double kSlowThreshold = 0.104;
constexpr double kCompensatorThreshold = 0.208;

std::int64_t Steps(double seconds) {
  return static_cast<std::int64_t>(std::llround(seconds / kStepS));
}

// The time constant of an exponential approach x(t) → x∞, from x at two
// instants dt apart.
double TimeConstant(double early, double late, double settled, double dt) {
  return dt / std::log((early - settled) / (late - settled));
}

TEST(CxControlPathTest, StartsAtRestAtTheKnee) {
  const CxControlPath path(kStepS);
  EXPECT_EQ(path.Fast(), kKnee);
  EXPECT_EQ(path.Capacitor(), kKnee);
  EXPECT_EQ(path.Compensator(), 0.0);
  EXPECT_EQ(path.ControlVoltage(), kKnee);
}

TEST(CxControlPathTest, FastBlockAttacksWithOneMillisecond) {
  CxControlPath path(kStepS);
  for (std::int64_t step = 0; step < Steps(0.5e-3); ++step) {
    path.Step(1.0);
  }
  const double early = path.Fast();
  for (std::int64_t step = 0; step < Steps(1e-3); ++step) {
    path.Step(1.0);
  }
  EXPECT_NEAR(TimeConstant(early, path.Fast(), 1.0, 1e-3), 1e-3,
              kTolerance * 1e-3);
}

TEST(CxControlPathTest, FastBlockReleasesWithTenMilliseconds) {
  CxControlPath path(kStepS);
  for (std::int64_t step = 0; step < Steps(20e-3); ++step) {
    path.Step(1.0);
  }
  const double early = path.Fast();
  for (std::int64_t step = 0; step < Steps(5e-3); ++step) {
    path.Step(kKnee);
  }
  // The first step still attacked: measure from 5 ms to 15 ms.
  const double start = path.Fast();
  for (std::int64_t step = 0; step < Steps(10e-3); ++step) {
    path.Step(kKnee);
  }
  EXPECT_GT(early, start);
  EXPECT_NEAR(TimeConstant(start, path.Fast(), kKnee, 10e-3), 10e-3,
              kTolerance * 10e-3);
}

// With F held above C by more than θ_s, d = F − C obeys
// d' = −d/τ_i − (d − θ_s)/τ_sa, so d decays with 1/(1/τ_i + 1/τ_sa)
// towards θ_s·τ_i/(τ_i + τ_sa).
TEST(CxControlPathTest, SlowAttackActsWithThirtyMilliseconds) {
  CxControlPath path(kStepS);
  // F reaches 1 within 20 ms (1 ms attack).
  for (std::int64_t step = 0; step < Steps(20e-3); ++step) {
    path.Step(1.0);
  }
  const double early = 1.0 - path.Capacitor();
  for (std::int64_t step = 0; step < Steps(40e-3); ++step) {
    path.Step(1.0);
  }
  const double late = 1.0 - path.Capacitor();
  ASSERT_GT(late, kSlowThreshold);
  const double settled = kSlowThreshold * 2.0 / (2.0 + 30e-3);
  const double combined = TimeConstant(early, late, settled, 40e-3);
  const double slow_attack = 1.0 / ((1.0 / combined) - (1.0 / 2.0));
  EXPECT_NEAR(slow_attack, 30e-3, kTolerance * 30e-3);
}

TEST(CxControlPathTest, SlowReleaseActsWithTwoHundredMilliseconds) {
  CxControlPath path(kStepS);
  // Charge the capacitor to 1, then drop the input to the knee.
  for (std::int64_t step = 0; step < Steps(1.0); ++step) {
    path.Step(1.0);
  }
  for (std::int64_t step = 0; step < Steps(60e-3); ++step) {
    path.Step(kKnee);
  }
  const double early = path.Capacitor() - kKnee;
  for (std::int64_t step = 0; step < Steps(100e-3); ++step) {
    path.Step(kKnee);
  }
  const double late = path.Capacitor() - kKnee;
  ASSERT_GT(late, kSlowThreshold);
  const double settled = kSlowThreshold * 2.0 / (2.0 + 0.2);
  const double combined = TimeConstant(early, late, settled, 100e-3);
  const double slow_release = 1.0 / ((1.0 / combined) - (1.0 / 2.0));
  EXPECT_NEAR(slow_release, 0.2, kTolerance * 0.2);
}

TEST(CxControlPathTest, IntegratorAloneActsWithinTheSlowThreshold) {
  CxControlPath path(kStepS);
  // A step of 0.9 θ_s: the slow blocks stay off, so C moves with 2 s.
  const double input = kKnee + (0.9 * kSlowThreshold);
  for (std::int64_t step = 0; step < Steps(0.1); ++step) {
    path.Step(input);
  }
  const double early = path.Capacitor();
  for (std::int64_t step = 0; step < Steps(1.0); ++step) {
    path.Step(input);
  }
  EXPECT_NEAR(TimeConstant(early, path.Capacitor(), input, 1.0), 2.0,
              kTolerance * 2.0);
}

TEST(CxControlPathTest, SlowBlocksStartAtTheirThreshold) {
  // C's change over one step, relative to F − C, after 20 ms at a step of
  // `difference`: F has settled (1 ms attack) and, beyond θ_s, the slow
  // attack has not yet brought F − C back inside it.
  const auto rate = [](double difference) {
    CxControlPath path(kStepS);
    for (std::int64_t step = 0; step < Steps(20e-3); ++step) {
      path.Step(kKnee + difference);
    }
    const double before = path.Capacitor();
    path.Step(path.Fast());
    return (path.Capacitor() - before) / (path.Fast() - before);
  };
  const double integrator_only = -std::expm1(-kStepS / 2.0);
  EXPECT_NEAR(rate(0.95 * kSlowThreshold), integrator_only,
              1e-6 * integrator_only);
  EXPECT_GT(rate(1.2 * kSlowThreshold), 2.0 * integrator_only);
}

TEST(CxControlPathTest, AttackCompensatorDecaysWithThirtyMilliseconds) {
  CxControlPath path(kStepS);
  for (std::int64_t step = 0; step < Steps(10e-3); ++step) {
    path.Step(1.0);
  }
  // A = F − L − θ_a, with F − L decaying with 30 ms once F has settled.
  const double early = path.Compensator() + kCompensatorThreshold;
  for (std::int64_t step = 0; step < Steps(20e-3); ++step) {
    path.Step(1.0);
  }
  const double late = path.Compensator() + kCompensatorThreshold;
  ASSERT_GT(path.Compensator(), 0.0);
  EXPECT_NEAR(TimeConstant(early, late, 0.0, 20e-3), 30e-3, kTolerance * 30e-3);
}

TEST(CxControlPathTest, AttackCompensatorStaysOffBelowItsThreshold) {
  CxControlPath path(kStepS);
  double peak = 0.0;
  // A step of 0.9 θ_a: F − L never exceeds θ_a.
  for (std::int64_t step = 0; step < Steps(0.1); ++step) {
    path.Step(kKnee + (0.9 * kCompensatorThreshold));
    peak = std::max(peak, path.Compensator());
  }
  EXPECT_EQ(peak, 0.0);
}

TEST(CxHighPassTest, CutsOffAtFiveHundredHertz) {
  // The −3 dB point: |H| = 1/√2 at 500 Hz ± 5 %.
  const auto gain = [](double frequency_hz) {
    CxHighPass high_pass(kStepS);
    std::vector<double> out;
    std::vector<double> times;
    for (std::int64_t step = 0; step < Steps(50e-3); ++step) {
      const double t = static_cast<double>(step) * kStepS;
      const double y =
          high_pass.Step(std::sin(2.0 * std::numbers::pi * frequency_hz * t));
      if (t > 20e-3) {
        out.push_back(y);
        times.push_back(t);
      }
    }
    return test::FitSinusoid(out, times, frequency_hz).amplitude;
  };
  EXPECT_LT(gain(500.0 * (1.0 - kTolerance)), std::numbers::sqrt2 / 2.0);
  EXPECT_GT(gain(500.0 * (1.0 + kTolerance)), std::numbers::sqrt2 / 2.0);
}

TEST(CxRectifierScaleTest, IsTheInverseMeanOfTheFastBlockAtOneKilohertz) {
  // The 1 kHz sine, high-passed (|H| = 1/√1.25), full-wave rectified and
  // smoothed: its mean is near 2/π·|H| = 0.569, a little more for the
  // attack's peak-holding.
  const double scale = CxRectifierScale(kStepS);
  EXPECT_GT(1.0 / scale, 0.569);
  EXPECT_LT(1.0 / scale, 0.8);
}

// The compressor's output for a 1 kHz tone at `input_db` on channel I,
// as a fraction of full scale, fitted over the last 100 ms of `seconds`.
double SteadyOutput(double input_db, double seconds,
                    AudioCompressorMode mode = AudioCompressorMode::kStereo) {
  const auto count = static_cast<std::int64_t>(seconds * 48000.0);
  const double amplitude = std::pow(10.0, input_db / 20.0);
  std::vector<double> tone;
  std::vector<double> silence(static_cast<std::size_t>(count), 0.0);
  for (std::int64_t m = 0; m < count; ++m) {
    tone.push_back(amplitude * std::sin(2.0 * std::numbers::pi * 1000.0 *
                                        static_cast<double>(m) / 48000.0));
  }
  test::VectorAudioSource source(tone, silence, 0, 4096);
  AudioCompressor compressor(mode, &source, 0, count, 4096);
  std::vector<double> out;
  AudioSampleBlock block;
  while (compressor.ReadBlock(&block)) {
    out.insert(out.end(), block.channel_i.begin(), block.channel_i.end());
  }
  const std::size_t window = 4800;
  std::vector<double> times;
  for (std::size_t index = out.size() - window; index < out.size(); ++index) {
    times.push_back(static_cast<double>(index) / 48000.0);
  }
  return test::FitSinusoid(std::span<const double>(out).last(window), times,
                           1000.0)
      .amplitude;
}

// IEC 60857-1986 Appendix B, Figure B1 at 1 kHz: 0 dB in gives 0 dB out
// (100 kHz), 2:1 above the threshold, and +21.94 dB of gain (100 kHz /
// 8 kHz) below it. 10 s lets the 2 s integrator settle.
TEST(AudioCompressorTest, ReproducesTheFigureB1StaticCurve) {
  const struct {
    double input_db;
    double output_db;
  } points[] = {{0.0, 0.0},
                {-20.0, -10.0},
                {-40.0, -20.0},
                {-55.0, -55.0 + 21.94},
                {-70.0, -70.0 + 21.94}};
  for (const auto& point : points) {
    const double expected = std::pow(10.0, point.output_db / 20.0);
    EXPECT_NEAR(SteadyOutput(point.input_db, 10.0), expected,
                kTolerance * expected)
        << point.input_db << " dB";
  }
}

// Figure B1's threshold, where its 2:1 and linear segments meet: 8 kHz out
// (20·log10 0.08 = −21.94 dB) for −43.88 dB in. The figure draws a sharp
// corner; the knee is a floor on the rectified signal (US 4 376 916), so a
// tone at the threshold spends part of each cycle on the floor and comes
// out 0.43 dB low. The bound is ±5 % plus the figure's reading error: its
// curve is drawn 0.44 dB thick on the scan, so a point is read to within
// ±0.22 dB of the line's centre.
TEST(AudioCompressorTest, MeetsTheFigureB1ThresholdWithinItsReadingError) {
  constexpr double kFigureB1ReadingDb = 0.22;
  const double tolerance_db =
      20.0 * std::log10(1.0 + kTolerance) + kFigureB1ReadingDb;
  const double knee_db = 20.0 * std::log10(kKnee);
  const double output_db = 20.0 * std::log10(SteadyOutput(2.0 * knee_db, 10.0));
  EXPECT_NEAR(output_db, knee_db, tolerance_db);
  // The corner is softened, never sharpened: the floor only raises F.
  EXPECT_LT(output_db, knee_db);
}

TEST(AudioCompressorTest, SilenceStaysSilentAtTheKneeGain) {
  std::vector<double> silence(4800, 0.0);
  std::vector<double> step(4800, 0.0);
  step[100] = 1e-3;
  test::VectorAudioSource source(step, silence, 0, 1000);
  AudioCompressor compressor(AudioCompressorMode::kStereo, &source, 0, 200,
                             1000);
  AudioSampleBlock block;
  ASSERT_TRUE(compressor.ReadBlock(&block));
  EXPECT_EQ(block.channel_i[99], 0.0);
  // At rest V_c = V_K: the gain is 1/0.08 = 12.5 (+21.94 dB), on the
  // 2⁻²³ code grid.
  EXPECT_EQ(block.channel_i[100],
            std::round(1e-3 / kKnee * 8388608.0) / 8388608.0);
  EXPECT_EQ(block.channel_ii[100], 0.0);
}

TEST(AudioCompressorTest, OutputLiesOnTheCodeGrid) {
  std::vector<double> noise;
  for (int m = 0; m < 2000; ++m) {
    noise.push_back(0.3 * std::sin(0.37 * m) * std::cos(0.011 * m));
  }
  test::VectorAudioSource source(noise, noise, 0, 512);
  AudioCompressor compressor(AudioCompressorMode::kStereo, &source, 0, 2000,
                             512);
  AudioSampleBlock block;
  while (compressor.ReadBlock(&block)) {
    for (const double y : block.channel_i) {
      const double code = y * 8388608.0;
      EXPECT_EQ(code, std::round(code));
    }
  }
}

// The emitted samples do not depend on the block size or on where emission
// starts: the compressor always runs from the source's first sample.
TEST(AudioCompressorTest, OutputIsIndependentOfBlocksAndWindow) {
  std::vector<double> programme;
  std::vector<double> other;
  for (int m = 0; m < 20000; ++m) {
    const double envelope = m < 8000 ? 0.01 : 0.5;
    programme.push_back(envelope * std::sin(0.13 * m));
    other.push_back(0.02 * std::sin(0.71 * m));
  }
  const auto run = [&](std::int64_t begin, std::int64_t end,
                       std::size_t source_block, std::int64_t out_block) {
    test::VectorAudioSource source(programme, other, 0, source_block);
    AudioCompressor compressor(AudioCompressorMode::kStereo, &source, begin,
                               end, out_block);
    std::vector<double> out;
    AudioSampleBlock block;
    std::int64_t expected_first = begin;
    while (compressor.ReadBlock(&block)) {
      EXPECT_EQ(block.first_sample, expected_first);
      expected_first += static_cast<std::int64_t>(block.channel_i.size());
      out.insert(out.end(), block.channel_i.begin(), block.channel_i.end());
    }
    EXPECT_EQ(expected_first, end);
    return out;
  };
  const std::vector<double> whole = run(0, 20000, 4096, 4096);
  const std::vector<double> window = run(7990, 8100, 333, 7);
  ASSERT_EQ(window.size(), 110U);
  for (std::size_t index = 0; index < window.size(); ++index) {
    EXPECT_EQ(window[index], whole[7990 + index]) << index;
  }
}

// Figure B2 (stereo): one control path, so a loud channel I lowers the
// gain of channel II. Figure B3 (bilingual): each channel has its own.
TEST(AudioCompressorTest, StereoSharesTheControlPathAndBilingualDoesNot) {
  const auto quiet_channel_gain = [](AudioCompressorMode mode) {
    const std::int64_t count = 24000;
    std::vector<double> loud;
    std::vector<double> quiet;
    for (std::int64_t m = 0; m < count; ++m) {
      const double angle =
          2.0 * std::numbers::pi * 1000.0 * static_cast<double>(m) / 48000.0;
      loud.push_back(0.5 * std::sin(angle));
      quiet.push_back(1e-3 * std::sin(angle));
    }
    test::VectorAudioSource source(loud, quiet, 0, 4096);
    AudioCompressor compressor(mode, &source, 0, count, 4096);
    AudioSampleBlock block;
    std::vector<double> out;
    while (compressor.ReadBlock(&block)) {
      out.insert(out.end(), block.channel_ii.begin(), block.channel_ii.end());
    }
    double peak = 0.0;
    for (std::size_t index = out.size() - 480; index < out.size(); ++index) {
      peak = std::max(peak, std::abs(out[index]));
    }
    return peak / 1e-3;
  };
  // Bilingual: channel II is below the knee, so its gain stays 12.5.
  EXPECT_NEAR(quiet_channel_gain(AudioCompressorMode::kBilingual), 12.5, 0.1);
  // Stereo: channel I's level sets V_c, so channel II's gain is far less.
  EXPECT_LT(quiet_channel_gain(AudioCompressorMode::kStereo), 3.0);
}

// PAL parity plan Task 4.3; A2 note, PAL: IEC 60856 Appendix B gives every
// CX value IEC 60857 Appendix B gives (A2 also checks this at compile time).
TEST(AudioCompressorTest, UsesTheSameValuesOnBothStandards) {
  EXPECT_EQ(iec60856::kCxHighPassHz, iec60857::kCxHighPassHz);
  EXPECT_EQ(iec60856::kCxFastAttackS, iec60857::kCxFastAttackS);
  EXPECT_EQ(iec60856::kCxFastReleaseS, iec60857::kCxFastReleaseS);
  EXPECT_EQ(iec60856::kCxSlowAttackS, iec60857::kCxSlowAttackS);
  EXPECT_EQ(iec60856::kCxSlowReleaseS, iec60857::kCxSlowReleaseS);
  EXPECT_EQ(iec60856::kCxIntegratorS, iec60857::kCxIntegratorS);
  EXPECT_EQ(iec60856::kCxSlowThresholdOfVcr, iec60857::kCxSlowThresholdOfVcr);
  EXPECT_EQ(iec60856::kCxCompensatorDecayS, iec60857::kCxCompensatorDecayS);
  EXPECT_EQ(iec60856::kCxCompensatorThresholdOfVcr,
            iec60857::kCxCompensatorThresholdOfVcr);
  EXPECT_EQ(iec60856::kCxReferenceControlOfFullScale,
            iec60857::kCxReferenceControlOfFullScale);
  EXPECT_EQ(iec60856::kCxKneeOfFullScale, iec60857::kCxKneeOfFullScale);
  EXPECT_EQ(iec60856::kCxCurveFrequencyHz, iec60857::kCxCurveFrequencyHz);
}

// PAL parity plan Task 4.3: A1 on the PAL constants reads a CX run from WAV
// sample 0, as on NTSC, and A2 compresses the same samples to the same
// output. One WAV, read as frame 2 of a PAL recording (samples 3840–5759)
// and as frame 2 of an NTSC one (3204–4804), compared where both runs
// emit.
TEST(AudioCompressorTest, CompressesTheSameSamplesTheSameOnBothStandards) {
  constexpr std::int64_t kSamples = 5760;  // 3 PAL frames of 1920
  std::vector<std::byte> wav = test::SilentWav(kSamples);
  constexpr std::size_t kDataOffset = 44;
  for (std::int64_t m = 0; m < kSamples; ++m) {
    const double envelope = m < 2500 ? 0.02 : 0.6;
    const double x = envelope * std::sin(0.13 * static_cast<double>(m));
    for (int channel = 0; channel < 2; ++channel) {
      const auto code = static_cast<std::int32_t>(
          std::lround((channel == 0 ? x : 0.5 * x) * 8388607.0));
      const auto value = static_cast<std::uint32_t>(code);
      const std::size_t at = kDataOffset + (static_cast<std::size_t>(m) * 6) +
                             (static_cast<std::size_t>(channel) * 3);
      for (std::size_t byte = 0; byte < 3; ++byte) {
        wav[at + byte] = static_cast<std::byte>((value >> (8 * byte)) & 0xFF);
      }
    }
  }
  const auto compress = [&wav](const StandardTiming& timing) {
    test::MemoryByteSource source(wav);
    const WavLayoutResult layout = ReadWavLayout(&source);
    EXPECT_TRUE(layout.layout.has_value());
    // As the run builds them with CX: A1 from sample 0, A2 emitting the
    // run and its context.
    const std::int64_t first = AudioSampleAtFrameStart(timing, 2);
    const std::int64_t end = AudioSampleAtFrameStart(timing, 3);
    AudioInput input(&source, layout.layout.value_or(WavLayout{}), timing, 2, 1,
                     1000, first, kAudioContextSamples + kAudioKernelHalfWidth);
    AudioCompressor compressor(AudioCompressorMode::kStereo, &input,
                               first - kAudioContextSamples,
                               end + kAudioContextSamples, 1000);
    std::vector<double> channel_i(static_cast<std::size_t>(kSamples), -9.0);
    std::vector<double> channel_ii(static_cast<std::size_t>(kSamples), -9.0);
    AudioSampleBlock block;
    while (compressor.ReadBlock(&block)) {
      for (std::size_t k = 0; k < block.channel_i.size(); ++k) {
        const auto m = static_cast<std::size_t>(block.first_sample) + k;
        if (m < channel_i.size()) {
          channel_i[m] = block.channel_i[k];
          channel_ii[m] = block.channel_ii[k];
        }
      }
    }
    return std::make_pair(channel_i, channel_ii);
  };
  const auto pal = compress(PalTiming());
  const auto ntsc = compress(NtscTiming());
  // Both emit 3819–4825 (PAL from 3840 − 21, NTSC to 4805 + 21).
  std::size_t compared = 0;
  for (std::size_t m = 3819; m < 4826; ++m) {
    ASSERT_NE(pal.first[m], -9.0) << m;
    ASSERT_EQ(pal.first[m], ntsc.first[m]) << m;
    ASSERT_EQ(pal.second[m], ntsc.second[m]) << m;
    ++compared;
  }
  EXPECT_EQ(compared, 4826U - 3819U);
}

TEST(AudioCompressorTest, DeliversNothingFromAnEmptySource) {
  test::VectorAudioSource source({}, {}, 0, 16);
  AudioCompressor compressor(AudioCompressorMode::kStereo, &source, 0, 10, 16);
  AudioSampleBlock block;
  EXPECT_FALSE(compressor.ReadBlock(&block));
}

}  // namespace
}  // namespace ld_creator
