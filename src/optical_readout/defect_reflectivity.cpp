/*
 * File:        defect_reflectivity.cpp
 * Module:      optical_readout
 * Purpose:     S11: the reflectivity loss of the disc's defects along the
 *              spiral
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/defect_reflectivity.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/optical_readout/readout_kernel.h"

namespace ld_creator {

namespace {

// F(u) for the footprint disc of radius R projected on the track.
double FootprintEdge(double u, double radius) {
  const double x = std::clamp(u / radius, -1.0, 1.0);
  const double root = std::sqrt((1.0 - x) * (1.0 + x));
  // asin x = atan(x/√(1 − x²)), ±π/2 at the ends.
  const double arcsine = root == 0.0 ? std::copysign(0.5 * std::numbers::pi, x)
                                     : PortableAtan(x / root);
  return 0.5 + (((x * root) + arcsine) / std::numbers::pi);
}

}  // namespace

DefectReflectivity::DefectReflectivity(const DefectMap& map,
                                       double numerical_aperture,
                                       double rim_intensity)
    : spread_(MakeReadoutEdgeResponse(numerical_aperture, rim_intensity)),
      inverse_mass_(1.0 / spread_.Mass()) {
  const std::vector<Defect>& defects = map.Defects();
  for (const DefectCrossing& crossing : map.Crossings()) {
    const Defect& defect = defects[crossing.defect];
    if (defect.loss != DefectLoss::kReflectivity) {
      continue;
    }
    const double reach = defect.kind == DefectKind::kDefocused
                             ? defect.footprint_radius_m
                             : spread_.HalfWidth();
    entries_.push_back(
        {.reach_start_m = crossing.start_m - reach,
         .reach_end_m = crossing.end_m + reach,
         .start_m = crossing.start_m,
         .end_m = crossing.end_m,
         .depth = defect.depth,
         .footprint_radius_m = defect.kind == DefectKind::kDefocused
                                   ? defect.footprint_radius_m
                                   : 0.0});
  }
  std::sort(entries_.begin(), entries_.end(),
            [](const Entry& a, const Entry& b) {
              return a.reach_start_m < b.reach_start_m;
            });
  double running = -std::numeric_limits<double>::infinity();
  running_end_m_.reserve(entries_.size());
  for (const Entry& entry : entries_) {
    running = std::max(running, entry.reach_end_m);
    running_end_m_.push_back(running);
  }
}

double DefectReflectivity::Weight(const Entry& entry, double arc_m) const {
  if (entry.footprint_radius_m > 0.0) {
    return FootprintEdge(arc_m - entry.start_m, entry.footprint_radius_m) -
           FootprintEdge(arc_m - entry.end_m, entry.footprint_radius_m);
  }
  return (spread_(arc_m - entry.start_m) - spread_(arc_m - entry.end_m)) *
         inverse_mass_;
}

void DefectReflectivity::AddRot(const RotMap& rot,
                                const CuttingTrajectory& cutting) {
  if (!rot.HasLoss()) {
    return;
  }
  rot_ = &rot;
  const auto steps = static_cast<std::size_t>(
                         std::ceil((rot.ToM() - rot.FromM()) / kRotLossStepM)) +
                     1;
  rot_delta_.resize(steps);
  for (std::size_t i = 0; i < steps; ++i) {
    const double arc =
        std::max(0.0, rot.FromM() + (static_cast<double>(i) * kRotLossStepM));
    const double radius = cutting.RadiusAt(cutting.TimeAtArcLength(arc));
    constexpr double kDecibelsPerAmplitudeDecade = 20.0;
    constexpr double kLnTen = 2.302585092994046;
    rot_delta_[i] = -PortableExpm1(-rot.LossDbAt(radius) * kLnTen /
                                   kDecibelsPerAmplitudeDecade);
  }
}

double DefectReflectivity::RotKept(double arc_m) const {
  const std::vector<RotSpan>& spans = rot_->Spans();
  const double reach = spread_.HalfWidth();
  // The first span ending after arc_m − reach.
  auto span = std::upper_bound(
      spans.begin(), spans.end(), arc_m - reach,
      [](double value, const RotSpan& s) { return value < s.end_m; });
  double weight = 0.0;
  for (; span != spans.end() && span->start_m - reach < arc_m; ++span) {
    weight += (spread_(arc_m - span->start_m) - spread_(arc_m - span->end_m)) *
              inverse_mass_;
  }
  if (weight <= 0.0) {
    return 1.0;
  }
  const std::size_t last = rot_delta_.size() - 1;
  const double position = std::clamp((arc_m - rot_->FromM()) / kRotLossStepM,
                                     0.0, static_cast<double>(last));
  const std::size_t low = std::min(static_cast<std::size_t>(position), last);
  const std::size_t high = std::min(low + 1, last);
  const double fraction = position - static_cast<double>(low);
  const double delta =
      rot_delta_[low] + (fraction * (rot_delta_[high] - rot_delta_[low]));
  return 1.0 - (delta * std::min(1.0, weight));
}

double DefectReflectivity::At(double arc_m) const {
  const auto end = std::upper_bound(
      entries_.begin(), entries_.end(), arc_m,
      [](double value, const Entry& e) { return value < e.reach_start_m; });
  double kept = rot_ == nullptr ? 1.0 : RotKept(arc_m);
  for (auto i = static_cast<std::ptrdiff_t>(end - entries_.begin()) - 1;
       i >= 0 && running_end_m_[static_cast<std::size_t>(i)] > arc_m; --i) {
    const Entry& entry = entries_[static_cast<std::size_t>(i)];
    if (entry.reach_end_m > arc_m) {
      kept *= 1.0 - (entry.depth * Weight(entry, arc_m));
    }
  }
  return kept;
}

}  // namespace ld_creator
