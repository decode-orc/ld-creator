/*
 * File:        test_playback_mechanics.cpp
 * Module:      tests
 * Purpose:     Unit tests for S10 eccentricity and time-base error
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
#include "ld_creator/playback_mechanics/playback_mechanics.h"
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
  config.time_base_error_us_pp = 8.0;
  config.time_base_error_hz = 60.0;
  config.time_base_error_phase_deg = -20.0;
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
  config.time_base_error_us_pp = 10.0;
  config.time_base_error_hz = 30.0;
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

}  // namespace
}  // namespace ld_creator
