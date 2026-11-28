/*
 * File:        iec_60857.h
 * Module:      standards
 * Purpose:     IEC 60857 (LaserVision NTSC) nominal values used as defaults
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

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

}  // namespace ld_creator::iec60857
