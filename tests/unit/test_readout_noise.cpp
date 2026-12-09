/*
 * File:        test_readout_noise.cpp
 * Module:      tests
 * Purpose:     Unit tests for the disc's surface noise and its calibration
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/counter_noise.h"
#include "ld_creator/dsp/fft.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/optical_readout.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ntsc_constants.h"
#include "pit_train.h"

namespace ld_creator {
namespace {

constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
constexpr double kInnerSpeed = 10.3577;

double Cutoff() { return 2.0 * kNa / kReadoutWavelengthM; }

ReadoutTransferModel Reference() {
  return {kNa, kRim, std::nullopt, ReadoutAberration{}};
}

// ∫ H(√(ν² + η²))² dη over the pass band by the composite Simpson rule on
// 20 000 intervals, with the readout's own H: an independent quadrature of
// R(ν) for the unaberrated spot.
double DirectRoughnessSpectrum(double along_per_m) {
  const double reach =
      std::sqrt((Cutoff() * Cutoff()) - (along_per_m * along_per_m));
  constexpr int kIntervals = 20000;
  const double h = reach / kIntervals;
  double sum = 0.0;
  for (int i = 0; i <= kIntervals; ++i) {
    const double eta = i * h;
    const double value = ReadoutTransfer(std::hypot(along_per_m, eta), kNa,
                                         kRim, kReadoutWavelengthM);
    const double weight = (i == 0 || i == kIntervals) ? 1.0
                          : (i % 2 == 1)              ? 4.0
                                                      : 2.0;
    sum += weight * value * value;
  }
  return 2.0 * sum * h / 3.0;
}

TEST(SurfaceNoiseTest, RoughnessSpectrumMatchesDirectIntegration) {
  const ReadoutTransferModel model = Reference();
  for (const double nu : {0.0, 200e3, 500e3, 802e3, 1000e3, 1200e3}) {
    const double direct = DirectRoughnessSpectrum(nu);
    EXPECT_NEAR(RoughnessSpectrum(model, nu) / direct, 1.0, 1e-6) << nu;
  }
  EXPECT_EQ(RoughnessSpectrum(model, Cutoff()), 0.0);
  EXPECT_EQ(RoughnessSpectrum(model, 1.1 * Cutoff()), 0.0);
}

TEST(SurfaceNoiseTest, RoughnessSpectrumFallsToTheCutoff) {
  const ReadoutTransferModel model = Reference();
  double previous = RoughnessSpectrum(model, 0.0);
  for (double nu = 50e3; nu < Cutoff(); nu += 50e3) {
    const double value = RoughnessSpectrum(model, nu);
    EXPECT_LT(value, previous) << nu;
    previous = value;
  }
}

// The kernel's transform is √R wherever the FM signal has content (S11
// note, "Disc noise": the window smears only the lowest frequencies).
TEST(SurfaceNoiseTest, KernelTransformIsTheRootOfTheSpectrum) {
  for (const ReadoutAberration aberration :
       {ReadoutAberration{},
        ReadoutAberration{.focus_error_m = 1.3e-6, .radial_tilt_rad = 5e-3}}) {
    const ReadoutTransferModel model(kNa, kRim, std::nullopt, aberration);
    const EdgeResponseTable kernel = MakeRoughnessKernel(model);
    double worst = 0.0;
    for (double nu = 110e3; nu < Cutoff(); nu += 23e3) {
      const double expected = std::sqrt(RoughnessSpectrum(model, nu));
      worst = std::max(worst, std::abs(kernel.Transfer(nu) - expected) /
                                  std::sqrt(RoughnessSpectrum(model, 0.0)));
    }
    std::printf("roughness kernel worst error %.3g of sqrt(R(0))\n", worst);
    EXPECT_LT(worst, 2e-3);
  }
}

TEST(SurfaceNoiseTest, DensityGivesTheConfiguredCarrierToNoiseRatio) {
  for (const double cnr : {40.0, 60.0, 75.5}) {
    const double rho = RoughnessDensity(cnr);
    const double one_sided =
        2.0 * rho *
        RoughnessSpectrum(Reference(), kHfmiReferenceFrequencyPerM) /
        kNoiseReferenceSpeedMS;
    const double carrier =
        0.5 * ReferenceCarrierAmplitude() * ReferenceCarrierAmplitude();
    EXPECT_NEAR(10.0 * std::log10(carrier / (one_sided * kNoiseBandwidthHz)),
                cnr, 1e-9);
  }
  EXPECT_NEAR(ReferenceCarrierAmplitude(), 0.13571, 1e-5);
}

TEST(SurfaceNoiseTest, DetectorSigmaGivesTheConfiguredCarrierToNoiseRatio) {
  for (const double cnr : {50.0, 70.0}) {
    const double sigma = DetectorNoiseSigma(cnr);
    const double one_sided = 2.0 * sigma * sigma / kReadoutRateHz;
    const double carrier =
        0.5 * ReferenceCarrierAmplitude() * ReferenceCarrierAmplitude();
    EXPECT_NEAR(10.0 * std::log10(carrier / (one_sided * kNoiseBandwidthHz)),
                cnr, 1e-9);
  }
}

// Renders noise alone (no pits) at a constant speed.
std::vector<double> RenderNoise(const ReadoutTransferModel& model, double cnr,
                                std::uint64_t seed, std::int64_t samples,
                                std::size_t block_edges,
                                const StandardTiming& timing = NtscTiming(),
                                double speed = kInnerSpeed,
                                unsigned int threads = 1) {
  DiscCutterConfig cutter;
  cutter.start_radius_mm = 55.0;
  cutter.track_pitch_um = 1.6667;
  const CuttingTrajectory cutting(cutter, timing);
  const test::ConstantSpeedTrajectory spot(speed);
  const EdgeResponseTable response = MakeReadoutEdgeResponse(model);
  const EdgeResponseTable kernel = MakeRoughnessKernel(model);
  const double length = static_cast<double>(samples) * speed / kReadoutRateHz;
  MultiTrackRenderer renderer(
      {ReadTrack{.response = &response, .turns = 0, .dc_gain = 1.0}}, &cutting,
      &spot, 0.0, {.sample_count = samples, .end_arc_length_m = length},
      SurfaceNoise{
          .kernel = &kernel,
          .scale = std::sqrt(RoughnessDensity(cnr) * kNoiseGridSpacingM),
          .seed = seed},
      nullptr, threads);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block :
       test::PitTrain(1.0 / 700e3, length, speed, block_edges)) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  // Contrast 0: the pits add nothing, so only the noise remains about 1.
  for (double& level : levels) {
    level -= 1.0;
  }
  return levels;
}

TEST(SurfaceNoiseTest, RenderedNoiseDependsOnlyOnTheSeedAndPosition) {
  const ReadoutTransferModel model = Reference();
  const std::vector<double> a = RenderNoise(model, 60.0, 7, 20000, 13);
  const std::vector<double> b = RenderNoise(model, 60.0, 7, 20000, 400);
  const std::vector<double> c = RenderNoise(model, 60.0, 8, 20000, 13);
  ASSERT_EQ(a.size(), 20000U);
  EXPECT_EQ(a, b);
  EXPECT_NE(a, c);
}

// The rendered noise has the one-sided density 2ρ·R(f/v)/v (S11 note,
// "Disc noise"): averaged over 64 periodograms, within ±0.4 dB (about four
// standard errors of the band average) in each 1 MHz band to 12 MHz.
void ExpectPredictedSpectrum(const StandardTiming& timing, double speed) {
  const ReadoutTransferModel model = Reference();
  constexpr std::size_t kSegment = 4096;
  constexpr std::size_t kSegments = 64;
  const std::vector<double> noise =
      RenderNoise(model, 60.0, 3, kSegment * kSegments, 1000, timing, speed);
  std::vector<double> density(kSegment / 2, 0.0);
  for (std::size_t s = 0; s < kSegments; ++s) {
    std::vector<ComplexValue> spectrum(kSegment);
    for (std::size_t i = 0; i < kSegment; ++i) {
      // Hann window, normalised for density.
      const double w = 0.5 - (0.5 * std::cos(2.0 * std::numbers::pi *
                                             static_cast<double>(i) /
                                             static_cast<double>(kSegment)));
      spectrum[i] = {.re = w * noise[(s * kSegment) + i], .im = 0.0};
    }
    FastFourierTransform(&spectrum, /*inverse=*/false);
    for (std::size_t k = 1; k < kSegment / 2; ++k) {
      const double power =
          (spectrum[k].re * spectrum[k].re) + (spectrum[k].im * spectrum[k].im);
      density[k] += 2.0 * power / (0.375 * kSegment * kReadoutRateHz) /
                    static_cast<double>(kSegments);
    }
  }
  const double rho = RoughnessDensity(60.0);
  const double bin = kReadoutRateHz / kSegment;
  // To 12 MHz, or the optical cutoff fc·v where that is lower (PAL's
  // 8.6394 m/s: 10.9 MHz), beyond which both are zero.
  for (double low = 1e6; low + 1e6 <= std::min(12e6, Cutoff() * speed);
       low += 1e6) {
    double measured = 0.0;
    double predicted = 0.0;
    int count = 0;
    for (std::size_t k = 1; k < kSegment / 2; ++k) {
      const double f = static_cast<double>(k) * bin;
      if (f >= low && f < low + 1e6) {
        measured += density[k];
        predicted += 2.0 * rho * RoughnessSpectrum(model, f / speed) / speed;
        ++count;
      }
    }
    ASSERT_GT(count, 0);
    EXPECT_NEAR(10.0 * std::log10(measured / predicted), 0.0, 0.4) << low;
  }
}

