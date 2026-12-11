/*
 * File:        readout_inverse.h
 * Module:      reference_demod
 * Purpose:     Inverse of the disc readout and of the capture filter
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <complex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "laservision_standard.h"

namespace reference_demod {

// IEC 60857-1986 11.1.1: the readout laser's wavelength.
inline constexpr double kReadoutWavelengthM = 632.8e-9;
// The inverse readout is applied where H is at least this. On the 55 mm ideal
// disc, whose RF is the linear H to 0.1 % down to H = 0.005, the chroma
// readings move by up to 1.2 % with a floor below 0.02 and hold within 0.15 %
// from 0.02 to 0.05 (HLD open-points plan Task 5.2).
inline constexpr double kMinTransfer = 0.02;

// The linear readout transfer H(ν), ν in units of NA/λ (cut-off at ν = 2):
// H(ν) = ∫ a(η)·a(η − ν) d²η / ∫ a(η)² d²η over the unit pupil, with the
// amplitude a(ρ) = exp(−β·ρ²/2), β = −ln(rim_intensity) (S11 note, "Pupil").
// Across the shift direction the overlap is a Gaussian chord (an erf); along
// it, adaptive Gauss-Kronrod quadrature to 1e-12. Thread-safe.
double ReadoutTransfer(double nu, double rim_intensity);

// The DomesdayDuplicator's anti-alias filter and amplifier C(f) (register
// S13.filter_fit: the netlist's ladder at its fitted values, the first-order
// input sections and the amplifier's closed-loop pole). 0 at DC. Thread-safe.
Complex CaptureResponse(double f);
// C(f) as the inverse divides by it: over the fit band, and held at its value
// at the band's top above it. Above 14 MHz C is the filter's stopband (0.16 at
// 16 MHz, 0.03 at 18 MHz); dividing by it there raises the stopband's noise
// up to 87 times at 145 mm (HLD open-points plan Task 5.2).
Complex CaptureResponseUndone(double f);

// 1/H(f/v) from the S11 linear readout, at the track speed of the run's
// resolved project; for a capture through the DomesdayDuplicator
// (`rf_capture.profile: domesday_duplicator`) also 1/C(f).
// Immutable after construction; safe to share between threads.
class ReadoutInverse {
 public:
  // Reads the disc and readout keys from the resolved project's text.
  // Throws std::runtime_error when a required key is missing.
  ReadoutInverse(std::string_view project_text, const Standard& standard);

  // The inverse at every f in `frequencies` for playback time t (s): 0 where
  // H is below kMinTransfer.
  std::vector<Complex> Gain(std::span<const double> frequencies,
                            double t) const;

  // The spot's speed along the track at playback time t (m/s).
  double Speed(double t) const;

 private:
  double frame_period_s_;
  std::string format_;
  double radius_m_ = 0.0;
  double pitch_m_ = 0.0;
  double numerical_aperture_ = 0.0;
  std::optional<double> velocity_m_s_;
  std::vector<double> nu_;
  std::vector<double> h_;
  bool capture_ = false;
};

// The value of the first indented `key: value` line in `text`, quotes
// stripped (the resolved project's flat keys).
std::optional<std::string> IndentedKey(std::string_view text,
                                       std::string_view key);
// The value of `  key: value` inside the top-level block `block:`.
std::optional<std::string> BlockKey(std::string_view text,
                                    std::string_view block,
                                    std::string_view key);

}  // namespace reference_demod
