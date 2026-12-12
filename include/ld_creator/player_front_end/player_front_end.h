/*
 * File:        player_front_end.h
 * Module:      player_front_end
 * Purpose:     S12: the player's photodiode amplifier and RF test point
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "ld_creator/dsp/complex_value.h"
#include "ld_creator/dsp/counter_noise.h"
#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/dsp/response_fir.h"
#include "ld_creator/dsp/spur_lines.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/pipeline/stage_interfaces.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// The diagnostic equaliser's kernel (S12 note, "MTF equaliser"; register
// S12.equaliser_kernel): a Kaiser-windowed sinc, the line-spread function
// of a low-pass at fe with a smooth transition from fe − Δν/2 to fe + Δν/2.
//   Window: Kaiser, β = 0.1102·(A − 8.7), A = 122 dB, over ±W with
//   W = 20 µm. Transition width Δν = D/(2W), D = (A − 7.95)/14.36 (Kaiser's
//   design formula), so Δν = 199 cycles/mm. (A = 120 dB, the 1e-6 target
//   itself, leaves a stop-band lobe of 1.2e-6; the 2 dB margin covers it.)
//   fe = fc − Δν/2, so the transition ends at the optical cut-off fc and
//   the RF stays inside the band the optics pass.
// With nominal optics the response is 1 ± 1e-6 up to fc − Δν = 0.843·fc,
// which covers every frequency where H > 0.05 (ν < 0.833·fc).
inline constexpr double kEqualiserStopbandDb = 122.0;
inline constexpr double kEqualiserHalfWidthM = 20.0e-6;

// Builds the table at kEdgeTableSpacingM (readout_kernel.h). `cutoff_per_m`
// is fc = 2·NA/λ.
EdgeResponseTable MakeBandLimitedEdgeResponse(double cutoff_per_m);

// The kernel's band edge fe, for `cutoff_per_m` = fc.
double EqualiserBandEdgePerM(double cutoff_per_m);

// S12 player_front_end, profile iec_reference with mtf_equaliser none (the
// ideal setting): a flat, unity-gain, noiseless preamplifier, so D9 = D8,
// the test-point RF. O(1) per sample.
class ReferenceFrontEnd final : public IPlayerFrontEnd {
 public:
  void Process(const ReadoutBlock& input, PhotocurrentBlock* output) override;
  void Finish(PhotocurrentBlock* output) override;
};

// S12 with mtf_equaliser inverse (diagnostic): G = K/H, where K is the
// band-limited kernel's transfer function, so the cascade S11 → S12 is the
// band-limited step instead of the spot's edge response. Computed from the
// D7 edges with that kernel (S12 note, "Implementation"); the D8
// photocurrent is not read.
//
// Ownership: borrows `trajectory`. Thread safety: one thread at a time.
class InverseMtfEqualiser final : public IPlayerFrontEnd {
 public:
  InverseMtfEqualiser(double numerical_aperture, double contrast,
                      const ISpotTrajectory* trajectory, ReadoutExtent extent);

  void Process(const ReadoutBlock& input, PhotocurrentBlock* output) override;
  void Finish(PhotocurrentBlock* output) override;

  [[nodiscard]] const EdgeResponseTable& Response() const { return response_; }

 private:
  EdgeResponseTable response_;
  EdgeSumRenderer renderer_;
};

// The bbc_vlp830 profile (S12 note, "Player profiles"; register
// S12.vlp830_fit): BBC RD 1986/01 Fig. 8, the measured response of a
// domestic player's photodiodes and preamplifier, digitised and fitted from
// 1 to 24 MHz by a minimum-phase all-pole response, a real pole and a pole
// pair (scripts/fit_vlp830_response.py), normalised to unity at DC:
//   P(f) = 1 / ((1 + jf/f_r)·(1 + jf/(f₀·Q) − (f/f₀)²)).
// Within 0.13 dB rms and 0.42 dB of the digitised points. The figure's
// roll-off below 100 kHz is not modelled (S12 note).
inline constexpr double kVlp830RealPoleHz = 13.17e6;
inline constexpr double kVlp830PairHz = 16.63e6;
inline constexpr double kVlp830PairQ = 1.139;

// P(f) above. Pure function.
ComplexValue Vlp830Response(double frequency_hz);

// P as an FIR at the readout rate Fr: sampled at 2^15 frequencies, tapered
// to zero between 36 and 40 MHz and truncated at 1e-9 of Σ|h| (register
// S12.profile_realisation), as the S13 filter is.
FirFilter DesignVlp830Fir();

// Whether S12 needs ProfiledFrontEnd: a player profile other than the IEC
// reference, detector noise, or spurs.
bool NeedsProfiledFrontEnd(const PlayerFrontEndConfig& config);

// S12 with a player profile or detector noise (S12 note, "Detector noise"
// and "Player profiles"): D9 = P ∗ (D9′ + n − μ) + μ, where D9′ is the
// output of `source` (the reference preamplifier or the diagnostic
// equaliser), n[k] = σ·GaussianSequence(seed)(k) is white detector noise at
// the readout sample index k, P the profile's FIR (none for iec_reference)
// and μ = `mean_level`, the photocurrent's mean, removed before filtering so
// the zero padding at the run's ends adds no step. P has unity gain at DC,
// so the mean is unchanged. The player's spurs s (S12 note, "Spurs";
// ReferenceSpurLines) are then added at the test point, after P:
// D9 = P ∗ (D9′ + n − μ) + μ + s, at the readout index k.
//
// Block-size and thread-count independent: the noise and the FIR are
// shared over `threads` workers. O(taps) per sample with a profile. Thread
// safety: one caller thread at a time.
class ProfiledFrontEnd final : public IPlayerFrontEnd {
 public:
  ProfiledFrontEnd(const PlayerFrontEndConfig& config, double mean_level,
                   std::unique_ptr<IPlayerFrontEnd> source,
                   unsigned int threads = 1);

  void Process(const ReadoutBlock& input, PhotocurrentBlock* output) override;
  void Finish(PhotocurrentBlock* output) override;

 private:
  // Adds the noise to `*block_`, then filters it into `*output`.
  void Shape(bool last, PhotocurrentBlock* output);

  std::unique_ptr<IPlayerFrontEnd> source_;
  double mean_level_;
  std::optional<GaussianSequence> noise_;
  double noise_sigma_ = 0.0;
  std::optional<StreamingFir> fir_;
  SpurLines spurs_;
  unsigned int threads_;
  PhotocurrentBlock block_;
  std::vector<double> centred_;
  std::int64_t next_output_ = 0;
};

}  // namespace ld_creator