// Shared over the worker threads, the rendered noise is the same bit for
// bit as one thread's (one block, so the workers start).
TEST(SurfaceNoiseTest, RenderedNoiseDoesNotDependOnThreadCount) {
  const ReadoutTransferModel model = Reference();
  constexpr std::int64_t kSamples = 40000;
  constexpr std::size_t kOneBlock = 1000000;
  EXPECT_EQ(RenderNoise(model, 60.0, 7, kSamples, kOneBlock, NtscTiming(),
                        kInnerSpeed, 4),
            RenderNoise(model, 60.0, 7, kSamples, kOneBlock));
}

TEST(SurfaceNoiseTest, RenderedNoiseHasThePredictedSpectrum) {
  ExpectPredictedSpectrum(NtscTiming(), kInnerSpeed);
}

// PAL parity plan Task 3.4: the noise reference is standard-neutral (802
// pits/mm, 10.1 m/s, 30 kHz), so one key is one disc surface on both
// standards. Read at the same speed, a PAL disc's noise is the NTSC disc's,
// sample for sample; read at PAL's own speed (CAV 55 mm, 25 rev/s:
// 8.6394 m/s) it has the same spatial density 2ρ·R(ν), seen through v.
TEST(SurfaceNoiseTest, AKeyGivesTheSameNoiseDensityOnBothStandards) {
  const ReadoutTransferModel model = Reference();
  EXPECT_EQ(RenderNoise(model, 60.0, 9, 20000, 13, PalTiming()),
            RenderNoise(model, 60.0, 9, 20000, 13, NtscTiming()));
  ExpectPredictedSpectrum(PalTiming(), 8.6394);
}

