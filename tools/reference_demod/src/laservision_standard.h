/*
 * File:        laservision_standard.h
 * Module:      reference_demod
 * Purpose:     NTSC and PAL LaserVision values and filters
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace reference_demod {

using Complex = std::complex<double>;

// The RF's sample rate: the DomesdayDuplicator's 40 MSPS (CVBS spec, RF).
inline constexpr double kRfRateHz = 40e6;

// The points of each standard's pre-distortion table (IEC 60857 §9.1.7,
// IEC 60856 §9.1.6).
inline constexpr std::size_t kPredistortionPoints = 7;

// One point of a group-delay pre-distortion table: frequency in MHz, delay in
// ns.
struct DelayPoint {
  double frequency_mhz;
  double delay_ns;
};

// One analogue audio subcarrier as an exact fraction of the RF rate.
struct Subcarrier {
  int numerator;
  int denominator;
};

// One standard's values, each from its IEC document. The video level is in
// the CVBS unit: IRE for NTSC, mV for PAL. A frame of `frame_samples` output
// samples is decoded from RF in blocks of `block_rf` RF samples to
// `block_out` output samples, the exact ratio of the two rates.
// Immutable; safe to share between threads.
struct Standard {
  std::string name;
  double out_rate_hz;
  double frame_period_s;
  int frame_samples;
  double origin_s;
  double blanking_hz;
  double hz_per_unit;
  double t1_s;
  double t2_s;
  std::array<DelayPoint, kPredistortionPoints> predistortion;
  double rf_band_low_hz;
  double rf_band_high_hz;
  double video_pass_hz;
  double video_stop_hz;
  std::int64_t block_rf;
  std::int64_t block_out;
  int blanking_code;
  double codes_per_unit;
  std::array<Subcarrier, 2> subcarriers;
  double subcarrier_pass_hz;
  double subcarrier_stop_hz;
  // WAV samples (48 kHz) per frame, as numerator/denominator.
  std::int64_t audio_per_frame_numerator;
  std::int64_t audio_per_frame_denominator;
};

// IEC 60857 (NTSC) and IEC 60856 (PAL).
const Standard& Ntsc();
const Standard& Pal();
// "NTSC" or "PAL" in any case; throws std::invalid_argument otherwise.
const Standard& StandardNamed(std::string_view name);

// Declared filter edges (reference_demod's own declarations).
// The raised-cosine edge of the FM band.
inline constexpr double kRfEdgeHz = 1.0e6;
// The band the carrier's phase and amplitude are fitted over: it holds the
// carrier and both first chroma sidebands of either standard at every level
// (PAL 2.3-12.4 MHz, NTSC 4.0-12.9 MHz), and stops below the carrier's third
// harmonic and a capture's anti-alias edge (the DdD's is -3 dB near 13.8 MHz).
inline constexpr double kFitBandLowHz = 1.5e6;
inline constexpr double kFitBandHighHz = 14.0e6;

// 1 in [low, high], falling to 0 over `edge` outside it (raised cosine).
double RaisedCosineBand(double f, double low, double high, double edge);
// 1 to `pass`, 0 from `stop`, a raised cosine between (even in f).
double RaisedCosineLowpass(double f, double pass_hz, double stop_hz);
// The video low-pass: flat to the standard's pass edge, zero from its stop
// edge.
double VideoLowpass(double f, const Standard& standard);
// The exact inverse of the IEC 60857/60856 §9.2.4 pre-emphasis:
// (1 + jωt2)/(1 + jωt1).
Complex DeEmphasis(double f, const Standard& standard);
// The playback equaliser the group-delay pre-distortion presumes (IEC 60857
// §9.1.7, IEC 60856 §9.1.6): a group delay of -t_d(f), t_d interpolated
// linearly in the table and held beyond its last point; the phase is
// -2π∫τ df, odd in f. Evaluated at every f in `frequencies`.
std::vector<Complex> PlaybackEqualiser(std::span<const double> frequencies,
                                       const Standard& standard);
// De-emphasis times the video low-pass, and the playback equaliser when
// `equalise` is set, at every f in `frequencies`.
std::vector<Complex> VideoFilter(std::span<const double> frequencies,
                                 bool equalise, const Standard& standard);

}  // namespace reference_demod
