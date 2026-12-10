/*
 * File:        test_phase_pit_readout.cpp
 * Module:      tests
 * Purpose:     Unit tests for the phase-pit readout model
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
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/phase_pit_renderer.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ntsc_constants.h"
#include "pit_train.h"
#include "sinusoid_fit.h"

namespace ld_creator {
namespace {

constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
constexpr double kPitch = 1.6667e-6;
// CAV at 55 mm.
constexpr double kInnerSpeed = 10.3577;
constexpr double kOptimumPhase = std::numbers::pi;

PitCrossSection Pit(double width_um, double wall_run_um, double phase) {
  return {.width_m = width_um * 1e-6,
          .wall_run_m = wall_run_um * 1e-6,
          .floor_phase_rad = phase};
}

PhasePitOptics Optics(const PitCrossSection& pit,
                      ReadoutAberration aberration = {}) {
  return {.numerical_aperture = kNa,
          .rim_intensity = kRim,
          .pit = pit,
          .aberration = aberration};
}

DiscCutterConfig Cutter(double radius_mm) {
  DiscCutterConfig config;
  config.format = DiscFormat::kCav;
  config.start_radius_mm = radius_mm;
  config.track_pitch_um = kPitch * 1e6;
  return config;
}

// The kernels and renderer of one field, built as PhasePitOpticalReadout
// builds them.
struct Readout {
  PhasePitSpectra spectra;
  std::vector<PhasePitTrackKernels> kernels;
  std::vector<PhasePitTrack> tracks;

  Readout(const PhasePitPupilField& field, const std::vector<int>& turns,
          unsigned int threads = 2)
      : spectra(BuildPhasePitSpectra(field, threads)) {
    kernels.reserve(turns.size());
    for (std::size_t k = 0; k < turns.size(); ++k) {
      kernels.push_back(MakePhasePitTrackKernels(spectra, k));
      tracks.push_back({.bank = &kernels.back().bank,
                        .mode_of = kernels.back().mode_of,
                        .mean = kernels.back().mean,
                        .turns = turns[k]});
    }
  }
};

// Renders `blocks` at constant speed and returns the levels.
std::vector<double> Render(const Readout& readout,
                           const CuttingTrajectory& cutting, double speed,
                           double length, const std::vector<ScanBlock>& blocks,
                           unsigned int threads) {
  const test::ConstantSpeedTrajectory spot(speed);
  const auto samples =
      static_cast<std::int64_t>(std::floor(length / speed * kReadoutRateHz));
  PhasePitRenderer renderer(
      readout.tracks, readout.spectra.modes.size(), readout.spectra.contrast,
      &cutting, &spot, {.sample_count = samples, .end_arc_length_m = length},
      std::nullopt, threads);
  std::vector<double> levels;
  PhotocurrentBlock out;
  for (const ScanBlock& block : blocks) {
    renderer.Process(block, &out);
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  }
  renderer.Finish(&out);
  levels.insert(levels.end(), out.level.begin(), out.level.end());
  return levels;
}

struct Harmonics {
  double mean;
  double first;
  double second;
};

// Fits the mean and the first two harmonics of a rendered pit train,
// away from the record's ends.
Harmonics FitTrain(const std::vector<double>& levels, double speed,
                   double period_m) {
  const double frequency = speed / period_m;
  const double per_period = kReadoutRateHz / frequency;
  const auto skip = static_cast<std::size_t>(40e-6 / speed * kReadoutRateHz);
  const auto count = static_cast<std::size_t>(std::round(
      std::floor(static_cast<double>(levels.size() - (2 * skip)) / per_period) *
      per_period));
  double sum = 0.0;
  for (std::size_t n = skip; n < skip + count; ++n) {
    sum += levels[n];
  }
  const double mean = sum / static_cast<double>(count);
  std::vector<double> values;
  std::vector<double> times;
  for (std::size_t n = skip; n < skip + count; ++n) {
    values.push_back(levels[n] - mean);
    times.push_back(static_cast<double>(n) / kReadoutRateHz);
  }
  return {
      .mean = mean,
      .first = test::FitSinusoid(values, times, frequency).amplitude,
      .second = test::FitSinusoid(values, times, 2.0 * frequency).amplitude};
}

TEST(PhasePitReadoutTest, WallContrastAtTheOptimumDepthHasTheLinearRealPart) {
  const PitCrossSection pit = Pit(0.6, 0.1, kOptimumPhase);
  for (const double f : {0.0, 0.1, 0.37, 0.5, 0.8, 1.0}) {
    const ComplexValue contrast = PhaseWallContrast(pit, f);
    EXPECT_NEAR(contrast.re, WallContrast(pit, f), 1e-15) << f;
    // The imaginary part is the bump −sin(πf)/2 at the optimum depth.
    EXPECT_NEAR(contrast.im, -0.5 * std::sin(std::numbers::pi * f), 1e-15);
  }
  const ComplexValue floor = PitFloorContrast(kOptimumPhase);
  EXPECT_NEAR(floor.re, -2.0, 1e-15);
  EXPECT_NEAR(floor.im, 0.0, 1e-15);
}

TEST(PhasePitReadoutTest, CrossTrackSpectrumReducesToTheLinearOne) {
  // Vertical walls, any depth: the profile is real, 1 on the floor.
  const PitCrossSection vertical = Pit(0.6, 0.0, 2.2);
  // Walls at the optimum depth: the real part is the linear profile.
  const PitCrossSection walls = Pit(0.6, 0.1, kOptimumPhase);
  for (const double nu : {0.0, 2e5, 7e5, 1.3e6, 2.5e6}) {
    const ComplexValue q = PhasePitCrossTrackSpectrum(vertical, nu);
    EXPECT_NEAR(q.re, CrossTrackSpectrum(vertical, nu), 1e-18) << nu;
    EXPECT_EQ(q.im, 0.0);
    EXPECT_NEAR(PhasePitCrossTrackSpectrum(walls, nu).re,
                CrossTrackSpectrum(walls, nu), 1e-18)
        << nu;
    // The slope is the derivative.
    for (const PitCrossSection& pit : {vertical, walls, Pit(0.8, 0.2, 2.5)}) {
      const double h = 10.0;
      const ComplexValue up = PhasePitCrossTrackSpectrum(pit, nu + h);
      const ComplexValue down = PhasePitCrossTrackSpectrum(pit, nu - h);
      const ComplexValue slope = PhasePitCrossTrackSlope(pit, nu);
      EXPECT_NEAR(slope.re, (up.re - down.re) / (2.0 * h), 1e-18) << nu;
      EXPECT_NEAR(slope.im, (up.im - down.im) / (2.0 * h), 1e-18) << nu;
    }
  }
}

TEST(PhasePitReadoutTest, WallTransferAtTheOptimumDepthIsTheLinearOne) {
  const PitCrossSection pit = Pit(0.6, 0.104, kOptimumPhase);
  for (const double nu : {0.0, 3e5, 8e5, 1.2e6, 2.5e6}) {
    const ComplexValue s = PhasePitWallTransfer(pit, nu);
    EXPECT_NEAR(s.re, AlongTrackWallTransfer(pit, nu), 1e-12) << nu;
    EXPECT_NEAR(s.im, 0.0, 1e-15);
  }
  // The imaginary part of the wall's contrast is the same at a pit's
  // start and end, so it never enters the signed part: S stays real.
  for (const double phase : {1.5, 2.0, 2.6}) {
    EXPECT_NEAR(PhasePitWallTransfer(Pit(0.6, 0.2, phase), 1e6).im, 0.0, 1e-15);
  }
  EXPECT_EQ(PhasePitWallTransfer(Pit(0.6, 0.0, 2.0), 1e6).re, 1.0);
}

// The term linear in the pattern is the linear model's transfer: with real
// profiles (vertical walls) the spectra's linear part is the conjugate of
// ReadoutTransferModel, the linear model's edge kernel's transform, for
// any focus, tilt and track offset.
TEST(PhasePitReadoutTest, LinearPartIsTheLinearModelsTransfer) {
  const PitCrossSection pit = Pit(0.6, 0.0, 2.6);
  const ReadoutAberration aberrated{.focus_error_m = 0.8e-6,
                                    .radial_tilt_rad = 4e-3,
                                    .tangential_tilt_rad = 6e-3};
  for (const ReadoutAberration& aberration : {ReadoutAberration{}, aberrated}) {
    const PhasePitPupilField field(Optics(pit, aberration),
                                   {0.0, -kPitch, kPitch + 0.1e-6});
    const PhasePitSpectra spectra = BuildPhasePitSpectra(field, 4);
    const std::vector<double> offsets = {0.0, -kPitch, kPitch + 0.1e-6};
    double worst = 0.0;
    for (std::size_t k = 0; k < offsets.size(); ++k) {
      const ReadoutTransferModel model(kNa, kRim, pit, aberration, offsets[k]);
      for (std::size_t m = 0; m < spectra.linear[k].size(); m += 5) {
        const std::size_t centre = (spectra.linear[k].size() - 1) / 2;
        const double nu =
            (static_cast<double>(m) - static_cast<double>(centre)) *
            spectra.spacing_per_m;
        const ComplexValue expected = Conjugate(model(nu));
        const ComplexValue got = spectra.linear[k][m];
        worst = std::max(
            worst, std::hypot(got.re - expected.re, got.im - expected.im));
      }
    }
    std::printf("linear part against ReadoutTransferModel: %.2e\n", worst);
    EXPECT_LT(worst, 1e-6);
  }
}

TEST(PhasePitReadoutTest, ModesAreFewAndDecreasing) {
  const PhasePitPupilField field(Optics(Pit(0.6, 0.104, kOptimumPhase)), {0.0});
  const PhasePitSpectra spectra = BuildPhasePitSpectra(field, 4);
  std::printf("modes kept: %zu, λ₁ = %.4g\n", spectra.modes.size(),
              spectra.eigenvalues.front());
  EXPECT_GE(spectra.modes.size(), 8U);
  EXPECT_LE(spectra.modes.size(), 24U);
  for (std::size_t j = 1; j < spectra.eigenvalues.size(); ++j) {
    EXPECT_LE(spectra.eigenvalues[j], spectra.eigenvalues[j - 1] * (1 + 1e-12));
  }
  EXPECT_GE(spectra.eigenvalues.back(),
            kPhasePitModeFloor * spectra.eigenvalues.front());
}

// The bank's edge responses are the windowed kernels of the spectra: the
// derivative of E_q is ℓ(u)·w(u) with ℓ(u) = Δf·Σ_m L_m·e^{2πi f_m u},
// evaluated here directly (FFT placement, window, Boole's rule and the
// Hermite interpolation together), and E_q(W) is the bank's mass.
TEST(PhasePitReadoutTest, BankEdgeResponsesIntegrateTheWindowedKernels) {
  const PhasePitPupilField field(Optics(Pit(0.6, 0.104, 2.9)), {0.0, kPitch});
  const PhasePitSpectra spectra = BuildPhasePitSpectra(field, 4);
  const PhasePitTrackKernels kernels = MakePhasePitTrackKernels(spectra, 1);
  const ComplexEdgeResponseBank& bank = kernels.bank;
  const double spacing =
      bank.HalfWidth() / static_cast<double>(kPhasePitWindowCoreIntervals +
                                             kPhasePitWindowTaperIntervals);
  const double core =
      spacing * static_cast<double>(kPhasePitWindowCoreIntervals);
  const double taper =
      spacing * static_cast<double>(kPhasePitWindowTaperIntervals);
  const auto direct = [&](std::size_t q, double u) {
    const std::vector<ComplexValue>& transform =
        q == 0 ? spectra.linear[1] : spectra.modes[kernels.mode_of[q]][1];
    const double centre = static_cast<double>(transform.size() - 1) / 2.0;
    ComplexValue sum;
    for (std::size_t m = 0; m < transform.size(); ++m) {
      const double f =
          (static_cast<double>(m) - centre) * spectra.spacing_per_m;
      const double turns = f * u;
      sum =
          sum + (transform[m] *
                 ComplexValue{.re = std::cos(2.0 * std::numbers::pi * turns),
                              .im = std::sin(2.0 * std::numbers::pi * turns)});
    }
    const double magnitude = std::abs(u);
    double window = 1.0;
    if (magnitude > core) {
      window =
          0.5 * (1.0 + std::cos(std::numbers::pi * (magnitude - core) / taper));
    }
    return (window * spectra.spacing_per_m) * sum;
  };
  double peak = 0.0;
  for (std::size_t q = 0; q < bank.KernelCount(); ++q) {
    peak = std::max(peak, Magnitude(direct(q, 0.0)));
  }
  double worst = 0.0;
  const double h = 0.05e-9;
  for (std::size_t q = 0; q < bank.KernelCount(); ++q) {
    for (const double u : {-6.3e-6, -1.1e-6, 0.0, 0.31e-6, 2.7e-6, 7.9e-6}) {
      const ComplexValue up = bank.Response(q, u + h);
      const ComplexValue down = bank.Response(q, u - h);
      const ComplexValue slope{.re = (up.re - down.re) / (2.0 * h),
                               .im = (up.im - down.im) / (2.0 * h)};
      const ComplexValue expected = direct(q, u);
      worst = std::max(
          worst, std::hypot(slope.re - expected.re, slope.im - expected.im));
    }
    const ComplexValue end = bank.Response(q, bank.HalfWidth());
    EXPECT_EQ(end.re, bank.Mass(q).re);
    EXPECT_EQ(end.im, bank.Mass(q).im);
    const ComplexValue start = bank.Response(q, -bank.HalfWidth());
    EXPECT_EQ(start.re, 0.0);
    EXPECT_EQ(start.im, 0.0);
  }
  std::printf("bank slope against the direct kernel: %.2e of the peak\n",
              worst / peak);
  EXPECT_LT(worst / peak, 1e-6);
}

// The rendered photocurrent of a pit train against the train's response by
// direct pupil quadrature: the kernels, the modes kept and the window
// together stay within 1e-4 of land in the first two harmonics. The modes
// left out bias the slowly varying level, here the mean, by up to 2e-4.
TEST(PhasePitReadoutTest, RenderedPitTrainMatchesThePeriodicResponse) {
  const CuttingTrajectory cutting(Cutter(55.0), NtscTiming());
  constexpr double kLength = 300e-6;
  for (const PhasePitOptics& optics :
       {Optics(Pit(0.6, 0.0, kOptimumPhase)),
        Optics(Pit(0.6, 0.104, kOptimumPhase)),
        Optics(Pit(0.45, 0.08, 0.85 * kOptimumPhase)),
        Optics(Pit(1.0, 0.1, kOptimumPhase), {.focus_error_m = 1.0e-6,
                                              .radial_tilt_rad = 0.0,
                                              .tangential_tilt_rad = 7e-3})}) {
    const PhasePitPupilField field(optics, {0.0});
    const Readout readout(field, {0});
    for (const double pits_per_mm : {350.0, 600.0, 802.0}) {
      const double period = 1e-3 / pits_per_mm;
      const std::vector<double> levels =
          Render(readout, cutting, kInnerSpeed, kLength,
                 test::PitTrain(period, kLength, kInnerSpeed, 50), 3);
      const Harmonics fit = FitTrain(levels, kInnerSpeed, period);
      const PhasePitTrainResponse response =
          PhasePitPeriodicResponse(field, 1.0 / period);
      const double second = response.harmonics.size() > 2
                                ? 2.0 * Magnitude(response.harmonics[2])
                                : 0.0;
      std::printf(
          "w %.2f µm, %4.0f pits/mm: mean %.6f/%.6f first %.6f/%.6f second "
          "%.6f/%.6f\n",
          optics.pit.width_m * 1e6, pits_per_mm, fit.mean, response.mean,
          fit.first, response.Fundamental(), fit.second, second);
      EXPECT_NEAR(fit.first, response.Fundamental(), 1e-4);
      EXPECT_NEAR(fit.second, second, 1e-4);
      EXPECT_NEAR(fit.mean, response.mean, 2e-4);
    }
  }
}

// Plan Task 10.1 acceptance: the two models agree in the small-signal
// limit. For pits much narrower than the spot the bilinear term vanishes
// against the linear one, and the phase-pit fundamental tends to the
// linear model's with the first-order contrast 2(1 − cos φ) = 4m.
TEST(PhasePitReadoutTest,
     NarrowPitsReadAsTheLinearModelWithFourTimesTheContrast) {
  const double frequency = 700e3;
  double previous = 1.0;
  for (const double width_um : {0.2, 0.1, 0.05, 0.025}) {
    const PitCrossSection pit = Pit(width_um, 0.0, kOptimumPhase);
    const PhasePitPupilField field(Optics(pit), {0.0});
    const double phase_pit =
        PhasePitPeriodicResponse(field, frequency).Fundamental();
    const ReadoutTransferModel linear(kNa, kRim, pit, ReadoutAberration{});
    const double first_order = 4.0 * PitDepthContrast(pit.floor_phase_rad) *
                               2.0 / std::numbers::pi *
                               Magnitude(linear(frequency));
    const double departure = std::abs(phase_pit / first_order - 1.0);
    std::printf("w %.3f µm: phase-pit / first order − 1 = %.3e\n", width_um,
                departure);
    // The departure is the bilinear term, of order w against the linear
    // term's order 1: it halves as the width halves.
    EXPECT_LT(departure, 0.6 * previous);
    previous = departure;
  }
  EXPECT_LT(previous, 0.05);
}

TEST(PhasePitReadoutTest, PredictedHfmiIsInsideFigure18ForProductionWidths) {
  // IEC 60857 Figure 18 at 1.6667 µm: 0.169–0.409.
  for (const double width_um : {0.4, 0.5, 0.6, 0.8}) {
    for (const double wall_run_um : {0.0, 0.104}) {
      const double hfmi = PredictedPhasePitHfmi(
          kNa, kRim, Pit(width_um, wall_run_um, kOptimumPhase));
      std::printf("w %.1f µm, run %.3f µm: HFMI %.4f\n", width_um, wall_run_um,
                  hfmi);
      EXPECT_GT(hfmi, 0.169);
      EXPECT_LT(hfmi, 0.409);
    }
  }
}

TEST(PhasePitReadoutTest, OutputDoesNotDependOnBlockSizeOrThreads) {
  const CuttingTrajectory cutting(Cutter(55.0), NtscTiming());
  constexpr double kLength = 120e-6;
  const double period = 1e-3 / 640.0;
  const PhasePitPupilField field(Optics(Pit(0.6, 0.104, 2.9)), {0.0});
  const Readout one(field, {0}, 1);
  const Readout four(field, {0}, 4);
  const std::vector<double> reference =
      Render(one, cutting, kInnerSpeed, kLength,
             test::PitTrain(period, kLength, kInnerSpeed, 50), 1);
  const std::vector<double> other =
      Render(four, cutting, kInnerSpeed, kLength,
             test::PitTrain(period, kLength, kInnerSpeed, 7), 5);
  ASSERT_EQ(reference.size(), other.size());
  for (std::size_t n = 0; n < reference.size(); ++n) {
    ASSERT_EQ(reference[n], other[n]) << n;
  }
}

// A spiral whose every revolution carries the same pattern at the same
// angle (as test_adjacent_tracks.cpp's), read with and without the
// neighbours: the crosstalk's fundamental and the mean's change follow the
// three-track periodic response. Aligned neighbours make a grating across
// the tracks whose first orders fall inside the pupil, so the change is
// far larger than an unaligned neighbour's leak (S11 note).
TEST(PhasePitReadoutTest, RenderedCrosstalkFollowsTheThreeTrackResponse) {
  constexpr double kRadiusMm = 2.0;
  constexpr int kPeriodsPerTurn = 8796;
  constexpr double kSpeed = 50.0;
  const CuttingTrajectory cutting(Cutter(kRadiusMm), NtscTiming());
  const double turns = 3.0;
  std::vector<ScanBlock> blocks;
  {
    ScanBlock block;
    EdgePolarity polarity = EdgePolarity::kPitEnd;
    for (double k = 0.25; k < turns * kPeriodsPerTurn; k += 0.5) {
      const double t = k / (kPeriodsPerTurn * ntsc::kFrameRateHz);
      block.edges.push_back(PitEdge{.arc_length_m = cutting.ArcLengthAt(t),
                                    .radius_m = cutting.RadiusAt(t),
                                    .polarity = polarity});
      polarity = polarity == EdgePolarity::kPitEnd ? EdgePolarity::kPitStart
                                                   : EdgePolarity::kPitEnd;
      if (block.edges.size() == 97) {
        block.complete_until_s = block.edges.back().arc_length_m / kSpeed;
        block.complete_until_m = block.edges.back().arc_length_m;
        blocks.push_back(block);
        block = ScanBlock{};
      }
    }
    block.complete_until_s =
        cutting.ArcLengthAt(turns / ntsc::kFrameRateHz) / kSpeed;
    block.complete_until_m = cutting.ArcLengthAt(turns / ntsc::kFrameRateHz);
    blocks.push_back(block);
  }
  const double length = cutting.ArcLengthAt(turns / ntsc::kFrameRateHz);
  const PhasePitOptics optics = Optics(Pit(0.6, 0.104, kOptimumPhase));
  const PhasePitPupilField alone_field(optics, {0.0});
  const PhasePitPupilField together_field(optics, {0.0, -kPitch, kPitch});
  const std::vector<double> alone =
      Render(Readout(alone_field, {0}), cutting, kSpeed, length, blocks, 4);
  const std::vector<double> together = Render(
      Readout(together_field, {0, -1, 1}), cutting, kSpeed, length, blocks, 4);
  ASSERT_EQ(alone.size(), together.size());

  const double r = cutting.RadiusAt(1.5 / ntsc::kFrameRateHz);
  const double revolution = 2.0 * std::numbers::pi * r;
  const auto per_turn =
      static_cast<std::size_t>(revolution / kSpeed * kReadoutRateHz);
  std::vector<double> difference;
  std::vector<double> positions;
  for (std::size_t n = per_turn + (per_turn / 10);
       n < (2 * per_turn) - (per_turn / 10); ++n) {
    const double x = static_cast<double>(n) / kReadoutRateHz * kSpeed;
    positions.push_back(cutting.TimeAtArcLength(x) * ntsc::kFrameRateHz);
    difference.push_back(together[n] - alone[n]);
  }
  double mean = 0.0;
  for (const double value : difference) {
    mean += value;
  }
  mean /= static_cast<double>(difference.size());
  for (double& value : difference) {
    value -= mean;
  }
  const test::SinusoidFit crosstalk =
      test::FitSinusoid(difference, positions, kPeriodsPerTurn);

  const double frequency = kPeriodsPerTurn / revolution;
  const PhasePitTrainResponse one =
      PhasePitPeriodicResponse(alone_field, frequency);
  const PhasePitTrainResponse three =
      PhasePitPeriodicResponse(together_field, frequency);
  const double predicted =
      2.0 * Magnitude(three.harmonics[1] - one.harmonics[1]);
  std::printf(
      "crosstalk fundamental %.6g predicted %.6g (%.1f dB); mean "
      "%.6g predicted %.6g\n",
      crosstalk.amplitude, predicted,
      20.0 * std::log10(predicted / one.Fundamental()), mean,
      three.mean - one.mean);
  // The modes left out: 1.4 % of the crosstalk, and 3e-4 in the mean.
  EXPECT_NEAR(crosstalk.amplitude, predicted, 0.02 * predicted);
  EXPECT_NEAR(mean, three.mean - one.mean, 4e-4);
}

}  // namespace
}  // namespace ld_creator
