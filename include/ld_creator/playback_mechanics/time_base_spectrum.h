/*
 * File:        time_base_spectrum.h
 * Module:      playback_mechanics
 * Purpose:     The seeded lines of the time-base wander
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <vector>

#include "ld_creator/project/project_config.h"

namespace ld_creator {

// The number of sinusoids that carry the wander (register S10.wander).
inline constexpr int kWanderLineCount = 64;

// One sinusoid of the wander: a_i·sin(2π·(f_i·τ + θ_i)).
struct WanderLine {
  double hz;
  double amplitude_s;
  double phase_turns;
};

// The wander's lines (S10 note, "Time-base spectrum"): [low_hz, high_hz]
// split into kWanderLineCount bins equal in log f; in bin i the frequency
// is drawn uniformly between the bin's edges and the phase uniformly in
// [0, 1); the amplitudes follow √(f_i^−α·Δf_i) and are scaled so that
// Σ a_i²/2 = σ². The draws come from SplitMix64Mix of the seed and the
// draw's index, so the lines depend on nothing but the configuration, and
// the powers use the portable exp and log, so they are the same on every
// host. Empty when ns_rms is 0. Pure function.
std::vector<WanderLine> WanderLines(const TimeBaseWanderConfig& wander);

}  // namespace ld_creator
