/*
 * File:        test_carrier_bessel_null.cpp
 * Module:      tests
 * Purpose:     Bessel-null deviation check of S5 and S7 with a single tone
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "ld_creator/fm_phase_modulator/fm_phase_modulator.h"
#include "ld_creator/optical_readout/optical_readout.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ld_creator/recording_limiter/recording_limiter.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"
#include "pit_train.h"

namespace ld_creator {
namespace {

// The classic FM deviation check (validation plan Task 2.1): a tone of
// frequency f_m and deviation Δf has the spectrum Σ J_n(β)·e^{i·n·ω_m·t}
// about the carrier, β = Δf/f_m, and the carrier vanishes at the first zero
// of J_0. Fm = 945/11 MHz and f_b = 8.1 MHz = 33·Fm/350, so a tone of
// f_m = Fm/350 (245.45 kHz) makes both S5's phase and S7's limited carrier
// periodic in one tone period: their Fourier coefficients are then exact
// sums, with no leakage.
constexpr std::size_t kSamplesPerTone = 350;
constexpr double kBlankingHz = 8.1e6;
// IEC 60857-1986 9.2.1–9.2.3: 1.7 MHz from sync tip (−40 IRE) to white
// (+100 IRE).
constexpr double kHzPerIre = 1.7e6 / kDeviationSpanIre;
// The first zero of J_0.
constexpr double kBesselNull = 2.404825557695773;
// Tone periods run, and the one analysed (away from the run's start).
constexpr std::size_t kTonePeriods = 4;
constexpr std::size_t kAnalysedPeriod = 2;

// The Bessel function of the first kind J_n(x), by its power series
// sum_k (-1)^k (x/2)^(2k+n) / (k! (k+n)!). libc++ has no
// std::cyl_bessel_j; at x <= 6 and n <= 4, 40 terms reach double precision.
double BesselJ(int n, double x) {
  const double half = x / 2.0;
  double term = 1.0;
  for (int i = 1; i <= n; ++i) {
    term *= half / i;
  }
  double sum = term;
  for (int k = 1; k < 40; ++k) {
    term *= -(half * half) / (static_cast<double>(k) * (k + n));
    sum += term;
  }
  return sum;
}

// A standard's tone set-up: the carrier at blanking and the tone are both
// whole numbers of cycles in `samples_per_tone` Fm samples.
struct ToneSetup {
  const StandardTiming* timing;
  FmPhaseModulatorConfig config;
  std::size_t samples_per_tone;
  // Carrier per unit of level (Hz/IRE or Hz/mV).
  double hz_per_level;

  [[nodiscard]] double Rate() const { return timing->modelling_rate_hz_value; }
  [[nodiscard]] double ToneHz() const {
    return Rate() / static_cast<double>(samples_per_tone);
  }
  [[nodiscard]] double BlankingHz() const { return config.blanking_hz; }
};

const ToneSetup& NtscSetup() {
  static const ToneSetup setup{.timing = &NtscTiming(),
                               .config = FmPhaseModulatorConfig{},
                               .samples_per_tone = kSamplesPerTone,
                               .hz_per_level = kHzPerIre};
  return setup;
}

double ToneHz() { return NtscSetup().ToneHz(); }

CarrierPhaseBlock Modulate(double amplitude_ire,
                           std::size_t periods = kTonePeriods,
                           const ToneSetup& setup = NtscSetup()) {
  FmPhaseModulator stage(setup.config, *setup.timing);
  IreSampleBlock in;
  in.first_sample = 0;
  in.ire.resize(setup.samples_per_tone * periods);
  for (std::size_t m = 0; m < in.ire.size(); ++m) {
    in.ire[m] = amplitude_ire *
                std::sin(2.0 * std::numbers::pi * static_cast<double>(m) /
                         static_cast<double>(setup.samples_per_tone));
  }
  CarrierPhaseBlock all;
  CarrierPhaseBlock out;
  stage.Process(in, &out);
  all = out;
  stage.Finish(&out);
  for (std::size_t i = 0; i < out.phase_rad.size(); ++i) {
    all.phase_rad.push_back(out.phase_rad[i]);
    all.frequency_hz.push_back(out.frequency_hz[i]);
    all.slice_level.push_back(out.slice_level[i]);
    all.slice_slope_per_s.push_back(out.slice_slope_per_s[i]);
  }
  return all;
}

// |c_n| of z = e^{i(φ − 2π·f_b·t)} over the analysed tone period of S5's
// output: |J_n(β)| for an exact modulator.
std::vector<double> ModulatorLines(const CarrierPhaseBlock& phase, int top,
                                   const ToneSetup& setup = NtscSetup()) {
  std::vector<double> lines;
  const std::size_t samples = setup.samples_per_tone;
  const std::size_t first = kAnalysedPeriod * samples;
  for (int n = 0; n <= top; ++n) {
    std::complex<double> sum = 0.0;
    for (std::size_t j = 0; j < samples; ++j) {
      const std::size_t m = first + j;
      const double t = static_cast<double>(m) / setup.Rate();
      const double carrier = 2.0 * std::numbers::pi * setup.BlankingHz() * t;
      const double tone = 2.0 * std::numbers::pi * n * static_cast<double>(j) /
                          static_cast<double>(samples);
      sum += std::polar(1.0, phase.phase_rad[m] - carrier - tone);
    }
    lines.push_back(std::abs(sum) / static_cast<double>(samples));
  }
  return lines;
}

// The limited carrier, +1 in a pit and −1 on land, from S7's edges: its
// coefficient at f_b + n·f_m over the analysed period, divided by 2/π (the
// square wave's fundamental zone is (4/π)·cos φ), so an exact limiter gives
// |J_n(β)| again. Each segment's integral of e^{−iωt} is exact.
RecordedEdgeBlock Limit(const CarrierPhaseBlock& phase,
                        const StandardTiming& timing = NtscTiming()) {
  RecordingLimiter limiter(timing);
  RecordedEdgeBlock edges;
  RecordedEdgeBlock out;
  limiter.Process(phase, &out);
  edges = out;
  limiter.Finish(&out);
  edges.edges.insert(edges.edges.end(), out.edges.begin(), out.edges.end());
  return edges;
}

std::vector<double> LimiterLines(const CarrierPhaseBlock& phase, int top,
                                 const ToneSetup& setup = NtscSetup()) {
  const RecordedEdgeBlock edges = Limit(phase, *setup.timing);

  const double period = 1.0 / setup.ToneHz();
  const double start = static_cast<double>(kAnalysedPeriod) * period;
  const double end = start + period;
  std::vector<double> lines;
  for (int n = 0; n <= top; ++n) {
    const double omega =
        2.0 * std::numbers::pi * (setup.BlankingHz() + (n * setup.ToneHz()));
    const auto integral = [omega](double a, double b) {
      // ∫_a^b e^{−iωt} dt.
      return (std::polar(1.0, -omega * b) - std::polar(1.0, -omega * a)) /
             std::complex<double>(0.0, -omega);
    };
    std::complex<double> sum = 0.0;
    double from = start;
    // The level before the first edge in the period: the polarity of the
    // last edge before it.
    double level = 0.0;
    for (const RecordedEdge& edge : edges.edges) {
      const double value =
          edge.polarity == EdgePolarity::kPitStart ? 1.0 : -1.0;
      if (edge.time_s <= start) {
        level = value;
        continue;
      }
      if (edge.time_s >= end) {
        break;
      }
      sum += level * integral(from, edge.time_s);
      from = edge.time_s;
      level = value;
    }
    sum += level * integral(from, end);
    lines.push_back(std::abs(sum) / period / (2.0 / std::numbers::pi));
  }
  return lines;
}

double Db(double ratio) { return 20.0 * std::log10(ratio); }

// The ideal disc: S7's edges at constant speed `speed`, read by the linear
// readout at the IEC §11 optics. 27 tone periods are 8800 samples at
// Fr = 80 MHz exactly (27·350·80/(945/11) = 8800), so |I_n|, the
// photocurrent's line at f_b + n·f_m, is an exact DFT bin over the 27
// periods after the first 27.
constexpr std::size_t kReadoutPeriods = 27;
constexpr std::size_t kReadoutWindow = 8800;
constexpr double kNa = 0.40;
constexpr double kRim = 0.23;

std::vector<double> DiscLines(double amplitude_ire, double speed, int top) {
  const RecordedEdgeBlock recorded =
      Limit(Modulate(amplitude_ire, (2 * kReadoutPeriods) + 2));
  ScanBlock scan;
  for (const RecordedEdge& edge : recorded.edges) {
    scan.edges.push_back({.arc_length_m = speed * edge.time_s,
                          .radius_m = 0.0,
                          .polarity = edge.polarity});
  }
  const double end_s =
      static_cast<double>((2 * kReadoutPeriods) + 2) / ToneHz();
  scan.complete_until_s = end_s;
  scan.complete_until_m = speed * end_s;
  const test::ConstantSpeedTrajectory spot(speed);
  LinearOpticalReadout readout(
      {.numerical_aperture = kNa,
       .rim_intensity = kRim,
       .hfmi = MaximumHfmi(kNa, kRim)},
      &spot,
      {.sample_count = static_cast<std::int64_t>(2 * kReadoutWindow) + 100,
       .end_arc_length_m = speed * end_s});
  std::vector<double> level;
  ReadoutBlock out;
  readout.Process(scan, &out);
  level = out.photocurrent.level;
  readout.Finish(&out);
  level.insert(level.end(), out.photocurrent.level.begin(),
               out.photocurrent.level.end());
  std::vector<double> lines;
  for (int n = 0; n <= top; ++n) {
    // Bin of f_b + n·f_m over the window: 27·(33 + n).
    const double bin = static_cast<double>(kReadoutPeriods) * (33.0 + n);
    std::complex<double> sum = 0.0;
    for (std::size_t j = 0; j < kReadoutWindow; ++j) {
      sum += level[kReadoutWindow + j] *
             std::polar(1.0, -2.0 * std::numbers::pi * bin *
                                 static_cast<double>(j) /
                                 static_cast<double>(kReadoutWindow));
    }
    lines.push_back(std::abs(sum) / static_cast<double>(kReadoutWindow));
  }
  return lines;
}

// The tone amplitude at the carrier's first null, by golden-section search
// on |c_0| over the bracket [lower, upper] in IRE.
double NullAmplitude(double lower, double upper,
                     const ToneSetup& setup = NtscSetup()) {
  const double ratio = (std::sqrt(5.0) - 1.0) / 2.0;
  const auto carrier = [&setup](double amplitude) {
    return ModulatorLines(Modulate(amplitude, kTonePeriods, setup), 0,
                          setup)[0];
  };
  double a = lower;
  double b = upper;
  for (int iteration = 0; iteration < 60 && b - a > 1e-9; ++iteration) {
    const double c = b - (ratio * (b - a));
    const double d = a + (ratio * (b - a));
    if (carrier(c) < carrier(d)) {
      b = d;
    } else {
      a = c;
    }
  }
  return 0.5 * (a + b);
}

TEST(CarrierBesselNullTest, ToneAndCarrierArePeriodicInOneTonePeriod) {
  // f_b·T = 33 cycles exactly.
  EXPECT_NEAR(kBlankingHz / ToneHz(), 33.0, 1e-9);
}

TEST(CarrierBesselNullTest, ModulatorPutsTheFirstNullAtTheIecDeviation) {
  const double nominal = kBesselNull * ToneHz() / kHzPerIre;
  const double found = NullAmplitude(0.95 * nominal, 1.05 * nominal);
  // Plan Task 2.1: the null within 0.1 % of the deviation §9.2 implies.
  EXPECT_NEAR(found / nominal, 1.0, 1e-3);
  const std::vector<double> lines = ModulatorLines(Modulate(found), 4);
  // The carrier at the null below −60 dBc.
  EXPECT_LT(Db(lines[0]), -60.0);
  // J_1 … J_4 within 0.05 dB.
  for (int n = 1; n <= 4; ++n) {
    EXPECT_NEAR(Db(lines[static_cast<std::size_t>(n)]),
                Db(std::abs(BesselJ(n, kBesselNull))), 0.05)
        << n;
  }
}

TEST(CarrierBesselNullTest, ModulatorSidebandsFollowTheBesselFunctions) {
  for (const double beta : {0.5, 1.5, 3.0, 5.0}) {
    const std::vector<double> lines =
        ModulatorLines(Modulate(beta * ToneHz() / kHzPerIre), 4);
    for (int n = 0; n <= 4; ++n) {
      const double expected = std::abs(BesselJ(n, beta));
      EXPECT_NEAR(Db(lines[static_cast<std::size_t>(n)]), Db(expected), 0.05)
          << beta << " " << n;
    }
  }
}

TEST(CarrierBesselNullTest, LimiterKeepsTheNullAndTheSidebands) {
  // S7 cuts the carrier at cos φ = 0, so the limited carrier's fundamental
  // zone is (4/π)·cos φ: the null and J_n carry over unchanged, to the
  // edge-time error (4 ps in 4.07 µs).
  const double amplitude = kBesselNull * ToneHz() / kHzPerIre;
  const std::vector<double> lines = LimiterLines(Modulate(amplitude), 4);
  EXPECT_LT(Db(lines[0]), -60.0);
  for (int n = 1; n <= 4; ++n) {
    EXPECT_NEAR(Db(lines[static_cast<std::size_t>(n)]),
                Db(std::abs(BesselJ(n, kBesselNull))), 0.05)
        << n;
  }
  for (const double beta : {1.5, 5.0}) {
    const std::vector<double> other =
        LimiterLines(Modulate(beta * ToneHz() / kHzPerIre), 4);
    for (int n = 0; n <= 4; ++n) {
      EXPECT_NEAR(Db(other[static_cast<std::size_t>(n)]),
                  Db(std::abs(BesselJ(n, beta))), 0.05)
          << beta << " " << n;
    }
  }
}

TEST(CarrierBesselNullTest, DiscWeightsEachSidebandByTheTransfer) {
  // The linear readout multiplies the line at f_b + n·f_m by
  // H((f_b + n·f_m)/v) (S11 note): the null stays a null, and each
  // sideband moves by H's tilt across the band.
  const double amplitude = kBesselNull * ToneHz() / kHzPerIre;
  for (const double speed : {10.3577, 27.305}) {
    const std::vector<double> lines = DiscLines(amplitude, speed, 4);
    const auto transfer = [speed](int n) {
      return ReadoutTransfer((kBlankingHz + (n * ToneHz())) / speed, kNa, kRim,
                             kReadoutWavelengthM);
    };
    // The line an unmodulated carrier would give, from J_1.
    const double unmodulated =
        lines[1] / (std::abs(BesselJ(1, kBesselNull)) * transfer(1));
    EXPECT_LT(Db(lines[0] / (unmodulated * transfer(0))), -60.0) << speed;
    for (int n = 2; n <= 4; ++n) {
      const double expected = std::abs(BesselJ(n, kBesselNull)) * transfer(n);
      EXPECT_NEAR(Db(lines[static_cast<std::size_t>(n)] / unmodulated),
                  Db(expected), 0.05)
          << speed << " " << n;
    }
  }
}

// PAL parity plan Task 3.2 (S5 note, PAL, "Bessel null"): at PAL Fm the
// nominal 7.1 MHz carrier repeats only every 2 128 137 samples, so the test
// sets blanking_hz to Fm/15 = 7 093 790 Hz, inside IEC 60856 §9.2.2's
// ±50 kHz, and the tone to Fm/435: 29 carrier cycles per tone period. The
// deviation is 8/7 kHz per mV.
const ToneSetup& PalSetup() {
  static const ToneSetup setup = [] {
    const StandardTiming& timing = TimingFor(VideoStandard::kPal);
    FmPhaseModulatorConfig config;
    config.blanking_hz = timing.modelling_rate_hz_value / 15.0;
    config.deviation_hz = 0.8e6;
    return ToneSetup{.timing = &timing,
                     .config = config,
                     .samples_per_tone = 435,
                     .hz_per_level = 0.8e6 / 700.0};
  }();
  return setup;
}

TEST(CarrierBesselNullTest, PalToneAndCarrierArePeriodicInOneTonePeriod) {
  EXPECT_NEAR(PalSetup().BlankingHz() / PalSetup().ToneHz(), 29.0, 1e-9);
  EXPECT_NEAR(PalSetup().BlankingHz(), 7'093'790.0, 1e-6);
  EXPECT_NEAR(PalSetup().ToneHz(), 244'613.448, 1e-3);
}

TEST(CarrierBesselNullTest, PalModulatorPutsTheFirstNullAtTheIecDeviation) {
  const ToneSetup& setup = PalSetup();
  const double nominal = kBesselNull * setup.ToneHz() / setup.hz_per_level;
  // 2.4048·f_m/k = 514.72 mV.
  EXPECT_NEAR(nominal, 514.72, 0.01);
  const double found = NullAmplitude(0.95 * nominal, 1.05 * nominal, setup);
  EXPECT_NEAR(found / nominal, 1.0, 1e-3);
  const std::vector<double> lines =
      ModulatorLines(Modulate(found, kTonePeriods, setup), 4, setup);
  EXPECT_LT(Db(lines[0]), -60.0);
  for (int n = 1; n <= 4; ++n) {
    EXPECT_NEAR(Db(lines[static_cast<std::size_t>(n)]),
                Db(std::abs(BesselJ(n, kBesselNull))), 0.05)
        << n;
  }
}

TEST(CarrierBesselNullTest, PalLimiterKeepsTheNullAndTheSidebands) {
  const ToneSetup& setup = PalSetup();
  const double amplitude = kBesselNull * setup.ToneHz() / setup.hz_per_level;
  const std::vector<double> lines =
      LimiterLines(Modulate(amplitude, kTonePeriods, setup), 4, setup);
  EXPECT_LT(Db(lines[0]), -60.0);
  for (int n = 1; n <= 4; ++n) {
    EXPECT_NEAR(Db(lines[static_cast<std::size_t>(n)]),
                Db(std::abs(BesselJ(n, kBesselNull))), 0.05)
        << n;
  }
}

}  // namespace
}  // namespace ld_creator
