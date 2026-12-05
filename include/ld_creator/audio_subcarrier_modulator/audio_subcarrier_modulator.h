/*
 * File:        audio_subcarrier_modulator.h
 * Module:      audio_subcarrier_modulator
 * Purpose:     A4: phases of the IEC 60857/60856 8 line-locked audio
 * subcarriers
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/diagnostics/tap_writer.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// DA2 (A4 output): the phases θ_I and θ_II of the two subcarriers in turns,
// in [0, 1), and their instantaneous frequencies θ′/2π in Hz, at the
// modelling rate Fm with origin 0 (the D3 grid). The four vectors have the
// same length; sample k is Fm sample first_sample + k.
struct SubcarrierPhaseBlock {
  std::int64_t first_sample = 0;
  std::vector<double> phase_i_turns;
  std::vector<double> frequency_i_hz;
  std::vector<double> phase_ii_turns;
  std::vector<double> frequency_ii_hz;
};

// A source of DA2, pulled by S6 for the samples of each D3 block. Injected
// into S6 for unit tests.
class IAudioSubcarrierSource {
 public:
  virtual ~IAudioSubcarrierSource() = default;
  // Fills `block` with Fm samples [first_sample, first_sample + count).
  // Calls cover the samples from 0 consecutively.
  virtual void Render(std::int64_t first_sample, std::int64_t count,
                      SubcarrierPhaseBlock* block) = 0;
  // After the last Render().
  virtual void Finish() = 0;
};

// A subcarrier frequency f_c as a fraction of Fm in lowest terms
// (A4 note, "Exact carrier term"): NTSC channel I 3/112, channel II 11/336;
// PAL 109 375/17 025 096 and 56 875/5 675 032.
struct SubcarrierCycleRatio {
  std::int64_t numerator = 0;
  std::int64_t denominator = 1;
};
SubcarrierCycleRatio SubcarrierCyclesPerModellingSample(
    const StandardTiming& timing, std::int64_t quarter_lines);

// f_c = quarter_lines/4 · fH in Hz (registers A4.f1, A4.f2): NTSC channel I
// 2 301 136.36… Hz, channel II 2 812 500 Hz; PAL 683 593.75 Hz and
// 1 066 406.25 Hz.
double SubcarrierFrequencyHz(const StandardTiming& timing,
                             std::int64_t quarter_lines);

// A4 audio_subcarrier_modulator: A3's output → DA2. For channel c, with
// σ = +1 for positive polarity and −1 for negative and k_d the deviation at
// full scale (IEC 60857-1986 8, 8.1, 8.2; IEC 60856-1986 8, 8.1, 8.2):
//   θ_c(t_n)/2π = f_c·t_n + σ·k_d·(P_c(t_n) − P_c(0))   (mod 1)
//   θ′_c/2π     = f_c + σ·k_d·y_c(t_n)
// where P = X + t₁·x and y come from A3, and θ_c(0) = 0 (register
// A4.initial_phase). f_c·t_n is (a·n mod b)/b turns for f_c/Fm = a/b
// (NTSC (3n mod 112)/112 and (11n mod 336)/336), exact for any run length.
//
// Each sample's deviation |k_d·y| must be below the §8.1 limit of 150 kHz
// (register A4.peak_limit), unless `allow_over_deviation`; otherwise Render()
// throws std::runtime_error naming the channel, the time and the frame. Nothing
// is ever clipped.
//
// `taps` are audio_subcarrier_modulator taps: two channels, σ·k_d·y in Hz
// for I and II, per Fm sample.
//
// O(D) per sample, plus O(2W·D) per 48 kHz sample interval (A3). Thread
// safety: one thread at a time. Ownership: borrows `pre_emphasis`; owns the
// tap writers.
class AudioSubcarrierModulator final : public IAudioSubcarrierSource {
 public:
  AudioSubcarrierModulator(const AudioSubcarrierModulatorConfig& config,
                           const StandardTiming& timing,
                           bool allow_over_deviation, std::int64_t first_frame,
                           AudioPreEmphasis* pre_emphasis,
                           std::vector<std::unique_ptr<SampledTapWriter>> taps);

  void Render(std::int64_t first_sample, std::int64_t count,
              SubcarrierPhaseBlock* block) override;
  void Finish() override;

 private:
  VideoStandard standard_;
  double modelling_rate_hz_;
  std::int64_t modelling_samples_per_frame_;
  double peak_limit_hz_;
  AudioPositionScale position_scale_;
  double sign_;
  double deviation_hz_;
  bool allow_over_deviation_;
  std::int64_t first_frame_;
  AudioPreEmphasis* pre_emphasis_;
  std::vector<std::unique_ptr<SampledTapWriter>> taps_;
  SubcarrierCycleRatio ratio_i_;
  SubcarrierCycleRatio ratio_ii_;
  double frequency_i_hz_;
  double frequency_ii_hz_;
  std::int64_t next_sample_ = 0;
  double origin_i_s_ = 0.0;
  double origin_ii_s_ = 0.0;
  std::vector<double> tap_samples_;
};

// The §8.1 scan of a run's programme (A4 note, decision 2).
struct AudioDeviationPeak {
  // The largest |k_d·y| on the scan grid, either channel, in Hz.
  double peak_hz = 0.0;
  // 1 for channel I, 2 for channel II.
  int peak_channel = 1;
  // The first frame of the file with a grid point at or beyond the limit.
  std::optional<std::int64_t> first_frame_beyond_limit;
};

// Grid points per 48 kHz sample of the scan: between them a single tone's
// peak falls at most 1 − cos(π·24/768) = 0.48 % (A4 note).
inline constexpr std::int64_t kDeviationScanPointsPerSample = 16;

// Scans y = x + t₁·x′ of both channels of a run of `frame_count` frames
// from `first_frame` on a grid of 16 points per 48 kHz sample, for the
// times 0 ≤ t < T_run, reading DA1 from `source` (A1 with its context).
// Pure apart from reading `source`. O(2W·D) per 48 kHz sample.
AudioDeviationPeak ScanAudioDeviation(const StandardTiming& timing,
                                      IAudioSampleSource* source, double t1_s,
                                      double deviation_hz_at_full_scale,
                                      std::int64_t first_frame,
                                      std::int64_t frame_count);

}  // namespace ld_creator
