/*
 * File:        spur_lines.h
 * Module:      dsp
 * Purpose:     Discrete lines (spurs) added to a sampled signal at real time
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <vector>

namespace ld_creator {

// One line: frequency, power in dB over the reference amplitude's, and
// phase at t = 0.
struct SpurLineSpec {
  double frequency_hz = 0.0;
  double level_db = 0.0;
  double phase_deg = 0.0;
};

// A set of lines (signal-loss plan D6; S12 and S13 notes, "Spurs"):
//   s[k] = Σ_i a_i·cos(2π·(frac(k·f_i/F) + φ_i/360)),
// at sample index k of a signal sampled at F, so t = k/F is real time
// (never the disc's: a player's clock does not follow the spindle), with
// a_i = `reference_amplitude`·10^(level_db/20).
//
// The phase is reduced to [0, 1) turns from the index alone: k·f/F is
// below 2³¹ turns over any run, so its fraction is exact to 10⁻⁶ turns.
// Depends only on (k, lines), never on block size or thread count.
// Immutable; safe to share between threads.
class SpurLines {
 public:
  SpurLines(const std::vector<SpurLineSpec>& spurs, double sample_rate_hz,
            double reference_amplitude);

  [[nodiscard]] bool Empty() const { return lines_.empty(); }
  // s[k]. O(lines).
  [[nodiscard]] double At(std::int64_t sample_index) const;
  // samples[i] += s[first_sample + i] for every i. O(lines) per sample.
  void Add(std::int64_t first_sample, std::vector<double>* samples) const;

 private:
  struct Line {
    double turns_per_sample = 0.0;
    double phase_turns = 0.0;
    double amplitude = 0.0;
  };
  std::vector<Line> lines_;
};

}  // namespace ld_creator
