/*
 * File:        iec_60857.h
 * Module:      standards
 * Purpose:     IEC 60857 (LaserVision NTSC) nominal values used as defaults
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>

namespace ld_creator::iec60857 {

// Nominal values only; their tolerances are checked by the project
// validator. Each names its parameter-register row.

// IEC 60857-1986 9.2.4, Figure 9: video pre-emphasis zero time constant t1
// (register S4.t1).
inline constexpr double kPreEmphasisT1Ns = 320.0;
// IEC 60857-1986 9.2.4, Figure 9: video pre-emphasis pole time constant t2
// (register S4.t2).
inline constexpr double kPreEmphasisT2Ns = 120.0;

// IEC 60857-1986 9.2.2: main carrier at blanking level (register
// S5.blanking_frequency).
inline constexpr double kBlankingCarrierHz = 8.1e6;
// IEC 60857-1986 9.2.3: carrier deviation from sync tip to white (register
// S5.deviation).
inline constexpr double kSyncToWhiteDeviationHz = 1.7e6;

// IEC 60857-1986 11.1.2 (Amendment 2): numerical aperture of the reference
// readout objective (register S11.numerical_aperture).
inline constexpr double kReadoutNumericalAperture = 0.40;
// IEC 60857-1986 11.1.3: intensity at the objective's rim relative to its
// centre (register S11.rim_intensity).
inline constexpr double kReadoutRimIntensity = 0.23;

// IEC 60857-1986 4.19.1: corner frequency of the time-base error limit's
// roll-off (register S10.time_base_error).
inline constexpr double kTimeBaseErrorCornerHz = 30.0;

// IEC 60857-1986 8.3, Figure 5: audio pre-emphasis time constant t1. The
// NTSC transcription has no value; Isailović 1.9.1 gives 75 µs (register
// A3.t1).
inline constexpr double kAudioPreEmphasisT1Us = 75.0;
// IEC 60857-1986 8.1: ±100 kHz deviation at 100 % modulation, here a
// low-frequency full-scale sample (register A4.deviation, decision 1).
inline constexpr double kAudioDeviationAtFullScaleKhz = 100.0;
// IEC 60857-1986 8.1: "The instantaneous peak deviation at all times shall
// be less than ±150 kHz" (register A4.peak_limit).
inline constexpr double kAudioPeakDeviationLimitHz = 150e3;
// IEC 60857-1986 8: channel I at 146.25 fH and channel II at 178.75 fH,
// as quarters of fH (registers A4.f1, A4.f2).
inline constexpr std::int64_t kAudioChannelIQuarterLines = 585;
inline constexpr std::int64_t kAudioChannelIIQuarterLines = 715;
inline constexpr std::int64_t kQuartersPerLine = 4;
// IEC 60857-1986 7.2.2: each audio subcarrier at −26 dB relative to the
// main carrier (register S6.analogue_level).
inline constexpr double kAnalogueAudioLevelDb = -26.0;
// IEC 60857-1986 Amendment 2 13.4: −30 dB when the disc also carries EFM
// (register S6.analogue_level, decision 4).
inline constexpr double kAnalogueAudioLevelWithEfmDb = -30.0;
// IEC 60857-1986 7.2.2 and Amendment 2 13.4: ±1 dB about the level.
inline constexpr double kAnalogueAudioLevelToleranceDb = 1.0;
// IEC 60857-1986 Amendment 2 13.1.5: EFM at −27 dB relative to the main
// carrier (register S6.efm_level).
inline constexpr double kEfmLevelDb = -27.0;
// IEC 60857-1986 Amendment 2 Figure 24: high-pass t1 = 75 µs, pre-emphasis
// pole t2 = 5 µs and zero t3 = 318 ns (register E2.hp_t1, E2.pe_t2,
// E2.pe_t3).
inline constexpr double kEfmHighPassT1Us = 75.0;
inline constexpr double kEfmPreEmphasisT2Us = 5.0;
inline constexpr double kEfmPreEmphasisT3Ns = 318.0;

}  // namespace ld_creator::iec60857
