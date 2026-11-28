/*
 * File:        kaiser_window.h
 * Module:      dsp
 * Purpose:     Kaiser window and the modified Bessel function I0
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

namespace ld_creator {

// The modified Bessel function of the first kind, order 0, by its power
// series Σ ((x/2)^k / k!)², summed until a term no longer changes the sum.
// Every term is positive, so the sum has no cancellation. Pure function;
// O(|x|) terms.
double BesselI0(double x);

// The Kaiser window w(x) = I0(β·√(1 − x²)) / I0(β) for |x| ≤ 1, and 0
// outside (Kaiser, "Nonrecursive digital filter design using the I0-sinh
// window function", 1974). Pure function.
double KaiserWindow(double x, double beta);

// Kaiser's empirical design formulas for a windowed-sinc low-pass with
// stopband attenuation A dB (Kaiser 1974; Oppenheim & Schafer,
// Discrete-Time Signal Processing, "Kaiser window filter design method"):
//   β = 0.1102·(A − 8.7)                  for A > 50 dB,
//   D = (A − 7.95)/14.36 = Δf·N/Fs,
// where D is the transition width Δf times the length N, in units of the
// sample rate Fs.
inline constexpr double kKaiserBetaSlope = 0.1102;
inline constexpr double kKaiserBetaOffsetDb = 8.7;
inline constexpr double kKaiserLengthOffsetDb = 7.95;
inline constexpr double kKaiserLengthDbPerUnit = 14.36;

// β for an attenuation of `attenuation_db` (> 50 dB). Pure function.
constexpr double KaiserBeta(double attenuation_db) {
  return kKaiserBetaSlope * (attenuation_db - kKaiserBetaOffsetDb);
}

// D = Δf·N/Fs for an attenuation of `attenuation_db`. Pure function.
constexpr double KaiserTransitionProduct(double attenuation_db) {
  return (attenuation_db - kKaiserLengthOffsetDb) / kKaiserLengthDbPerUnit;
}

}  // namespace ld_creator
