/*
 * File:        audio_compressor.cpp
 * Module:      audio_compressor
 * Purpose:     A2: the IEC 60857/60856 Appendix B CX compressor on DA1
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/audio_compressor/audio_compressor.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <mutex>

#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/standards/iec_60856.h"
#include "ld_creator/standards/iec_60857.h"

namespace ld_creator {

namespace {

// IEC 60856-1986 Appendix B is IEC 60857-1986 Appendix B, value for value
// (A2 note, PAL: B2 1)–8) and Figures B1–B3 compared), so A2 has one set of
// constants for both standards. These checks keep the two headers equal.
static_assert(iec60856::kCxHighPassHz == iec60857::kCxHighPassHz);
static_assert(iec60856::kCxFastAttackS == iec60857::kCxFastAttackS);
static_assert(iec60856::kCxFastReleaseS == iec60857::kCxFastReleaseS);
static_assert(iec60856::kCxSlowAttackS == iec60857::kCxSlowAttackS);
static_assert(iec60856::kCxSlowReleaseS == iec60857::kCxSlowReleaseS);
static_assert(iec60856::kCxIntegratorS == iec60857::kCxIntegratorS);
static_assert(iec60856::kCxSlowThresholdOfVcr ==
              iec60857::kCxSlowThresholdOfVcr);
static_assert(iec60856::kCxCompensatorDecayS == iec60857::kCxCompensatorDecayS);
static_assert(iec60856::kCxCompensatorThresholdOfVcr ==
              iec60857::kCxCompensatorThresholdOfVcr);
static_assert(iec60856::kCxReferenceControlOfFullScale ==
              iec60857::kCxReferenceControlOfFullScale);
static_assert(iec60856::kCxKneeOfFullScale == iec60857::kCxKneeOfFullScale);
static_assert(iec60856::kCxCurveFrequencyHz == iec60857::kCxCurveFrequencyHz);

constexpr std::int64_t kHalfWidth = kAudioKernelHalfWidth;
constexpr double kAudioRate = static_cast<double>(kAudioSampleRateHz);
// Thresholds and the knee in units of V_ref (Appendix B, B2 5), 6) and
// Figure B1; A2 note, "Units").
constexpr double kVcr = iec60857::kCxReferenceControlOfFullScale;
constexpr double kSlowThreshold = iec60857::kCxSlowThresholdOfVcr * kVcr;
constexpr double kCompensatorThreshold =
    iec60857::kCxCompensatorThresholdOfVcr * kVcr;
constexpr double kKnee = iec60857::kCxKneeOfFullScale;
// Calibration: the high-pass and the fast block settle for 300 ms (30 of
// the slowest, the 10 ms release) before one period of the 1 kHz tone is
// averaged.
constexpr double kCalibrationSettleS = 0.3;
// A sample of the compressor's output on A1's code grid (A1 note,
// "Normalisation"): A3's prefix sum is exact only on whole codes.
constexpr double kCodesPerFullScale = kAudioFullScaleCodes;
// Leftover samples are discarded in batches of this many: memory only.
constexpr std::int64_t kDiscardBatch = 1 << 16;

double Decay(double step_s, double time_constant_s) {
  return PortableExp(-step_s / time_constant_s);
}

}  // namespace

CxControlPath::CxControlPath(double step_s)
    : fast_(kKnee),
      capacitor_(kKnee),
      compensator_low_(kKnee),
      fast_attack_decay_(Decay(step_s, iec60857::kCxFastAttackS)),
      fast_release_decay_(Decay(step_s, iec60857::kCxFastReleaseS)),
      integrator_decay_(Decay(step_s, iec60857::kCxIntegratorS)),
      slow_attack_decay_(
          Decay(step_s, 1.0 / ((1.0 / iec60857::kCxIntegratorS) +
                               (1.0 / iec60857::kCxSlowAttackS)))),
      slow_release_decay_(
          Decay(step_s, 1.0 / ((1.0 / iec60857::kCxIntegratorS) +
                               (1.0 / iec60857::kCxSlowReleaseS)))),
      compensator_decay_(Decay(step_s, iec60857::kCxCompensatorDecayS)) {
  assert(step_s > 0.0);
}

double CxControlPath::Compensator() const {
  return std::max(fast_ - compensator_low_ - kCompensatorThreshold, 0.0);
}

void CxControlPath::Step(double rectified) {
  const double fast = fast_;
  const double capacitor = capacitor_;
  // Fast attack and release block: the diode-steered RC of B2 3).
  fast_ = rectified +
          ((fast - rectified) *
           (rectified > fast ? fast_attack_decay_ : fast_release_decay_));
  // Common capacitor (B2 4), 5)): the integrator always conducts; the slow
  // attack and release blocks conduct the part of the difference beyond
  // θ_s. In each regime C' = (target − C)/τ, a first-order step.
  const double difference = fast - capacitor;
  if (difference > kSlowThreshold) {
    constexpr double kAttackRate =
        (1.0 / iec60857::kCxIntegratorS) + (1.0 / iec60857::kCxSlowAttackS);
    const double target =
        fast - (kSlowThreshold / iec60857::kCxSlowAttackS / kAttackRate);
    capacitor_ = target + ((capacitor - target) * slow_attack_decay_);
  } else if (-difference > kSlowThreshold) {
    constexpr double kReleaseRate =
        (1.0 / iec60857::kCxIntegratorS) + (1.0 / iec60857::kCxSlowReleaseS);
    const double target =
        fast + (kSlowThreshold / iec60857::kCxSlowReleaseS / kReleaseRate);
    capacitor_ = target + ((capacitor - target) * slow_release_decay_);
  } else {
    capacitor_ = fast + ((capacitor - fast) * integrator_decay_);
  }
  // Attack compensator (B2 6)): F high-passed with the 30 ms decay.
  compensator_low_ = fast + ((compensator_low_ - fast) * compensator_decay_);
}

CxHighPass::CxHighPass(double step_s)
    : decay_(Decay(step_s, 1.0 / (kTwoPi * iec60857::kCxHighPassHz))) {}

double CxHighPass::Step(double y) {
  const double high = y - low_;
  low_ = y + ((low_ - y) * decay_);
  return high;
}

double CxRectifierScale(double step_s) {
  static std::mutex mutex;
  static std::map<double, double> scales;
  const std::lock_guard<std::mutex> lock(mutex);
  if (const auto found = scales.find(step_s); found != scales.end()) {
    return found->second;
  }
  // The output is sin(2π·1 kHz·t) on the step grid; only the high-pass
  // and the fast block are needed, since V_c settles to the mean of F
  // (the slow blocks and the compensator stay below their thresholds:
  // F's ripple is about 1.5 % of its mean).
  const double turns_per_step = iec60857::kCxCurveFrequencyHz * step_s;
  const auto period =
      static_cast<std::int64_t>(std::llround(1.0 / turns_per_step));
  const auto settle =
      static_cast<std::int64_t>(std::llround(kCalibrationSettleS / step_s));
  const double attack = Decay(step_s, iec60857::kCxFastAttackS);
  const double release = Decay(step_s, iec60857::kCxFastReleaseS);
  CxHighPass high_pass(step_s);
  double fast = 0.0;
  double sum = 0.0;
  for (std::int64_t step = 0; step < settle + period; ++step) {
    const double turns =
        static_cast<double>(step % period) / static_cast<double>(period);
    if (step >= settle) {
      sum += fast;
    }
    const double rectified = std::abs(high_pass.Step(SinTurns(turns)));
    fast = rectified +
           ((fast - rectified) * (rectified > fast ? attack : release));
  }
  const double scale = static_cast<double>(period) / sum;
  scales.emplace(step_s, scale);
  return scale;
}

namespace {

constexpr double kStepS = 1.0 / (kAudioRate * static_cast<double>(kCxSubSteps));

}  // namespace

AudioCompressor::AudioCompressor(AudioCompressorMode mode,
                                 IAudioSampleSource* source,
                                 std::int64_t emit_begin, std::int64_t emit_end,
                                 std::int64_t block_samples)
    : mode_(mode),
      source_(source),
      emit_end_(emit_end),
      block_samples_(block_samples),
      rectifier_scale_(CxRectifierScale(kStepS)),
      high_pass_{CxHighPass(kStepS), CxHighPass(kStepS)},
      paths_{CxControlPath(kStepS), CxControlPath(kStepS)},
      emit_begin_(emit_begin) {
  assert(source_ != nullptr);
  assert(block_samples_ > 0);
  assert(emit_begin_ <= emit_end_);
  // κ_i at the sub-step positions z_s = 2s/M − 1 (A3's kernel polynomials).
  const auto& kernel = AudioInterpolationKernel();
  for (std::size_t step = 1; step < static_cast<std::size_t>(kCxSubSteps);
       ++step) {
    const double z =
        (2.0 * static_cast<double>(step) / static_cast<double>(kCxSubSteps)) -
        1.0;
    for (std::size_t interval = 0; interval < kAudioKernelIntervals;
         ++interval) {
      const auto& value = kernel[interval].value;
      double sum = 0.0;
      for (std::size_t power = value.size(); power-- > 0;) {
        sum = (sum * z) + value[power];
      }
      weights_[step - 1][interval] = sum;
    }
  }
}

bool AudioCompressor::ReadBlock(AudioSampleBlock* block) {
  assert(block != nullptr);
  if (!started_) {
    Fill(std::numeric_limits<std::int64_t>::min());
    if (!started_) {
      return false;
    }
    next_sample_ = buffer_first_;
    emit_begin_ = std::max(emit_begin_, buffer_first_);
  }
  double discard_i = 0.0;
  double discard_ii = 0.0;
  while (next_sample_ < emit_begin_) {
    Compress(next_sample_, &discard_i, &discard_ii);
    ++next_sample_;
  }
  if (next_sample_ >= emit_end_) {
    return false;
  }
  const std::int64_t count = std::min(block_samples_, emit_end_ - next_sample_);
  const auto size = static_cast<std::size_t>(count);
  block->first_sample = next_sample_;
  block->channel_i.resize(size);
  block->channel_ii.resize(size);
  for (std::size_t index = 0; index < size; ++index) {
    Compress(next_sample_, &block->channel_i[index], &block->channel_ii[index]);
    ++next_sample_;
  }
  return true;
}

void AudioCompressor::Compress(std::int64_t sample, double* out_i,
                               double* out_ii) {
  Fill(sample + kHalfWidth);
  if (sample - kHalfWidth + 1 - buffer_first_ >= kDiscardBatch) {
    Discard(sample - kHalfWidth + 1);
  }
  for (std::size_t step = 0; step < static_cast<std::size_t>(kCxSubSteps);
       ++step) {
    const double x_i = step == 0 ? At(channel_i_, sample)
                                 : Interpolated(channel_i_, sample, step);
    const double x_ii = step == 0 ? At(channel_ii_, sample)
                                  : Interpolated(channel_ii_, sample, step);
    double y_i = 0.0;
    double y_ii = 0.0;
    if (mode_ == AudioCompressorMode::kStereo) {
      // Figure B2: one control voltage for both VCAs; the two rectifiers
      // feed one line, which takes the larger (US 4 376 916).
      const double control = paths_[0].ControlVoltage();
      y_i = x_i / control;
      y_ii = x_ii / control;
      const double rectified = std::max(std::abs(high_pass_[0].Step(y_i)),
                                        std::abs(high_pass_[1].Step(y_ii))) *
                               rectifier_scale_;
      paths_[0].Step(std::max(rectified, kKnee));
    } else {
      y_i = x_i / paths_[0].ControlVoltage();
      y_ii = x_ii / paths_[1].ControlVoltage();
      paths_[0].Step(std::max(
          std::abs(high_pass_[0].Step(y_i)) * rectifier_scale_, kKnee));
      paths_[1].Step(std::max(
          std::abs(high_pass_[1].Step(y_ii)) * rectifier_scale_, kKnee));
    }
    if (step == 0) {
      *out_i = std::round(y_i * kCodesPerFullScale) / kCodesPerFullScale;
      *out_ii = std::round(y_ii * kCodesPerFullScale) / kCodesPerFullScale;
    }
  }
}

double AudioCompressor::At(const std::vector<double>& channel,
                           std::int64_t sample) const {
  if (sample < buffer_first_ || sample >= delivered_end_) {
    return 0.0;
  }
  return channel[static_cast<std::size_t>(sample - buffer_first_)];
}

double AudioCompressor::Interpolated(const std::vector<double>& channel,
                                     std::int64_t sample,
                                     std::size_t step) const {
  // A3 note, "The band-limited signal": x(m + f) = Σ_i x_{m+W−i}·κ_i(z).
  const auto& weights = weights_[step - 1];
  double sum = 0.0;
  for (std::size_t interval = 0; interval < kAudioKernelIntervals; ++interval) {
    sum +=
        weights[interval] *
        At(channel, sample + kHalfWidth - static_cast<std::int64_t>(interval));
  }
  return sum;
}

void AudioCompressor::Fill(std::int64_t last) {
  AudioSampleBlock block;
  while (!source_ended_ && (!started_ || delivered_end_ <= last)) {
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

void AudioCompressor::Discard(std::int64_t first_needed) {
  const std::int64_t end = std::min(first_needed, delivered_end_);
  if (end <= buffer_first_) {
    return;
  }
  const auto count = static_cast<std::ptrdiff_t>(end - buffer_first_);
  channel_i_.erase(channel_i_.begin(), channel_i_.begin() + count);
  channel_ii_.erase(channel_ii_.begin(), channel_ii_.begin() + count);
  buffer_first_ = end;
}

}  // namespace ld_creator
