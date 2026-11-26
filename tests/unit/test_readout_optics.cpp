/*
 * File:        test_readout_optics.cpp
 * Module:      tests
 * Purpose:     Unit tests for focus, tilt and pit geometry in the readout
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
#include <utility>
#include <vector>

#include "ld_creator/dsp/gauss_legendre.h"
#include "ld_creator/optical_readout/optical_readout.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "pit_train.h"
#include "sinusoid_fit.h"

namespace ld_creator {
namespace {

constexpr double kNa = 0.40;
constexpr double kRim = 0.23;
// CAV at 55 mm.
constexpr double kInnerSpeed = 10.3577;

double Cutoff() { return 2.0 * kNa / kReadoutWavelengthM; }

// The generalised-pupil autocorrelation integrated independently of the
// implementation: across the track outer, along it inner, over the exact
// lens for a shift (ν, 0) along the track, with std:: functions and
// 200-point Gauss–Legendre in each direction.
struct Complex {
  double re = 0.0;
  double im = 0.0;
};
Complex DirectTransfer(double along_per_m, const PupilAberration& w,
                       double phase_scale = 1.0) {
  const double nu = along_per_m * kReadoutWavelengthM / kNa;
  const double beta = -std::log(kRim);
  const double k = 2.0 * std::numbers::pi / kReadoutWavelengthM * phase_scale;
  const GaussLegendreRule rule = MakeGaussLegendreRule(200);
  const double y_max = std::sqrt(1.0 - (0.25 * nu * nu));
  Complex sum;
  for (std::size_t i = 0; i < rule.nodes.size(); ++i) {
    const double y = y_max * rule.nodes[i];
    const double half = std::sqrt(1.0 - (y * y));
    const double low = nu - half;
    const double high = half;
    for (std::size_t j = 0; j < rule.nodes.size(); ++j) {
      const double x =
          0.5 * (low + high) + (0.5 * (high - low) * rule.nodes[j]);
      const double amplitude = std::exp(
          -0.5 * beta * ((x * x) + (y * y) + ((x - nu) * (x - nu)) + (y * y)));
      const double phase = k * (w(x, y) - w(x - nu, y));
      const double weight =
          rule.weights[i] * y_max * rule.weights[j] * 0.5 * (high - low);
      sum.re += weight * amplitude * std::cos(phase);
      sum.im += weight * amplitude * std::sin(phase);
    }
  }
  const double power = std::numbers::pi * (1.0 - std::exp(-beta)) / beta;
  return {.re = sum.re / power, .im = sum.im / power};
}

ReadoutAberration Aberration(double focus_um, double radial_mrad,
                             double tangential_mrad) {
  return {.focus_error_m = focus_um * 1e-6,
          .radial_tilt_rad = radial_mrad * 1e-3,
          .tangential_tilt_rad = tangential_mrad * 1e-3};
}

TEST(ReadoutOpticsTest, AberratedTransferWithoutAberrationIsTheReference) {
  const PupilAberration none(kNa, ReadoutAberration{});
  for (const double fraction : {0.05, 0.3, 0.634, 1.0, 1.5, 1.95}) {
    const double nu = fraction * kNa / kReadoutWavelengthM;
    const double h = ReadoutTransfer(nu, kNa, kRim, kReadoutWavelengthM);
    for (const double angle : {0.0, 0.4, 1.3}) {
      const ComplexValue value = AberratedTransfer(
          nu * std::cos(angle), nu * std::sin(angle), kNa, kRim, none);
      EXPECT_NEAR(value.re, h, 1e-12) << fraction << " " << angle;
      EXPECT_NEAR(value.im, 0.0, 1e-12) << fraction << " " << angle;
    }
  }
}

// S11 note, "Aberrations": the implementation's quadrature against the
// direct integration, for focus and both tilts at and beyond their IEC
// limits.
TEST(ReadoutOpticsTest, AberratedTransferMatchesDirectIntegration) {
  for (const ReadoutAberration& aberration :
       {Aberration(1.3, 0.0, 0.0), Aberration(-2.5, 0.0, 0.0),
        Aberration(0.0, 10.0, 0.0), Aberration(0.0, 0.0, 10.0),
        Aberration(1.3, 6.0, -8.0)}) {
    const PupilAberration w(kNa, aberration);
    for (const double fraction : {0.2, 0.634, 1.2, 1.8}) {
      const double nu = fraction * kNa / kReadoutWavelengthM;
      const ComplexValue value = AberratedTransfer(nu, 0.0, kNa, kRim, w);
      const Complex direct = DirectTransfer(nu, w);
      EXPECT_NEAR(value.re, direct.re, 2e-7) << fraction;
      EXPECT_NEAR(value.im, direct.im, 2e-7) << fraction;
    }
  }
}

// S11 note, "Aberrations": the plate's aberration is third-order coma
// W₃₁ = (d/2)·((n² − 1)/n³)·t·NA³ to leading order, and defocus is
// −Δz·NA²ρ²/(2n) near the axis.
TEST(ReadoutOpticsTest, PupilAberrationHasTheLeadingOrderForms) {
  const double tilt = 1e-3;
  const double n = kSubstrateIndex;
  const double coma = 0.5 * kSubstrateThicknessM * ((n * n) - 1.0) /
                      (n * n * n) * tilt * kNa * kNa * kNa;
  const PupilAberration tangential(kNa, Aberration(0.0, 0.0, 1.0));
  const PupilAberration radial(kNa, Aberration(0.0, 1.0, 0.0));
  const double r = 0.05;
  // The part odd along the tilt is −W₃₁·ρ³ at small ρ; the even part is
  // a defocus of order t², far smaller.
  const auto odd = [](const PupilAberration& w, double x, double y) {
    return 0.5 * (w(x, y) - w(-x, -y));
  };
  EXPECT_NEAR(odd(tangential, r, 0.0) / (r * r * r), -coma, 2e-3 * coma);
  EXPECT_NEAR(odd(radial, 0.0, r) / (r * r * r), -coma, 2e-3 * coma);
  EXPECT_LT(std::abs(tangential(r, 0.0) - odd(tangential, r, 0.0)),
            0.1 * std::abs(odd(tangential, r, 0.0)));
  // No coma across the tilt's plane at first order in the tilt.
  EXPECT_NEAR(tangential(0.0, r), 0.0, 1e-6 * coma);

  const double dz = 1e-6;
  const PupilAberration defocus(kNa, Aberration(1.0, 0.0, 0.0));
  EXPECT_NEAR(defocus(r, 0.0) / (r * r), -dz * kNa * kNa / (2.0 * n),
              1e-3 * dz * kNa * kNa / (2.0 * n));
}

// Plan Task 8.4 acceptance: for a small aberration the transfer changes by
// −½⟨Δ²⟩ (Δ the phase difference of the two pupils, averaged with the
// overlap weight; S11 note), so the computed change matches that
// derivation as the aberration shrinks.
TEST(ReadoutOpticsTest, SmallDefocusChangesTheMtfAsTheSecondOrderTerm) {
  for (const double fraction : {0.3, 0.634, 1.2}) {
    const double nu = fraction * kNa / kReadoutWavelengthM;
    const double h = ReadoutTransfer(nu, kNa, kRim, kReadoutWavelengthM);
    const PupilAberration w(kNa, Aberration(0.05, 0.0, 0.0));
    const ComplexValue value = AberratedTransfer(nu, 0.0, kNa, kRim, w);
    // ½⟨Δ²⟩·H: the second derivative of the direct integral in the phase
    // scale, by a central difference of the real part.
    const double e = 1e-2;
    const double second = (DirectTransfer(nu, w, e).re +
                           DirectTransfer(nu, w, -e).re - (2.0 * h)) /
                          (e * e);
    const double predicted = -0.5 * second;
    EXPECT_NEAR(h - value.re, predicted, 2e-3 * predicted) << fraction;
    EXPECT_GT(h - value.re, 0.0);
  }
}

TEST(ReadoutOpticsTest, DefocusReducesTheTransferMoreAtHighFrequencies) {
  const ReadoutTransferModel focused(kNa, kRim, std::nullopt,
                                     ReadoutAberration{});
  const ReadoutTransferModel defocused(kNa, kRim, std::nullopt,
                                       Aberration(1.3, 0.0, 0.0));
  // Defocus lowers the transfer at every frequency, and more in the
  // carrier band than at low frequencies (it need not be monotonic above).
  for (const double fraction : {0.2, 0.5, 0.8, 1.1, 1.4, 1.8}) {
    const double nu = fraction * kNa / kReadoutWavelengthM;
    EXPECT_LT(defocused(nu).re / focused(nu).re, 1.0) << fraction;
  }
  const auto ratio = [&](double fraction) {
    const double nu = fraction * kNa / kReadoutWavelengthM;
    return defocused(nu).re / focused(nu).re;
  };
  EXPECT_LT(ratio(0.634), ratio(0.2));
  EXPECT_EQ(defocused(0.0).re, 1.0);
}

// A pit of width w with vertical walls at the optimum depth: the model's
// transfer is ∫ H(√(ν² + η²))·w·sinc(wη) dη, as integrated independently
// in the S11 note's finite-width test, and the DC gain is the 0.72 the note
// gives for 0.8 µm.
TEST(ReadoutOpticsTest, VerticalWallPitMatchesTheFiniteWidthIntegral) {
  const double width = 0.8e-6;
  const PitCrossSection pit{
      .width_m = width, .wall_run_m = 0.0, .floor_phase_rad = std::numbers::pi};
  const ReadoutTransferModel model(kNa, kRim, pit, ReadoutAberration{});
  const double fc = Cutoff();
  const GaussLegendreRule rule = MakeGaussLegendreRule(64);
  const auto finite = [&](double nu) {
    const double reach = std::sqrt((fc * fc) - (nu * nu));
    double sum = 0.0;
    constexpr int kPanels = 16;
    for (int p = 0; p < kPanels; ++p) {
      for (std::size_t q = 0; q < rule.nodes.size(); ++q) {
        const double eta = -reach + (2.0 * reach / kPanels) *
                                        (p + (0.5 * (rule.nodes[q] + 1.0)));
        const double x = std::numbers::pi * width * eta;
        const double sinc = x == 0.0 ? 1.0 : std::sin(x) / x;
        sum += (reach / kPanels) * rule.weights[q] * width * sinc *
               ReadoutTransfer(std::hypot(nu, eta), kNa, kRim,
                               kReadoutWavelengthM);
      }
    }
    return sum;
  };
  for (double nu = 0.0; nu < fc; nu += 97e3) {
    EXPECT_NEAR(model(nu).re, finite(nu), 2e-6) << nu;
  }
  EXPECT_NEAR(model(0.0).re, 0.72, 0.005);
}

TEST(ReadoutOpticsTest, CrossTrackSpectrumOfTheProfile) {
  const PitCrossSection vertical{.width_m = 0.6e-6,
                                 .wall_run_m = 0.0,
                                 .floor_phase_rad = std::numbers::pi};
  for (const double nu : {0.0, 3e5, 1.1e6}) {
    const double x = std::numbers::pi * 0.6e-6 * nu;
    EXPECT_NEAR(CrossTrackSpectrum(vertical, nu),
                0.6e-6 * (nu == 0.0 ? 1.0 : std::sin(x) / x), 1e-18);
  }
  // At the optimum depth the wall contrast (1 − cos πf)/2 averages ½ over
  // the wall, so ∫q is the half-depth width.
  const PitCrossSection sloped{.width_m = 0.6e-6,
                               .wall_run_m = 0.12e-6,
                               .floor_phase_rad = std::numbers::pi};
  EXPECT_NEAR(CrossTrackSpectrum(sloped, 0.0), 0.6e-6, 1e-18);
  // Sloped walls round the profile and so attenuate high frequencies.
  EXPECT_LT(std::abs(CrossTrackSpectrum(sloped, 1.2e6)),
            std::abs(CrossTrackSpectrum(vertical, 1.2e6)) + 1e-9);
  // Along the track, at the optimum depth the contrast rises across a wall
  // of run s as (1 + sin(πu/s))/2, so r′ = (π/2s)·cos(πu/s) and
  //   S(ν) = (π/2s)·[sin((a − b)s/2)/(a − b) + sin((a + b)s/2)/(a + b)],
  // a = π/s, b = 2πν.
  const double nu = 802e3;
  const double s_run = 0.12e-6;
  const double a = std::numbers::pi / s_run;
  const double b = 2.0 * std::numbers::pi * nu;
  const double expected = std::numbers::pi / (2.0 * s_run) *
                          ((std::sin((a - b) * s_run / 2.0) / (a - b)) +
                           (std::sin((a + b) * s_run / 2.0) / (a + b)));
  EXPECT_NEAR(AlongTrackWallTransfer(sloped, nu), expected, 1e-12);
  EXPECT_EQ(AlongTrackWallTransfer(vertical, nu), 1.0);
}

TEST(ReadoutOpticsTest, DepthContrastIsOneAtTheOptimumDepth) {
  const double phase = 4.0 * std::numbers::pi * kSubstrateIndex *
                       OptimumPitDepthM() / kReadoutWavelengthM;
  EXPECT_NEAR(phase, std::numbers::pi, 1e-15);
  EXPECT_NEAR(PitDepthContrast(phase), 1.0, 1e-15);
  // PTR 33 p. 189: the residual signal falls with the square of the depth
  // error; (1 + cos δ)/2 ≈ 1 − δ²/4.
  const double delta = 0.1;
  EXPECT_NEAR(PitDepthContrast(std::numbers::pi + delta),
              1.0 - (delta * delta / 4.0), 1e-5);
  EXPECT_NEAR(OptimumPitDepthM(), 103.74e-9, 0.01e-9);
}

TEST(ReadoutOpticsTest, ConfigWithoutWidthHasNoGeometry) {
  EXPECT_FALSE(PitCrossSectionFromConfig(DiscReplicatorConfig{}).has_value());
  DiscReplicatorConfig config;
  config.pit_width_um = 0.6;
  config.wall_angle_deg = 45.0;
  config.depth_transfer = 0.9;
  ASSERT_TRUE(PitCrossSectionFromConfig(config).has_value());
  const PitCrossSection pit =
      PitCrossSectionFromConfig(config).value_or(PitCrossSection{});
  const double depth = MasterPitDepthNm(config) * 1e-9 * 0.9;
  EXPECT_NEAR(pit.wall_run_m, depth, 1e-20);
  EXPECT_NEAR(pit.floor_phase_rad, 0.9 * std::numbers::pi, 1e-14);
}

// S9 note, "Pit geometry": in the linear model the HFMI grows with the pit
// width and stays below the stripe limit; 0.4, 0.6 and 0.8 µm give the
// values recorded in the note.
TEST(ReadoutOpticsTest, PredictedHfmiOfANarrowPitIsBelowTheStripeLimit) {
  double previous = 0.0;
  for (const double width : {0.4, 0.5, 0.6, 0.7, 0.8, 1.0, 1.2}) {
    const PitCrossSection pit{.width_m = width * 1e-6,
                              .wall_run_m = 0.0,
                              .floor_phase_rad = std::numbers::pi};
    const double hfmi = PredictedHfmi(kNa, kRim, pit);
    if (width == 0.4) {
      EXPECT_NEAR(hfmi, 0.10490, 1e-5);
    } else if (width == 0.6) {
      EXPECT_NEAR(hfmi, 0.15083, 1e-5);
    } else if (width == 0.8) {
      EXPECT_NEAR(hfmi, 0.18981, 1e-5);
    }
    EXPECT_LT(hfmi, MaximumHfmi(kNa, kRim));
    EXPECT_GT(hfmi, previous);
    previous = hfmi;
  }
}

// The kernel of an asymmetric (tangentially tilted) spot: its Fourier
// transform is H(−ν) = H(ν)*, since the edge kernel is the mirrored line
// spread (readout_kernel.h).
TEST(ReadoutOpticsTest, TiltedKernelTransformIsTheConjugateTransfer) {
  const ReadoutTransferModel model(kNa, kRim, std::nullopt,
                                   Aberration(0.0, 0.0, 10.0));
  ASSERT_FALSE(model.IsEven());
  const EdgeResponseTable table = MakeReadoutEdgeResponse(model);
  double largest_imaginary = 0.0;
  for (double nu = 110e3; nu < Cutoff(); nu += 53e3) {
    const ComplexValue h = model(nu);
    largest_imaginary = std::max(largest_imaginary, std::abs(h.im));
    // ∫ k e^{−2πiνu} = Transfer − i·SineTransfer = H*.
    EXPECT_NEAR(table.Transfer(nu), h.re, 1.1e-4) << nu;
    EXPECT_NEAR(table.SineTransfer(nu), h.im, 1.1e-4) << nu;
  }
  // Tangential coma at the IEC limit does make the spot asymmetric.
  EXPECT_GT(largest_imaginary, 0.01);
  EXPECT_NEAR(table.Mass(), 0.99695, 1e-3);
}

// Renders a 50 % pit train of `period_m` through `model` at the inner CAV
// speed and returns the fitted fundamental amplitude and the mean.
struct Fit {
  double amplitude;
  double mean;
};
Fit RenderAndFit(const ReadoutTransferModel& model, double contrast,
                 double period_m) {
  constexpr double kLength = 600e-6;
  const test::ConstantSpeedTrajectory spot(kInnerSpeed);
  const auto samples = static_cast<std::int64_t>(
      std::floor(kLength / kInnerSpeed * kReadoutRateHz));
  LinearOpticalReadout readout(
      model, contrast, &spot,
      {.sample_count = samples, .end_arc_length_m = kLength});
  std::vector<double> levels;
  ReadoutBlock out;
  for (const ScanBlock& block :
       test::PitTrain(period_m, kLength, kInnerSpeed, 50)) {
    readout.Process(block, &out);
    levels.insert(levels.end(), out.photocurrent.level.begin(),
                  out.photocurrent.level.end());
  }
  readout.Finish(&out);
  levels.insert(levels.end(), out.photocurrent.level.begin(),
                out.photocurrent.level.end());
  const double frequency = kInnerSpeed / period_m;
  const double per_period = kReadoutRateHz / frequency;
  const auto skip =
      static_cast<std::size_t>(100e-6 / kInnerSpeed * kReadoutRateHz);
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
  return {.amplitude = test::FitSinusoid(values, times, frequency).amplitude,
          .mean = mean};
}

// Plan Task 8.4 acceptance, end to end: a pit train read with focus error
// and tilt gives the fundamental (2/π)·m·|H(V)| of the aberrated transfer.
// With pit geometry the mean level is 1 − m·G₀/2.
TEST(ReadoutOpticsTest, RenderedFundamentalFollowsTheModel) {
  const double period = 1.0 / 700e3;
  const std::optional<PitCrossSection> pit =
      PitCrossSection{.width_m = 0.6e-6,
                      .wall_run_m = 0.1e-6,
                      .floor_phase_rad = 0.9 * 3.14159};
  for (const auto& [section, aberration] :
       {std::pair{std::optional<PitCrossSection>{}, Aberration(1.3, 0.0, 0.0)},
        std::pair{std::optional<PitCrossSection>{}, Aberration(0.0, 0.0, 10.0)},
        std::pair{pit, ReadoutAberration{}},
        std::pair{pit, Aberration(-1.0, 5.0, 0.0)}}) {
    const ReadoutTransferModel model(kNa, kRim, section, aberration);
    const double m = section ? PitDepthContrast(section->floor_phase_rad) : 1.0;
    const Fit fit = RenderAndFit(model, m, period);
    EXPECT_NEAR(fit.amplitude,
                2.0 / std::numbers::pi * m * Magnitude(model(1.0 / period)),
                1.1e-4);
    // The fit window is not a whole number of samples per period, which
    // leaves up to 3e-5 in the mean.
    EXPECT_NEAR(fit.mean, 1.0 - (0.5 * m * model(0.0).re), 1e-4);
  }
}

}  // namespace
}  // namespace ld_creator
