/*
 * File:        test_player_front_end.cpp
 * Module:      tests
 * Purpose:     Unit tests for S12, the player front end and its equaliser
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
#include <utility>
#include <vector>

#include "ld_creator/dsp/response_fir.h"
#include "ld_creator/optical_readout/optical_readout.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ld_creator/player_front_end/player_front_end.h"
#include "pit_train.h"
#include "sinusoid_fit.h"

namespace ld_creator {
namespace {

constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
constexpr double kSpeed = 10.3577;

double Cutoff() { return 2.0 * kNa / kReadoutWavelengthM; }

const EdgeResponseTable& Equaliser() {
  static const EdgeResponseTable table = MakeBandLimitedEdgeResponse(Cutoff());
  return table;
}

TEST(ReferenceFrontEndTest, PassesTheTestPointRfUnchanged) {
  ReferenceFrontEnd front_end;
  ReadoutBlock input;
  input.photocurrent = {.first_sample = 17, .level = {1.0, 0.7, 0.25, 0.9}};
  PhotocurrentBlock output;
  front_end.Process(input, &output);
  EXPECT_EQ(output.first_sample, 17);
  EXPECT_EQ(output.level, input.photocurrent.level);
  front_end.Finish(&output);
  EXPECT_TRUE(output.level.empty());
}

// S12 note: the cascade is flat to 1e-6 wherever H > 0.05 and passes
// nothing beyond the optical cut-off.
TEST(BandLimitedEdgeTest, IsFlatBelowTheBandAndZeroAboveTheCutoff) {
  for (double nu = 0.0; nu <= 0.843 * Cutoff(); nu += 5e3) {
    EXPECT_NEAR(Equaliser().Transfer(nu), 1.0, 1e-6) << nu;
  }
  for (double nu = Cutoff(); nu < 2.0 * Cutoff(); nu += 5e3) {
    EXPECT_NEAR(Equaliser().Transfer(nu), 0.0, 1e-6) << nu;
  }
  // H = 0.05 is reached below the flat band.
  EXPECT_LT(ReadoutTransfer(0.843 * Cutoff(), kNa, kRim, kReadoutWavelengthM),
            0.05);
}

TEST(BandLimitedEdgeTest, OvershootsLikeTheBandLimitedStep) {
  // E(x) = ½ + Si(2π·fe·x)/π peaks at 1.0895 (Gibbs).
  double peak = 0.0;
  for (double u = 0.0; u < 5e-6; u += 1e-9) {
    peak = std::max(peak, Equaliser()(u));
  }
  EXPECT_NEAR(peak, 1.0895, 1e-3);
}

struct Rendered {
  std::vector<double> d8;
  std::vector<double> d9;
};

Rendered RenderBoth(double period_m, double length_m) {
  const test::ConstantSpeedTrajectory spot(kSpeed);
  const ReadoutExtent extent{
      .sample_count = static_cast<std::int64_t>(
          std::floor(length_m / kSpeed * kReadoutRateHz)),
      .end_arc_length_m = length_m};
  LinearOpticalReadout readout({.numerical_aperture = kNa,
                                .rim_intensity = kRim,
                                .hfmi = MaximumHfmi(kNa, kRim)},
                               &spot, extent);
  InverseMtfEqualiser equaliser(kNa, readout.Contrast(), &spot, extent);
  Rendered result;
  ReadoutBlock d8;
  PhotocurrentBlock d9;
  auto take = [&] {
    result.d8.insert(result.d8.end(), d8.photocurrent.level.begin(),
                     d8.photocurrent.level.end());
    equaliser.Process(d8, &d9);
    result.d9.insert(result.d9.end(), d9.level.begin(), d9.level.end());
  };
  for (const ScanBlock& block :
       test::PitTrain(period_m, length_m, kSpeed, 500)) {
    readout.Process(block, &d8);
    take();
  }
  readout.Finish(&d8);
  take();
  equaliser.Finish(&d9);
  result.d9.insert(result.d9.end(), d9.level.begin(), d9.level.end());
  return result;
}

double FundamentalAmplitude(const std::vector<double>& levels,
                            double period_m) {
  const double frequency = kSpeed / period_m;
  const double per_period = kReadoutRateHz / frequency;
  const auto skip = static_cast<std::size_t>(100e-6 / kSpeed * kReadoutRateHz);
  const auto count = static_cast<std::size_t>(std::round(
      std::floor(static_cast<double>(levels.size() - (2 * skip)) / per_period) *
      per_period));
  double mean = 0.0;
  for (std::size_t n = skip; n < skip + count; ++n) {
    mean += levels[n];
  }
  mean /= static_cast<double>(count);
  std::vector<double> values;
  std::vector<double> times;
  for (std::size_t n = skip; n < skip + count; ++n) {
    values.push_back(levels[n] - mean);
    times.push_back(static_cast<double>(n) / kReadoutRateHz);
  }
  return test::FitSinusoid(values, times, frequency).amplitude;
}

// Plan Task 5.3 / S12 note verification: with the inverse equaliser the D9
// fundamental is the pit pattern's own, (4/π)·m/2 peak, and D9/D8 = 1/K
// with K the S11 kernel's transfer.
TEST(InverseMtfEqualiserTest, RestoresThePitPatternsFundamental) {
  const EdgeResponseTable s11 = MakeReadoutEdgeResponse(kNa, kRim);
  // Periods of 26, 10 and 8 readout samples (297, 772 and 966 pits/mm), so
  // the fit spans whole periods exactly.
  for (int samples : {26, 10, 8}) {
    const double period = kSpeed * samples / kReadoutRateHz;
    const double pits_per_mm = 1e-3 / period;
    const Rendered rendered = RenderBoth(period, 0.6e-3);
    ASSERT_EQ(rendered.d8.size(), rendered.d9.size());
    const double d9 = FundamentalAmplitude(rendered.d9, period);
    const double d8 = FundamentalAmplitude(rendered.d8, period);
    EXPECT_NEAR(d9, 2.0 / std::numbers::pi, 2e-6) << pits_per_mm;
    EXPECT_NEAR(d9 / d8, 1.0 / s11.Transfer(1.0 / period),
                2e-6 / s11.Transfer(1.0 / period))
        << pits_per_mm;
  }
}

// BBC RD 1986/01 Fig. 8, digitised (S12 note, "Player profiles"): dB
// relative to the mid-band level, 1 to 24 MHz.
struct Figure8Point {
  double mhz;
  double db;
};
constexpr Figure8Point kFigure8[] = {
    {1, 0.0},   {2, -0.1},  {3, -0.1},  {4, -0.1},  {5, -0.1},  {6, -0.2},
    {7, -0.2},  {8, -0.3},  {9, -0.3},  {10, -0.3}, {11, -0.5}, {12, -0.6},
    {13, -0.9}, {14, -1.2}, {15, -1.8}, {16, -2.4}, {17, -3.4}, {18, -4.1},
    {19, -5.4}, {20, -6.8}, {21, -7.4}, {22, -8.7}, {23, -9.4}, {24, -10.8}};

double Decibels(ComplexValue value) {
  return 20.0 * std::log10(Magnitude(value));
}

TEST(PlayerProfileTest, Vlp830FitFollowsTheDigitisedFigure) {
  double squares = 0.0;
  for (const Figure8Point& point : kFigure8) {
    const double error = Decibels(Vlp830Response(point.mhz * 1e6)) - point.db;
    EXPECT_NEAR(error, 0.0, 0.45) << point.mhz;
    squares += error * error;
  }
  EXPECT_LT(std::sqrt(squares / std::size(kFigure8)), 0.13);
  EXPECT_EQ(Vlp830Response(0.0).re, 1.0);
}

TEST(PlayerProfileTest, Vlp830FirRealisesTheResponse) {
  const FirFilter fir = DesignVlp830Fir();
  double worst = 0.0;
  for (double f = 0.0; f <= 35e6; f += 0.25e6) {
    const ComplexValue error =
        fir.ResponseAt(f, kReadoutRateHz) - Vlp830Response(f);
    worst = std::max(worst, Magnitude(error));
  }
  EXPECT_LT(worst, 1e-6);
}

// The streamed FIR equals direct convolution with zero padding, for any
// block split.
TEST(StreamingFirTest, EqualsDirectConvolutionForAnyBlockSplit) {
  const FirFilter fir{.taps = {0.5, -0.25, 1.0, 0.125, 2.0}, .first_index = -2};
  std::vector<double> input(203);
  for (std::size_t i = 0; i < input.size(); ++i) {
    input[i] = std::sin(0.37 * static_cast<double>(i)) +
               (0.01 * static_cast<double>(i));
  }
  std::vector<double> direct(input.size(), 0.0);
  for (std::size_t n = 0; n < input.size(); ++n) {
    for (std::size_t k = 0; k < fir.taps.size(); ++k) {
      const std::int64_t index = static_cast<std::int64_t>(n) -
                                 fir.first_index - static_cast<std::int64_t>(k);
      if (index >= 0 && index < static_cast<std::int64_t>(input.size())) {
        direct[n] += fir.taps[k] * input[static_cast<std::size_t>(index)];
      }
    }
  }
  for (const std::size_t block :
       {std::size_t{1}, std::size_t{7}, std::size_t{500}}) {
    StreamingFir streaming(fir);
    std::vector<double> output;
    for (std::size_t first = 0; first < input.size(); first += block) {
      const std::size_t count = std::min(block, input.size() - first);
      streaming.Process(std::span(input).subspan(first, count), &output);
    }
    streaming.Finish(&output);
    ASSERT_EQ(output.size(), direct.size()) << block;
    for (std::size_t n = 0; n < direct.size(); ++n) {
      EXPECT_NEAR(output[n], direct[n], 1e-12) << block << " " << n;
    }
  }
}

// Shared over the worker threads, the streamed FIR is the same bit for bit
// as one thread's, for any block split.
TEST(StreamingFirTest, OutputDoesNotDependOnThreadCount) {
  FirFilter fir{.taps = std::vector<double>(41), .first_index = -20};
  for (std::size_t k = 0; k < fir.taps.size(); ++k) {
    fir.taps[k] = std::cos(0.21 * static_cast<double>(k)) /
                  (1.0 + static_cast<double>(k));
  }
  std::vector<double> input(30000);
  for (std::size_t i = 0; i < input.size(); ++i) {
    input[i] = std::sin(0.37 * static_cast<double>(i));
  }
  const auto stream = [&](unsigned int threads, std::size_t block) {
    StreamingFir streaming(fir, threads);
    std::vector<double> output;
    for (std::size_t first = 0; first < input.size(); first += block) {
      const std::size_t count = std::min(block, input.size() - first);
      streaming.Process(std::span(input).subspan(first, count), &output);
    }
    streaming.Finish(&output);
    return output;
  };
  const std::vector<double> reference = stream(1, input.size());
  EXPECT_EQ(stream(4, input.size()), reference);
  EXPECT_EQ(stream(3, 9000), reference);
}

// Feeds `samples` constant-level samples with a sinusoid through `front_end`
// in blocks of `block`.
std::vector<double> RunFrontEnd(IPlayerFrontEnd* front_end,
                                const std::vector<double>& input,
                                std::size_t block) {
  std::vector<double> output;
  PhotocurrentBlock out;
  for (std::size_t first = 0; first < input.size(); first += block) {
    ReadoutBlock in;
    in.photocurrent.first_sample = static_cast<std::int64_t>(first);
    const std::size_t count = std::min(block, input.size() - first);
    in.photocurrent.level.assign(
        input.begin() + static_cast<std::ptrdiff_t>(first),
        input.begin() + static_cast<std::ptrdiff_t>(first + count));
    front_end->Process(in, &out);
    output.insert(output.end(), out.level.begin(), out.level.end());
  }
  front_end->Finish(&out);
  output.insert(output.end(), out.level.begin(), out.level.end());
  return output;
}

TEST(ProfiledFrontEndTest, DetectorNoiseIsWhiteAtTheCalibratedLevel) {
  PlayerFrontEndConfig config;
  config.noise_cnr_db = 60.0;
  config.seed = 11;
  const std::vector<double> input(200000, 0.75);
  ProfiledFrontEnd front_end(config, 0.75,
                             std::make_unique<ReferenceFrontEnd>());
  const std::vector<double> output = RunFrontEnd(&front_end, input, 4096);
  ASSERT_EQ(output.size(), input.size());
  double squares = 0.0;
  double lag = 0.0;
  for (std::size_t n = 0; n < output.size(); ++n) {
    const double value = output[n] - 0.75;
    squares += value * value;
    if (n > 0) {
      lag += value * (output[n - 1] - 0.75);
    }
  }
  const double sigma = DetectorNoiseSigma(60.0);
  const auto count = static_cast<double>(output.size());
  // Four standard errors: √(2/N) relative for the variance, 1/√N for the
  // normalised lag.
  EXPECT_NEAR(squares / count / (sigma * sigma), 1.0, 0.013);
  EXPECT_NEAR(lag / squares, 0.0, 0.009);

  ProfiledFrontEnd again(config, 0.75, std::make_unique<ReferenceFrontEnd>());
  EXPECT_EQ(RunFrontEnd(&again, input, 333), output);
}

TEST(ProfiledFrontEndTest, Vlp830ProfileFiltersAboutTheMean) {
  PlayerFrontEndConfig config;
  config.profile = PlayerProfile::kBbcVlp830;
  std::vector<double> input(40000);
  constexpr double kFrequency = 12.0e6;
  for (std::size_t n = 0; n < input.size(); ++n) {
    input[n] = 0.6 + (0.1 * std::cos(2.0 * std::numbers::pi * kFrequency *
                                     static_cast<double>(n) / kReadoutRateHz));
  }
  ProfiledFrontEnd small_blocks(config, 0.6,
                                std::make_unique<ReferenceFrontEnd>());
  const std::vector<double> output = RunFrontEnd(&small_blocks, input, 97);
  ProfiledFrontEnd large_blocks(config, 0.6,
                                std::make_unique<ReferenceFrontEnd>());
  EXPECT_EQ(RunFrontEnd(&large_blocks, input, 40000), output);
  ASSERT_EQ(output.size(), input.size());
  std::vector<double> values;
  std::vector<double> times;
  double mean = 0.0;
  for (std::size_t n = 2000; n < 38000; ++n) {
    values.push_back(output[n] - 0.6);
    times.push_back(static_cast<double>(n) / kReadoutRateHz);
    mean += output[n];
  }
  mean /= static_cast<double>(values.size());
  const test::SinusoidFit fit = test::FitSinusoid(values, times, kFrequency);
  EXPECT_NEAR(fit.amplitude, 0.1 * Magnitude(Vlp830Response(kFrequency)), 1e-6);
  EXPECT_NEAR(mean, 0.6, 1e-5);
}

// PAL parity plan Task 3.4 (S12 note, PAL): the profile is in Hz, so it
// holds for PAL unchanged; a 7.1 MHz tone, PAL's blanking carrier, comes
// out at |P(7.1 MHz)|, −0.19 dB.
TEST(ProfiledFrontEndTest, Vlp830ProfileReadsThePalBlankingCarrier) {
  constexpr double kFrequency = 7.1e6;
  EXPECT_NEAR(Decibels(Vlp830Response(kFrequency)), -0.19, 0.005);
  PlayerFrontEndConfig config;
  config.profile = PlayerProfile::kBbcVlp830;
  std::vector<double> input(40000);
  for (std::size_t n = 0; n < input.size(); ++n) {
    input[n] = 0.6 + (0.1 * std::cos(2.0 * std::numbers::pi * kFrequency *
                                     static_cast<double>(n) / kReadoutRateHz));
  }
  ProfiledFrontEnd front_end(config, 0.6,
                             std::make_unique<ReferenceFrontEnd>());
  const std::vector<double> output = RunFrontEnd(&front_end, input, 4096);
  ASSERT_EQ(output.size(), input.size());
  std::vector<double> values;
  std::vector<double> times;
  for (std::size_t n = 2000; n < 38000; ++n) {
    values.push_back(output[n] - 0.6);
    times.push_back(static_cast<double>(n) / kReadoutRateHz);
  }
  const test::SinusoidFit fit = test::FitSinusoid(values, times, kFrequency);
  EXPECT_NEAR(fit.amplitude, 0.1 * Magnitude(Vlp830Response(kFrequency)), 1e-6);
}

}  // namespace
}  // namespace ld_creator
