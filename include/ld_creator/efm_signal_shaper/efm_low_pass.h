/*
 * File:        efm_low_pass.h
 * Module:      efm_signal_shaper
 * Purpose:     The EFM recorder low-pass of IEC 60857/60856 Amendment 2
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <vector>

#include "ld_creator/dsp/complex_value.h"

namespace ld_creator {

// IEC 60857-1986 Amendment 2 13.1.2 and Figure 23: the EFM low-pass (IEC
// 60856-1986 Amendment 2 Figure 24 has the same components), the
// recommended network read as a doubly terminated ladder in normalised units
// (1 Ω source and load, ω = 1 at the unit frequency), with the centre-tapped
// coils T1–T4 tightly coupled (register E2.lowpass; E2 note, "H_LP from the
// Figure 23 netlist").
//
// The network is a front section and six all-pass sections in cascade:
//   - front: the order-7 elliptic ladder C1, L1∥C2, C3, L2∥C4, C5, L3∥C6, C7
//     and the bridged-T amplitude equaliser C8, R1, R2, R3 + L4. Its
//     transfer function is that of a 9-state pencil s·M − A (state: the node
//     voltages in, b, c, d, e and the currents in L1–L4), terminated in 1 Ω;
//   - four type-A all-pass sections (C9/T1/C10/L5 … C15/T4/C16/L8) and two
//     type-B (L9∥C17 with C18, C19, L10; L11∥C20 with C21, C22, L12). Each is
//     a constant-resistance bridged-T, so it presents 1 Ω to the section
//     before it and the cascade factorises exactly. By Bartlett's bisection
//     its lattice arm is Z = (sT/2)/(1 + s²·T·C9) (type A, series coil T and
//     bridge C9) or Z = sL9/(2 + s²·(L9²/2 + 2·L9·C17)) (type B), and its
//     transfer function is (1 − Z)/(1 + Z).
// The table's dual pairs agree to its four digits (C9 = L5, C10 = T1 and so
// on), not exactly: the drawn type-A sections are all-pass only to about
// 10⁻⁴, and the drawn network differs from this one by at most 7 × 10⁻⁵ in
// H (−83 dB; E2 note, "Assumptions and approximations").

// H_LP at the normalised complex frequency s (ω = 1 at the unit frequency),
// 0 dB in the passband. Pure function.
ComplexValue EfmLowPassNormalisedResponse(ComplexValue s);

// The frequency of the table's ω = 1: the one that puts the whole filter's
// −3 dB point, relative to 0.5 MHz, at F_c = 1.75 MHz (13.1.2; E2 note,
// "Frequency normalisation"), 1.7302 MHz. Found by bisection once
// (thread-safe).
double EfmLowPassUnitFrequencyHz();

// H_LP(j·2π·f) at frequency `frequency_hz`. Pure function.
ComplexValue EfmLowPassResponse(double frequency_hz);

// The 21 poles of H_LP in normalised units: one entry for each real pole and
// one, with positive imaginary part, for each conjugate pair. The front's
// nine are the roots of det(s·M − A), found by the Aberth–Ehrlich iteration
// (each correction 1/trace((s·M − A)⁻¹·M)) and then polished by Newton's
// method; the all-pass sections' twelve follow from their quadratics.
// Computed once (thread-safe).
const std::vector<ComplexValue>& EfmLowPassNormalisedPoles();

}  // namespace ld_creator