TEST(SurfaceNoiseTest, GaussianSequenceIsTheSplitMix64Stream) {
  // SplitMix64 seeded with 0: its first output (Steele, Lea & Flood 2014,
  // the published reference value).
  EXPECT_EQ(SplitMix64Mix(0x9E3779B97F4A7C15ULL), 0xE220A8397B1DCDAFULL);
  const GaussianSequence sequence(42);
  const GaussianSequence same(42);
  EXPECT_EQ(sequence(-5), same(-5));
  EXPECT_EQ(sequence(123456789), same(123456789));
  EXPECT_NE(sequence(0), GaussianSequence(43)(0));
}

TEST(SurfaceNoiseTest, GaussianSequenceHasUnitVarianceAndNoCorrelation) {
  const GaussianSequence sequence(1);
  constexpr int kCount = 400000;
  double sum = 0.0;
  double squares = 0.0;
  double fourth = 0.0;
  double lag = 0.0;
  double previous = sequence(-1);
  for (int i = 0; i < kCount; ++i) {
    const double value = sequence(i);
    sum += value;
    squares += value * value;
    fourth += value * value * value * value;
    lag += value * previous;
    previous = value;
  }
  // Standard errors: 1/√N for the mean and lag, √(2/N) for the variance,
  // √(96/N) for the fourth moment; bounds at about four of them.
  EXPECT_NEAR(sum / kCount, 0.0, 0.0065);
  EXPECT_NEAR(squares / kCount, 1.0, 0.009);
  EXPECT_NEAR(fourth / kCount, 3.0, 0.065);
  EXPECT_NEAR(lag / kCount, 0.0, 0.0065);
}

}  // namespace
}  // namespace ld_creator
