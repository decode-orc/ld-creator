/*
 * File:        carrier_diagnostic_renderer.h
 * Module:      carrier_diagnostic
 * Purpose:     Renders cos φ at the capture rate in carrier diagnostic mode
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

// D3 sample position of capture sample n is n·P/Q Fm samples, with
// P/Q = Fm / 40 MHz in lowest terms (NTSC 189/88, PAL 2 128 137/800 000).
struct CaptureToModellingRatio {
  std::int64_t numerator = 0;
  std::int64_t denominator = 0;
};
CaptureToModellingRatio CaptureToModellingRate(const StandardTiming& timing);

// The carrier diagnostic (output.mode carrier_diagnostic). NOT A DISC: it
// skips S7–S12 and renders the sum before the recording limiter directly
// (Amendment 2 Figure 22), so that a fault can be placed before or after
// the limiter (plan, "Carrier diagnostic").
//
// Capture sample n is at τ_n = n / 40 MHz. φ(τ_n) and s(τ_n) are the cubic
// Hermite interpolants of the D3 samples on either side (S5 and S7 notes),
// s in two pieces either side of a slice break (an EFM transition), and
// the ADC input is
//   u = level_fraction · (cos φ(τ_n) − s(τ_n)) / (1 + slice_peak),
// where slice_peak bounds |s| (0 for video only, 2a_A with analogue audio
// only, and the level calibration's 0.999 with EFM), so the peak-to-peak
// amplitude is at most level_fraction of full scale: the S13 level rule
// applied to the pre-limiter sum. Programme EFM can take |s| past 0.999 at
// some in-tolerance settings; such samples clip and are counted. With s ≡ 0
// this is level_fraction · cos φ. u is quantised by the S13 profile's Q.
// Samples are produced for every τ_n before the end of the run (the last D3
// sample).
//
// O(1) per output sample. Block-size independent. Thread safety: one thread
// at a time.
class CarrierDiagnosticRenderer final
    : public IBlockStage<CarrierPhaseBlock, RfCodeBlock> {
 public:
  CarrierDiagnosticRenderer(const RfCaptureConfig& capture, double slice_peak,
                            const StandardTiming& timing);

  void Process(const CarrierPhaseBlock& input, RfCodeBlock* output) override;
  void Finish(RfCodeBlock* output) override;

  // Samples whose code was clamped at the end of the converter's range.
  [[nodiscard]] std::int64_t ClippedSamples() const { return clipped_; }

 private:
  void Emit(RfCodeBlock* output);

  CaptureProfile profile_;
  double scale_;
  CaptureToModellingRatio ratio_;
  // 1 / Fm.
  double modelling_interval_s_;
  std::vector<double> phase_;
  std::vector<double> frequency_;
  std::vector<double> slice_;
  std::vector<double> slice_slope_;
  // The slice breaks not yet passed, and the first that may still apply.
  std::vector<SliceBreak> breaks_;
  std::size_t next_break_ = 0;
  std::int64_t history_first_ = 0;
  std::int64_t received_ = 0;
  std::int64_t next_output_ = 0;
  std::int64_t clipped_ = 0;
};

}  // namespace ld_creator
