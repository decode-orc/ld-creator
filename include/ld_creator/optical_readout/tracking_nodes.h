/*
 * File:        tracking_nodes.h
 * Module:      optical_readout
 * Purpose:     The readout's nodes for a spot off the track or out of focus
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>

#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// Register S11.tracking_nodes (S11 note, "Loss of tracking"): the readout
// is built at nodes of the spot's offset from the nearest track, every
// 1/32 of the pitch, and of its focus error, every 0.25 µm; a sample
// between two nodes is their photocurrents blended linearly.
inline constexpr double kOffsetNodesPerPitch = 32.0;
inline constexpr double kFocusNodeSpacingM = 0.25e-6;

// A uniform grid of node values: node i at first + i·spacing.
struct ReadoutNodeGrid {
  double first_m = 0.0;
  double spacing_m = 0.0;
  std::size_t count = 0;

  // The node below `value_m` and the weight of the one above it, so that
  // value = first + (node + weight)·spacing; clamped to the grid. With one
  // node, that node and weight 0.
  struct Place {
    std::size_t node = 0;
    double weight = 0.0;
  };
  [[nodiscard]] Place Locate(double value_m) const;
  [[nodiscard]] double ValueAt(std::size_t node) const {
    return first_m + (static_cast<double>(node) * spacing_m);
  }
};

// The grid of `spacing_m` through `anchor_m` that covers [low_m, high_m]
// (and the anchor). Pure function.
ReadoutNodeGrid MakeNodeGrid(double anchor_m, double low_m, double high_m,
                             double spacing_m);

// The largest focus error the readout renders (S11 note, "Loss of
// tracking"): the ±10 µm the static readout accepts (S10's
// focus_error_um range), and no more than where the defocused spot's
// geometric blur radius, Δz·tan(asin(NA/n)) in the substrate, reaches the
// track two pitches out, which the three tracks read do not include.
// Beyond it the readout gives no signal. Pure function.
inline constexpr double kFocusRenderLimitM = 10e-6;
double FocusSignalLimit(double pitch_m, double numerical_aperture);

// Whether the project's start-up has a span with no signal: a focus path
// that starts beyond FocusSignalLimit. Such a run writes the dropout truth
// (RF output, "The dropout truth"), so its resolved project records its
// hash. Pure function.
bool HasNoSignalSpan(const ProjectConfig& config);

// What the readout renders for one sample.
struct NodeSample {
  enum class Kind : std::uint8_t {
    // On the track and in focus: the static readout.
    kStatic,
    // Off the track: the offset nodes, about track `turn`.
    kOffset,
    // On the focus path within the limit: the focus nodes, about track 0.
    kFocus,
    // On the focus path beyond the limit: the mean level alone.
    kNoSignal,
  };
  Kind kind = Kind::kStatic;
  // The nearest track, in revolutions from the segment's.
  std::int64_t turn = 0;
  std::size_t node = 0;
  double weight = 0.0;
};

// The geometry the nodes stand for, and where a sample falls among them.
// Borrows the schedule. Immutable; safe to share between threads.
struct TrackingGeometry {
  const PlaybackSchedule* schedule = nullptr;
  double pitch_m = 0.0;
  // The static tracking offset δ and focus error, which hold on track.
  double static_offset_m = 0.0;
  double static_focus_m = 0.0;
  double focus_limit_m = 0.0;
  // Offsets from the nearest track, u − j·p, in [−p/2, p/2]; and focus
  // errors within ±focus_limit_m. Empty when not needed.
  ReadoutNodeGrid offset_grid;
  ReadoutNodeGrid focus_grid;

  // The sample at playback time `playback_time_s`: with u = δ + q(τ), the
  // nearest track j = round(u/p) and the node place of u − j·p; on the
  // focus path, the place of the static focus error plus Δz(τ). O(log N)
  // in the schedule's spans.
  [[nodiscard]] NodeSample Locate(double playback_time_s) const;
};

// The geometry for a project and its schedule (which must have tracking
// spans): the grids cover every offset and focus error the spans reach.
TrackingGeometry TrackingGeometryFor(const ProjectConfig& config,
                                     const PlaybackSchedule& schedule);

// The project with the spot at tracking offset `offset_m` or focus error
// `focus_m`: what a node's kernels are built from.
ProjectConfig OffsetNodeConfig(const ProjectConfig& config, double offset_m);
ProjectConfig FocusNodeConfig(const ProjectConfig& config, double focus_m);

}  // namespace ld_creator
