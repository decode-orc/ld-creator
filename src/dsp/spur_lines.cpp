/*
 * File:        spur_lines.cpp
 * Module:      dsp
 * Purpose:     Discrete lines (spurs) added to a sampled signal at real time
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/dsp/spur_lines.h"

#include <cmath>
#include <cstddef>

#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

constexpr double kDegreesPerTurn = 360.0;
constexpr double kDecibelsPerAmplitudeDecade = 20.0;
constexpr double kLnTen = 2.302585092994046;

}  // namespace

SpurLines::SpurLines(const std::vector<SpurLineSpec>& spurs,
                     double sample_rate_hz, double reference_amplitude) {
  lines_.reserve(spurs.size());
  for (const SpurLineSpec& spur : spurs) {
    lines_.push_back({.turns_per_sample = spur.frequency_hz / sample_rate_hz,
                      .phase_turns = spur.phase_deg / kDegreesPerTurn,
                      .amplitude = reference_amplitude *
                                   PortableExp(spur.level_db * kLnTen /
                                               kDecibelsPerAmplitudeDecade)});
  }
}

double SpurLines::At(std::int64_t sample_index) const {
  double sum = 0.0;
  const auto k = static_cast<double>(sample_index);
  for (const Line& line : lines_) {
    const double cycles = k * line.turns_per_sample;
    const double turns = (cycles - std::floor(cycles)) + line.phase_turns;
    sum += line.amplitude * CosTurns(turns);
  }
  return sum;
}

void SpurLines::Add(std::int64_t first_sample,
                    std::vector<double>* samples) const {
  if (lines_.empty()) {
    return;
  }
  for (std::size_t i = 0; i < samples->size(); ++i) {
    (*samples)[i] += At(first_sample + static_cast<std::int64_t>(i));
  }
}

}  // namespace ld_creator
