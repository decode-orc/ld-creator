/*
 * File:        readout_noise.cpp
 * Module:      optical_readout
 * Purpose:     Disc surface noise and detector noise: spectra, calibration
 *              and the predicted video signal-to-noise ratio
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/optical_readout/readout_noise.h"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <vector>

#include "ld_creator/dsp/gauss_legendre.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ld_creator/standards/iec_60857.h"

namespace ld_creator {

namespace {

// IEC 60857-1986 11.1.2, 11.1.3: the reference optics.
constexpr double kReferenceNumericalAperture =
    iec60857::kReadoutNumericalAperture;
constexpr double kReferenceRimIntensity = iec60857::kReadoutRimIntensity;

// Cross-track quadrature of R(ν): points on each half.
constexpr std::size_t kRoughnessAcrossOrder = 32;

// The kernel's frequency nodes, as the readout kernel's (S11 note,
// "Rendering").
constexpr std::size_t kKernelPanels = 32;
constexpr std::size_t kKernelOrder = 16;

// Gauss–Legendre points over the video band of the predicted
// signal-to-noise ratio (register S9.video_snr_band); the band itself is
// the standard's (StandardTiming::video_band_hz).
constexpr std::size_t kVideoBandOrder = 64;

constexpr double kNsPerSecond = 1e9;
constexpr double kLnTen = 2.302585092994046;
// 10·log10: a power ratio in bels is a tenth of it in decibels.
constexpr double kDecibelsPerBel = 10.0;
constexpr double kBelsPerDecibel = 0.1;

// 10^(dB/10) = e^(dB/10 · ln 10).
double DecibelsToPower(double db) {
  return PortableExp(kBelsPerDecibel * db * kLnTen);
}

}  // namespace

double ReferenceCarrierAmplitude() {
  return 2.0 / std::numbers::pi *
         ReadoutTransfer(kHfmiReferenceFrequencyPerM,
                         kReferenceNumericalAperture, kReferenceRimIntensity,
                         kReadoutWavelengthM);
}

double RoughnessSpectrum(const ReadoutTransferModel& model,
                         double along_per_m) {
  const double cutoff = model.CutoffPerM();
  const double along = std::abs(along_per_m);
  if (along >= cutoff) {
    return 0.0;
  }
  static const GaussLegendreRule rule =
      MakeGaussLegendreRule(kRoughnessAcrossOrder);
  const double reach = std::sqrt((cutoff * cutoff) - (along * along));
  const bool symmetric = model.Aberration().IsSymmetricAlongTrack() ||
                         model.Aberration().radial_tilt_rad == 0.0;
  double sum = 0.0;
  for (std::size_t i = 0; i < kRoughnessAcrossOrder; ++i) {
    const double t = 0.5 * (rule.nodes[i] + 1.0);
    const double across = reach * (1.0 - (t * t));
    const double upper = Magnitude(model.TwoDimensional(along, across));
    double pair = 2.0 * upper * upper;
    if (!symmetric) {
      const double lower = Magnitude(model.TwoDimensional(along, -across));
      pair = (upper * upper) + (lower * lower);
    }
    // dν_y = 2Yt dt; the node map's Jacobian is ½.
    sum += rule.weights[i] * 0.5 * 2.0 * reach * t * pair;
  }
  return sum;
}

double RoughnessDensity(double cnr_db) {
  const ReadoutTransferModel reference(kReferenceNumericalAperture,
                                       kReferenceRimIntensity, std::nullopt,
                                       ReadoutAberration{});
  const double amplitude = ReferenceCarrierAmplitude();
  const double carrier_power = 0.5 * amplitude * amplitude;
  return carrier_power * kNoiseReferenceSpeedMS /
         (2.0 * RoughnessSpectrum(reference, kHfmiReferenceFrequencyPerM) *
          kNoiseBandwidthHz * DecibelsToPower(cnr_db));
}

EdgeResponseTable MakeRoughnessKernel(const ReadoutTransferModel& model) {
  const double cutoff = model.CutoffPerM();
  const GaussLegendreRule rule = MakeGaussLegendreRule(kKernelOrder);
  const double panel = 1.0 / static_cast<double>(kKernelPanels);
  std::vector<double> frequency;
  std::vector<double> weight;
  for (std::size_t p = 0; p < kKernelPanels; ++p) {
    for (std::size_t q = 0; q < kKernelOrder; ++q) {
      const double t =
          panel * (static_cast<double>(p) + (0.5 * (rule.nodes[q] + 1.0)));
      const double nu = cutoff * (1.0 - (t * t));
      // dν = fc·2t·dt; the factor 2 of k = 2∫…; panel Jacobian ½·panel.
      frequency.push_back(nu);
      weight.push_back(2.0 * cutoff * 2.0 * t * 0.5 * panel * rule.weights[q] *
                       std::sqrt(RoughnessSpectrum(model, nu)));
    }
  }
  const auto transform = [&](double u) {
    double sum = 0.0;
    for (std::size_t i = 0; i < frequency.size(); ++i) {
      sum += weight[i] * CosTurns(frequency[i] * u);
    }
    return sum;
  };
  const auto kernel = [&transform](double u) {
    const double magnitude = std::abs(u);
    if (magnitude <= kNoiseKernelCoreM) {
      return transform(u);
    }
    const double into_taper =
        (magnitude - kNoiseKernelCoreM) / kNoiseKernelTaperM;
    if (into_taper >= 1.0) {
      return 0.0;
    }
    return transform(u) * 0.5 * (1.0 + CosTurns(0.5 * into_taper));
  };
  return {kernel, kNoiseKernelCoreM + kNoiseKernelTaperM, kEdgeTableSpacingM};
}

double DetectorNoiseSigma(double cnr_db) {
  const double amplitude = ReferenceCarrierAmplitude();
  const double density = 0.5 * amplitude * amplitude /
                         (kNoiseBandwidthHz * DecibelsToPower(cnr_db));
  return std::sqrt(density * kReadoutRateHz * 0.5);
}

double PredictedVideoSnrDb(const ProjectConfig& config,
                           const StandardTiming& timing, double speed_m_s) {
  const OpticalReadoutConfig& optics = config.optical_readout;
  // The reference player: in focus, on the track.
  const ReadoutTransferModel carrier_model(
      optics.numerical_aperture, optics.rim_intensity,
      PitCrossSectionFromConfig(config.disc_replicator), ReadoutAberration{});

  const ReadoutTransferModel noise_model(optics.numerical_aperture,
                                         optics.rim_intensity, std::nullopt,
                                         ReadoutAberration{});
  // The pit contrast as the readout uses it; an unvalidated project's
  // unset HFMI is its default, the largest with m ≤ 1.
  const std::optional<PitCrossSection> pit =
      PitCrossSectionFromConfig(config.disc_replicator);
  const double contrast =
      pit ? PitDepthContrast(pit->floor_phase_rad)
          : PitContrast(optics.hfmi.value_or(MaximumHfmi(
                            optics.numerical_aperture, optics.rim_intensity)),
                        optics.numerical_aperture, optics.rim_intensity);
  const double carrier_hz = config.fm_phase_modulator.blanking_hz;
  // The fundamental of a 50 %-duty train of contrast m, (2/π)·m·|H|: the
  // square wave's (4/π) on its half-amplitude m/2.
  double amplitude = contrast * 2.0 / std::numbers::pi *
                     Magnitude(carrier_model(carrier_hz / speed_m_s));
  if (pit && EffectiveReadoutModel(config) == ReadoutModel::kPhasePit) {
    // The phase-pit carrier: the fundamental of the 50 %-duty train at the
    // blanking carrier's spatial frequency (S11 note, "Phase-pit readout").
    const PhasePitPupilField field(
        {.numerical_aperture = optics.numerical_aperture,
         .rim_intensity = optics.rim_intensity,
         .pit = *pit,
         .aberration = ReadoutAberration{}},
        {0.0});
    amplitude =
        PhasePitPeriodicResponse(field, carrier_hz / speed_m_s).Fundamental();
  }
  const double density =
      RoughnessDensity(config.disc_replicator.noise_cnr_db.value_or(0.0));
  const auto one_sided = [&](double frequency_hz) {
    return 2.0 * density *
           RoughnessSpectrum(noise_model, frequency_hz / speed_m_s) / speed_m_s;
  };
  const double t1 = config.video_pre_emphasis.t1_ns / kNsPerSecond;
  const double t2 = config.video_pre_emphasis.t2_ns / kNsPerSecond;
  const double band_hz = timing.video_band_hz;
  static const GaussLegendreRule rule = MakeGaussLegendreRule(kVideoBandOrder);
  double variance = 0.0;
  for (std::size_t i = 0; i < kVideoBandOrder; ++i) {
    const double f = 0.5 * band_hz * (rule.nodes[i] + 1.0);
    const double w1 = kTwoPi * f * t1;
    const double w2 = kTwoPi * f * t2;
    const double de_emphasis = (1.0 + (w2 * w2)) / (1.0 + (w1 * w1));
    variance += rule.weights[i] * f * f * de_emphasis *
                (one_sided(carrier_hz + f) + one_sided(carrier_hz - f));
  }
  variance *= 0.5 * band_hz / (amplitude * amplitude);
  // The signal is blanking to white: of S5's deviation span, 100 of 140 IRE
  // on NTSC (sync tip to white) and 700 of 700 mV on PAL (blanking to
  // white).
  const double white_fraction =
      timing.level_at_white /
      LaserVisionValuesFor(timing.standard).deviation_span;
  const double white = config.fm_phase_modulator.deviation_hz * white_fraction;
  return kDecibelsPerBel * PortableLog(white * white / variance) / kLnTen;
}

SpurLines ReferenceSpurLines(const std::vector<SpurConfig>& spurs) {
  std::vector<SpurLineSpec> lines;
  lines.reserve(spurs.size());
  for (const SpurConfig& spur : spurs) {
    lines.push_back({.frequency_hz = spur.frequency_hz,
                     .level_db = spur.level_db,
                     .phase_deg = spur.phase_deg});
  }
  // A_ref is the fundamental's amplitude, so 10^(L/20)·A_ref has power
  // 10^(L/10) over the carrier's.
  return {lines, kReadoutRateHz, ReferenceCarrierAmplitude()};
}

}  // namespace ld_creator
