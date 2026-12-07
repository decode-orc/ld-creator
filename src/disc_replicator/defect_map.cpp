/*
 * File:        defect_map.cpp
 * Module:      disc_replicator
 * Purpose:     S9: the disc's defects in disc space and where the spiral
 *              crosses them
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/disc_replicator/defect_map.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "ld_creator/dsp/counter_noise.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/optical_readout/readout_optics.h"

namespace ld_creator {

namespace {

constexpr double kMetresPerUm = 1e-6;
constexpr double kMetresPerMm = 1e-3;
constexpr double kSquareMetresPerSquareCm = 1e-4;
constexpr double kRadiansPerDegree = std::numbers::pi / 180.0;

// The SplitMix64 increment (Steele, Lea & Flood 2014).
constexpr std::uint64_t kGolden = 0x9E3779B97F4A7C15ULL;
// 2⁻⁵³: a 53-bit integer to [0, 1).
constexpr double kUnitScale = 1.0 / 9007199254740992.0;
constexpr int kMantissaShift = 11;

// Draws per defect; each has its own slot, so adding a draw to one class
// never moves another's.
enum DrawSlot : std::uint64_t {
  kRadiusSlot,
  kAngleSlot,
  kSizeSlot,
  kRatioSlot,
  kDepthSlot,
  kLossSlot,
  kScratchAngleSlot,
  kScratchSignSlot,
  kDistanceSlot,
  kSlotCount,
};

// Poisson inversion stops here: the mean's tail beyond it is below 1e-30
// for every mean the validator allows.
constexpr std::int64_t kPoissonTailFactor = 10;
constexpr std::int64_t kPoissonTailOffset = 100;

// Bisection steps for the exp_sqrt law and the scratch roots: 2⁻⁶⁴ of the
// interval.
constexpr int kBisectionSteps = 64;
// Intervals on which a scratch's signed distance is sampled for roots.
constexpr int kScratchRootIntervals = 64;
// The search for a scratch's crossings extends this far beyond its
// half-length plus width, relatively.
constexpr double kScratchSearchMargin = 1.01;

double PortableAsin(double y) {
  if (y >= 1.0) {
    return 0.5 * std::numbers::pi;
  }
  if (y <= -1.0) {
    return -0.5 * std::numbers::pi;
  }
  return PortableAtan(y / std::sqrt((1.0 - y) * (1.0 + y)));
}

double Uniform(std::uint64_t key, DefectKind kind, std::int64_t ring,
               std::int64_t sector, std::int64_t index, std::uint64_t slot) {
  std::uint64_t h =
      SplitMix64Mix(key + (static_cast<std::uint64_t>(kind) + 1) * kGolden);
  h = SplitMix64Mix(h + static_cast<std::uint64_t>(ring) * kGolden);
  h = SplitMix64Mix(h + static_cast<std::uint64_t>(sector) * kGolden);
  h = SplitMix64Mix(
      h + ((static_cast<std::uint64_t>(index) * kSlotCount) + slot) * kGolden);
  return static_cast<double>(h >> kMantissaShift) * kUnitScale;
}

double Draw(DefectRange range, double u) {
  return range.low + (u * (range.high - range.low));
}

// A Poisson count with mean `mean`, by inversion of `u`.
std::int64_t PoissonCount(double mean, double u) {
  if (mean <= 0.0) {
    return 0;
  }
  double probability = PortableExp(-mean);
  double cumulative = probability;
  std::int64_t count = 0;
  const std::int64_t limit =
      (kPoissonTailFactor * static_cast<std::int64_t>(std::ceil(mean))) +
      kPoissonTailOffset;
  while (u > cumulative && count < limit) {
    ++count;
    probability *= mean / static_cast<double>(count);
    cumulative += probability;
  }
  return count;
}

// (1 + b·y)·e^(−b·y), y = √x: proportional to the exp_sqrt law's tail
// ∫ₓ^∞ e^(−b√t) dt = (2/b²)(1 + b√x)e^(−b√x).
double ExpSqrtTail(double b, double y) {
  return (1.0 + (b * y)) * PortableExp(-b * y);
}

// The spot's length in µm from the size law truncated to [min, max].
double SpotLengthUm(const SpotDefectsConfig& spots, double u) {
  const double low = spots.size_min_um;
  const double high = spots.size_max_um;
  const double b = spots.size_b_per_um;
  switch (spots.size_law) {
    case DefectSizeLaw::kExponential: {
      // F(x) = (1 − e^(−b(x − low))) / (1 − e^(−b(high − low))).
      const double mass = -PortableExpm1(-b * (high - low));
      return low - (PortableLog(1.0 - (u * mass)) / b);
    }
    case DefectSizeLaw::kInverseSquare:
      // F(x) = (1/low − 1/x) / (1/low − 1/high).
      return 1.0 / ((1.0 / low) - (u * ((1.0 / low) - (1.0 / high))));
    case DefectSizeLaw::kExpSqrt: {
      const double y_low = std::sqrt(low);
      const double y_high = std::sqrt(high);
      const double tail_low = ExpSqrtTail(b, y_low);
      const double target =
          tail_low - (u * (tail_low - ExpSqrtTail(b, y_high)));
      double a = y_low;
      double c = y_high;
      for (int step = 0; step < kBisectionSteps; ++step) {
        const double mid = 0.5 * (a + c);
        if (ExpSqrtTail(b, mid) > target) {
          a = mid;
        } else {
          c = mid;
        }
      }
      const double y = 0.5 * (a + c);
      return y * y;
    }
  }
  return low;
}

}  // namespace

double DefectFootprintRadiusM(double distance_m, double numerical_aperture) {
  // tan(asin(s)) = s/√(1 − s²), s = NA/n: the marginal ray's slope in the
  // substrate.
  const double sine = numerical_aperture / kSubstrateIndex;
  return distance_m * sine / std::sqrt((1.0 - sine) * (1.0 + sine));
}

LongestDefectChords LongestDefectChordsFor(const DefectsConfig& config,
                                           double numerical_aperture) {
  LongestDefectChords chords;
  if (config.spots.density_per_cm2 > 0.0) {
    chords.spot_m = config.spots.size_max_um * kMetresPerUm;
  }
  if (config.scratches.count_per_side > 0.0) {
    const double sine =
        SinCosRadians(config.scratches.angle_deg.low * kRadiansPerDegree).sin;
    chords.scratch_m = config.scratches.width_um.high * kMetresPerUm / sine;
  }
  if (config.defocused.density_per_cm2 > 0.0) {
    chords.defocused_m =
        (config.defocused.diameter_um.high * kMetresPerUm) +
        (2.0 * DefectFootprintRadiusM(
                   config.defocused.distance_mm.high * kMetresPerMm,
                   numerical_aperture));
  }
  return chords;
}

std::int64_t DefectSectorCount(std::int64_t ring) {
  const double middle = (static_cast<double>(ring) + 0.5) * kDefectCellRadialM;
  return std::max<std::int64_t>(
      1, static_cast<std::int64_t>(
             std::ceil(2.0 * std::numbers::pi * middle / kDefectCellArcM)));
}

DefectMap::DefectMap(const DefectsConfig& config, double numerical_aperture,
                     const CuttingTrajectory& cutting, double from_m,
                     double to_m)
    : numerical_aperture_(numerical_aperture),
      key_(SplitMix64Mix(static_cast<std::uint64_t>(config.seed))) {
  const double pitch = cutting.TrackPitch();
  const auto radius_at = [&cutting, pitch](double arc_m) {
    return cutting.StartRadius() +
           (pitch * cutting.TurnsAt(cutting.TimeAtArcLength(arc_m)));
  };
  const LongestDefectChords chords =
      LongestDefectChordsFor(config, numerical_aperture);
  double reach = 0.5 * std::max(chords.spot_m, chords.defocused_m);
  if (config.scratches.count_per_side > 0.0) {
    reach =
        std::max(reach, (0.5 * config.scratches.length_mm.high * kMetresPerMm) +
                            (config.scratches.width_um.high * kMetresPerUm));
  }
  const double inner = std::max(0.0, radius_at(from_m) - reach);
  const double outer = radius_at(to_m) + reach;
  first_ring_ =
      static_cast<std::int64_t>(std::floor(inner / kDefectCellRadialM));
  last_ring_ =
      static_cast<std::int64_t>(std::floor(outer / kDefectCellRadialM));
  for (std::int64_t ring = first_ring_; ring <= last_ring_; ++ring) {
    DrawRing(config, ring);
  }
  CrossAll(cutting, from_m, to_m);
}

DefectMap::DefectMap(std::vector<Defect> defects,
                     const CuttingTrajectory& cutting, double from_m,
                     double to_m)
    : defects_(std::move(defects)) {
  CrossAll(cutting, from_m, to_m);
}

void DefectMap::CrossAll(const CuttingTrajectory& cutting, double from_m,
                         double to_m) {
  for (std::size_t defect = 0; defect < defects_.size(); ++defect) {
    Cross(cutting, defect, from_m, to_m);
  }
  std::sort(crossings_.begin(), crossings_.end(),
            [](const DefectCrossing& a, const DefectCrossing& b) {
              return a.start_m < b.start_m ||
                     (a.start_m == b.start_m && a.defect < b.defect);
            });
  reach_end_m_.reserve(crossings_.size());
  double reach_end = -std::numeric_limits<double>::infinity();
  for (const DefectCrossing& crossing : crossings_) {
    reach_end = std::max(reach_end, crossing.end_m);
    reach_end_m_.push_back(reach_end);
  }
}

void DefectMap::DrawRing(const DefectsConfig& config, std::int64_t ring) {
  const double r1 = static_cast<double>(ring) * kDefectCellRadialM;
  const double r2 = r1 + kDefectCellRadialM;
  const double middle = 0.5 * (r1 + r2);
  const std::int64_t sectors = DefectSectorCount(ring);
  const double cell_area =
      std::numbers::pi * ((r2 * r2) - (r1 * r1)) / static_cast<double>(sectors);
  const double programme_area =
      std::numbers::pi * ((kDefectProgrammeOuterM * kDefectProgrammeOuterM) -
                          (kDefectProgrammeInnerM * kDefectProgrammeInnerM));
  const bool in_programme =
      middle >= kDefectProgrammeInnerM && middle <= kDefectProgrammeOuterM;

  const double spot_mean =
      config.spots.density_per_cm2 / kSquareMetresPerSquareCm * cell_area;
  const double scratch_mean = in_programme ? config.scratches.count_per_side *
                                                 cell_area / programme_area
                                           : 0.0;
  const double defocused_mean =
      config.defocused.density_per_cm2 / kSquareMetresPerSquareCm * cell_area;

  for (const DefectKind kind :
       {DefectKind::kSpot, DefectKind::kScratch, DefectKind::kDefocused}) {
    const double mean = kind == DefectKind::kSpot      ? spot_mean
                        : kind == DefectKind::kScratch ? scratch_mean
                                                       : defocused_mean;
    if (mean <= 0.0) {
      continue;
    }
    for (std::int64_t sector = 0; sector < sectors; ++sector) {
      // Index 0 draws the count; defect j uses index j + 1.
      const std::int64_t count =
          PoissonCount(mean, Uniform(key_, kind, ring, sector, 0, kRadiusSlot));
      for (std::int64_t j = 0; j < count; ++j) {
        const auto u = [&](std::uint64_t slot) {
          return Uniform(key_, kind, ring, sector, j + 1, slot);
        };
        Defect defect;
        defect.kind = kind;
        defect.ring = ring;
        defect.sector = sector;
        defect.index = j;
        defect.radius_m =
            std::sqrt((r1 * r1) + (u(kRadiusSlot) * ((r2 * r2) - (r1 * r1))));
        defect.angle_turns = (static_cast<double>(sector) + u(kAngleSlot)) /
                             static_cast<double>(sectors);
        switch (kind) {
          case DefectKind::kSpot: {
            const SpotDefectsConfig& spots = config.spots;
            defect.length_m = SpotLengthUm(spots, u(kSizeSlot)) * kMetresPerUm;
            defect.width_m =
                defect.length_m * Draw(spots.aspect_ratio, u(kRatioSlot));
            defect.depth = Draw(spots.depth, u(kDepthSlot));
            defect.loss = u(kLossSlot) < spots.modulation_share
                              ? DefectLoss::kModulation
                              : DefectLoss::kReflectivity;
            break;
          }
          case DefectKind::kScratch: {
            const ScratchDefectsConfig& scratches = config.scratches;
            defect.length_m =
                Draw(scratches.length_mm, u(kSizeSlot)) * kMetresPerMm;
            defect.width_m =
                Draw(scratches.width_um, u(kRatioSlot)) * kMetresPerUm;
            const double angle =
                Draw(scratches.angle_deg, u(kScratchAngleSlot)) *
                kRadiansPerDegree;
            defect.angle_rad = u(kScratchSignSlot) < 0.5 ? angle : -angle;
            defect.depth = Draw(scratches.depth, u(kDepthSlot));
            defect.loss = u(kLossSlot) < scratches.modulation_share
                              ? DefectLoss::kModulation
                              : DefectLoss::kReflectivity;
            break;
          }
          case DefectKind::kDefocused: {
            const DefocusedDefectsConfig& defocused = config.defocused;
            defect.length_m =
                Draw(defocused.diameter_um, u(kSizeSlot)) * kMetresPerUm;
            defect.width_m = defect.length_m;
            defect.distance_m =
                Draw(defocused.distance_mm, u(kDistanceSlot)) * kMetresPerMm;
            defect.footprint_radius_m =
                DefectFootprintRadiusM(defect.distance_m, numerical_aperture_);
            defect.depth = Draw(defocused.depth, u(kDepthSlot));
            break;
          }
        }
        defects_.push_back(defect);
      }
    }
  }
}

void DefectMap::Cross(const CuttingTrajectory& cutting, std::size_t index,
                      double from_m, double to_m) {
  const Defect& defect = defects_[index];
  const double pitch = cutting.TrackPitch();
  const double r_c = defect.radius_m;
  const double half_length = 0.5 * defect.length_m;
  const double half_width = 0.5 * defect.width_m;

  // The radii of the tracks that can meet it, and how far along the track
  // a crossing can reach from the defect's angle.
  double inner = r_c - half_width;
  double outer = r_c + half_width;
  double along = half_length;
  const SinCosValue angle = SinCosRadians(defect.angle_rad);
  if (defect.kind == DefectKind::kDefocused) {
    inner = r_c - half_length;
    outer = r_c + half_length;
  } else if (defect.kind == DefectKind::kScratch) {
    // The strip's corners, in the frame (t along the track, r outward) at
    // its centre, and its centre line's closest approach to the disc
    // centre, which lies on the strip when |r_c·sin α| ≤ L/2.
    inner = std::numeric_limits<double>::infinity();
    outer = 0.0;
    for (const double sl : {-half_length, half_length}) {
      for (const double sw : {-half_width, half_width}) {
        const double t = (sl * angle.cos) - (sw * angle.sin);
        const double r = r_c + (sl * angle.sin) + (sw * angle.cos);
        const double radius = std::sqrt((t * t) + (r * r));
        inner = std::min(inner, radius);
        outer = std::max(outer, radius);
      }
    }
    if (std::abs(r_c * angle.sin) <= half_length) {
      inner = std::min(inner, (r_c * std::abs(angle.cos)) - half_width);
    }
    along = kScratchSearchMargin * (half_length + defect.width_m);
  }

  const double turn_offset = cutting.StartRadius() / pitch;
  const auto first = static_cast<std::int64_t>(
      std::ceil((inner / pitch) - defect.angle_turns));
  const auto last = static_cast<std::int64_t>(
      std::floor((outer / pitch) - defect.angle_turns));
  for (std::int64_t k = first; k <= last; ++k) {
    const double r_k = pitch * (static_cast<double>(k) + defect.angle_turns);
    const double turns =
        (static_cast<double>(k) - turn_offset) + defect.angle_turns;
    const double centre = cutting.ArcLengthAtTurns(turns);
    if (centre + along < from_m || centre - along > to_m) {
      continue;
    }
    const auto add = [&](double s_a, double s_b) {
      if (s_b > s_a && centre + s_b >= from_m && centre + s_a <= to_m) {
        crossings_.push_back({.start_m = centre + s_a,
                              .end_m = centre + s_b,
                              .track_radius_m = r_k,
                              .defect = index});
      }
    };
    const double v = r_k - r_c;
    switch (defect.kind) {
      case DefectKind::kSpot: {
        if (std::abs(v) < half_width) {
          const double ratio = v / half_width;
          const double half =
              half_length * std::sqrt((1.0 - ratio) * (1.0 + ratio));
          add(-half, half);
        }
        break;
      }
      case DefectKind::kDefocused: {
        const double radius = half_length;
        if (std::abs(v) < radius) {
          const double sine =
              std::sqrt((radius - v) * (radius + v) / (4.0 * r_k * r_c));
          const double half = r_k * 2.0 * PortableAsin(sine);
          add(-half, half);
        }
        break;
      }
      case DefectKind::kScratch: {
        // P(s) = (r_k·sin(s/r_k), r_k·cos(s/r_k) − r_c); the signed
        // distance from the centre line f = P·n, n = (−sin α, cos α), and
        // the position along it g = P·d, d = (cos α, sin α).
        const auto point = [&](double s) {
          const SinCosValue phase = SinCosRadians(s / r_k);
          return std::pair<double, double>(r_k * phase.sin,
                                           (r_k * phase.cos) - r_c);
        };
        const auto distance = [&](double s) {
          const auto [t, r] = point(s);
          return (-t * angle.sin) + (r * angle.cos);
        };
        const double step = 2.0 * along / kScratchRootIntervals;
        double s0 = -along;
        double f0 = distance(s0);
        for (int interval = 0; interval < kScratchRootIntervals; ++interval) {
          const double s1 = -along + (step * (interval + 1));
          const double f1 = distance(s1);
          if ((f0 < 0.0) != (f1 < 0.0)) {
            double a = s0;
            double c = s1;
            const bool rising = f0 < 0.0;
            for (int bisect = 0; bisect < kBisectionSteps; ++bisect) {
              const double mid = 0.5 * (a + c);
              if ((distance(mid) < 0.0) == rising) {
                a = mid;
              } else {
                c = mid;
              }
            }
            const double root = 0.5 * (a + c);
            const SinCosValue phase = SinCosRadians(root / r_k);
            // The track's tangent at the root.
            const double tangent_t = phase.cos;
            const double tangent_r = -phase.sin;
            const double across =
                (-tangent_t * angle.sin) + (tangent_r * angle.cos);
            const double lengthwise =
                (tangent_t * angle.cos) + (tangent_r * angle.sin);
            const auto [t, r] = point(root);
            const double position = (t * angle.cos) + (r * angle.sin);
            double s_a = root - (half_width / std::abs(across));
            double s_b = root + (half_width / std::abs(across));
            if (lengthwise != 0.0) {
              const double e1 = root + ((-half_length - position) / lengthwise);
              const double e2 = root + ((half_length - position) / lengthwise);
              s_a = std::max(s_a, std::min(e1, e2));
              s_b = std::min(s_b, std::max(e1, e2));
            } else if (std::abs(position) > half_length) {
              s_b = s_a;
            }
            add(s_a, s_b);
          }
          s0 = s1;
          f0 = f1;
        }
        break;
      }
    }
  }
}

std::vector<DefectCrossing> DefectMap::CrossingsIn(double from_m,
                                                   double to_m) const {
  std::vector<DefectCrossing> found;
  auto end = std::upper_bound(
      crossings_.begin(), crossings_.end(), to_m,
      [](double value, const DefectCrossing& c) { return value < c.start_m; });
  for (auto i = static_cast<std::ptrdiff_t>(end - crossings_.begin()) - 1;
       i >= 0 && reach_end_m_[static_cast<std::size_t>(i)] >= from_m; --i) {
    const DefectCrossing& crossing = crossings_[static_cast<std::size_t>(i)];
    if (crossing.end_m >= from_m) {
      found.push_back(crossing);
    }
  }
  std::reverse(found.begin(), found.end());
  return found;
}

}  // namespace ld_creator
