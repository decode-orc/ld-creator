/*
 * File:        recording_signal_combiner.h
 * Module:      recording_signal_combiner
 * Purpose:     S6: slice level for audio and EFM pulse-width modulation
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/efm_signal_shaper/efm_signal_shaper.h"
#include "ld_creator/pipeline/stage_interfaces.h"

namespace ld_creator {

// The largest |s| S6 lets through (register S6.slice_limit, declared): at
// |s| ≥ 1, cos φ = s has no solution and a pit or land would vanish. Below
// 0.999, 1/√(1 − s²) ≤ 22.4 bounds how far an error in s moves an edge
// (S7). Programme EFM at −27 dB reaches |s| = 0.988 (S6 note, "Bound on
// |s|"), so the limit sits just below 1 rather than leaving a margin.
inline constexpr double kSliceLevelLimit = 0.999;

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
// limit (−9.25 dB, above the key's −10 dB range). Returns nothing if the
// level needs more. Pure function.
std::optional<double> AnalogueSubcarrierAmplitude(double level_db);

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

// The reference EFM statistics S6 calibrates its levels on with EFM present
// (S6 note, "Levels with EFM"; decision 5): the digital-silence stream of
// tests/functional/projects/ntsc_efm_digital_silence_videosynth.yaml from
// the pinned videosynth, shaped by E2 (60 frames, 1 703 772 t-values), as
// `scripts/audio_efm_derivations.py efm-statistics` derives them.
//   - P_RBW: the power of e in the Figure 25 analyser, a 30 kHz Gaussian
//     resolution bandwidth with an rms detector, at its peak over
//     400–500 kHz (446 kHz) (register S6.efm_reference);
//   - |e| as the rms value of each of 64 equal-probability bins, after the
//     filters have settled (peak 0.359, rms 0.130).
inline constexpr double kReferenceEfmBandPower = 1.052320e-3;
inline constexpr std::size_t kReferenceEfmBins = 64;
const std::array<double, kReferenceEfmBins>& ReferenceEfmMagnitudes();

// The two levels on the cut pit pattern with EFM present, for subcarrier
// amplitude a_A (0 without analogue audio) and EFM gain a_E, by the closed
// forms of the S6 note with x = a_A·(cos θ_I + cos θ_II) + x_E, x_E = a_E·e,
// and the expectations over two uniform phases (a 64 × 64 periodic rule)
// and over ±|e| from the reference bins:
//   C = E[√(1 − x²)],  β₁ = 2·E[arcsin(x)·cos θ_I],
//   G = E[x_E·arcsin(x)] / E[x_E²],
//   L_A = 20·log₁₀(β₁/(2C)),
//   L_E = 20·log₁₀(a_E·G·√(P_RBW/2)/C).
// G is the gain of arcsin for the EFM: the projection of arcsin(x) on x_E.
// (Bussgang's E[1/√(1 − x²)] is the same for a Gaussian e, but the EFM is
// less peaked, kurtosis 2.37, and that gain reads 0.06 dB high on the cut
// pit pattern; S6 note.) Pure function, O(64² × 128); `analogue_db` is
// meaningless when a_A = 0.
struct RecordingLevelsDb {
  double analogue_db = 0.0;
  double efm_db = 0.0;
};
RecordingLevelsDb LevelsWithEfmDb(double subcarrier_amplitude,
                                  double efm_amplitude);

// The amplitudes S6 records with: a_A for the subcarriers (0 without
// analogue audio) and a_E for the EFM (0 without EFM).
struct RecordingAmplitudes {
  double subcarrier = 0.0;
  double efm = 0.0;
};

// Solves the amplitudes for the levels the run asks for: `analogue_level_db`
// when the run has analogue audio, `efm_level_db` when it has EFM. Without
// EFM this is AnalogueSubcarrierAmplitude(). With EFM, a_A and a_E are
// solved together from LevelsWithEfmDb(), each by false position with the
// other held, in turn, until neither moves (register S6.a_A, S6.a_E).
// Returns nothing if the levels need |s| beyond the S6 limit on the
// reference bins. Pure function; the EFM solve takes about 0.1 s.
std::optional<RecordingAmplitudes> RecordingAmplitudesFor(
    std::optional<double> analogue_level_db,
    std::optional<double> efm_level_db);

// A bound on |s| for the amplitudes: 2·a_A without EFM, and the S6 limit
// with EFM, whose peak S6 checks at run time.
double SlicePeakBound(const RecordingAmplitudes& amplitudes);

// S6 recording_signal_combiner with analogue audio, EFM or both: D3 + DA2
// + DE2 → D3 with the slice level of Amendment 2 Figure 22's sum before the
// limiter (IEC 60857-1986 7.2.1; Amendment 2 13.1.5):
//   s  = −a_A·(cos θ_I + cos θ_II) − a_E·e
//   s′ =  a_A·(θ′_I·sin θ_I + θ′_II·sin θ_II) − a_E·e′
// φ and f pass through unchanged. DA2 and DE2 are pulled for each D3
// block's samples, so A1–A4 and E1–E2 stream in step with the video. Each
// EFM transition becomes a SliceBreak: s there, with the subcarrier term
// from its cubic Hermite interpolant between the samples (error ≤ 5 × 10⁻⁷,
// S7 note), and the one-sided slopes.
//
// Throws std::runtime_error, naming the time, if |s| reaches
// kSliceLevelLimit at a sample or a break.
//
// O(1) per sample plus A4's and E2's cost. Block-size independent. Thread
// safety: one thread at a time. Ownership: borrows `audio` and `efm`, either
// of which may be null (its term is then absent), not both.
class SliceLevelCombiner final : public IRecordingSignalCombiner {
 public:
  SliceLevelCombiner(const RecordingAmplitudes& amplitudes,
                     IAudioSubcarrierSource* audio, IEfmSignalSource* efm);

  void Process(const CarrierPhaseBlock& input,
               CarrierPhaseBlock* output) override;
  void Finish(CarrierPhaseBlock* output) override;

 private:
  RecordingAmplitudes amplitudes_;
  IAudioSubcarrierSource* audio_;
  IEfmSignalSource* efm_;
  SubcarrierPhaseBlock subcarriers_;
  EfmSignalBlock efm_block_;
  // The subcarrier term at the previous block's last sample, for a break
  // in the interval that joins two blocks.
  bool have_previous_ = false;
  double previous_subcarrier_slice_ = 0.0;
  double previous_subcarrier_slope_per_s_ = 0.0;
  std::vector<double> subcarrier_slice_;
  std::vector<double> subcarrier_slope_per_s_;
};

}  // namespace ld_creator
