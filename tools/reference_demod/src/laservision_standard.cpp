/*
 * File:        laservision_standard.cpp
 * Module:      reference_demod
 * Purpose:     NTSC and PAL LaserVision values and filters
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "laservision_standard.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "numeric.h"

namespace reference_demod {
namespace {

// NTSC 4fsc: fsc = 315/88 MHz (SMPTE 170M), the output rate is 63/176 of 40
// MHz.
constexpr double kNtscFscHz = 315e6 / 88;
constexpr double kNtscOutRateHz = 4 * kNtscFscHz;
constexpr double kNtscFramePeriodS = 1001.0 / 30000;
constexpr int kNtscFrameSamples = 525 * 910;
// SMPTE 244M §3.1-§3.2: 0H falls 57/90 of a sample before stored sample 0.
constexpr double kNtscOriginSamples = 57.0 / 90;
// PAL 4fsc, fsc = (1135/4 + 1/625)·15 625 Hz (ITU-R BT.1700 Part B).
constexpr double kPalOutRateHz = 17'734'475.0;
constexpr double kPalFramePeriodS = 1.0 / 25;
constexpr int kPalFrameSamples = 709'379;
// The playback equaliser's phase table: points from 0 to the highest |f|.
constexpr int kEqualiserGridPoints = 20001;
constexpr double kHzPerMhz = 1e6;
constexpr double kSecondsPerNs = 1e-9;

// Each standard is one constant: its values carry their sources here.
const Standard& MakeNtsc() {
  static const Standard kStandard{
      .name = "NTSC",
      .out_rate_hz = kNtscOutRateHz,
      .frame_period_s = kNtscFramePeriodS,
      .frame_samples = kNtscFrameSamples,
      .origin_s = kNtscOriginSamples / kNtscOutRateHz,
      // IEC 60857 §9.2.1-§9.2.3: blanking 8.1 MHz; sync tip (-40 IRE) to
      // white (100 IRE) spans 1.7 MHz.
      .blanking_hz = 8.1e6,
      .hz_per_unit = 1.7e6 / 140,
      // IEC 60857 §9.2.4: pre-emphasis (1 + jωt1)/(1 + jωt2).
      .t1_s = 320e-9,
      .t2_s = 120e-9,
      // IEC 60857 §9.1.7: pre-distortion t_d(f), relative to 0.5 MHz.
      .predistortion = {{{0.0, 0.0},
                         {0.5, 0.0},
                         {2.0, -15.0},
                         {3.0, -45.0},
                         {3.58, -80.0},
                         {4.0, -135.0},
                         {4.2, -200.0}}},
      // The FM band passed to the demodulator.
      .rf_band_low_hz = 1.5e6,
      .rf_band_high_hz = 18.5e6,
      // The video low-pass: flat over the band the metrics use.
      .video_pass_hz = 4.6e6,
      .video_stop_hz = 6.0e6,
      // 40 MHz : 4fsc = 176 : 63.
      .block_rf = 176,
      .block_out = 63,
      // CVBS NTSC preset: blanking 240, 5.6 codes per IRE (white 800).
      .blanking_code = 240,
      .codes_per_unit = 5.6,
      // IEC 60857 §8: channel I at 146.25 fH, channel II at 178.75 fH; as
      // fractions of the 40 MHz RF rate, 81/1408 and 9/128 exactly.
      .subcarriers = {{{81, 1408}, {9, 128}}},
      .subcarrier_pass_hz = 200e3,
      .subcarrier_stop_hz = 330e3,
      // 8008/5 WAV samples per frame (CVBS spec, audio-video sync).
      .audio_per_frame_numerator = 8008,
      .audio_per_frame_denominator = 5,
  };
  return kStandard;
}

const Standard& MakePal() {
  static const Standard kStandard{
      .name = "PAL",
      .out_rate_hz = kPalOutRateHz,
      .frame_period_s = kPalFramePeriodS,
      .frame_samples = kPalFrameSamples,
      // CVBS spec, PAL preset: 0H midway between two samples.
      .origin_s = 0.5 / kPalOutRateHz,
      // IEC 60856 §9.2.2-§9.2.3: blanking 7.1 MHz; 800 kHz from blanking to
      // white (700 mV).
      .blanking_hz = 7.1e6,
      .hz_per_unit = 800e3 / 700,
      // IEC 60856 §9.2.4, Figure 12.
      .t1_s = 400e-9,
      .t2_s = 100e-9,
      // IEC 60856 §9.1.6: pre-distortion t_d(f), relative to 0.5 MHz.
      .predistortion = {{{0.0, 0.0},
                         {0.5, 0.0},
                         {2.0, -10.0},
                         {3.0, -35.0},
                         {4.0, -85.0},
                         {4.43, -135.0},
                         {4.8, -200.0}}},
      // As NTSC's from below; above, clear of the third harmonic of the
      // 6.757 MHz sync tip (20.3 MHz).
      .rf_band_low_hz = 1.5e6,
      .rf_band_high_hz = 16.0e6,
      // Flat over line 20's 5.8 MHz packet (IEC 60856 Figure 8), zero below
      // 4fsc/2.
      .video_pass_hz = 6.0e6,
      .video_stop_hz = 7.5e6,
      // One frame of each: coprime.
      .block_rf = 1'600'000,
      .block_out = kPalFrameSamples,
      // CVBS PAL preset: blanking 256, white 844 (588 codes for 700 mV).
      .blanking_code = 256,
      .codes_per_unit = 588.0 / 700,
      // IEC 60856 §8: channel I at 43.75 fH, channel II at 68.25 fH:
      // 35/2048 and 273/10 240 of 40 MHz exactly.
      .subcarriers = {{{35, 2048}, {273, 10'240}}},
      .subcarrier_pass_hz = 170e3,
      .subcarrier_stop_hz = 240e3,
      // 1920 WAV samples per frame (CVBS spec, audio-video sync).
      .audio_per_frame_numerator = 1920,
      .audio_per_frame_denominator = 1,
  };
  return kStandard;
}

double RaisedCosine(double x) {
  return 0.5 * (1.0 + std::cos(std::numbers::pi * std::clamp(x, 0.0, 1.0)));
}

}  // namespace

const Standard& Ntsc() { return MakeNtsc(); }

const Standard& Pal() { return MakePal(); }

const Standard& StandardNamed(std::string_view name) {
  std::string upper(name);
  std::transform(upper.begin(), upper.end(), upper.begin(),
                 [](unsigned char c) { return std::toupper(c); });
  if (upper == "NTSC") {
    return Ntsc();
  }
  if (upper == "PAL") {
    return Pal();
  }
  throw std::invalid_argument("no LaserVision standard '" + std::string(name) +
                              "' (NTSC or PAL)");
}

double RaisedCosineBand(double f, double low, double high, double edge) {
  const double a = std::abs(f);
  if (a < low) {
    return RaisedCosine((low - a) / edge);
  }
  if (a > high) {
    return RaisedCosine((a - high) / edge);
  }
  return 1.0;
}

double RaisedCosineLowpass(double f, double pass_hz, double stop_hz) {
  return RaisedCosine((std::abs(f) - pass_hz) / (stop_hz - pass_hz));
}

double VideoLowpass(double f, const Standard& standard) {
  return RaisedCosineLowpass(f, standard.video_pass_hz, standard.video_stop_hz);
}

Complex DeEmphasis(double f, const Standard& standard) {
  const Complex w(0.0, 2.0 * std::numbers::pi * f);
  return (1.0 + w * standard.t2_s) / (1.0 + w * standard.t1_s);
}

std::vector<Complex> PlaybackEqualiser(std::span<const double> frequencies,
                                       const Standard& standard) {
  std::vector<double> fm;
  std::vector<double> td;
  for (const DelayPoint& p : standard.predistortion) {
    fm.push_back(p.frequency_mhz * kHzPerMhz);
    td.push_back(p.delay_ns * kSecondsPerNs);
  }
  double top = fm.back();
  for (double f : frequencies) {
    top = std::max(top, std::abs(f));
  }
  const std::vector<double> grid = Linspace(0.0, top, kEqualiserGridPoints);
  std::vector<double> phase(grid.size(), 0.0);
  double sum = 0.0;
  double previous_tau = -Interp(grid[0], fm, td);
  for (std::size_t i = 1; i < grid.size(); ++i) {
    const double tau = -Interp(grid[i], fm, td);
    sum += 0.5 * (tau + previous_tau) * (grid[i] - grid[i - 1]);
    phase[i] = -2.0 * std::numbers::pi * sum;
    previous_tau = tau;
  }
  std::vector<Complex> out(frequencies.size());
  for (std::size_t i = 0; i < frequencies.size(); ++i) {
    const double f = frequencies[i];
    const double sign = f > 0 ? 1.0 : (f < 0 ? -1.0 : 0.0);
    out[i] = std::polar(1.0, sign * Interp(std::abs(f), grid, phase));
  }
  return out;
}

std::vector<Complex> VideoFilter(std::span<const double> frequencies,
                                 bool equalise, const Standard& standard) {
  std::vector<Complex> g(frequencies.size());
  for (std::size_t i = 0; i < frequencies.size(); ++i) {
    g[i] = DeEmphasis(frequencies[i], standard) *
           VideoLowpass(frequencies[i], standard);
  }
  if (equalise) {
    const std::vector<Complex> e = PlaybackEqualiser(frequencies, standard);
    for (std::size_t i = 0; i < g.size(); ++i) {
      g[i] *= e[i];
    }
  }
  return g;
}

}  // namespace reference_demod
