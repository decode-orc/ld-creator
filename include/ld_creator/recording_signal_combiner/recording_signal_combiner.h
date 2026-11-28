/*
 * File:        recording_signal_combiner.h
 * Module:      recording_signal_combiner
 * Purpose:     S6: slice level for audio and EFM pulse-width modulation
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <optional>

#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/pipeline/stage_interfaces.h"

namespace ld_creator {

// The largest |s| S6 lets through (register S6.slice_limit, declared): at
// |s| ≥ 1, cos φ = s has no solution and a pit or land would vanish; below
// 0.95, 1/√(1 − s²) ≤ 3.2 bounds how far an error in s moves an edge (S7).
inline constexpr double kSliceLevelLimit = 0.95;

// The level of each subcarrier line against the carrier line in the
// spectrum of the cut pit pattern (S6 note, "Analogue level: closed form";
// decision 5), for subcarriers of amplitude a with silent audio:
//   L = 20·log₁₀( β₁(a) / (2·E[√(1 − s²)]) ),
//   β₁ = 2·E[arcsin(a·(cos θ_I + cos θ_II))·cos θ_I],
//   s = −a·(cos θ_I + cos θ_II),
// with the expectations over two independent uniform phases, by the
// 512 × 512 periodic trapezoidal rule (exact to rounding for these smooth
// periodic functions). 0 < a < 0.5. Pure function, O(512²).
double AnalogueSubcarrierLevelDb(double amplitude);

// The amplitude a_A whose level is `level_db` (register S6.a_A): 0.099367
// at −26 dB and 0.063025 at −30 dB. Solved by false position on (0, a_max],
// a_max = kSliceLevelLimit/2, the most for which |s| stays within the S6
// limit. Returns nothing if the level needs more. Pure function.
std::optional<double> AnalogueSubcarrierAmplitude(double level_db);

// The highest analogue level S6 can reach, at a_max = kSliceLevelLimit/2
// (−10.14 dB). Computed once (thread-safe).
double MaximumAnalogueSubcarrierLevelDb();

// S6 recording_signal_combiner, video only: D3 → D3 unchanged. The slice
// level s is 0 (register S6.slice_level), so S7 cuts at φ = (k + ½)π.
//
// O(1) per sample. Block-size independent. Thread safety: one thread at a
// time.
class PassThroughSignalCombiner final : public IRecordingSignalCombiner {
 public:
  void Process(const CarrierPhaseBlock& input,
               CarrierPhaseBlock* output) override;
  void Finish(CarrierPhaseBlock* output) override;
};

// S6 recording_signal_combiner with analogue audio: D3 + DA2 → D3 with the
// slice level of Amendment 2 Figure 22's sum before the limiter
// (IEC 60857-1986 7.2.1):
//   s  = −a_A·(cos θ_I + cos θ_II)
//   s′ =  a_A·(θ′_I·sin θ_I + θ′_II·sin θ_II)
// φ and f pass through unchanged. DA2 is pulled from `audio` for each D3
// block's samples, so A1–A4 stream in step with the video.
//
// Throws std::runtime_error, naming the time, if |s| reaches
// kSliceLevelLimit.
//
// O(1) per sample plus A4's cost. Block-size independent. Thread safety:
// one thread at a time. Ownership: borrows `audio`.
class AudioSignalCombiner final : public IRecordingSignalCombiner {
 public:
  AudioSignalCombiner(double subcarrier_amplitude,
                      IAudioSubcarrierSource* audio);

  void Process(const CarrierPhaseBlock& input,
               CarrierPhaseBlock* output) override;
  void Finish(CarrierPhaseBlock* output) override;

 private:
  double amplitude_;
  IAudioSubcarrierSource* audio_;
  SubcarrierPhaseBlock subcarriers_;
};

}  // namespace ld_creator
