/*
 * File:        audio_pre_emphasis.h
 * Module:      audio_pre_emphasis
 * Purpose:     A3: the IEC 60857/60856 8.3 audio pre-emphasis 1 + jωt1 of DA1
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// Interpolation kernel κ (register A3.kernel): a Kaiser-windowed sinc with
// cut-off at 24 kHz, half-width W = 20 samples and β = 10.4, normalised so
// that Σ_m κ(v − m) = 1. β is above Kaiser's 10.06 for 100 dB because the
// normalised kernel needs it to meet both targets: deviation ≤ 7.8 × 10⁻⁶
// to 20 kHz and images ≤ −102.8 dB from 28 kHz (A3 note, "Kernel").
inline constexpr std::int64_t kAudioKernelHalfWidth = 20;
inline constexpr double kAudioKernelBeta = 10.4;
// κ is held as one polynomial of this degree per unit interval, which
// interpolates it at the interval's Chebyshev nodes to within 7 × 10⁻¹⁵
// (A3 note, "Numerical settings").
inline constexpr std::size_t kAudioKernelDegree = 13;
inline constexpr std::size_t kAudioKernelCoefficients = kAudioKernelDegree + 1;
inline constexpr std::size_t kAudioKernelIntervals =
    static_cast<std::size_t>(2 * kAudioKernelHalfWidth);

// κ on one unit interval [i − W, i − W + 1) of its argument v, as
// polynomials in z = 2f − 1, where v = i − W + f and f ∈ [0, 1):
//   κ(v) = Σ_d value[d]·z^d,   K(v) = ∫_{−W}^{v} κ = Σ_d integral[d]·z^d.
struct AudioKernelInterval {
  std::array<double, kAudioKernelCoefficients> value{};
  std::array<double, kAudioKernelCoefficients + 1> integral{};
};

// The 2W intervals of κ, built once on first use (thread-safe). Each
// interval's polynomial interpolates the normalised kernel at the
// kAudioKernelCoefficients Chebyshev nodes of the interval. The kernel is
// normalised at each node, so the polynomials sum to 1 for every f, and K
// reaches 1 at v = W.
const std::array<AudioKernelInterval, kAudioKernelIntervals>&
AudioInterpolationKernel();

// The WAV sample position of Fm sample n on a run from frame F (A3 note,
// "The band-limited signal"):
//   u_n = 48 000 Hz·(n/Fm − o/4fsc) + A·F/S
//       = 48 000 Hz/(D₀·4fsc) · (p·n − q) + A·F/S
//       = AudioPositionNumerator(n, F) / denominator
// exactly, with (p·n − q)/D₀ the S2 position of Fm sample n in 4fsc samples
// (OutputPositionRatioFor), o the stored origin and A/S the audio samples
// per frame as a sequence (NTSC 8008/5, PAL 1920/1). scale/denominator is
// 48 000 Hz/(D₀·4fsc) in lowest terms, the denominator raised to a
// multiple of S when it is not one:
//   NTSC: 22·(5n − 19) + 8008·F·39 375 over 196 875 (the A3 note's
//         22·(15n − 57) + 8008·F·118 125 over 590 625, in lowest terms);
//   PAL:  320·(n − 3) + 1920·F·709 379 over 709 379.
struct AudioPositionScale {
  std::int64_t scale = 0;
  std::int64_t per_sample = 0;
  std::int64_t origin = 0;
  std::int64_t denominator = 1;
  // A·denominator/S: the numerator's step per frame of F.
  std::int64_t frame_step = 0;
};

// The scale for a standard, from its exact rationals. Throws
// std::overflow_error if the longest run's numerators leave int64.
AudioPositionScale AudioPositionScaleFor(const StandardTiming& timing);

std::int64_t AudioPositionNumerator(const AudioPositionScale& scale,
                                    std::int64_t modelling_sample,
                                    std::int64_t first_frame);

// A position u = interval + f, f ∈ [0, 1), as the interval and z = 2f − 1.
struct AudioPosition {
  std::int64_t interval = 0;
  double z = -1.0;
};

// The position numerator / scale.denominator split exactly into its whole
// part and its fraction; z is rounded once.
AudioPosition AudioPositionOf(const AudioPositionScale& scale,
                              std::int64_t numerator);

// One channel of A3's output at one instant (A3 note, "Realisation"):
// `integral_s` = X(t) + t₁·x(t), where X is the integral of x from the
// first sample the source delivered, and `deviation` = y(t) = x + t₁·x′, as
// fractions of full scale.
struct PreEmphasisedValue {
  double integral_s = 0.0;
  double deviation = 0.0;
};

struct PreEmphasisedPair {
  PreEmphasisedValue channel_i;
  PreEmphasisedValue channel_ii;
};

// A3 audio_pre_emphasis: DA1 → the pair (X + t₁·x, y) per channel, for
// y = x + t₁·x′ (IEC 60857-1986 8.3 and IEC 60856-1986 8.3, Figure 5:
// A = 1 + jωt₁), where x is
// the band-limited interpolant Σ_m x_m·κ(u − m) of the samples.
//
// Samples before the first one `source` delivers, and after its last, are 0.
// X is the exact integer prefix sum of the codes up to u − W, plus 2W
// kernel-integral terms (register A3.integral).
//
// Method: on one interval [m, m + 1) of u, each of the outputs is a
// polynomial in z whose coefficients are the 2W samples around it weighted
// by the kernel's polynomials. They are formed once per interval (O(2W·D)),
// then each instant costs one Horner evaluation per output (O(D)).
//
// Thread safety: one thread at a time. Ownership: borrows `source`.
class AudioPreEmphasis {
 public:
  AudioPreEmphasis(double t1_s, IAudioSampleSource* source);

  // A3's output at u = position.interval + (position.z + 1)/2. The interval
  // must not decrease from one call to the next.
  PreEmphasisedPair At(const AudioPosition& position);

  // y alone, for the over-deviation scan; same contract as At().
  void DeviationAt(const AudioPosition& position, double* channel_i,
                   double* channel_ii);

 private:
  // Polynomial coefficients for one channel on the current interval.
  struct IntervalPolynomials {
    std::array<double, kAudioKernelCoefficients + 1> integral{};
    std::array<double, kAudioKernelCoefficients> deviation{};
    double prefix_s = 0.0;
  };

  void Prepare(std::int64_t interval, bool with_integral);
  void Fill(std::int64_t last_sample);
  void Discard(std::int64_t first_needed);

  IAudioSampleSource* source_;
  // integral_basis_[i] = K_i/48 000 Hz + t₁·κ_i, deviation_basis_[i] =
  // κ_i + t₁·48 000 Hz·dκ_i/df: the kernel's polynomials for each output.
  std::array<std::array<double, kAudioKernelCoefficients + 1>,
             kAudioKernelIntervals>
      integral_basis_{};
  std::array<std::array<double, kAudioKernelCoefficients>,
             kAudioKernelIntervals>
      deviation_basis_{};

  // Delivered samples from buffer_first_ on; earlier ones are in the prefix
  // sums of their integer codes.
  std::vector<double> channel_i_;
  std::vector<double> channel_ii_;
  bool started_ = false;
  bool source_ended_ = false;
  std::int64_t buffer_first_ = 0;
  std::int64_t delivered_end_ = 0;
  std::int64_t prefix_codes_i_ = 0;
  std::int64_t prefix_codes_ii_ = 0;

  // The interval whose polynomials are ready, and whether they include the
  // integral.
  bool prepared_ = false;
  bool prepared_integral_ = false;
  std::int64_t prepared_interval_ = 0;
  IntervalPolynomials polynomials_i_;
  IntervalPolynomials polynomials_ii_;
};

}  // namespace ld_creator
