/*
 * File:        iec_60856.h
 * Module:      standards
 * Purpose:     IEC 60856 (LaserVision PAL) nominal values used as defaults
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>

namespace ld_creator::iec60856 {

// Nominal values only; their tolerances are checked by the project
// validator. Each names its parameter-register row; a row without a (PAL)
// suffix has the same value on both standards. The CX and EFM values
// equal IEC 60857's, whose names the stages use; audio_compressor.cpp and
// efm_signal_shaper.cpp check that at compile time.

// IEC 60856-1986 9.2.4, Figure 12: video pre-emphasis zero time constant t1
// (register S4.t1 (PAL)).
inline constexpr double kPreEmphasisT1Ns = 400.0;
// IEC 60856-1986 9.2.4, Figure 12: video pre-emphasis pole time constant t2
// (register S4.t2 (PAL)).
inline constexpr double kPreEmphasisT2Ns = 100.0;

// IEC 60856-1986 9.2.2: main carrier at blanking level (register
// S5.blanking_frequency (PAL)).
inline constexpr double kBlankingCarrierHz = 7.1e6;
// IEC 60856-1986 9.2.3: carrier deviation from blanking to white (register
// S5.deviation (PAL)). Its span is blanking to white, not NTSC's sync tip
// to white.
inline constexpr double kBlankingToWhiteDeviationHz = 0.8e6;
// IEC 60856-1986 9.2.3: the deviation is specified from blanking (0 mV) to
// white (700 mV), a span of 700 mV (register S5.deviation_span (PAL)).
inline constexpr double kDeviationSpanMv = 700.0;

// IEC 60856-1986 11.1.2: numerical aperture of the reference readout
// objective (register S11.numerical_aperture).
inline constexpr double kReadoutNumericalAperture = 0.40;
// IEC 60856-1986 11.1.3: intensity at the objective's rim relative to its
// centre (register S11.rim_intensity).
inline constexpr double kReadoutRimIntensity = 0.23;

// IEC 60856-1986 4.19.1: corner frequency of the time-base error limit's
// roll-off, CAV at both radii and CLV at 55 mm (register
// S10.time_base_error (PAL)).
inline constexpr double kTimeBaseErrorCornerHz = 25.0;

// IEC 60856-1986 8.3, Figure 5: audio pre-emphasis time constant t1, 75 µs
// ± 1.5 µs (register A3.t1 (PAL)).
inline constexpr double kAudioPreEmphasisT1Us = 75.0;
// IEC 60856-1986 Appendix B, B2 1) to 6), Figure B1: the CX values, equal
// to IEC 60857's (registers A2.*; A2 note, PAL section).
inline constexpr double kCxHighPassHz = 500.0;
inline constexpr double kCxFastAttackS = 1e-3;
inline constexpr double kCxFastReleaseS = 10e-3;
inline constexpr double kCxSlowAttackS = 30e-3;
inline constexpr double kCxSlowReleaseS = 200e-3;
inline constexpr double kCxIntegratorS = 2.0;
inline constexpr double kCxSlowThresholdOfVcr = 0.26;
inline constexpr double kCxCompensatorDecayS = 30e-3;
inline constexpr double kCxCompensatorThresholdOfVcr = 0.52;
inline constexpr double kCxReferenceControlOfFullScale = 0.4;
inline constexpr double kCxKneeOfFullScale = 0.08;
inline constexpr double kCxCurveFrequencyHz = 1000.0;
// IEC 60856-1986 8.1: ±100 kHz deviation at 100 % modulation (register
// A4.deviation).
inline constexpr double kAudioDeviationAtFullScaleKhz = 100.0;
// IEC 60856-1986 8.1: "The instantaneous peak deviation at all times shall
// be less than ±150 kHz" (register A4.peak_limit).
inline constexpr double kAudioPeakDeviationLimitHz = 150e3;
// IEC 60856-1986 8: channel I at 43.75 fH and channel II at 68.25 fH, as
// quarters of fH (registers A4.f1 (PAL), A4.f2 (PAL)).
inline constexpr std::int64_t kAudioChannelIQuarterLines = 175;
inline constexpr std::int64_t kAudioChannelIIQuarterLines = 273;
inline constexpr std::int64_t kQuartersPerLine = 4;
// IEC 60856-1986 7.2.2: each audio subcarrier at −26 ± 1 dB relative to the
// main carrier (register S6.analogue_level (PAL)). With EFM the
// subcarriers are not recorded (IEC 60856-1986 Amendment 2 13.4).
inline constexpr double kAnalogueAudioLevelDb = -26.0;
inline constexpr double kAnalogueAudioLevelToleranceDb = 1.0;
// IEC 60856-1986 Amendment 2 13.1.5: EFM at −27 dB relative to the main
// carrier (register S6.efm_level (PAL)).
inline constexpr double kEfmLevelDb = -27.0;
// IEC 60856-1986 Amendment 2 Figure 25: high-pass t1 = 75 µs, pre-emphasis
// pole t2 = 5 µs and zero t3 = 318 ns, equal to IEC 60857 Amendment 2
// Figure 24's (registers E2.hp_t1, E2.pe_t2, E2.pe_t3; E2 note, PAL
// section).
inline constexpr double kEfmHighPassT1Us = 75.0;
inline constexpr double kEfmPreEmphasisT2Us = 5.0;
inline constexpr double kEfmPreEmphasisT3Ns = 318.0;
// IEC 60856-1986 Amendment 2 13.1.2: the EFM low-pass is −3 dB at
// F_c = 1.75 MHz (register E2.lp_cutoff).
inline constexpr double kEfmLowPassCutoffMhz = 1.75;

}  // namespace ld_creator::iec60856
