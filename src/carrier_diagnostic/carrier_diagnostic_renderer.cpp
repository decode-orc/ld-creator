/*
 * File:        carrier_diagnostic_renderer.cpp
 * Module:      carrier_diagnostic
 * Purpose:     Renders cos φ at the capture rate in carrier diagnostic mode
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/carrier_diagnostic/carrier_diagnostic_renderer.h"

#include <algorithm>
#include <cstddef>
#include <numeric>

#include "ld_creator/dsp/hermite_phase.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/rf_capture/capture_quantiser.h"
#include "ld_creator/standards/ntsc_timing.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

CaptureToModellingRatio CaptureToModellingRate() {
  // Fm = 6 · 910 · fH = 6 · 910 · 4.5 MHz / 286.
  const std::int64_t numerator = kModellingRateMultiple *
                                 ntsc::kSamplesPerLine *
                                 ntsc::kLineFrequencyNumeratorHz;
  const std::int64_t denominator =
      ntsc::kLineFrequencyDenominator * kCaptureRateHz;
  const std::int64_t divisor = std::gcd(numerator, denominator);
  return {.numerator = numerator / divisor,
          .denominator = denominator / divisor};
}

CarrierDiagnosticRenderer::CarrierDiagnosticRenderer(
    const RfCaptureConfig& capture, double slice_peak)
    : profile_(capture.profile),
      scale_(capture.level_fraction / (1.0 + slice_peak)),
      ratio_(CaptureToModellingRate()) {}

void CarrierDiagnosticRenderer::Process(const CarrierPhaseBlock& input,
                                        RfCodeBlock* output) {
  phase_.insert(phase_.end(), input.phase_rad.begin(), input.phase_rad.end());
  frequency_.insert(frequency_.end(), input.frequency_hz.begin(),
                    input.frequency_hz.end());
  slice_.insert(slice_.end(), input.slice_level.begin(),
                input.slice_level.end());
  slice_slope_.insert(slice_slope_.end(), input.slice_slope_per_s.begin(),
                      input.slice_slope_per_s.end());
  breaks_.insert(breaks_.end(), input.slice_breaks.begin(),
                 input.slice_breaks.end());
  received_ += static_cast<std::int64_t>(input.phase_rad.size());
  Emit(output);
}

void CarrierDiagnosticRenderer::Finish(RfCodeBlock* output) { Emit(output); }

void CarrierDiagnosticRenderer::Emit(RfCodeBlock* output) {
  output->first_sample = next_output_;
  output->codes.clear();
  constexpr double kModellingIntervalS = 1.0 / kModellingRateHz;
  while (true) {
    const std::int64_t position = next_output_ * ratio_.numerator;
    const std::int64_t index = position / ratio_.denominator;
    // Needs D3 samples index and index + 1; the last D3 sample is the end
    // of the run, so this also stops at the end.
    if (index + 1 >= received_) {
      break;
    }
    const double u = static_cast<double>(position % ratio_.denominator) /
                     static_cast<double>(ratio_.denominator);
    const auto local = static_cast<std::size_t>(index - history_first_);
    const double phase =
        phase_[local] + HermitePhaseIncrement(phase_[local + 1] - phase_[local],
                                              frequency_[local],
                                              frequency_[local + 1],
                                              kModellingIntervalS, u);
    // s between samples: the cubic Hermite interpolant on s and s′, in
    // two pieces either side of a break (an EFM transition) in the
    // interval, as S7 interpolates it.
    while (next_break_ < breaks_.size() &&
           breaks_[next_break_].interval < index) {
      ++next_break_;
    }
    const SliceBreak* slice_break =
        next_break_ < breaks_.size() && breaks_[next_break_].interval == index
            ? &breaks_[next_break_]
            : nullptr;
    const double s0 = slice_[local];
    const double s1 = slice_[local + 1];
    double slice = 0.0;
    if (slice_break != nullptr) {
      const double split = slice_break->fraction;
      if (u <= split) {
        const double length = split * kModellingIntervalS;
        slice = HermiteValue(
            s0, slice_break->slice_level, length * slice_slope_[local],
            length * slice_break->slope_before_per_s, u / split);
      } else {
        const double length = (1.0 - split) * kModellingIntervalS;
        slice = HermiteValue(slice_break->slice_level, s1,
                             length * slice_break->slope_after_per_s,
                             length * slice_slope_[local + 1],
                             (u - split) / (1.0 - split));
      }
    } else if (s0 != 0.0 || s1 != 0.0 || slice_slope_[local] != 0.0 ||
               slice_slope_[local + 1] != 0.0) {
      slice = HermiteValue(s0, s1, kModellingIntervalS * slice_slope_[local],
                           kModellingIntervalS * slice_slope_[local + 1], u);
    }
    const QuantisedCode code = QuantiseCaptureInput(
        profile_, scale_ * (CosTurns(phase / kTwoPi) - slice));
    output->codes.push_back(code.code);
    if (code.clipped) {
      ++clipped_;
    }
    ++next_output_;
  }
  const std::int64_t keep_from = std::min(
      received_, (next_output_ * ratio_.numerator) / ratio_.denominator);
  if (keep_from > history_first_) {
    const auto drop = static_cast<std::ptrdiff_t>(keep_from - history_first_);
    phase_.erase(phase_.begin(), phase_.begin() + drop);
    frequency_.erase(frequency_.begin(), frequency_.begin() + drop);
    slice_.erase(slice_.begin(), slice_.begin() + drop);
    slice_slope_.erase(slice_slope_.begin(), slice_slope_.begin() + drop);
    history_first_ = keep_from;
  }
  // Breaks in intervals before the history are done with.
  if (next_break_ > 0) {
    breaks_.erase(breaks_.begin(),
                  breaks_.begin() + static_cast<std::ptrdiff_t>(next_break_));
    next_break_ = 0;
  }
}

}  // namespace ld_creator
