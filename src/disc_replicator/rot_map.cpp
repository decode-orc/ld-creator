/*
 * File:        rot_map.cpp
 * Module:      disc_replicator
 * Purpose:     S9: the disc's laser rot, the defect map's cells it covers
 *              and where the spiral runs through them
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/disc_replicator/rot_map.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/dsp/counter_noise.h"

namespace ld_creator {

namespace {

constexpr std::uint64_t kGolden = 0x9E3779B97F4A7C15ULL;
// The rot's class in the cell hash, after DefectMap's three kinds.
constexpr std::uint64_t kRotClass = 4;
constexpr int kMantissaShift = 11;
constexpr double kUnitScale = 1.0 / 9007199254740992.0;  // 2⁻⁵³
constexpr double kMetresPerMm = 1e-3;
constexpr double kBisectionToleranceM = 1e-9;
constexpr int kBisectionIterations = 64;

}  // namespace

RotMap::RotMap(const DefectsConfig& config, const CuttingTrajectory& cutting,
               double from_m, double to_m)
    : config_(config.rot.value_or(RotDefectsConfig{})),
      key_(SplitMix64Mix(static_cast<std::uint64_t>(config.seed))),
      pitch_m_(cutting.TrackPitch()),
      from_m_(from_m),
      to_m_(to_m) {
  if (!config.rot || !(to_m > from_m) || config_.coverage <= 0.0) {
    return;
  }
  if (config_.coverage >= 1.0) {
    spans_.push_back({.start_m = from_m, .end_m = to_m});
    return;
  }
  bool inside = RottedAt(cutting, from_m);
  double start_m = from_m;
  double previous_m = from_m;
  while (previous_m < to_m) {
    const double next_m = std::min(to_m, previous_m + kRotSampleStepM);
    const bool next = RottedAt(cutting, next_m);
    if (next != inside) {
      // The change lies in (previous, next]: bisect it.
      double low = previous_m;
      double high = next_m;
      for (int iteration = 0; iteration < kBisectionIterations &&
                              high - low > kBisectionToleranceM;
           ++iteration) {
        const double middle = 0.5 * (low + high);
        (RottedAt(cutting, middle) == inside ? low : high) = middle;
      }
      if (inside) {
        spans_.push_back({.start_m = start_m, .end_m = high});
      } else {
        start_m = high;
      }
      inside = next;
    }
    previous_m = next_m;
  }
  if (inside) {
    spans_.push_back({.start_m = start_m, .end_m = to_m});
  }
}

bool RotMap::Rotted(std::int64_t ring, std::int64_t sector) const {
  if (config_.coverage >= 1.0) {
    return true;
  }
  std::uint64_t h = SplitMix64Mix(key_ + (kRotClass * kGolden));
  h = SplitMix64Mix(h + (static_cast<std::uint64_t>(ring) * kGolden));
  h = SplitMix64Mix(h + (static_cast<std::uint64_t>(sector) * kGolden));
  const double u = static_cast<double>(h >> kMantissaShift) * kUnitScale;
  return u < config_.coverage;
}

bool RotMap::RottedAt(const CuttingTrajectory& cutting, double arc_m) const {
  const double radius =
      cutting.RadiusAt(cutting.TimeAtArcLength(std::max(0.0, arc_m)));
  const auto ring =
      static_cast<std::int64_t>(std::floor(radius / kDefectCellRadialM));
  const double turns = radius / pitch_m_;
  const double angle = turns - std::floor(turns);
  const std::int64_t sectors = DefectSectorCount(ring);
  const auto sector = std::min<std::int64_t>(
      sectors - 1, static_cast<std::int64_t>(
                       std::floor(angle * static_cast<double>(sectors))));
  return Rotted(ring, sector);
}

bool RotMap::Contains(double arc_m) const {
  const auto after = std::upper_bound(
      spans_.begin(), spans_.end(), arc_m,
      [](double value, const RotSpan& span) { return value < span.start_m; });
  if (after == spans_.begin()) {
    return false;
  }
  return arc_m < std::prev(after)->end_m;
}

double RotMap::CnrDbAt(double radius_m) const {
  return config_.cnr_db + (config_.cnr_db_per_mm *
                           ((radius_m / kMetresPerMm) - kRotReferenceRadiusMm));
}

double RotMap::LossDbAt(double radius_m) const {
  return std::max(0.0, config_.loss_db + (config_.loss_db_per_mm *
                                          ((radius_m / kMetresPerMm) -
                                           kRotReferenceRadiusMm)));
}

}  // namespace ld_creator
