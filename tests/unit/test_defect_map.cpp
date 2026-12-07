/*
 * File:        test_defect_map.cpp
 * Module:      tests
 * Purpose:     Unit tests for the disc's defect map and its crossings
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <tuple>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {
namespace {

constexpr double kPitchUm = 1.6667;
constexpr double kPitchM = kPitchUm * 1e-6;

DiscCutterConfig Cav(double start_radius_mm = 55.0) {
  return {.format = DiscFormat::kCav,
          .start_radius_mm = start_radius_mm,
          .track_pitch_um = kPitchUm,
          .linear_velocity_m_s = std::nullopt};
}

DiscCutterConfig Clv(double start_radius_mm = 55.0) {
  return {.format = DiscFormat::kClv,
          .start_radius_mm = start_radius_mm,
          .track_pitch_um = kPitchUm,
          .linear_velocity_m_s = 11.0};
}

CuttingTrajectory Trajectory(const DiscCutterConfig& config,
                             VideoStandard standard = VideoStandard::kNtsc) {
  return CuttingTrajectory(config, TimingFor(standard));
}

// Spots only, at `density` per cm².
DefectsConfig Spots(double density,
                    DefectSizeLaw law = DefectSizeLaw::kExponential,
                    double b = 0.25) {
  DefectsConfig config;
  config.seed = 7;
  config.spots.density_per_cm2 = density;
  config.spots.size_law = law;
  config.spots.size_b_per_um = b;
  return config;
}

// The truncated law's distribution function on [low, high], in µm.
double LawCdf(DefectSizeLaw law, double b, double low, double high, double x) {
  switch (law) {
    case DefectSizeLaw::kExponential:
      return (1.0 - std::exp(-b * (x - low))) /
             (1.0 - std::exp(-b * (high - low)));
    case DefectSizeLaw::kInverseSquare:
      return ((1.0 / low) - (1.0 / x)) / ((1.0 / low) - (1.0 / high));
    case DefectSizeLaw::kExpSqrt: {
      const auto tail = [b](double v) {
        return (1.0 + (b * std::sqrt(v))) * std::exp(-b * std::sqrt(v));
      };
      return (tail(low) - tail(x)) / (tail(low) - tail(high));
    }
  }
  return 0.0;
}

// The spots of ring `ring` drawn by a map over 120 CAV turns from 55 mm.
std::vector<Defect> RingSpots(const DefectsConfig& config, std::int64_t ring) {
  const CuttingTrajectory cutting = Trajectory(Cav());
  const DefectMap map(config, 0.40, cutting, 0.0,
                      cutting.ArcLengthAtTurns(120.0));
  std::vector<Defect> spots;
  for (const Defect& defect : map.Defects()) {
    if (defect.ring == ring && defect.kind == DefectKind::kSpot) {
      spots.push_back(defect);
    }
  }
  return spots;
}

TEST(DefectMapTest, SpotDensityMatchesTheKey) {
  // Ring 55 (55–56 mm) is 3.487 cm²: 3 487 spots at 1 000 per cm², with a
  // Poisson standard deviation of 59.
  const std::vector<Defect> spots = RingSpots(Spots(1000.0), 55);
  const double area_cm2 = std::numbers::pi * ((5.6 * 5.6) - (5.5 * 5.5));
  EXPECT_NEAR(static_cast<double>(spots.size()), 1000.0 * area_cm2, 240.0);
  for (const Defect& spot : spots) {
    EXPECT_GE(spot.radius_m, 55e-3);
    EXPECT_LT(spot.radius_m, 56e-3);
    EXPECT_GE(spot.angle_turns, 0.0);
    EXPECT_LT(spot.angle_turns, 1.0);
    EXPECT_GE(spot.width_m / spot.length_m, 0.3 - 1e-12);
    EXPECT_LE(spot.width_m / spot.length_m, 1.0 + 1e-12);
    EXPECT_GE(spot.depth, 0.75);
    EXPECT_LE(spot.depth, 1.0);
    EXPECT_EQ(spot.loss, DefectLoss::kReflectivity);
  }
}

// Kolmogorov–Smirnov distance of the spots' lengths from the truncated law.
double KsDistance(const std::vector<Defect>& spots, DefectSizeLaw law,
                  double b) {
  std::vector<double> lengths;
  for (const Defect& spot : spots) {
    lengths.push_back(spot.length_m * 1e6);
  }
  std::sort(lengths.begin(), lengths.end());
  double distance = 0.0;
  const auto n = static_cast<double>(lengths.size());
  for (std::size_t i = 0; i < lengths.size(); ++i) {
    const double f = LawCdf(law, b, 1.0, 50.0, lengths[i]);
    distance = std::max({distance, std::abs(f - (static_cast<double>(i) / n)),
                         std::abs(f - (static_cast<double>(i + 1) / n))});
  }
  return distance;
}

TEST(DefectMapTest, SpotLengthsFollowEachSizeLaw) {
  // 1.63/√n is the KS distance's 1 % point.
  for (const auto& [law, b] : std::vector<std::pair<DefectSizeLaw, double>>{
           {DefectSizeLaw::kExponential, 0.25},
           {DefectSizeLaw::kInverseSquare, 0.0},
           {DefectSizeLaw::kExpSqrt, 1.2}}) {
    const std::vector<Defect> spots = RingSpots(Spots(1000.0, law, b), 55);
    ASSERT_GT(spots.size(), 3000U);
    EXPECT_LT(KsDistance(spots, law, b),
              1.63 / std::sqrt(static_cast<double>(spots.size())))
        << static_cast<int>(law);
    for (const Defect& spot : spots) {
      EXPECT_GE(spot.length_m, 1e-6 - 1e-15);
      EXPECT_LE(spot.length_m, 50e-6 + 1e-15);
    }
  }
}

TEST(DefectMapTest, ModulationShareIsTheShareOfModulationLosses) {
  DefectsConfig config = Spots(1000.0);
  config.spots.modulation_share = 0.3;
  const std::vector<Defect> spots = RingSpots(config, 55);
  const auto modulation = std::count_if(
      spots.begin(), spots.end(),
      [](const Defect& d) { return d.loss == DefectLoss::kModulation; });
  EXPECT_NEAR(
      static_cast<double>(modulation) / static_cast<double>(spots.size()), 0.3,
      0.03);
}

using DefectKey = std::tuple<int, std::int64_t, std::int64_t, std::int64_t>;
DefectKey KeyOf(const Defect& d) {
  return {static_cast<int>(d.kind), d.ring, d.sector, d.index};
}

TEST(DefectMapTest, CellsDrawTheSameDefectsWhateverTheInterval) {
  DefectsConfig config = Spots(200.0);
  config.defocused.density_per_cm2 = 5.0;
  config.scratches.count_per_side = 2000.0;
  const CuttingTrajectory cutting = Trajectory(Cav());
  const DefectMap first(config, 0.40, cutting, 0.0,
                        cutting.ArcLengthAtTurns(400.0));
  const DefectMap second(config, 0.40, cutting, cutting.ArcLengthAtTurns(300.0),
                         cutting.ArcLengthAtTurns(900.0));
  std::map<DefectKey, Defect> drawn;
  for (const Defect& d : first.Defects()) {
    drawn[KeyOf(d)] = d;
  }
  std::size_t shared = 0;
  for (const Defect& d : second.Defects()) {
    const auto found = drawn.find(KeyOf(d));
    if (found == drawn.end()) {
      continue;
    }
    ++shared;
    EXPECT_EQ(found->second.radius_m, d.radius_m);
    EXPECT_EQ(found->second.angle_turns, d.angle_turns);
    EXPECT_EQ(found->second.length_m, d.length_m);
    EXPECT_EQ(found->second.width_m, d.width_m);
    EXPECT_EQ(found->second.depth, d.depth);
  }
  EXPECT_GT(shared, 1000U);

  // The crossings in the overlap, turns 300–400, are the same.
  const double from = cutting.ArcLengthAtTurns(310.0);
  const double to = cutting.ArcLengthAtTurns(390.0);
  const std::vector<DefectCrossing> a = first.CrossingsIn(from, to);
  const std::vector<DefectCrossing> b = second.CrossingsIn(from, to);
  ASSERT_EQ(a.size(), b.size());
  ASSERT_GT(a.size(), 10U);
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].start_m, b[i].start_m);
    EXPECT_EQ(a[i].end_m, b[i].end_m);
    EXPECT_EQ(KeyOf(first.Defects()[a[i].defect]),
              KeyOf(second.Defects()[b[i].defect]));
  }
}

TEST(DefectMapTest, ADifferentSeedDrawsDifferentDefects) {
  DefectsConfig config = Spots(200.0);
  const CuttingTrajectory cutting = Trajectory(Cav());
  const DefectMap first(config, 0.40, cutting, 0.0, 1.0);
  config.seed = 8;
  const DefectMap second(config, 0.40, cutting, 0.0, 1.0);
  ASSERT_FALSE(first.Defects().empty());
  EXPECT_NE(first.Defects().front().radius_m,
            second.Defects().front().radius_m);
}

// Two runs of one disc that start at different frames meet the same
// defects at the same disc positions: CAV starts 10 turns later, CLV at the
// radius the first run reaches at 0.3 s. Their crossings agree in cutting
// time once the second run's start is added.
TEST(DefectMapTest, RunsThatOverlapShareTheirDefects) {
  DefectsConfig config = Spots(300.0);
  config.defocused.density_per_cm2 = 20.0;
  for (const DiscFormat format : {DiscFormat::kCav, DiscFormat::kClv}) {
    for (const VideoStandard standard :
         {VideoStandard::kNtsc, VideoStandard::kPal}) {
      const DiscCutterConfig a_config =
          format == DiscFormat::kCav ? Cav() : Clv();
      const CuttingTrajectory a = Trajectory(a_config, standard);
      const double offset_s =
          format == DiscFormat::kCav
              ? 10.0 / TimingFor(standard).frame_rate_hz_value
              : 0.3;
      DiscCutterConfig b_config = a_config;
      b_config.start_radius_mm = a.RadiusAt(offset_s) * 1e3;
      const CuttingTrajectory b = Trajectory(b_config, standard);
      const double end_s = offset_s + 0.4;
      const DefectMap a_map(config, 0.40, a, 0.0, a.ArcLengthAt(end_s));
      const DefectMap b_map(config, 0.40, b, 0.0,
                            b.ArcLengthAt(end_s - offset_s));
      std::map<std::pair<DefectKey, std::int64_t>, double> a_times;
      for (const DefectCrossing& c : a_map.Crossings()) {
        const double t = a.TimeAtArcLength(c.start_m);
        if (t > offset_s + 0.01 && t < end_s - 0.01) {
          a_times[{KeyOf(a_map.Defects()[c.defect]),
                   std::llround(c.track_radius_m / kPitchM)}] = t;
        }
      }
      std::size_t matched = 0;
      for (const DefectCrossing& c : b_map.Crossings()) {
        const auto found =
            a_times.find({KeyOf(b_map.Defects()[c.defect]),
                          std::llround(c.track_radius_m / kPitchM)});
        if (found == a_times.end()) {
          continue;
        }
        ++matched;
        EXPECT_NEAR(b.TimeAtArcLength(c.start_m) + offset_s, found->second,
                    1e-9);
      }
      EXPECT_EQ(matched, a_times.size());
      EXPECT_GT(matched, 5U);
    }
  }
}

// A spot placed at angle 0.3 turns, 0.2 µm outside the track that passes
// it: one crossing, the straight chord of the ellipse, centred where that
// track reaches the angle.
TEST(DefectMapTest, SpotCrossingMatchesTheClosedForm) {
  for (const DiscCutterConfig& config : {Cav(), Clv()}) {
    const CuttingTrajectory cutting = Trajectory(config);
    const double turns_from_axis = std::floor(55.1e-3 / kPitchM);
    const double track_radius = kPitchM * (turns_from_axis + 0.3);
    Defect spot;
    spot.radius_m = track_radius + 0.2e-6;
    spot.angle_turns = 0.3;
    spot.length_m = 10e-6;
    spot.width_m = 2e-6;
    spot.depth = 0.9;
    const DefectMap map({spot}, cutting, 0.0, cutting.ArcLengthAtTurns(500.0));
    ASSERT_EQ(map.Crossings().size(), 1U);
    const DefectCrossing& c = map.Crossings().front();
    const double turns =
        (turns_from_axis - (cutting.StartRadius() / kPitchM)) + 0.3;
    const double centre = cutting.ArcLengthAtTurns(turns);
    const double half = 5e-6 * std::sqrt(1.0 - (0.2 * 0.2));
    EXPECT_NEAR(c.start_m, centre - half, 1e-12);
    EXPECT_NEAR(c.end_m, centre + half, 1e-12);
    EXPECT_NEAR(c.track_radius_m, track_radius, 1e-15);
    // The trajectory's radius there is the track's.
    EXPECT_NEAR(cutting.RadiusAt(cutting.TimeAtArcLength(centre)), track_radius,
                1e-12);
  }
}

// A defocused disc of radius R: every track within R crosses it on the
// chord the law of cosines gives, cos Δθ = (r_k² + r_c² − R²)/(2·r_k·r_c).
TEST(DefectMapTest, DefocusedCrossingsMatchTheLawOfCosines) {
  const CuttingTrajectory cutting = Trajectory(Clv());
  Defect disc;
  disc.kind = DefectKind::kDefocused;
  disc.radius_m = 56e-3;
  disc.angle_turns = 0.55;
  disc.length_m = 400e-6;
  disc.width_m = 400e-6;
  disc.depth = 0.8;
  const DefectMap map({disc}, cutting, 0.0, cutting.ArcLengthAtTurns(2000.0));
  EXPECT_NEAR(static_cast<double>(map.Crossings().size()), 400e-6 / kPitchM,
              1.0);
  for (const DefectCrossing& c : map.Crossings()) {
    const double r = c.track_radius_m;
    const double cosine =
        ((r * r) + (disc.radius_m * disc.radius_m) - (200e-6 * 200e-6)) /
        (2.0 * r * disc.radius_m);
    const double half = r * std::acos(cosine);
    EXPECT_NEAR(0.5 * (c.end_m - c.start_m), half, 2e-11);
  }
}

// A scratch at α to the track: on the track circle of radius r_k the
// centre line is met where r_k·cos(θ + α) = r_c·cos α, and the chord is
// w/sin(θ + α), clipped by the strip's ends.
TEST(DefectMapTest, ScratchCrossingsMatchTheClosedForm) {
  const CuttingTrajectory cutting = Trajectory(Cav());
  Defect scratch;
  scratch.kind = DefectKind::kScratch;
  scratch.radius_m = 60e-3;
  scratch.angle_turns = 0.1;
  scratch.length_m = 1e-3;
  scratch.width_m = 10e-6;
  scratch.angle_rad = 30.0 * std::numbers::pi / 180.0;
  scratch.depth = 1.0;
  const double turns_to = (61e-3 - cutting.StartRadius()) / kPitchM;
  const DefectMap map({scratch}, cutting, 0.0,
                      cutting.ArcLengthAtTurns(turns_to));
  // L·sin α / p tracks.
  EXPECT_NEAR(static_cast<double>(map.Crossings().size()), 1e-3 * 0.5 / kPitchM,
              8.0);
  const double alpha = scratch.angle_rad;
  std::size_t interior = 0;
  for (const DefectCrossing& c : map.Crossings()) {
    const double r = c.track_radius_m;
    const double theta =
        -std::acos(scratch.radius_m * std::cos(alpha) / r) - alpha;
    const double theta_other =
        std::acos(scratch.radius_m * std::cos(alpha) / r) - alpha;
    const double turns = ((r / kPitchM) - (cutting.StartRadius() / kPitchM));
    const double centre = cutting.ArcLengthAtTurns(turns);
    // The root near the strip.
    const double root =
        std::abs(theta) < std::abs(theta_other) ? theta : theta_other;
    const double s = r * root;
    const double half = 5e-6 / std::abs(std::sin(root + alpha));
    // Away from the strip's ends, the chord is the strip's whole width.
    if (std::abs(s) < 0.4e-3) {
      ++interior;
      EXPECT_NEAR(c.start_m, centre + s - half, 1e-9);
      EXPECT_NEAR(c.end_m, centre + s + half, 1e-9);
    }
  }
  EXPECT_GT(interior, 200U);
}

TEST(DefectMapTest, CrossingsInFindsEveryOverlappingCrossing) {
  DefectsConfig config = Spots(500.0);
  config.defocused.density_per_cm2 = 50.0;
  const CuttingTrajectory cutting = Trajectory(Cav());
  const DefectMap map(config, 0.40, cutting, 0.0,
                      cutting.ArcLengthAtTurns(300.0));
  for (const double from : {0.1, 3.0, 17.2, 40.0}) {
    const double to = from + 0.05;
    std::vector<DefectCrossing> expected;
    for (const DefectCrossing& c : map.Crossings()) {
      if (c.end_m >= from && c.start_m <= to) {
        expected.push_back(c);
      }
    }
    const std::vector<DefectCrossing> found = map.CrossingsIn(from, to);
    ASSERT_EQ(found.size(), expected.size()) << from;
    for (std::size_t i = 0; i < found.size(); ++i) {
      EXPECT_EQ(found[i].start_m, expected[i].start_m);
      EXPECT_EQ(found[i].defect, expected[i].defect);
    }
  }
}

TEST(DefectMapTest, FootprintAndLongestChordsFollowTheOptics) {
  // z·tan(asin(0.40/1.525)) = 0.27181·z (S9 note).
  EXPECT_NEAR(DefectFootprintRadiusM(1e-3, 0.40), 0.271812e-3, 1e-9);
  DefectsConfig config;
  config.scratches.count_per_side = 1.0;
  config.defocused.density_per_cm2 = 1.0;
  const LongestDefectChords chords = LongestDefectChordsFor(config, 0.40);
  EXPECT_DOUBLE_EQ(chords.spot_m, 50e-6);
  EXPECT_NEAR(chords.scratch_m, 20e-6 / std::sin(10.0 * std::numbers::pi / 180),
              1e-15);
  EXPECT_NEAR(chords.defocused_m,
              680e-6 + (2.0 * DefectFootprintRadiusM(1.2e-3, 0.40)), 1e-15);
  config.spots.density_per_cm2 = 0.0;
  EXPECT_EQ(LongestDefectChordsFor(config, 0.40).spot_m, 0.0);
}

TEST(DefectMapTest, SectorsKeepCellsAboutOneMillimetreLong) {
  EXPECT_EQ(DefectSectorCount(0), 4);
  EXPECT_EQ(DefectSectorCount(55), 349);
}

}  // namespace
}  // namespace ld_creator
