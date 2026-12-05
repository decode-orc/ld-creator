/*
 * File:        audio_compressor.h
 * Module:      audio_compressor
 * Purpose:     A2: the IEC 60857/60856 Appendix B CX compressor on DA1
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// The control path is stepped on a grid this many times finer than the
// 48 kHz samples (register A2.sub_steps). A first-order scheme: at 8 the
// output is within 1.2 % of the continuous-time system's at the worst
// transient tested (a +40 dB step) and within 0.001 dB in steady state
// (A2 note, "Numerical settings").
inline constexpr std::int64_t kCxSubSteps = 8;

// One CX control path (Appendix B, Figure B2 "Detail control path"), as
// continuous-time state stepped by exponential integration with its input
// held over each step. Voltages are in units of V_ref, the steady control
// voltage of a 1 kHz output at 100 % modulation, so the VCA gain is
// 1/ControlVoltage() (A2 note, "Model and equations"):
//
//   r            the rectifier output, floored at the knee V_K = 0.08
//   F' = (r − F)/τ_fa if r > F, else (r − F)/τ_fr        fast attack/release
//   C' = (F − C)/τ_i + (F − C − θ_s)⁺/τ_sa − (C − F − θ_s)⁺/τ_sr
//                                                      common capacitor
//   L' = (F − L)/τ_ac,  A = (F − L − θ_a)⁺               attack compensator
//   V_c = C + A
//
// Thread safety: one thread at a time.
class CxControlPath {
 public:
  explicit CxControlPath(double step_s);

  // V_c at the current instant.
  [[nodiscard]] double ControlVoltage() const {
    return capacitor_ + Compensator();
  }
  // The states, for tests.
  [[nodiscard]] double Fast() const { return fast_; }
  [[nodiscard]] double Capacitor() const { return capacitor_; }
  [[nodiscard]] double Compensator() const;

  // Advances one step with the rectifier output `rectified` (already
  // floored at the knee) held over it.
  void Step(double rectified);

 private:
  double fast_;
  double capacitor_;
  double compensator_low_;
  double fast_attack_decay_;
  double fast_release_decay_;
  double integrator_decay_;
  double slow_attack_decay_;
  double slow_release_decay_;
  double compensator_decay_;
};

// The first-order 500 Hz high-pass at the head of a control path (B2 1)),
// h = y − P with P' = (y − P)/τ_h, stepped as CxControlPath is.
//
// Thread safety: one thread at a time.
class CxHighPass {
 public:
  explicit CxHighPass(double step_s);
  // The output for input `y` at the current instant; then advances one
  // step with `y` held.
  double Step(double y);

 private:
  double low_ = 0.0;
  double decay_;
};

// The rectifier's scale: |h| times it is in units of V_ref. It is
// 1/mean(F) for a unit 1 kHz sine at the compressor's output, in the
// periodic steady state of the high-pass and the fast block on the grid of
// step `step_s`, so a 1 kHz tone at 100 % modulation passes at unity gain
// (Figure B1's 0 dB point). Computed once per step size.
double CxRectifierScale(double step_s);

// A2 audio_compressor: the CX encoder of IEC 60857-1986 8.4 and Appendix
// B, a feedback compressor; IEC 60856-1986 8.4 and Appendix B are the same
// system with the same values, so A2 does not depend on the standard. Each
// output sample is
//   y_n = x_n / V_c(t_n),
// where V_c comes from the control path driven by the high-passed output
// (Figure B2). The control path runs on kCxSubSteps steps per sample,
// with x interpolated between samples by A3's kernel κ, and each step uses
// the output at its start (explicit). The output is rounded to A1's
// 2⁻²³ code grid, which A3's exact prefix sum needs; it is never clipped.
//
// The compressor starts at rest (every state at the knee, the high-pass
// at 0) at the first sample the source delivers, with silence before it.
// It emits the samples [emit_begin, emit_end) in blocks of `block_samples`
// and reads ahead W samples for the interpolation; samples past the end of
// the source are 0.
//
// Thread safety: one thread at a time. Ownership: borrows `source`.
class AudioCompressor final : public IAudioSampleSource {
 public:
  AudioCompressor(AudioCompressorMode mode, IAudioSampleSource* source,
                  std::int64_t emit_begin, std::int64_t emit_end,
                  std::int64_t block_samples);

  bool ReadBlock(AudioSampleBlock* block) override;

 private:
  // Compresses sample n into *out_i and *out_ii.
  void Compress(std::int64_t sample, double* out_i, double* out_ii);
  // The input at sample + step/kCxSubSteps, step ≥ 1.
  [[nodiscard]] double Interpolated(const std::vector<double>& channel,
                                    std::int64_t sample,
                                    std::size_t step) const;
  [[nodiscard]] double At(const std::vector<double>& channel,
                          std::int64_t sample) const;
  // Reads source blocks until sample `last` is buffered or the source ends.
  void Fill(std::int64_t last);
  void Discard(std::int64_t first_needed);

  AudioCompressorMode mode_;
  IAudioSampleSource* source_;
  std::int64_t emit_end_;
  std::int64_t block_samples_;
  double rectifier_scale_;
  // weights_[s − 1][i] = κ_i(z_s), z_s = 2s/kCxSubSteps − 1.
  std::array<std::array<double, kAudioKernelIntervals>, kCxSubSteps - 1>
      weights_{};
  std::array<CxHighPass, 2> high_pass_;
  // Stereo uses paths_[0] for both channels.
  std::array<CxControlPath, 2> paths_;

  std::vector<double> channel_i_;
  std::vector<double> channel_ii_;
  bool started_ = false;
  bool source_ended_ = false;
  std::int64_t buffer_first_ = 0;
  std::int64_t delivered_end_ = 0;
  std::int64_t next_sample_ = 0;
  std::int64_t emit_begin_;
};

}  // namespace ld_creator
