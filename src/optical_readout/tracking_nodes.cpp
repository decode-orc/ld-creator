/*
 * File:        tracking_nodes.cpp
 * Module:      optical_readout
 * Purpose:     The readout's nodes for a spot off the track or out of focus
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/tracking_nodes.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <optional>

#include "ld_creator/optical_readout/readout_optics.h"

namespace ld_creator {

namespace {

constexpr double kMetresPerUm = 1e-6;
constexpr double kHalf = 0.5;

}  // namespace

ReadoutNodeGrid::Place ReadoutNodeGrid::Locate(double value_m) const {
  if (count < 2) {
    return {};
  }
  const double last = static_cast<double>(count - 1);
  const double position =
      std::clamp((value_m - first_m) / spacing_m, 0.0, last);
  auto node = static_cast<std::size_t>(position);
  if (node >= count - 1) {
    node = count - 2;
  }
  return {.node = node, .weight = position - static_cast<double>(node)};
}

ReadoutNodeGrid MakeNodeGrid(double anchor_m, double low_m, double high_m,
                             double spacing_m) {
  assert(spacing_m > 0.0);
  const double low = std::min(low_m, anchor_m);
  const double high = std::max(high_m, anchor_m);
  const auto below =
      static_cast<std::int64_t>(std::floor((low - anchor_m) / spacing_m));
  const auto above =
      static_cast<std::int64_t>(std::ceil((high - anchor_m) / spacing_m));
  return {.first_m = anchor_m + (static_cast<double>(below) * spacing_m),
          .spacing_m = spacing_m,
          .count = static_cast<std::size_t>(above - below + 1)};
}

double FocusSignalLimit(double pitch_m, double numerical_aperture) {
  // The marginal ray in the substrate: sin θ = NA/n.
  const double sine = numerical_aperture / kSubstrateIndex;
  const double tangent = sine / std::sqrt(1.0 - (sine * sine));
  constexpr double kPitchesHeld = 2.0;
  return std::min(kFocusRenderLimitM, kPitchesHeld * pitch_m / tangent);
}

bool HasNoSignalSpan(const ProjectConfig& config) {
  const std::optional<PlaybackConfig>& playback =
      config.playback_mechanics.playback;
  if (!playback || !playback->start_up ||
      playback->start_up->focus_start_um == 0.0 ||
      !(playback->start_up->focus_rate_um_per_ms > 0.0)) {
    return false;
  }
  const double limit_m =
      FocusSignalLimit(config.disc_cutter.track_pitch_um * kMetresPerUm,
                       config.optical_readout.numerical_aperture);
  return std::abs((config.playback_mechanics.focus_error_um +
                   playback->start_up->focus_start_um) *
                  kMetresPerUm) > limit_m;
}

NodeSample TrackingGeometry::Locate(double playback_time_s) const {
  const TrackingState state = schedule->TrackingStateAt(playback_time_s);
  if (!state.disturbed) {
    return {};
  }
  if (state.focus_path) {
    const double focus = static_focus_m + state.focus_m;
    if (std::abs(focus) > focus_limit_m) {
      return {.kind = NodeSample::Kind::kNoSignal};
    }
    const ReadoutNodeGrid::Place place = focus_grid.Locate(focus);
    return {.kind = NodeSample::Kind::kFocus,
            .node = place.node,
            .weight = place.weight};
  }
  const double offset = static_offset_m + state.offset_m;
  const auto turn = static_cast<std::int64_t>(std::llround(offset / pitch_m));
  const ReadoutNodeGrid::Place place =
      offset_grid.Locate(offset - (static_cast<double>(turn) * pitch_m));
  return {.kind = NodeSample::Kind::kOffset,
          .turn = turn,
          .node = place.node,
          .weight = place.weight};
}

TrackingGeometry TrackingGeometryFor(const ProjectConfig& config,
                                     const PlaybackSchedule& schedule) {
  const double pitch = config.disc_cutter.track_pitch_um * kMetresPerUm;
  TrackingGeometry geometry{
      .schedule = &schedule,
      .pitch_m = pitch,
      .static_offset_m =
          config.playback_mechanics.tracking_offset_um * kMetresPerUm,
      .static_focus_m = config.playback_mechanics.focus_error_um * kMetresPerUm,
      .focus_limit_m =
          FocusSignalLimit(pitch, config.optical_readout.numerical_aperture)};
  bool offsets = false;
  bool focus = false;
  for (const TrackingSpan& span : schedule.TrackingSpans()) {
    (span.kind == TrackingSpanKind::kFocus ? focus : offsets) = true;
  }
  if (offsets) {
    // u − j·p over the offsets the spans reach: within one track's half
    // pitch when they stay near one track, the whole pitch otherwise.
    const double low = geometry.static_offset_m + schedule.LowestOffset();
    const double high = geometry.static_offset_m + schedule.HighestOffset();
    const double low_turn = std::round(low / pitch);
    const double half = kHalf * pitch;
    const bool one_track = low_turn == std::round(high / pitch);
    geometry.offset_grid = MakeNodeGrid(
        geometry.static_offset_m, one_track ? low - (low_turn * pitch) : -half,
        one_track ? high - (low_turn * pitch) : half,
        pitch / kOffsetNodesPerPitch);
  }
  if (focus) {
    const double reach = schedule.LargestFocusOffset();
    geometry.focus_grid = MakeNodeGrid(
        geometry.static_focus_m,
        std::max(geometry.static_focus_m - reach, -geometry.focus_limit_m),
        std::min(geometry.static_focus_m + reach, geometry.focus_limit_m),
        kFocusNodeSpacingM);
  }
  return geometry;
}

ProjectConfig OffsetNodeConfig(const ProjectConfig& config, double offset_m) {
  ProjectConfig node = config;
  node.playback_mechanics.tracking_offset_um = offset_m / kMetresPerUm;
  return node;
}

ProjectConfig FocusNodeConfig(const ProjectConfig& config, double focus_m) {
  ProjectConfig node = config;
  node.playback_mechanics.focus_error_um = focus_m / kMetresPerUm;
  return node;
}

}  // namespace ld_creator
