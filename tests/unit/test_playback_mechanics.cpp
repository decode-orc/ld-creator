/*
 * File:        test_playback_mechanics.cpp
 * Module:      tests
 * Purpose:     Unit tests for S10 eccentricity and the time-base spectrum
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/playback_mechanics/playback_mechanics.h"
#include "ld_creator/playback_mechanics/time_base_spectrum.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

DiscCutterConfig Cav(double radius_mm) {
  return {.format = DiscFormat::kCav,
          .start_radius_mm = radius_mm,
          .track_pitch_um = 1.6667,
          .linear_velocity_m_s = std::nullopt};
}

DiscCutterConfig Clv() {
  return {.format = DiscFormat::kClv,
          .start_radius_mm = 55.0,
          .track_pitch_um = 1.6667,
          .linear_velocity_m_s = 10.1};
}

PlaybackMechanicsConfig Eccentric(double um, double phase_deg = 0.0) {
  PlaybackMechanicsConfig config;
  config.eccentricity_um = um;
  config.eccentricity_phase_deg = phase_deg;
  return config;
}

// The track point under a fixed spot when the track's centre is e from
// the spindle, found independently of the implementation: the spot lies on
// the lab x axis; the disc has turned by θ, so the track centre is at
// e·(cos(θ + β), sin(θ + β)); the spot is where the track circle of radius
// r crosses the axis, and its angle on the track, measured back from the
// disc's rotation, gives the arc offset −r·γ.
double GeometricOffset(double r, double e, double theta, double beta) {
  const double cx = e * std::cos(theta + beta);
  const double cy = e * std::sin(theta + beta);
  const double spot_x = cx + std::sqrt((r * r) - (cy * cy));
  const double gamma = std::atan2(-cy, spot_x - cx);
  return -r * gamma;
}

TEST(PlaybackMechanicsTest, WithoutTimingErrorTheTrajectoryIsLocked) {
  const CuttingTrajectory cutting(Cav(55.0), NtscTiming());
  const auto spot = MakeSpotTrajectory(cutting, PlaybackMechanicsConfig{});
  for (const double t : {0.0, 0.01, 1.7, 3600.0}) {
    EXPECT_EQ(spot->ArcLengthAt(t), cutting.ArcLengthAt(t));
  }
}

TEST(PlaybackMechanicsTest, EccentricOffsetMatchesTheGeometry) {
  for (const DiscCutterConfig& config : {Cav(55.0), Cav(144.0), Clv()}) {
    const CuttingTrajectory cutting(config, NtscTiming());
    const ImpairedSpotTrajectory spot(cutting, Eccentric(80.0, 37.0));
    for (double t = 0.0; t < 0.2; t += 0.00731) {
      const double r = cutting.RadiusAt(t);
      const double theta = 2.0 * std::numbers::pi * cutting.TurnsAt(t);
      EXPECT_NEAR(
          spot.ArcLengthAt(t) - cutting.ArcLengthAt(t),
          GeometricOffset(r, 80e-6, theta, 37.0 / 180.0 * std::numbers::pi),
          1e-12)
          << t;
    }
  }
}

TEST(PlaybackMechanicsTest, TurnsGainOnePitchOfRadiusEach) {
  for (const DiscCutterConfig& config : {Cav(55.0), Clv()}) {
    const CuttingTrajectory cutting(config, NtscTiming());
    for (const double t : {0.001, 10.0, 1000.0}) {
      EXPECT_NEAR(cutting.TurnsAt(t), (cutting.RadiusAt(t) - 55e-3) / 1.6667e-6,
                  1e-9 * cutting.TurnsAt(t));
      const double h = 1e-4;
      EXPECT_NEAR(cutting.RadialSpeedAt(t),
                  (cutting.RadiusAt(t + h) - cutting.RadiusAt(t - h)) / (2 * h),
                  1e-7 * cutting.RadialSpeedAt(t));
    }
  }
}

TEST(PlaybackMechanicsTest, SpeedIsTheDerivativeAndTheInverseIsExact) {
  PlaybackMechanicsConfig config = Eccentric(60.0, 100.0);
  config.time_base.sinusoid.us_pp = 8.0;
  config.time_base.sinusoid.hz = 60.0;
  config.time_base.sinusoid.phase_deg = -20.0;
  for (const DiscCutterConfig& cutter : {Cav(55.0), Cav(140.0), Clv()}) {
    const ImpairedSpotTrajectory spot(CuttingTrajectory(cutter, NtscTiming()),
                                      config);
    for (double tau = 0.0005; tau < 0.1; tau += 0.00377) {
      const double h = 1e-7;
      const double numeric =
          (spot.ArcLengthAt(tau + h) - spot.ArcLengthAt(tau - h)) / (2 * h);
      EXPECT_NEAR(spot.SpeedAt(tau), numeric, 1e-7 * numeric) << tau;
      const double x = spot.ArcLengthAt(tau);
      EXPECT_NEAR(spot.TimeAtArcLength(x), tau, 1e-15) << tau;
    }
  }
}

// S10 note: the peak-to-peak time-base error of eccentricity e at radius r
// is 2r·asin(e/r)/v: 9.7 µs for 50 µm at 55 mm (CAV), Isailović's "10 µs"
// for 100 µm p-p radial deviation.
TEST(PlaybackMechanicsTest, EccentricityGivesTheDerivedTimeBaseError) {
  const CuttingTrajectory cutting(Cav(55.0), NtscTiming());
  const ImpairedSpotTrajectory spot(cutting, Eccentric(50.0));
  double low = 0.0;
  double high = 0.0;
  const double revolution = 1.0 / ntsc::kFrameRateHz;
  for (double t = 0.0; t < revolution; t += revolution / 2000.0) {
    // The playback time at which the edge cut at t is read, less t.
    const double error = spot.TimeAtArcLength(cutting.ArcLengthAt(t)) - t;
    low = std::min(low, error);
    high = std::max(high, error);
  }
  const double r = 55e-3;
  const double v = cutting.SpeedAt(0.0);
  EXPECT_NEAR(high - low, 2.0 * r * std::asin(50e-6 / r) / v, 2e-9);
  EXPECT_NEAR(high - low, 9.65e-6, 0.01e-6);
}

TEST(PlaybackMechanicsTest, TimeBaseErrorShiftsPlaybackTimeSinusoidally) {
  PlaybackMechanicsConfig config;
  config.time_base.sinusoid.us_pp = 10.0;
  config.time_base.sinusoid.hz = 30.0;
  const CuttingTrajectory cutting(Clv(), NtscTiming());
  const ImpairedSpotTrajectory spot(cutting, config);
  for (double tau = 0.0; tau < 0.05; tau += 0.0011) {
    EXPECT_NEAR(spot.DiscTimeAt(tau) - tau,
                5e-6 * std::sin(2.0 * std::numbers::pi * 30.0 * tau), 1e-15);
    EXPECT_NEAR(spot.ArcLengthAt(tau),
                cutting.ArcLengthAt(spot.DiscTimeAt(tau)), 1e-12);
  }
}

// Plan Task 8.1 acceptance: a carrier recorded at a constant frequency f
// is read at f·(dx_s/dτ)/(dx/dt); to first order f·(1 + (e/r)·cos ψ) for
// the eccentricity, so its relative modulation at the rotation rate has
// amplitude e/r. Measured from the playback times of the pit edges (what
// the playback_mechanics tap writes).
TEST(PlaybackMechanicsTest, CarrierModulationAtTheRotationRateIsEOverR) {
  constexpr double kFrequencyHz = 8.1e6;
  for (const double radius_mm : {55.0, 145.0}) {
    const CuttingTrajectory cutting(Cav(radius_mm), NtscTiming());
    const double e = 51.8e-6;
    const ImpairedSpotTrajectory spot(cutting, Eccentric(51.8));
    const double revolution = 1.0 / ntsc::kFrameRateHz;
    double low = 1.0;
    double high = 1.0;
    double previous = spot.TimeAtArcLength(cutting.ArcLengthAt(0.0));
    // Pit starts, one per carrier cycle.
    for (std::int64_t k = 1;
         k < static_cast<std::int64_t>(revolution * kFrequencyHz) - 1; k += 1) {
      const double t = static_cast<double>(k) / kFrequencyHz;
      const double tau = spot.TimeAtArcLength(cutting.ArcLengthAt(t));
      if (k % 97 == 0) {
        const double read = 1.0 / (tau - previous) / kFrequencyHz;
        low = std::min(low, read);
        high = std::max(high, read);
      }
      previous = tau;
    }
    const double predicted = e / (radius_mm * 1e-3);
    EXPECT_NEAR(0.5 * (high - low), predicted, 0.002 * predicted) << radius_mm;
    // At 55 mm: 9.4e-4, so 7.6 kHz of an 8.1 MHz carrier, 0.63 IRE.
  }
}

TEST(PlaybackMechanicsTest, StageConvertsTheWatermarkThroughTheTrajectory) {
  const CuttingTrajectory cutting(Cav(55.0), NtscTiming());
  PlaybackMechanics mechanics(cutting, Eccentric(40.0, 90.0));
  PitEdgeBlock block;
  block.edges = {{.arc_length_m = 1e-3,
                  .radius_m = 55e-3,
                  .polarity = EdgePolarity::kPitStart}};
  block.complete_until_m = 2e-3;
  ScanBlock scan;
  mechanics.Process(block, &scan);
  ASSERT_EQ(scan.edges.size(), 1U);
  EXPECT_NEAR(mechanics.Trajectory().ArcLengthAt(scan.complete_until_s), 2e-3,
              1e-15);
}

// PAL parity plan Task 3.3 (S10 note, PAL): the model is NTSC's, at 25 rev/s.

TEST(PlaybackMechanicsTest, PalEccentricityGivesTheDerivedTimeBaseError) {
  // 50 µm at 55 mm CAV, 25 rev/s: 11.57 µs p-p, 2r·asin(e/r)/v within 2 ns.
  const CuttingTrajectory cutting(Cav(55.0), PalTiming());
  const ImpairedSpotTrajectory spot(cutting, Eccentric(50.0));
  double low = 0.0;
  double high = 0.0;
  const double revolution = 1.0 / 25.0;
  for (double t = 0.0; t < revolution; t += revolution / 2000.0) {
    const double error = spot.TimeAtArcLength(cutting.ArcLengthAt(t)) - t;
    low = std::min(low, error);
    high = std::max(high, error);
  }
  const double r = 55e-3;
  const double v = cutting.SpeedAt(0.0);
  EXPECT_NEAR(high - low, 2.0 * r * std::asin(50e-6 / r) / v, 2e-9);
  EXPECT_NEAR(high - low, 11.57e-6, 0.01e-6);
}

TEST(PlaybackMechanicsTest, PalCarrierModulationAtTheRotationRateIsEOverR) {
  // The 7.1 MHz blanking carrier at 55 and 145 mm: relative modulation e/r
  // within 0.2 %; at 55 mm 9.418·10⁻⁴, ±6.69 kHz.
  constexpr double kFrequencyHz = 7.1e6;
  for (const double radius_mm : {55.0, 145.0}) {
    const CuttingTrajectory cutting(Cav(radius_mm), PalTiming());
    const double e = 51.8e-6;
    const ImpairedSpotTrajectory spot(cutting, Eccentric(51.8));
    const double revolution = 1.0 / 25.0;
    double low = 1.0;
    double high = 1.0;
    double previous = spot.TimeAtArcLength(cutting.ArcLengthAt(0.0));
    for (std::int64_t k = 1;
         k < static_cast<std::int64_t>(revolution * kFrequencyHz) - 1; k += 1) {
      const double t = static_cast<double>(k) / kFrequencyHz;
      const double tau = spot.TimeAtArcLength(cutting.ArcLengthAt(t));
      if (k % 97 == 0) {
        const double read = 1.0 / (tau - previous) / kFrequencyHz;
        low = std::min(low, read);
        high = std::max(high, read);
      }
      previous = tau;
    }
    const double predicted = e / (radius_mm * 1e-3);
    EXPECT_NEAR(0.5 * (high - low), predicted, 0.002 * predicted) << radius_mm;
  }
}

TEST(PlaybackMechanicsTest, PalNeighbourTrackIsOneFrameAway) {
  // CAV at 25 rev/s: the track one pitch out is the arc length one frame,
  // 1/25 s, later (S11 note, PAL, "Crosstalk").
  const CuttingTrajectory cutting(Cav(55.0), PalTiming());
  for (const double t : {0.1, 1.0, 10.0}) {
    EXPECT_NEAR(cutting.RadiusAt(t + (1.0 / 25.0)) - cutting.RadiusAt(t),
                1.6667e-6, 1e-15)
        << t;
    EXPECT_NEAR(
        cutting.ArcLengthAt(t + (1.0 / 25.0)) - cutting.ArcLengthAt(t),
        2.0 * std::numbers::pi * (cutting.RadiusAt(t) + (0.5 * 1.6667e-6)),
        1e-9)
        << t;
  }
}

// The time-base spectrum (S10 note, "Time-base spectrum").

PlaybackMechanicsConfig Spectrum() {
  PlaybackMechanicsConfig config = Eccentric(45.0, 30.0);
  config.time_base.sinusoid.us_pp = 1.0;
  config.time_base.sinusoid.hz = 120.0;
  config.time_base.rotation_harmonics = {
      {.order = 1, .us_pp = 3.8, .us_pp_per_mm = 0.0, .phase_deg = 60.0},
      {.order = 2, .us_pp = 0.25, .us_pp_per_mm = 0.009, .phase_deg = -40.0},
      {.order = 7, .us_pp = 0.1, .us_pp_per_mm = 0.0, .phase_deg = 10.0}};
  config.time_base.wander = {
      .ns_rms = 200.0, .low_hz = 0.5, .high_hz = 30.0, .slope = 2.0, .seed = 3};
  config.time_base.speed_offset_ppm = 5.0;
  config.time_base.speed_drift_ppm_per_s = 0.5;
  return config;
}

TEST(TimeBaseSpectrumTest, DefaultsKeepTheLockedTrajectory) {
  PlaybackMechanicsConfig config;
  EXPECT_FALSE(config.HasTimingError());
  // A harmonic of zero amplitude and slope, or a wander's band without an
  // rms, is no error either.
  config.time_base.rotation_harmonics = {{.order = 3}};
  config.time_base.wander.seed = 9;
  EXPECT_FALSE(config.HasTimingError());
  const CuttingTrajectory cutting(Cav(55.0), NtscTiming());
  const auto spot = MakeSpotTrajectory(cutting, config);
  for (double tau = 0.0; tau < 0.1; tau += 0.0123) {
    EXPECT_EQ(spot->ArcLengthAt(tau), cutting.ArcLengthAt(tau));
  }
}

TEST(TimeBaseSpectrumTest, TheSinusoidAloneIsTheFormerFormulaBitForBit) {
  PlaybackMechanicsConfig config;
  config.time_base.sinusoid = {.us_pp = 9.9, .hz = 30.0, .phase_deg = 15.0};
  const ImpairedSpotTrajectory spot(CuttingTrajectory(Cav(55.0), NtscTiming()),
                                    config);
  for (double tau = 0.0; tau < 0.1; tau += 0.0071) {
    const double half = 0.5 * 9.9 * 1e-6;
    EXPECT_EQ(spot.DiscTimeAt(tau),
              tau + (half * SinTurns((30.0 * tau) + (15.0 / 360.0))));
  }
}

TEST(TimeBaseSpectrumTest, RotationHarmonicFollowsTheDiscAngle) {
  PlaybackMechanicsConfig config;
  config.time_base.rotation_harmonics = {
      {.order = 2, .us_pp = 0.6, .us_pp_per_mm = 0.0, .phase_deg = 45.0}};
  for (const DiscCutterConfig& cutter : {Cav(55.0), Clv()}) {
    const CuttingTrajectory cutting(cutter, NtscTiming());
    const ImpairedSpotTrajectory spot(cutting, config);
    for (double tau = 0.0; tau < 0.2; tau += 0.0037) {
      const double expected =
          0.3e-6 * std::sin(2.0 * std::numbers::pi *
                            ((2.0 * cutting.TurnsAt(tau)) + 0.125));
      // τ′ − τ loses the bits of τ: a few ulp of 0.2 s.
      EXPECT_NEAR(spot.DiscTimeAt(tau) - tau, expected, 1e-16) << tau;
    }
  }
}

TEST(TimeBaseSpectrumTest, RotationHarmonicIsLinearInRadius) {
  // A_k(r) = A_k + s_k·(r − 55 mm): the swing over one revolution at
  // 120 mm is 0.25 + 0.009 × 65 µs on CAV.
  PlaybackMechanicsConfig config;
  config.time_base.rotation_harmonics = {
      {.order = 2, .us_pp = 0.25, .us_pp_per_mm = 0.009, .phase_deg = 0.0}};
  const CuttingTrajectory cutting(Cav(120.0), NtscTiming());
  const ImpairedSpotTrajectory spot(cutting, config);
  double low = 0.0;
  double high = 0.0;
  const double revolution = 1.0 / ntsc::kFrameRateHz;
  for (double tau = 0.0; tau < revolution; tau += revolution / 4000.0) {
    low = std::min(low, spot.DiscTimeAt(tau) - tau);
    high = std::max(high, spot.DiscTimeAt(tau) - tau);
  }
  // The radius grows by one pitch (1.7 µm, 15 ps of A_k) over the turn.
  EXPECT_NEAR(high - low, (0.25 + (0.009 * 65.0)) * 1e-6, 2e-11);
}

TEST(TimeBaseSpectrumTest, ClvSpeedErrorGrowsWithRadius) {
  // R9: a relative speed error δ at the rotation rate is δ/(π·f_rot) p-p,
  // which on CLV is proportional to r. As A_1 = s_1·55 mm the harmonic
  // passes through zero at r = 0, so its swing at the radius r(τ) is
  // s_1·r.
  PlaybackMechanicsConfig config;
  config.time_base.rotation_harmonics = {
      {.order = 1, .us_pp = 2.75, .us_pp_per_mm = 0.05, .phase_deg = 0.0}};
  DiscCutterConfig cutter = Clv();
  cutter.start_radius_mm = 120.0;
  const CuttingTrajectory cutting(cutter, NtscTiming());
  const ImpairedSpotTrajectory spot(cutting, config);
  const double period = 2.0 * std::numbers::pi * 0.120 / 10.1;
  double low = 0.0;
  double high = 0.0;
  for (double tau = 0.0; tau < period; tau += period / 4000.0) {
    low = std::min(low, spot.DiscTimeAt(tau) - tau);
    high = std::max(high, spot.DiscTimeAt(tau) - tau);
  }
  EXPECT_NEAR(high - low, 0.05 * 120.0 * 1e-6, 2e-9);
}

TEST(TimeBaseSpectrumTest, WanderLinesHoldTheRmsInTheirBand) {
  const TimeBaseWanderConfig wander = {
      .ns_rms = 85.0, .low_hz = 0.5, .high_hz = 30.0, .slope = 2.0, .seed = 1};
  const std::vector<WanderLine> lines = WanderLines(wander);
  ASSERT_EQ(lines.size(), static_cast<std::size_t>(kWanderLineCount));
  double power = 0.0;
  const double step = std::log(30.0 / 0.5) / kWanderLineCount;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    power += 0.5 * lines[i].amplitude_s * lines[i].amplitude_s;
    // One line in each bin equal in log f.
    EXPECT_GE(lines[i].hz,
              0.5 * std::exp(step * static_cast<double>(i)) * (1 - 1e-12));
    EXPECT_LE(lines[i].hz,
              0.5 * std::exp(step * static_cast<double>(i + 1)) * (1 + 1e-12));
    EXPECT_GE(lines[i].phase_turns, 0.0);
    EXPECT_LT(lines[i].phase_turns, 1.0);
  }
  EXPECT_NEAR(std::sqrt(power), 85e-9, 1e-15);
  EXPECT_TRUE(WanderLines({.ns_rms = 0.0}).empty());
}

TEST(TimeBaseSpectrumTest, WanderPowerFallsWithTheSlope) {
  // α = 2: the power per octave falls by 2 between octaves. Sum each
  // octave's a²/2 and compare the first and the fourth.
  const std::vector<WanderLine> lines = WanderLines(
      {.ns_rms = 100.0, .low_hz = 1.0, .high_hz = 64.0, .slope = 2.0});
  double first = 0.0;
  double fourth = 0.0;
  for (const WanderLine& line : lines) {
    const double power = 0.5 * line.amplitude_s * line.amplitude_s;
    if (line.hz < 2.0) {
      first += power;
    } else if (line.hz >= 8.0 && line.hz < 16.0) {
      fourth += power;
    }
  }
  // S ∝ f^−2 integrates to 1/f per octave: a factor of 2 each octave.
  EXPECT_NEAR(first / fourth, 8.0, 1.5);
}

TEST(TimeBaseSpectrumTest, WanderDependsOnlyOnItsConfiguration) {
  const TimeBaseWanderConfig wander = {.ns_rms = 50.0, .seed = 7};
  const std::vector<WanderLine> a = WanderLines(wander);
  const std::vector<WanderLine> b = WanderLines(wander);
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].hz, b[i].hz);
    EXPECT_EQ(a[i].amplitude_s, b[i].amplitude_s);
    EXPECT_EQ(a[i].phase_turns, b[i].phase_turns);
  }
  TimeBaseWanderConfig other = wander;
  other.seed = 8;
  EXPECT_NE(WanderLines(other)[0].hz, a[0].hz);
}

TEST(TimeBaseSpectrumTest, WanderOfTheTrajectoryIsTheSumOfItsLines) {
  PlaybackMechanicsConfig config;
  config.time_base.wander = {.ns_rms = 300.0, .seed = 2};
  const ImpairedSpotTrajectory spot(CuttingTrajectory(Cav(55.0), NtscTiming()),
                                    config);
  const std::vector<WanderLine> lines = WanderLines(config.time_base.wander);
  double square = 0.0;
  int count = 0;
  for (double tau = 0.0; tau < 20.0; tau += 0.0013) {
    double expected = 0.0;
    for (const WanderLine& line : lines) {
      expected +=
          line.amplitude_s * std::sin(2.0 * std::numbers::pi *
                                      ((line.hz * tau) + line.phase_turns));
    }
    const double error = spot.DiscTimeAt(tau) - tau;
    // A few ulp of τ at 20 s.
    EXPECT_NEAR(error, expected, 2e-14) << tau;
    square += error * error;
    ++count;
  }
  // Over 20 s, 10 periods of the lowest line, the rms is near σ.
  EXPECT_NEAR(std::sqrt(square / count), 300e-9, 60e-9);
}

TEST(TimeBaseSpectrumTest, SpeedOffsetAndDriftAccumulate) {
  PlaybackMechanicsConfig config;
  config.time_base.speed_offset_ppm = -3.8;
  config.time_base.speed_drift_ppm_per_s = 0.4;
  const ImpairedSpotTrajectory spot(CuttingTrajectory(Cav(55.0), NtscTiming()),
                                    config);
  for (const double tau : {0.0, 0.5, 3.0, 60.0}) {
    EXPECT_NEAR(spot.DiscTimeAt(tau) - tau,
                (-3.8e-6 * tau) + (0.5 * 0.4e-6 * tau * tau), 5e-14);
    EXPECT_NEAR(spot.DiscTimeRateAt(tau), 1.0 - 3.8e-6 + (0.4e-6 * tau), 1e-15);
  }
}

TEST(TimeBaseSpectrumTest, SpeedIsTheDerivativeAndTheInverseIsExact) {
  const PlaybackMechanicsConfig config = Spectrum();
  for (const DiscCutterConfig& cutter : {Cav(55.0), Cav(140.0), Clv()}) {
    for (const StandardTiming& timing : {NtscTiming(), PalTiming()}) {
      const ImpairedSpotTrajectory spot(CuttingTrajectory(cutter, timing),
                                        config);
      for (double tau = 0.0005; tau < 0.1; tau += 0.00377) {
        const double h = 1e-7;
        const double numeric =
            (spot.ArcLengthAt(tau + h) - spot.ArcLengthAt(tau - h)) / (2 * h);
        EXPECT_NEAR(spot.SpeedAt(tau), numeric, 1e-7 * numeric) << tau;
        EXPECT_NEAR(spot.TimeAtArcLength(spot.ArcLengthAt(tau)), tau, 1e-15)
            << tau;
      }
    }
  }
}

TEST(TimeBaseSpectrumTest, NewtonConvergesAtTheLargestPermittedAmplitudes) {
  // Near the validator's bound on the summed rate modulation (0.5): the
  // 10th harmonic at 50 µs on CAV 55 mm modulates by π·300 Hz·50 µs =
  // 0.047, the sinusoid at 50 µs and 2 kHz by 0.31, the wander at 5 µs rms
  // up to 2 kHz by about 0.08.
  PlaybackMechanicsConfig config = Eccentric(80.0);
  config.time_base.sinusoid = {.us_pp = 50.0, .hz = 2000.0, .phase_deg = 0.0};
  config.time_base.rotation_harmonics = {
      {.order = 10, .us_pp = 50.0, .us_pp_per_mm = 0.0, .phase_deg = 0.0}};
  config.time_base.wander = {.ns_rms = 5000.0,
                             .low_hz = 0.1,
                             .high_hz = 2000.0,
                             .slope = 0.0,
                             .seed = 4};
  config.time_base.speed_offset_ppm = 100.0;
  const ImpairedSpotTrajectory spot(CuttingTrajectory(Cav(55.0), NtscTiming()),
                                    config);
  for (double tau = 0.0005; tau < 0.2; tau += 0.000377) {
    EXPECT_GT(spot.SpeedAt(tau), 0.0) << tau;
    EXPECT_NEAR(spot.TimeAtArcLength(spot.ArcLengthAt(tau)), tau, 1e-15) << tau;
  }
}

TEST(TimeBaseSpectrumTest, StageIsIndependentOfBlockSize) {
  const CuttingTrajectory cutting(Cav(55.0), NtscTiming());
  const PlaybackMechanicsConfig config = Spectrum();
  const double end = cutting.ArcLengthAt(0.05);
  for (const int blocks : {1, 7, 64}) {
    PlaybackMechanics stage(cutting, config);
    ScanBlock output;
    for (int b = 1; b <= blocks; ++b) {
      stage.Process({.edges = {}, .complete_until_m = end * b / blocks},
                    &output);
    }
    EXPECT_EQ(output.complete_until_s, stage.Trajectory().TimeAtArcLength(end))
        << blocks;
  }
}

}  // namespace
}  // namespace ld_creator
