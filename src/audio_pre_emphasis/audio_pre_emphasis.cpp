/*
 * File:        audio_pre_emphasis.cpp
 * Module:      audio_pre_emphasis
 * Purpose:     A3: the IEC 60857/60856 8.3 audio pre-emphasis 1 + jωt1 of DA1
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <numeric>

#include "ld_creator/dsp/kaiser_window.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

constexpr std::int64_t kHalfWidth = kAudioKernelHalfWidth;
constexpr std::size_t kNodes = kAudioKernelCoefficients;
constexpr double kPi = kTwoPi / 2.0;
constexpr double kAudioRate = static_cast<double>(kAudioSampleRateHz);

// sinc(x) = sin(πx)/(πx).
double Sinc(double x) { return x == 0.0 ? 1.0 : SinTurns(0.5 * x) / (kPi * x); }

std::int64_t FloorDivide(std::int64_t numerator, std::int64_t denominator) {
  std::int64_t quotient = numerator / denominator;
  if ((numerator % denominator != 0) &&
      ((numerator < 0) != (denominator < 0))) {
    --quotient;
  }
  return quotient;
}

// Builds κ as one polynomial per unit interval: the Chebyshev interpolant
// through the normalised kernel at the interval's nodes, converted to
// powers of z. Because the kernel is normalised at every node, the
// polynomials of the 2W intervals sum to a polynomial equal to 1 at every
// node, which is 1 identically (to rounding). K follows in closed form.
std::array<AudioKernelInterval, kAudioKernelIntervals> BuildKernel() {
  // Chebyshev nodes z_i = cos(π(i + ½)/N), i = 0 … N − 1.
  const auto turns_of = [](std::size_t order, std::size_t node) {
    return static_cast<double>(order) * (static_cast<double>(node) + 0.5) /
           (2.0 * static_cast<double>(kNodes));
  };
  std::array<std::array<double, kNodes>, kAudioKernelIntervals> values{};
  for (std::size_t node = 0; node < kNodes; ++node) {
    const double f = 0.5 * (CosTurns(turns_of(1, node)) + 1.0);
    double sum = 0.0;
    for (std::size_t interval = 0; interval < kAudioKernelIntervals;
         ++interval) {
      const double v =
          f +
          static_cast<double>(static_cast<std::int64_t>(interval) - kHalfWidth);
      const double weight =
          Sinc(v) *
          KaiserWindow(v / static_cast<double>(kHalfWidth), kAudioKernelBeta);
      values[interval][node] = weight;
      sum += weight;
    }
    for (auto& interval : values) {
      interval[node] /= sum;
    }
  }

  // Power coefficients of the Chebyshev polynomials T_m:
  // T_0 = 1, T_1 = z, T_m = 2z·T_{m−1} − T_{m−2}.
  std::array<std::array<double, kNodes>, kNodes> chebyshev{};
  chebyshev[0][0] = 1.0;
  chebyshev[1][1] = 1.0;
  for (std::size_t order = 2; order < kNodes; ++order) {
    for (std::size_t power = 0; power < kNodes; ++power) {
      const double raised =
          power > 0 ? 2.0 * chebyshev[order - 1][power - 1] : 0.0;
      chebyshev[order][power] = raised - chebyshev[order - 2][power];
    }
  }

  std::array<AudioKernelInterval, kAudioKernelIntervals> kernel{};
  double cumulative = 0.0;
  for (std::size_t interval = 0; interval < kAudioKernelIntervals; ++interval) {
    AudioKernelInterval& piece = kernel[interval];
    for (std::size_t order = 0; order < kNodes; ++order) {
      // c_m = (2/N)·Σ_i value_i·T_m(z_i), halved for m = 0.
      double coefficient = 0.0;
      for (std::size_t node = 0; node < kNodes; ++node) {
        coefficient += values[interval][node] * CosTurns(turns_of(order, node));
      }
      coefficient *= 2.0 / static_cast<double>(kNodes);
      if (order == 0) {
        coefficient *= 0.5;
      }
      for (std::size_t power = 0; power < kNodes; ++power) {
        piece.value[power] += coefficient * chebyshev[order][power];
      }
    }
    // ∫₀^f κ df′ = ½·∫_{−1}^{z} κ dz′ = ½·Σ_d value_d·(z^{d+1} −
    // (−1)^{d+1})/(d+1).
    double at_start = 0.0;
    double over_interval = 0.0;
    for (std::size_t power = 0; power < kNodes; ++power) {
      const double scaled =
          0.5 * piece.value[power] / static_cast<double>(power + 1);
      piece.integral[power + 1] = scaled;
      // (−1)^{d+1}: −1 for even d.
      const double minus_one_power = (power % 2 == 0) ? -1.0 : 1.0;
      at_start += scaled * minus_one_power;
      over_interval += scaled * (1.0 - minus_one_power);
    }
    piece.integral[0] = cumulative - at_start;
    cumulative += over_interval;
  }
  return kernel;
}

template <std::size_t N>
double Horner(const std::array<double, N>& coefficients, double z) {
  double value = 0.0;
  for (std::size_t index = N; index-- > 0;) {
    value = (value * z) + coefficients[index];
  }
  return value;
}

}  // namespace

const std::array<AudioKernelInterval, kAudioKernelIntervals>&
AudioInterpolationKernel() {
  static const std::array<AudioKernelInterval, kAudioKernelIntervals> kernel =
      BuildKernel();
  return kernel;
}

AudioPositionScale AudioPositionScaleFor(const StandardTiming& timing) {
  const OutputPositionRatio fm = OutputPositionRatioFor(timing);
  // 48 000 Hz/(D₀·4fsc), in lowest terms.
  const Rational ratio =
      Divide(MakeRational(kAudioSampleRateHz, 1),
             Multiply(MakeRational(fm.denominator, 1), timing.sample_rate_hz));
  const std::int64_t frames = timing.audio_frames_per_sequence;
  // Raise the denominator to a multiple of S, so that A·F·denominator/S is
  // whole.
  const std::int64_t raise = frames / std::gcd(ratio.denominator, frames);
  AudioPositionScale scale;
  scale.scale = CheckedMultiply(ratio.numerator, raise);
  scale.per_sample = fm.per_output;
  scale.origin = fm.offset;
  scale.denominator = CheckedMultiply(ratio.denominator, raise);
  scale.frame_step = CheckedMultiply(timing.audio_samples_per_sequence,
                                     scale.denominator / frames);
  // Headroom: twice the longest run's last numerator (AudioPositionOf
  // forms 2·remainder), from its last frame.
  const std::int64_t last_sample =
      CheckedMultiply(timing.modelling_samples_per_frame, kMaximumRunFrames);
  CheckedMultiply(
      2,
      CheckedAdd(CheckedMultiply(scale.scale, CheckedMultiply(scale.per_sample,
                                                              last_sample)),
                 CheckedMultiply(scale.frame_step, kMaximumRunFrames)));
  return scale;
}

std::int64_t AudioPositionNumerator(const AudioPositionScale& scale,
                                    std::int64_t modelling_sample,
                                    std::int64_t first_frame) {
  return (scale.scale *
          ((scale.per_sample * modelling_sample) - scale.origin)) +
         (scale.frame_step * first_frame);
}

AudioPosition AudioPositionOf(const AudioPositionScale& scale,
                              std::int64_t numerator) {
  const std::int64_t denominator = scale.denominator;
  const std::int64_t interval = FloorDivide(numerator, denominator);
  const std::int64_t remainder = numerator - (interval * denominator);
  return {.interval = interval,
          .z = static_cast<double>((2 * remainder) - denominator) /
               static_cast<double>(denominator)};
}

AudioPreEmphasis::AudioPreEmphasis(double t1_s, IAudioSampleSource* source)
    : source_(source) {
  assert(source_ != nullptr);
  const auto& kernel = AudioInterpolationKernel();
  for (std::size_t interval = 0; interval < kAudioKernelIntervals; ++interval) {
    const AudioKernelInterval& piece = kernel[interval];
    for (std::size_t power = 0; power <= kAudioKernelDegree + 1; ++power) {
      const double value =
          power < kAudioKernelCoefficients ? piece.value[power] : 0.0;
      integral_basis_[interval][power] =
          (piece.integral[power] / kAudioRate) + (t1_s * value);
    }
    for (std::size_t power = 0; power < kAudioKernelCoefficients; ++power) {
      // dκ/df = 2·dκ/dz; the z^d coefficient of dκ/dz is (d + 1)·value_{d+1}.
      const double slope =
          power + 1 < kAudioKernelCoefficients
              ? 2.0 * static_cast<double>(power + 1) * piece.value[power + 1]
              : 0.0;
      deviation_basis_[interval][power] =
          piece.value[power] + (t1_s * kAudioRate * slope);
    }
  }
}

void AudioPreEmphasis::Fill(std::int64_t last_sample) {
  AudioSampleBlock block;
  while (!source_ended_ && (!started_ || delivered_end_ <= last_sample)) {
    if (!source_->ReadBlock(&block)) {
      source_ended_ = true;
      break;
    }
    if (!started_) {
      buffer_first_ = block.first_sample;
      delivered_end_ = block.first_sample;
      started_ = true;
    }
    assert(block.first_sample == delivered_end_);
    channel_i_.insert(channel_i_.end(), block.channel_i.begin(),
                      block.channel_i.end());
    channel_ii_.insert(channel_ii_.end(), block.channel_ii.begin(),
                       block.channel_ii.end());
    delivered_end_ += static_cast<std::int64_t>(block.channel_i.size());
  }
}

void AudioPreEmphasis::Discard(std::int64_t first_needed) {
  if (!started_ || first_needed <= buffer_first_) {
    return;
  }
  const std::int64_t end = std::min(first_needed, delivered_end_);
  const auto count = static_cast<std::size_t>(end - buffer_first_);
  // The samples are codes / 2²³ (A1), so the codes are recovered exactly.
  for (std::size_t index = 0; index < count; ++index) {
    const double code_i = channel_i_[index] * kAudioFullScaleCodes;
    const double code_ii = channel_ii_[index] * kAudioFullScaleCodes;
    prefix_codes_i_ += static_cast<std::int64_t>(code_i);
    prefix_codes_ii_ += static_cast<std::int64_t>(code_ii);
    assert(static_cast<double>(static_cast<std::int64_t>(code_i)) == code_i);
    assert(static_cast<double>(static_cast<std::int64_t>(code_ii)) == code_ii);
  }
  channel_i_.erase(channel_i_.begin(),
                   channel_i_.begin() + static_cast<std::ptrdiff_t>(count));
  channel_ii_.erase(channel_ii_.begin(),
                    channel_ii_.begin() + static_cast<std::ptrdiff_t>(count));
  buffer_first_ = std::max(buffer_first_, first_needed);
  if (buffer_first_ > delivered_end_) {
    delivered_end_ = buffer_first_;
  }
}

void AudioPreEmphasis::Prepare(std::int64_t interval, bool with_integral) {
  if (prepared_ && interval == prepared_interval_ &&
      (prepared_integral_ || !with_integral)) {
    return;
  }
  assert(!prepared_ || interval >= prepared_interval_);
  // Kernel interval i weights sample interval + W − i, i = 0 … 2W − 1;
  // samples up to interval − W have K = 1 and are in the prefix sums.
  Fill(interval + kHalfWidth);
  Discard(interval - kHalfWidth + 1);
  polynomials_i_ = IntervalPolynomials{};
  polynomials_ii_ = IntervalPolynomials{};
  for (std::size_t index = 0; index < kAudioKernelIntervals; ++index) {
    const std::int64_t sample =
        interval + kHalfWidth - static_cast<std::int64_t>(index);
    if (!started_ || sample < buffer_first_ || sample >= delivered_end_) {
      continue;
    }
    const auto local = static_cast<std::size_t>(sample - buffer_first_);
    const double x_i = channel_i_[local];
    const double x_ii = channel_ii_[local];
    if (x_i == 0.0 && x_ii == 0.0) {
      continue;
    }
    const auto& deviation = deviation_basis_[index];
    for (std::size_t power = 0; power < kAudioKernelCoefficients; ++power) {
      polynomials_i_.deviation[power] += x_i * deviation[power];
      polynomials_ii_.deviation[power] += x_ii * deviation[power];
    }
    if (with_integral) {
      const auto& integral = integral_basis_[index];
      for (std::size_t power = 0; power <= kAudioKernelDegree + 1; ++power) {
        polynomials_i_.integral[power] += x_i * integral[power];
        polynomials_ii_.integral[power] += x_ii * integral[power];
      }
    }
  }
  const double per_code_s = 1.0 / (kAudioFullScaleCodes * kAudioRate);
  polynomials_i_.prefix_s = static_cast<double>(prefix_codes_i_) * per_code_s;
  polynomials_ii_.prefix_s = static_cast<double>(prefix_codes_ii_) * per_code_s;
  prepared_ = true;
  prepared_integral_ = with_integral;
  prepared_interval_ = interval;
}

PreEmphasisedPair AudioPreEmphasis::At(const AudioPosition& position) {
  Prepare(position.interval, /*with_integral=*/true);
  const double z = position.z;
  return {.channel_i = {.integral_s = polynomials_i_.prefix_s +
                                      Horner(polynomials_i_.integral, z),
                        .deviation = Horner(polynomials_i_.deviation, z)},
          .channel_ii = {.integral_s = polynomials_ii_.prefix_s +
                                       Horner(polynomials_ii_.integral, z),
                         .deviation = Horner(polynomials_ii_.deviation, z)}};
}

void AudioPreEmphasis::DeviationAt(const AudioPosition& position,
                                   double* channel_i, double* channel_ii) {
  Prepare(position.interval, /*with_integral=*/false);
  *channel_i = Horner(polynomials_i_.deviation, position.z);
  *channel_ii = Horner(polynomials_ii_.deviation, position.z);
}

}  // namespace ld_creator
