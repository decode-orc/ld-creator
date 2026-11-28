/*
 * File:        readout_optics.h
 * Module:      optical_readout
 * Purpose:     Focus, tilt and pit cross-section in the readout transfer
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <optional>

#include "ld_creator/dsp/complex_value.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// IEC 60857-1986 5.1, Figure 1a: the nominal substrate (dotted line) for
// which the reference objective is designed (registers S9.substrate_index,
// S9.substrate_thickness).
inline constexpr double kSubstrateIndex = 1.525;
inline constexpr double kSubstrateThicknessM = 1.225e-3;

// The static focus error and tilt of the information plane against the
// reference optics (S10 note, "Focus and tilt"; S11 note, "Aberrations").
struct ReadoutAberration {
  // Information plane behind (+) or in front of (−) the spot's focus,
  // measured in the substrate.
  double focus_error_m = 0.0;
  // Disc normal against the optical axis: across the track (radial) and
  // along it (tangential).
  double radial_tilt_rad = 0.0;
  double tangential_tilt_rad = 0.0;

  [[nodiscard]] bool IsNone() const {
    return focus_error_m == 0.0 && radial_tilt_rad == 0.0 &&
           tangential_tilt_rad == 0.0;
  }
  // Only a tangential tilt makes the spot asymmetric along the track
  // (S11 note, "Aberrations").
  [[nodiscard]] bool IsSymmetricAlongTrack() const {
    return tangential_tilt_rad == 0.0;
  }

  static ReadoutAberration FromConfig(const PlaybackMechanicsConfig& config);
};

// The wavefront aberration W(η) in metres over the pupil, η = (along,
// across) normalised to the pupil radius (S11 note, "Aberrations"):
//
//   defocus:  W_d = Δz·(√(n² − NA²|η|²) − n)
//   tilt:     W_t = d·(√(n² − 1 + c_N²) − c_N) − d·(√(n² − 1 + c_z²) − c_z)
//
// where c_N = s·N and c_z = s·ẑ for the ray direction in air
// s = (NA·η, √(1 − NA²|η|²)) (sine condition), N is the tilted disc normal,
// and d, n are the nominal substrate thickness and index. The plate's
// untilted path is the objective's design and is subtracted. The value and
// gradient at η = 0 (piston and the spot's lateral shift) are removed: a
// shift along the track is a constant delay and one across it is taken up
// by the tracking servo (S10 note).
//
// Uses only + − × ÷ and std::sqrt (correctly rounded), so the value is the
// same on every host. Immutable; safe to share between threads.
class PupilAberration {
 public:
  PupilAberration(double numerical_aperture, ReadoutAberration aberration);

  [[nodiscard]] double operator()(double along, double across) const;

 private:
  [[nodiscard]] double Raw(double along, double across) const;

  double numerical_aperture_;
  ReadoutAberration aberration_;
  double normal_[3] = {0.0, 0.0, 1.0};
  double piston_ = 0.0;
  double gradient_along_ = 0.0;
  double gradient_across_ = 0.0;
};

// The two-dimensional transfer function of the aberrated readout at
// spatial frequency (along, across) in cycles per metre: the normalised
// autocorrelation of the generalised pupil P = a·exp(i·2π·W/λ),
//   H(ν) = ∫ P(η)·P*(η − ν) dη / ∫ |P|² dη,
// the Fourier transform of the spot's intensity (S11 note, "Aberrations").
// Integrated over both halves of the lens with x = cos θ along the shift
// and 32-point Gauss–Legendre across it (40 points along). Equals
// ReadoutTransfer() at
// W = 0 within 1e-12 (unit tests). Pure function; O(2560).
ComplexValue AberratedTransfer(double along_per_m, double across_per_m,
                               double numerical_aperture, double rim_intensity,
                               const PupilAberration& aberration);

// The pressed pit's cross-section (S9 note, "Pit geometry").
struct PitCrossSection {
  // Width at half depth.
  double width_m = 0.0;
  // Horizontal extent of each wall: depth·tan(wall angle).
  double wall_run_m = 0.0;
  // Round-trip phase depth of the pit floor, 4π·n·depth/λ.
  double floor_phase_rad = 0.0;
};

// λ/(4n): the depth whose floor reflects in antiphase with the land
// (register S9.pit_depth_optimum).
double OptimumPitDepthM();

// The master pit depth in nm: the configured value, or the optimum.
// Projects and resolved projects give depth in nm, so the default is also
// formed in nm, and a resolved project reproduces it exactly.
double MasterPitDepthNm(const DiscReplicatorConfig& config);

// The pressed pit, or nothing when the project leaves the geometry out.
std::optional<PitCrossSection> PitCrossSectionFromConfig(
    const DiscReplicatorConfig& config);

// The pit contrast m of a pit with floor phase φ in the linear model,
// (1 − cos φ)/2: 1 at the optimum depth (S9 note). Pure function.
double PitDepthContrast(double floor_phase_rad);

// The fraction of full pit contrast at fractional depth f across a wall,
// (1 − cos φf)/(1 − cos φ) (S9 note).
double WallContrast(const PitCrossSection& pit, double depth_fraction);

// Q(ν) = ∫ q(y)·cos(2πνy) dy, the spectrum of the pit's cross-track
// contrast profile q, in metres. Pure function.
double CrossTrackSpectrum(const PitCrossSection& pit, double across_per_m);

// The along-track transfer of the pit walls: ∫ r′(u)·cos(2πνu) du, with r
// the contrast rise across one wall (S9 note). 1 for vertical walls.
double AlongTrackWallTransfer(const PitCrossSection& pit, double along_per_m);

// The readout's along-track transfer function for the stage (S11 note):
//   stripes, nominal focus:  H(ν), as ReadoutTransfer();
//   otherwise:               S(ν)·∫ H₂(ν, ν_y)·Q(ν_y)·e^(2πi·ν_y·y₀) dν_y,
// with H₂ the two-dimensional transfer (radially symmetric H, or
// AberratedTransfer), Q the cross-track spectrum, S the wall transfer and
// y₀ the centre of the pit track across it, relative to the spot, positive
// outward (S11 note, "Adjacent tracks"): −δ for the track read with a
// tracking offset δ, ∓p − δ for the neighbours at pitch p. For stripes the
// integral is H₂(ν, 0) and y₀ has no effect. Immutable; safe to share.
class ReadoutTransferModel {
 public:
  ReadoutTransferModel(double numerical_aperture, double rim_intensity,
                       std::optional<PitCrossSection> pit,
                       ReadoutAberration aberration,
                       double cross_track_offset_m = 0.0);

  [[nodiscard]] ComplexValue operator()(double along_per_m) const;

  // The IEC §11 reference case, for which the original stripe model and
  // its tables are used unchanged.
  [[nodiscard]] bool IsReference() const {
    return !pit_.has_value() && aberration_.IsNone();
  }
  [[nodiscard]] bool IsEven() const {
    return aberration_.IsSymmetricAlongTrack();
  }
  [[nodiscard]] double CutoffPerM() const { return cutoff_per_m_; }
  [[nodiscard]] double NumericalAperture() const { return numerical_aperture_; }
  [[nodiscard]] double RimIntensity() const { return rim_intensity_; }
  [[nodiscard]] const ReadoutAberration& Aberration() const {
    return aberration_;
  }

  // The two-dimensional transfer H₂ at (along, across) in cycles per
  // metre: the Fourier transform of the spot's intensity.
  [[nodiscard]] ComplexValue TwoDimensional(double along_per_m,
                                            double across_per_m) const;

 private:
  double numerical_aperture_;
  double rim_intensity_;
  double cutoff_per_m_;
  std::optional<PitCrossSection> pit_;
  ReadoutAberration aberration_;
  double cross_track_offset_m_;
  PupilAberration pupil_;
};

// The HFMI a disc with this geometry gives (S9 note):
// m·(4/π)·|H_eff(802 pits/mm)|, nominal focus. The validator and the resolved
// project pass the IEC 60857 11 reference optics, where 12.3 measures it.
double PredictedHfmi(double numerical_aperture, double rim_intensity,
                     const PitCrossSection& pit);

}  // namespace ld_creator
