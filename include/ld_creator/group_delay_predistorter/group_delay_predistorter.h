/*
 * File:        group_delay_predistorter.h
 * Module:      group_delay_predistorter
 * Purpose:     S3: IEC 60857 9.1.7 and IEC 60856 9.1.6 group-delay
 *              pre-distortion of the video
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <vector>

#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/project/project_config.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// The filter's design parameters, which depend on the standard's 4fsc and
// video band (S3 note; registers S3.filter_taps, S3.design_band):
//
// - taps at 4fsc spacing: NTSC 48 (3.28 µs), the shortest length whose
//   delay at every §9.1.7 table frequency is inside the middle third of its
//   tolerance; PAL 58, the same span at PAL's shorter 4fsc period (3.21 µs);
// - the least-squares band, 0.95 × 2fsc: NTSC 0–6.8 MHz, PAL 0–8.4 MHz;
// - the band of full weight: the table's range, and on PAL up to the
//   5.5 MHz video band, which extends past the last table point (4.8 MHz).
//   NTSC's video band ends at its last table point (4.2 MHz), so its flat
//   band is the table's range alone. Above it the target holds the last
//   delay with weight 0.1.
struct GroupDelayDesign {
  int taps = 0;
  double band_hz = 0.0;
  // Full weight up to the larger of this and the table's last frequency;
  // 0 for the table's range alone.
  double flat_band_hz = 0.0;
};
GroupDelayDesign GroupDelayDesignFor(const StandardTiming& timing);

inline constexpr double kGroupDelayDesignStepHz = 10.0e3;
inline constexpr double kGroupDelayOutOfTableWeight = 0.1;

// The nominal delay curve relative to 0.5 MHz: a shape-preserving cubic
// through (0, 0) and the table points, held constant beyond them (S3 note).
// Returns ns at `frequency_hz`.
double TargetGroupDelayNs(const std::vector<GroupDelayPoint>& table,
                          double frequency_hz);

// The designed filter. y[m] = Σₖ taps[k]·x[m + advance_samples − M·k] at
// Fm = M × 4fsc: tap k is k input periods (k / 4fsc) late, and the whole
// filter is advanced by `advance_samples` Fm periods, an exact shift of the
// time origin. It records the standard's clocks it was designed on.
struct GroupDelayFilter {
  std::vector<double> taps;
  std::int64_t advance_samples = 0;
  // M, the Fm samples per tap.
  std::int64_t tap_stride = 0;
  // 1 / 4fsc and Fm.
  double tap_interval_s = 0.0;
  double modelling_rate_hz = 0.0;
};

// Designs the filter for `table` (validated: ascending, first point
// [0.5, 0]). Weighted least squares over GroupDelayDesignFor(timing)'s band
// on a 10 kHz grid, solved by Cholesky; the taps are then divided by their sum
// so the DC gain is 1 and constant video levels pass unchanged. Deterministic.
// O(grid · taps²).
GroupDelayFilter DesignGroupDelayFilter(
    const std::vector<GroupDelayPoint>& table, const StandardTiming& timing);

// The realised group delay of `filter` at `frequency_hz`, in seconds, after
// the advance: what S3 adds to a component at that frequency.
double RealisedGroupDelaySeconds(const GroupDelayFilter& filter,
                                 double frequency_hz);
double RealisedMagnitude(const GroupDelayFilter& filter, double frequency_hz);

// S3 group_delay_predistorter: D2 → D2. With `enabled`, applies the designed
// filter; otherwise passes D2 through unchanged (A/B comparisons only). The
// input is taken as 0 IRE outside the run, and the output has the same
// length as the input.
//
// O(taps) multiply-adds per sample. Block-size independent. Thread safety: one
// thread at a time.
class GroupDelayPredistorter final : public IGroupDelayPredistorter {
 public:
  GroupDelayPredistorter(const GroupDelayPredistorterConfig& config,
                         const StandardTiming& timing);

  void Process(const IreSampleBlock& input, IreSampleBlock* output) override;
  void Finish(IreSampleBlock* output) override;

  [[nodiscard]] const GroupDelayFilter& Filter() const { return filter_; }

 private:
  void Emit(bool at_end, IreSampleBlock* output);

  bool enabled_;
  GroupDelayFilter filter_;
  std::vector<double> history_;
  std::int64_t history_first_ = 0;
  std::int64_t input_count_ = 0;
  std::int64_t next_output_ = 0;
};

}  // namespace ld_creator
