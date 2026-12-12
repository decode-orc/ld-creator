/*
 * File:        readout_noise.h
 * Module:      optical_readout
 * Purpose:     Disc surface noise and detector noise: spectra, calibration
 *              and the predicted video signal-to-noise ratio
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <vector>

#include "ld_creator/dsp/edge_response_table.h"
#include "ld_creator/dsp/spur_lines.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/project/project_config.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// The noise keys' reference (S9 note, "Surface noise"; registers
// S9.noise_reference and S12.noise_cnr): the carrier-to-noise ratio is that
// of the ideal disc's carrier (pit contrast 1, stripes, IEC 60857-1986 11.1
// reference optics) at the IEC 60857-1986 12.3.1 HFMI reference frequency,
// 802 pits/mm, read at 10.1 m/s (the 4.7.2 CLV minimum, so 8.1 MHz), with
// the noise measured in 30 kHz (IEC 60857-1986 Amendment 2 13.1.5,
// Figure 25: RBW 30 kHz).
inline constexpr double kNoiseReferenceSpeedMS = 10.1;
inline constexpr double kNoiseBandwidthHz = 30.0e3;

// Grid of the surface noise along the track (register
// S11.noise_rendering): 0.25 µm, so its Nyquist frequency, 2 000 cycles/mm,
// is above every frequency the windowed kernel passes and the rendered
// noise is stationary.
inline constexpr double kNoiseGridSpacingM = 0.25e-6;

// Window of the surface-noise kernel (register S11.noise_rendering): the
// kernel is used unchanged within ±5 µm and tapered to zero by a raised
// cosine over the next 5 µm.
inline constexpr double kNoiseKernelCoreM = 5.0e-6;
inline constexpr double kNoiseKernelTaperM = 5.0e-6;

// The amplitude of the reference carrier's fundamental, (2/π)·H(802
// pits/mm) at the reference optics, in photocurrent units (land = 1):
// 0.13571. Pure function.
double ReferenceCarrierAmplitude();

// R(ν) = ∫ |H₂(ν, ν_y)|² dν_y over the optics' pass band, in cycles per
// metre: the along-track spectrum that two-dimensional white roughness gives
// through the spot (S11 note, "Disc noise"). With ν_y = Y·(1 − t²),
// Y = √(fc² − ν²), and 32-point Gauss–Legendre on each half. Pure function.
double RoughnessSpectrum(const ReadoutTransferModel& model, double along_per_m);

// ρ: the scale of the surface noise's two-sided spatial power spectrum in
// the photocurrent, P(ν) = ρ·R(ν) (land = 1; ρ in m²), chosen so that the
// reference carrier has `cnr_db` in 30 kHz:
//   ρ = (A_ref²/2)·v_ref / (2·R_ref(802 pits/mm)·B·10^(cnr/10)).
// Pure function.
double RoughnessDensity(double cnr_db);

// The surface-noise kernel for a readout model: the windowed inverse
// transform of √R, k(u) = 2∫₀^fc √R(ν)·cos(2πνu) dν, on the 512 nodes of
// the readout kernel, as a table whose Slope() is k (EdgeResponseTable).
// Zero phase: a stationary Gaussian process is set by its spectrum alone.
EdgeResponseTable MakeRoughnessKernel(const ReadoutTransferModel& model);

// The standard deviation, per 80 MHz readout sample, of white detector
// noise whose one-sided density S gives the reference carrier `cnr_db` in
// 30 kHz: σ² = S·Fr/2, S = (A_ref²/2) / (B·10^(cnr/10)). Pure function.
double DetectorNoiseSigma(double cnr_db);

// The unweighted video signal-to-noise ratio at blanking predicted for the
// surface noise of `config` on the §11 reference player of the run's
// standard (the configured optics and pit geometry, in focus, noiseless and
// flat), at track speed `speed_m_s` (S9 note, "Video signal-to-noise
// ratio"):
//   σ_f² = ∫₀^B f²·|D(f)|²·[S(f_c + f) + S(f_c − f)] / A_c² df,
//   SNR = 20·log10(Δ_w / σ_f),
// with S(f) = 2ρ·R(f/v)/v the noise's one-sided density, A_c the
// blanking carrier's amplitude (m·(2/π)·|H_eff(f_c/v)| in the linear model;
// the 50 % train's fundamental at f_c/v in the phase-pit model), D the
// de-emphasis (1 + jωt₂)/(1 + jωt₁) of the S4 time constants, Δ_w the
// deviation from blanking to white (NTSC: S5 deviation × 100/140; PAL: S5
// deviation) and B the standard's video band (NTSC 4.2 MHz, PAL 5.5 MHz).
// `config` must have disc_replicator.noise_cnr_db set and be valid. Pure
// function.
double PredictedVideoSnrDb(const ProjectConfig& config,
                           const StandardTiming& timing, double speed_m_s);

// `spurs` at the readout rate Fr, in photocurrent units (land = 1), each
// level over the reference carrier's power, (A_ref)²/2 with A_ref =
// ReferenceCarrierAmplitude() (S12 and S13 notes, "Spurs"): the noise keys'
// reference, so a spur's level and a noise key read on one scale. Pure
// function.
SpurLines ReferenceSpurLines(const std::vector<SpurConfig>& spurs);

}  // namespace ld_creator
