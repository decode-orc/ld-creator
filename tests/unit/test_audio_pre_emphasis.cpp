/*
 * File:        test_audio_pre_emphasis.cpp
 * Module:      tests
 * Purpose:     Unit tests for A3, the audio pre-emphasis
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "audio_sources.h"
#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/dsp/gauss_legendre.h"
#include "ld_creator/dsp/kaiser_window.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kT1 = 75e-6;

template <std::size_t N>
double Polynomial(const std::array<double, N>& coefficients, double z) {
  double value = 0.0;
  for (std::size_t index = N; index-- > 0;) {
    value = (value * z) + coefficients[index];
  }
  return value;
}

double RawKernel(double v) {
  const double sinc = v == 0.0 ? 1.0 : std::sin(kPi * v) / (kPi * v);
  return sinc * KaiserWindow(v / 20.0, kAudioKernelBeta);
}

// κ(v) normalised as the A3 note defines it, Σ_m κ(v − m) = 1.
double NormalisedKernel(double v) {
  const double f = v - std::floor(v);
  double sum = 0.0;
  for (int j = -20; j < 20; ++j) {
    sum += RawKernel(f + j);
  }
  return RawKernel(v) / sum;
}

// u = position as a double, from its exact numerator.
double PositionValue(std::int64_t numerator) {
  return static_cast<double>(numerator) /
         static_cast<double>(NtscAudioPositions().denominator);
}

TEST(AudioPreEmphasisTest, KernelPolynomialsInterpolateTheWindowedSinc) {
  const auto& kernel = AudioInterpolationKernel();
  double worst = 0.0;
  for (std::size_t interval = 0; interval < kAudioKernelIntervals; ++interval) {
    for (int step = 0; step <= 64; ++step) {
      const double f = (step + 0.37) / 65.0;
      const double v = static_cast<double>(interval) - 20.0 + f;
      const double z = (2.0 * f) - 1.0;
      worst = std::max(worst, std::abs(Polynomial(kernel[interval].value, z) -
                                       NormalisedKernel(v)));
    }
  }
  EXPECT_LT(worst, 1e-13);
}

TEST(AudioPreEmphasisTest, KernelSumsToOneAndItsIntegralReachesOne) {
  const auto& kernel = AudioInterpolationKernel();
  for (int step = 0; step <= 100; ++step) {
    const double z = (step / 50.0) - 1.0;
    double sum = 0.0;
    for (const AudioKernelInterval& piece : kernel) {
      sum += Polynomial(piece.value, z);
    }
    EXPECT_NEAR(sum, 1.0, 1e-14) << z;
  }
  EXPECT_NEAR(Polynomial(kernel.front().integral, -1.0), 0.0, 1e-16);
  EXPECT_NEAR(Polynomial(kernel.back().integral, 1.0), 1.0, 1e-14);
  for (std::size_t interval = 0; interval + 1 < kAudioKernelIntervals;
       ++interval) {
    EXPECT_NEAR(Polynomial(kernel[interval].integral, 1.0),
                Polynomial(kernel[interval + 1].integral, -1.0), 1e-15);
  }
}

// The A3 note's design targets: flat to 10⁻⁵ up to 20 kHz, images at most
// −100 dB from 28 kHz (frequencies in cycles per 48 kHz sample).
TEST(AudioPreEmphasisTest, KernelMeetsItsPassbandAndImageTargets) {
  const auto& kernel = AudioInterpolationKernel();
  const GaussLegendreRule rule = MakeGaussLegendreRule(24);
  const auto response = [&](double frequency) {
    double sum = 0.0;
    for (std::size_t interval = 0; interval < kAudioKernelIntervals;
         ++interval) {
      for (std::size_t node = 0; node < rule.nodes.size(); ++node) {
        const double z = rule.nodes[node];
        const double v =
            static_cast<double>(interval) - 20.0 + (0.5 * (z + 1.0));
        sum += 0.5 * rule.weights[node] *
               Polynomial(kernel[interval].value, z) *
               std::cos(2.0 * kPi * frequency * v);
      }
    }
    return sum;
  };
  double passband = 0.0;
  for (int step = 0; step <= 200; ++step) {
    passband = std::max(passband,
                        std::abs(response(step * (20.0 / 48.0) / 200) - 1.0));
  }
  double images = 0.0;
  for (int step = 0; step <= 800; ++step) {
    const double frequency =
        (28.0 / 48.0) + (step * (4.0 - (28.0 / 48.0)) / 800);
    images = std::max(images, std::abs(response(frequency)));
  }
  EXPECT_LE(passband, 1e-5);
  EXPECT_LE(images, 1e-5);
}

TEST(AudioPreEmphasisTest, PositionsFollowTheSynchronousClock) {
  // 22·(5n − 19) + 8008·F·39 375 over 196 875: the A3 note's
  // 22·(15n − 57) + 8008·F·118 125 over 590 625 in lowest terms.
  const AudioPositionScale& scale = NtscAudioPositions();
  EXPECT_EQ(scale.scale, 22);
  EXPECT_EQ(scale.per_sample, 5);
  EXPECT_EQ(scale.origin, 19);
  EXPECT_EQ(scale.denominator, 196'875);
  EXPECT_EQ(scale.frame_step, 8008 * 39'375);
  const double origin_s = ntsc::kStoredOriginSamples / ntsc::kSampleRateHz;
  for (const std::int64_t frame : {0, 1, 2, 3, 4, 7, 1000}) {
    for (const std::int64_t sample : {0, 1, 1789, 1790, 2'866'500, 9'999'999}) {
      const double expected =
          (48000.0 *
           ((static_cast<double>(sample) / kModellingRateHz) - origin_s)) +
          (8008.0 * static_cast<double>(frame) / 5.0);
      const std::int64_t numerator =
          AudioPositionNumerator(NtscAudioPositions(), sample, frame);
      EXPECT_NEAR(PositionValue(numerator), expected, 1e-8);
      const AudioPosition position =
          AudioPositionOf(NtscAudioPositions(), numerator);
      EXPECT_GE(position.z, -1.0);
      EXPECT_LT(position.z, 1.0);
      EXPECT_NEAR(
          static_cast<double>(position.interval) + (0.5 * (position.z + 1.0)),
          expected, 1e-8);
    }
  }
  // Each frame start is 8008/5 samples on: Fm sample 2 866 500·k.
  EXPECT_EQ(AudioPositionNumerator(NtscAudioPositions(),
                                   5 * kModellingSamplesPerFrame, 0) -
                AudioPositionNumerator(NtscAudioPositions(), 0, 0),
            8008 * NtscAudioPositions().denominator);
}

// PAL parity plan Task 4.2; A3 note, PAL, "Position":
//   u_n = 320·(n − 3 + 4 256 274·F) / 709 379,
// the exact rational 48 000 Hz·(n/Fm − (1/2)/4fsc) + 1920F. Checked in
// 128-bit integers at F = 0, 1 and 90 000, and at the last Fm sample of the
// longest PAL side, 4809 s from the last frame of a 4809 s CLV side
// (A3 note, PAL, "int64 headroom").
TEST(AudioPreEmphasisTest, PalPositionsAreTheExactRational) {
  const AudioPositionScale scale = AudioPositionScaleFor(PalTiming());
  EXPECT_EQ(scale.scale, 320);
  EXPECT_EQ(scale.per_sample, 1);
  EXPECT_EQ(scale.origin, 3);
  EXPECT_EQ(scale.denominator, 709'379);
  EXPECT_EQ(scale.frame_step, 1920 * 709'379);
  constexpr std::int64_t kFrameSamples = 4'256'274;
  constexpr std::int64_t kLongestSideS = 4809;
  constexpr std::int64_t kLastSample =
      (106'406'850 * kLongestSideS) - 1;  // Fm·4809 − 1
  constexpr std::int64_t kLastFrame = 25 * kLongestSideS;
  for (const std::int64_t frame :
       {std::int64_t{0}, std::int64_t{1}, std::int64_t{90'000}, kLastFrame}) {
    for (const std::int64_t sample :
         {std::int64_t{0}, std::int64_t{2}, std::int64_t{3}, std::int64_t{4},
          std::int64_t{2217}, kFrameSamples, std::int64_t{9'999'999},
          kLastSample}) {
      const std::int64_t numerator =
          AudioPositionNumerator(scale, sample, frame);
      // 48 000·(n/Fm − (1/2)/4fsc) + 1920F over the common denominator
      // 709 379, with Fm = 6·25·709 379 and 4fsc = 25·709 379.
      const __int128 exact = (__int128{48'000} * sample / 150) -
                             (__int128{48'000} / 50) +
                             (__int128{1920} * 709'379 * frame);
      ASSERT_EQ(__int128{48'000} * sample % 150, 0)
          << "48 000·n/150 = 320·n is whole";
      EXPECT_TRUE(exact == __int128{numerator}) << frame << " " << sample;
    }
  }
  // At n = 3 the position is 1920F exactly, the frame's first audio
  // sample, with fraction 0; at n = 2 it is in the interval before.
  for (const std::int64_t frame : {0, 1, 90'000}) {
    const AudioPosition at_three =
        AudioPositionOf(scale, AudioPositionNumerator(scale, 3, frame));
    EXPECT_EQ(at_three.interval, 1920 * frame);
    EXPECT_EQ(at_three.z, -1.0);
    const AudioPosition at_two =
        AudioPositionOf(scale, AudioPositionNumerator(scale, 2, frame));
    EXPECT_EQ(at_two.interval, (1920 * frame) - 1);
    EXPECT_NEAR(0.5 * (at_two.z + 1.0), 1.0 - (320.0 / 709'379.0), 1e-15);
  }
  // A whole frame on is 1920 samples on.
  EXPECT_EQ(AudioPositionNumerator(scale, kFrameSamples, 0) -
                AudioPositionNumerator(scale, 0, 0),
            1920 * scale.denominator);
}

TEST(AudioPreEmphasisTest, ConstantInputGivesItsValueAndAStraightIntegral) {
  const double x = 1234567.0 / 8388608.0;
  test::VectorAudioSource source(std::vector<double>(4000, x),
                                 std::vector<double>(4000, -x), 0, 4000);
  AudioPreEmphasis pre_emphasis(kT1, &source);
  const AudioPosition first = AudioPositionOf(
      NtscAudioPositions(),
      AudioPositionNumerator(NtscAudioPositions(), 1'000'000, 0));
  const AudioPosition second = AudioPositionOf(
      NtscAudioPositions(),
      AudioPositionNumerator(NtscAudioPositions(), 2'000'000, 0));
  const PreEmphasisedPair a = pre_emphasis.At(first);
  const PreEmphasisedPair b = pre_emphasis.At(second);
  // The kernel sums to 1 to within 10⁻¹⁴ (polynomial rounding).
  EXPECT_NEAR(a.channel_i.deviation, x, 1e-14);
  EXPECT_NEAR(b.channel_ii.deviation, -x, 1e-14);
  const double elapsed_s = 1'000'000.0 / kModellingRateHz;
  EXPECT_NEAR(b.channel_i.integral_s - a.channel_i.integral_s, x * elapsed_s,
              1e-15);
  EXPECT_NEAR(b.channel_ii.integral_s - a.channel_ii.integral_s, -x * elapsed_s,
              1e-15);
}

// y = A·(sin ωt + ωt₁·cos ωt), and its integral −A·cos(ωt)/ω + t₁·x.
// Pointwise, y also holds the kernel's images (≤ 10⁻⁵ of the input) raised
// by the pre-emphasis: |1 + jωt₁| = 22 at 47 kHz, the images of 1 kHz. The
// bound below allows for them; in band, the fit of the A4 test applies.
TEST(AudioPreEmphasisTest, SineMatchesOnePlusJOmegaTOne) {
  for (const double frequency : {1000.0, 15000.0}) {
    const double amplitude = 0.6;
    const double omega = 2.0 * kPi * frequency;
    test::VectorAudioSource source(
        test::SampledCodes(test::Sine(amplitude, frequency), 0, 6000),
        test::SampledCodes(test::Sine(-amplitude, frequency), 0, 6000), 0, 512);
    AudioPreEmphasis pre_emphasis(kT1, &source);
    const double gain = std::hypot(1.0, omega * kT1);
    double reference_integral = 0.0;
    double reference_closed = 0.0;
    double worst_y = 0.0;
    double worst_integral = 0.0;
    for (int step = 0; step < 300; ++step) {
      const std::int64_t sample = 3'000'000 + (step * 12'347);
      const double t = static_cast<double>(sample) / kModellingRateHz;
      const PreEmphasisedPair value = pre_emphasis.At(AudioPositionOf(
          NtscAudioPositions(),
          AudioPositionNumerator(NtscAudioPositions(), sample, 0)));
      const double expected_y =
          amplitude *
          (std::sin(omega * t) + (omega * kT1 * std::cos(omega * t)));
      const double expected_integral =
          (-amplitude * std::cos(omega * t) / omega) +
          (kT1 * amplitude * std::sin(omega * t));
      if (step == 0) {
        reference_integral = value.channel_i.integral_s;
        reference_closed = expected_integral;
      }
      worst_y =
          std::max(worst_y, std::abs(value.channel_i.deviation - expected_y));
      worst_integral =
          std::max(worst_integral,
                   std::abs((value.channel_i.integral_s - reference_integral) -
                            (expected_integral - reference_closed)));
      EXPECT_NEAR(value.channel_ii.deviation, -value.channel_i.deviation, 1e-6);
    }
    EXPECT_LT(worst_y, 3e-4 * amplitude * gain) << frequency;
    EXPECT_LT(worst_integral, 2e-5 * amplitude * gain / omega) << frequency;
  }
}

TEST(AudioPreEmphasisTest, OutputDoesNotDependOnTheSourceBlockSize) {
  const std::vector<double> tone =
      test::SampledCodes(test::Sine(0.4, 3100.0), 100, 3000);
  const auto evaluate = [&](std::size_t block) {
    test::VectorAudioSource source(tone, tone, 100, block);
    AudioPreEmphasis pre_emphasis(kT1, &source);
    std::vector<double> values;
    for (std::int64_t sample = 0; sample < 4'000'000; sample += 9'973) {
      const PreEmphasisedPair value = pre_emphasis.At(AudioPositionOf(
          NtscAudioPositions(),
          AudioPositionNumerator(NtscAudioPositions(), sample, 0)));
      values.push_back(value.channel_i.integral_s);
      values.push_back(value.channel_i.deviation);
      values.push_back(value.channel_ii.integral_s);
    }
    return values;
  };
  const std::vector<double> whole = evaluate(100000);
  for (const std::size_t block : {1U, 7U, 4096U}) {
    EXPECT_EQ(evaluate(block), whole) << block;
  }
}

TEST(AudioPreEmphasisTest, DeviationAloneMatchesTheFullOutput) {
  const std::vector<double> tone =
      test::SampledCodes(test::Sine(0.4, 3100.0), 0, 3000);
  test::VectorAudioSource full_source(tone, tone, 0, 4096);
  test::VectorAudioSource scan_source(tone, tone, 0, 4096);
  AudioPreEmphasis full(kT1, &full_source);
  AudioPreEmphasis scan(kT1, &scan_source);
  for (std::int64_t sample = 0; sample < 4'000'000; sample += 77'777) {
    const AudioPosition position = AudioPositionOf(
        NtscAudioPositions(),
        AudioPositionNumerator(NtscAudioPositions(), sample, 0));
    double y_i = 0.0;
    double y_ii = 0.0;
    scan.DeviationAt(position, &y_i, &y_ii);
    const PreEmphasisedPair value = full.At(position);
    EXPECT_EQ(y_i, value.channel_i.deviation);
    EXPECT_EQ(y_ii, value.channel_ii.deviation);
  }
}

}  // namespace
}  // namespace ld_creator
