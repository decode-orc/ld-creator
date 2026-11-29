/*
 * File:        phase_pit_optics.h
 * Module:      optical_readout
 * Purpose:     S11 phase-pit readout: scalar diffraction from phase pits
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <vector>

#include "ld_creator/dsp/complex_value.h"
#include "ld_creator/dsp/gauss_legendre.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/standards/iec_60857.h"

namespace ld_creator {

// The readout optics and pressed pit that the phase-pit model reads (S11
// note, "Phase-pit readout"). The defaults are the IEC 60857 reference
// objective's (registers S11.numerical_aperture, S11.rim_intensity).
struct PhasePitOptics {
  double numerical_aperture = iec60857::kReadoutNumericalAperture;
  double rim_intensity = iec60857::kReadoutRimIntensity;
  PitCrossSection pit;
  ReadoutAberration aberration;
};

// The discretisations of the phase-pit model (S11 note, "Phase-pit
// readout", "Computing it"). The model uses the defaults; other values serve
// convergence studies only (scripts/phase_pit_convergence.cpp).
//
// G_k's chord: Gauss–Legendre points, and the spectrum Q's table nodes per
// unit of NA/λ (register S11.phase_pit_quadrature).
inline constexpr std::size_t kPhasePitChordOrder = 32;
inline constexpr int kPhasePitSpectrumPerUnit = 512;
// BuildPhasePitSpectra's pupil quadrature: points per panel in θ and across
// (register S11.phase_pit_quadrature).
inline constexpr std::size_t kPhasePitGridPanelOrder = 6;
inline constexpr std::size_t kPhasePitGridAcrossOrder = 24;
// PhasePitPeriodicResponse's pupil quadrature: points per panel in θ and
// across.
inline constexpr std::size_t kPhasePitTrainPanelOrder = 16;
inline constexpr std::size_t kPhasePitTrainAcrossOrder = 64;
// Grid density of PhasePitSpectra: points per normalised unit NA/λ
// (register S11.phase_pit_grid).
inline constexpr int kPhasePitGridPerUnit = 40;
// Register S11.phase_pit_modes: the modes kept, λ_j ≥ this × λ₁.
inline constexpr double kPhasePitModeFloor = 1e-4;
// A track's part of a mode is dropped when its energy is below this × λ₁.
inline constexpr double kPhasePitTrackPartFloor = 1e-10;

// PhasePitPupilField's discretisation.
struct PhasePitFieldSettings {
  std::size_t chord_order = kPhasePitChordOrder;
  int spectrum_per_unit = kPhasePitSpectrumPerUnit;
};

// BuildPhasePitSpectra's discretisation. The pupil is cut at every grid
// frequency, and each such panel is split into `panel_splits` equal panels.
struct PhasePitSpectraSettings {
  int grid_per_unit = kPhasePitGridPerUnit;
  int panel_splits = 1;
  std::size_t panel_order = kPhasePitGridPanelOrder;
  std::size_t across_order = kPhasePitGridAcrossOrder;
  double mode_floor = kPhasePitModeFloor;
  double track_part_floor = kPhasePitTrackPartFloor;
};

// PhasePitPeriodicResponse's pupil quadrature.
struct PhasePitTrainSettings {
  std::size_t panel_order = kPhasePitTrainPanelOrder;
  std::size_t across_order = kPhasePitTrainAcrossOrder;
};

// The pit floor's reflectance against the land, less one: e^{iφ} − 1 for
// the round-trip floor phase φ (S9 note, "Contrast of a depth"). Pure
// function.
ComplexValue PitFloorContrast(double floor_phase_rad);

// The complex contrast at fractional depth f across a wall, relative to the
// floor's: (e^{iφf} − 1)/(e^{iφ} − 1). Its real part at φ = π is the linear
// model's WallContrast. Pure function.
ComplexValue PhaseWallContrast(const PitCrossSection& pit,
                               double depth_fraction);

// Q(ν_y) = ∫ q(y)·cos(2πν_y y) dy for the complex cross-track profile q of
// the phase pit (1 on the floor, PhaseWallContrast on the walls), in metres,
// and its derivative dQ/dν_y in m². Gauss–Legendre over the floor (32
// points) and each wall (16). Pure functions.
ComplexValue PhasePitCrossTrackSpectrum(const PitCrossSection& pit,
                                        double across_per_m);
ComplexValue PhasePitCrossTrackSlope(const PitCrossSection& pit,
                                     double across_per_m);

// The along-track transfer of the pit walls' signed part (S11 note,
// "Phase-pit readout"): with r(u) = PhaseWallContrast(u/s + ½) the complex
// rise across a pit start and e₊(u) = r(u) − H(u) its departure from a
// vertical wall, e_a its odd part,
//   S(ν) = 1 + 2πν·2∫₀^{s/2} e_a(u)·sin(2πνu) du.
// At φ = π it equals AlongTrackWallTransfer. 1 for vertical walls. Pure
// function.
ComplexValue PhasePitWallTransfer(const PitCrossSection& pit,
                                  double along_per_m);

// The field the phase pits diffract into the objective's pupil (S11 note,
// "Phase-pit readout"). Pupil coordinates ξ = (along, across) and spatial
// frequencies are normalised to NA/λ. The incident pupil is
// P(η) = exp(−β|η|²/2)·exp(i·2π·W(η)/λ) for |η| ≤ 1, as in
// AberratedTransfer. For a track of pits centred at y_k across the track
// (relative to the spot, positive outward), the field in the pupil from the
// along-track spatial frequency f is
//   G_k(ξ, f) = ∫ P(ξ − (f, g))·Q(g·NA/λ)·e^{−2πi·g·y_k·NA/λ} dg·NA/λ,
// the integral over the chord |ξ − (f, g)| ≤ 1 by Gauss–Legendre
// (settings.chord_order points, 32 by default). Q is tabulated per track at
// spacing 1/settings.spectrum_per_unit (1/512) on |g| ≤ 2 with cubic Hermite
// interpolation. Immutable after construction; safe to share between
// threads.
class PhasePitPupilField {
 public:
  PhasePitPupilField(const PhasePitOptics& optics,
                     std::vector<double> track_offsets_m,
                     const PhasePitFieldSettings& settings = {});

  [[nodiscard]] std::size_t TrackCount() const { return offsets_m_.size(); }
  [[nodiscard]] const PhasePitOptics& Optics() const { return optics_; }
  // NA/λ: one normalised unit of spatial frequency, in cycles per metre.
  [[nodiscard]] double UnitPerM() const { return unit_per_m_; }
  // e^{iφ} − 1 of the pit floor.
  [[nodiscard]] ComplexValue FloorContrast() const { return contrast_; }
  // P(ξ).
  [[nodiscard]] ComplexValue Incident(double along, double across) const;
  // ∫|P|² over the pupil, the land's photocurrent before normalisation.
  [[nodiscard]] double IncidentPower() const { return incident_power_; }
  // out[k] = G_k(ξ, f) for every track k, at normalised frequency f.
  void Diffracted(double xi_along, double xi_across, double along,
                  ComplexValue* out) const;
  // S(f) at normalised frequency f.
  [[nodiscard]] ComplexValue WallTransfer(double along) const;

 private:
  [[nodiscard]] ComplexValue Pupil(double along, double across) const;
  [[nodiscard]] ComplexValue Spectrum(std::size_t track, double g) const;

  PhasePitOptics optics_;
  std::vector<double> offsets_m_;
  double unit_per_m_;
  double beta_;
  double wave_number_;
  ComplexValue contrast_;
  double incident_power_;
  PupilAberration aberration_;
  GaussLegendreRule chord_rule_;
  int spectrum_per_unit_;
  // Per track: value and slope of the tabulated spectrum at g = −2 + i/N,
  // N = spectrum_per_unit_.
  std::vector<std::vector<ComplexValue>> spectrum_value_;
  std::vector<std::vector<ComplexValue>> spectrum_slope_;
};

// The photocurrent read from 50 %-duty pit trains of one spatial frequency,
// the same on every track of `field`, in phase (S11 note, "Phase-pit
// readout"): i(s) = Σ_n I_n·e^{2πinνs}, land = 1.
struct PhasePitTrainResponse {
  // I_n for n = 0 … 2M, where M is the highest harmonic below the cut-off.
  std::vector<ComplexValue> harmonics;
  double mean = 0.0;
  double minimum = 0.0;
  double maximum = 0.0;
  // Peak amplitude of the fundamental, 2|I₁|.
  [[nodiscard]] double Fundamental() const;
};

// The train's photocurrent by direct quadrature over the pupil: the pupil
// is cut into panels at ±1 and at every m·ν ± 1 (breaks closer than 1e-12
// merged), each integrated with settings.panel_order points in θ (16;
// ξ = a + (b − a)(1 − cos θ)/2, which makes the chord ends' square roots
// smooth) and settings.across_order across (64). The minimum and maximum are
// taken from 4096 points of one period. Pure function.
PhasePitTrainResponse PhasePitPeriodicResponse(
    const PhasePitPupilField& field, double frequency_per_m,
    const PhasePitTrainSettings& settings = {});

// The HFMI that the phase-pit model predicts with these optics (nominal
// focus, one track): the peak-to-peak of the 802 pits/mm train's
// photocurrent, (V₂ − V₃)/V₁ with V₁ = 1 (IEC 60857-1986 12.3.1). The
// validator and the resolved project pass the 11 reference optics.
double PredictedPhasePitHfmi(double numerical_aperture, double rim_intensity,
                             const PitCrossSection& pit);

// The rendering spectra of the phase-pit model (S11 note, "Phase-pit
// readout"), on the grid f_m = m·Δf, |m| ≤ 2·kPhasePitGridPerUnit, with
// Δf = (NA/λ)/kPhasePitGridPerUnit: the dual of a pit pattern periodic in
// kPhasePitGridPerUnit·λ/NA (63.3 µm at NA 0.40). The photocurrent is
//   i(s) = 1 + 2·Re[c·Σ_k (h_k ⋆ a_k)(X_k)] + |c|²·Σ_j |Σ_k (ℓ_jk ⋆ a_k)(X_k)|²
// with a_k the pit pattern of track k read at X_k, h_k the kernel whose
// transform is linear[k] and ℓ_jk that of modes[j][k].
struct PhasePitSpectra {
  double spacing_per_m = 0.0;
  ComplexValue contrast;
  // linear[k][m + 2G], modes[j][k][m + 2G] (G = kPhasePitGridPerUnit).
  std::vector<std::vector<ComplexValue>> linear;
  std::vector<std::vector<std::vector<ComplexValue>>> modes;
  // The eigenvalue of each mode, |L_j|² summed over tracks and grid.
  std::vector<double> eigenvalues;
  // Whether track k's part of mode j is kept (S11.phase_pit_modes).
  std::vector<std::vector<bool>> mode_on_track;
};

// Builds the spectra: G_k(ξ, f_m) at a pupil quadrature cut at every grid
// frequency (by default 80 panels of 6 points in θ, 24 across), the linear
// transfer H_k(f_m) = ∫ P*·G_k dξ / ∫|P|², the bilinear matrix
// B = ∫ G·Gᴴ dξ / ∫|P|² over every (track, frequency) pair, its pivoted
// Cholesky factor (relative tolerance 1e-12) and the factor's leading
// eigenpairs above settings.mode_floor. `settings.grid_per_unit` takes the
// place of kPhasePitGridPerUnit above. `threads` (≥ 1) only shares the
// work; the result does not depend on it. About 1–3 s with the defaults.
PhasePitSpectra BuildPhasePitSpectra(
    const PhasePitPupilField& field, unsigned int threads,
    const PhasePitSpectraSettings& settings = {});

}  // namespace ld_creator
