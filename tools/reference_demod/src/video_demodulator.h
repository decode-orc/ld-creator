/*
 * File:        video_demodulator.h
 * Module:      reference_demod
 * Purpose:     Fits the carrier's phase and amplitude to demodulate video
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "laservision_standard.h"
#include "readout_inverse.h"

namespace reference_demod {

// The fit of the carrier's phase θ and amplitude a (Demodulate).
// Gauss-Newton passes: on synthetic FM the chroma gain is within 0.01 % of the
// truth after 6 (the residual falls about fourfold a pass); on ld-creator's RF
// the step settles by the fourth.
inline constexpr int kFitPasses = 6;
// The pit train's harmonics predicted; the 7th's in-band part needs the 9th
// Bessel order, below 1e-5.
inline constexpr std::array<int, 2> kPitHarmonics = {3, 5};
// e^{j5θ} reaches 62 MHz at PAL's highest carrier, inside ±80 MHz.
inline constexpr int kOversample = 4;
// a(t) is smooth below this band's top, clear of |z|'s ripple at the chroma
// subcarrier.
inline constexpr double kAmplitudePassHz = 1.0e6;
inline constexpr double kAmplitudeStopHz = 2.0e6;
// The least sideband weight a phase step is divided by.
inline constexpr double kPreconditionFloor = 0.5;
// Where the carrier is taken as absent (below the first, as a share of its
// level) and present (above the second).
inline constexpr double kFadeAbsent = 0.05;
inline constexpr double kFadePresent = 0.2;
// The start's misfit over the fit band, relative to the band: 0.02-0.07 on
// PAL frames that fit (CAV 145 mm, slow motion), 1.35 where θ is inverted past
// a step.
inline constexpr double kStartMisfitLimit = 0.5;
// Each frame is decoded with this much RF either side of it.
inline constexpr double kPadS = 100e-6;

// rfft (bins 0 … n/2) of the real RF that θ and a predict, θ(t) =
// 2π·mean_hz·t + the deviation whose rfft is `phase_spec`, a(t) with rfft
// `amplitude_spec`. The RF is a·cos θ from the carrier, or, from a pit train
// sign(cos θ) (S7: edges at θ = (k + ½)π), a·Σ c_m cos mθ over kPitHarmonics
// with c_m = (−1)^((m−1)/2)/m. cos mθ lies near m·f_c, so it is formed
// kOversample times finer, as kOversample phases of n samples, and only the
// bins below n/2 kept. Thread-safe (no shared state).
std::vector<Complex> PredictedRfSpectrum(
    double mean_hz, std::span<const Complex> phase_spec,
    std::span<const Complex> amplitude_spec, std::size_t n, double rate_hz,
    bool pit_train);

// Video in IRE (NTSC) or mV (PAL), before de-emphasis, from RF samples x.
//
// The instantaneous frequency of the analytic band alone is biased at high
// chroma levels by the mirror of the FM signal's sidebands below 0 Hz and,
// from a disc, the pit train's harmonics. So θ and a are fitted, by
// Gauss-Newton, to make the RF they predict match the analytic band over the
// fit band:
//  1. θ from the band's instantaneous frequency, limited to the video band
//     and integrated exactly; a from |z| below kAmplitudeStopHz. Where that
//     start misfits the band (θ inverted past a step in the carrier's phase
//     where the read jumps tracks), θ is moved onto the band's own phase.
//  2. Each pass: the residual r between the analytic band and the
//     prediction's; the phase step Im(r·e^{−jθ})/a in the video band (faded
//     out where there is no carrier), divided by the share of its two
//     sidebands inside the fit band; the amplitude step Re(r·e^{−jθ}).
//  3. The frequency is the fitted θ's derivative.
// `gain`, when not empty, is the inverse readout at the rfft frequencies of
// x (n/2 + 1 values), and `pit_train` says the RF was read from pits.
// Thread-safe (no shared state).
std::vector<double> Demodulate(std::span<const double> x, double rate_hz,
                               std::span<const Complex> gain,
                               const Standard& standard, bool pit_train);

// One stored frame (NTSC 477 750 samples of IRE, PAL 709 379 of mV) from the
// RF's 16-bit words: decoded over the frame and kPadS either side, filtered
// by VideoFilter, and resampled exactly to 4fsc, 0H-aligned (CVBS spec). The
// resampling runs over whole blocks of standard.block_rf samples (PAL's is a
// frame long, so a frame and its pads take two); the fit runs over the
// shorter of those blocks and the frame's span rounded up to a length FFTW
// transforms fast, and its video is eased back to its first value across the
// rest of the blocks.
// `readout` (may be null) divides the inverse readout out and marks the RF
// as read from pits. Thread-safe.
std::vector<double> DecodeFrame(std::span<const std::int16_t> rf,
                                std::int64_t frame, bool equalise,
                                const ReadoutInverse* readout,
                                const Standard& standard);

// The whole frames the RF holds.
std::int64_t FrameCount(std::size_t rf_samples, const Standard& standard);

// CVBS_S16_4FSC words of one frame: (code − blanking)·32, the code
// round(blanking + codes_per_unit·level) (ties to even) clamped to 4-1019.
std::vector<std::int16_t> CvbsWords(std::span<const double> level,
                                    const Standard& standard);

}  // namespace reference_demod
