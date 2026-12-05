/*
 * File:        efm_signal_shaper.cpp
 * Module:      efm_signal_shaper
 * Purpose:     E2: the filtered EFM signal e(t) at the modelling rate (DE2)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/efm_signal_shaper/efm_signal_shaper.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string>
#include <utility>

#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/efm_signal_shaper/efm_low_pass.h"
#include "ld_creator/standards/iec_60856.h"
#include "ld_creator/standards/iec_60857.h"

namespace ld_creator {

namespace {

// The EFM filters are the same on both standards (E2 note, PAL): IEC 60856
// Amendment 2 Figure 24 has IEC 60857 Amendment 2 Figure 23's components,
// and Figure 25 its t₁, t₂ and t₃. The shaper, and the project defaults,
// use the IEC 60857 names, so each IEC 60856 value must equal them.
static_assert(iec60856::kEfmHighPassT1Us == iec60857::kEfmHighPassT1Us);
static_assert(iec60856::kEfmPreEmphasisT2Us == iec60857::kEfmPreEmphasisT2Us);
static_assert(iec60856::kEfmPreEmphasisT3Ns == iec60857::kEfmPreEmphasisT3Ns);
static_assert(iec60856::kEfmLowPassCutoffMhz == iec60857::kEfmLowPassCutoffMhz);
// IEC 60856 and IEC 60857 Amendment 2 13.1.5: −27 dB on both, the default
// of recording_signal_combiner.efm_level_db.
static_assert(iec60856::kEfmLevelDb == iec60857::kEfmLevelDb);

constexpr double kMicrosecondsPerSecond = 1e6;
constexpr double kNanosecondsPerSecond = 1e9;

// The residue rule: points on the circle, and its radius as a fraction of
// the distance to the nearest other pole. The error of the trapezoidal rule
// for the other poles' terms is about (1/4)^64.
constexpr std::size_t kResiduePoints = 64;
constexpr double kResidueRadiusFraction = 0.25;
// Two poles closer than this, relative to the larger, make the partial
// fractions ill-conditioned; the reconstruction must then agree with the
// factors to this relative accuracy at the check frequencies.
constexpr double kPoleSeparation = 1e-3;
constexpr double kReconstructionTolerance = 1e-9;
// The squared magnitude below which a response is compared absolutely.
constexpr double kSmallestNorm = 1e-12;
constexpr std::array<double, 4> kCheckFrequenciesHz = {1e3, 1e5, 1e6, 3e6};

// The real-axis root of 1/(1 + s·t): −1/t.
ComplexValue RealPole(double time_constant_s) {
  return {.re = -1.0 / time_constant_s, .im = 0.0};
}

double Norm(ComplexValue value) {
  return (value.re * value.re) + (value.im * value.im);
}

// e^{pΔ} and (e^{pΔ} − 1)/p, without cancellation for small |pΔ|:
//   e^{pΔ} − 1 = (expm1(x)·cos y + (cos y − 1)) + j·e^x·sin y,
// x + jy = pΔ, with cos y − 1 = −sin²y/(1 + cos y) while cos y > 0.
struct StepFactors {
  ComplexValue decay;
  ComplexValue input;
};

StepFactors Step(ComplexValue pole, double interval_s) {
  const double x = pole.re * interval_s;
  const double y = pole.im * interval_s;
  const double growth = PortableExp(x);
  const double growth_minus_one = PortableExpm1(x);
  StepFactors factors;
  if (y == 0.0) {
    factors.decay = {.re = growth, .im = 0.0};
    factors.input = {.re = growth_minus_one / pole.re, .im = 0.0};
    return factors;
  }
  const SinCosValue turn = SinCosRadians(y);
  const double cos_minus_one = turn.cos > 0.0
                                   ? -(turn.sin * turn.sin) / (1.0 + turn.cos)
                                   : turn.cos - 1.0;
  factors.decay = {.re = growth * turn.cos, .im = growth * turn.sin};
  const ComplexValue minus_one{
      .re = (growth_minus_one * turn.cos) + cos_minus_one,
      .im = growth * turn.sin};
  factors.input = minus_one / pole;
  return factors;
}

}  // namespace

EfmGrid EfmGridFor(const StandardTiming& timing) {
  // Fm/f_bit = (Fm samples per frame)/(bits per frame), and the datum M·o
  // in Fm samples.
  const Rational fm_per_bit =
      Divide(MakeRational(timing.modelling_samples_per_frame, 1),
             timing.efm_bits_per_frame);
  const Rational origin =
      Multiply(MakeRational(timing.modelling_rate_multiple, 1),
               timing.stored_origin_samples);
  EfmGrid grid;
  grid.per_sample = std::lcm(fm_per_bit.denominator, origin.denominator);
  grid.per_bit = CheckedMultiply(grid.per_sample / fm_per_bit.denominator,
                                 fm_per_bit.numerator);
  grid.origin =
      CheckedMultiply(grid.per_sample / origin.denominator, origin.numerator);
  grid.per_frame =
      CheckedMultiply(grid.per_sample, timing.modelling_samples_per_frame);
  // Headroom: the last frame of the longest run, and its last bit.
  CheckedMultiply(grid.per_frame, kMaximumRunFrames);
  CheckedMultiply(
      grid.per_bit,
      CheckedMultiply(timing.efm_bits_per_frame.numerator, kMaximumRunFrames));
  grid.interval_s = 1.0 / (timing.modelling_rate_hz_value *
                           static_cast<double>(grid.per_sample));
  grid.sample_interval_s = 1.0 / timing.modelling_rate_hz_value;
  return grid;
}

std::int64_t EfmGridPosition(const EfmGrid& grid, std::int64_t bit,
                             std::int64_t first_frame) {
  return grid.origin + (grid.per_bit * bit) - (grid.per_frame * first_frame);
}

EfmShaperResponse::EfmShaperResponse(const EfmSignalShaperConfig& config)
    : t1_s_(config.high_pass_t1_us / kMicrosecondsPerSecond),
      t2_s_(config.pre_emphasis_t2_us / kMicrosecondsPerSecond),
      t3_s_(config.pre_emphasis_t3_ns / kNanosecondsPerSecond),
      unit_rad_per_s_(
          kTwoPi * EfmLowPassUnitFrequencyHz() *
          (config.low_pass_cutoff_mhz / iec60857::kEfmLowPassCutoffMhz)) {
  std::vector<EfmShaperMode> modes;
  for (const ComplexValue pole : EfmLowPassNormalisedPoles()) {
    modes.push_back({.pole_per_s = unit_rad_per_s_ * pole,
                     .residue_per_s = {},
                     .paired = pole.im != 0.0});
  }
  modes.push_back({.pole_per_s = RealPole(t1_s_), .residue_per_s = {}});
  modes.push_back({.pole_per_s = RealPole(t2_s_), .residue_per_s = {}});

  // Every pole, with its conjugate, for the distances.
  std::vector<ComplexValue> all;
  for (const EfmShaperMode& mode : modes) {
    all.push_back(mode.pole_per_s);
    if (mode.paired) {
      all.push_back(Conjugate(mode.pole_per_s));
    }
  }
  slowest_s_ = 0.0;
  for (EfmShaperMode& mode : modes) {
    const ComplexValue pole = mode.pole_per_s;
    double nearest = std::numeric_limits<double>::infinity();
    for (const ComplexValue other : all) {
      const double distance = Magnitude(other - pole);
      if (distance > 0.0) {
        nearest = std::min(nearest, distance);
      }
    }
    if (!(nearest > kPoleSeparation * Magnitude(pole))) {
      throw std::invalid_argument(
          "efm_signal_shaper: a time constant coincides with another pole of "
          "the EFM filters (t1 = " +
          std::to_string(config.high_pass_t1_us) +
          " us, t2 = " + std::to_string(config.pre_emphasis_t2_us) + " us)");
    }
    // r = (1/2πj)∮H(s)ds = mean over the circle of H(p + ρe^{jθ})·ρe^{jθ}.
    const double radius = kResidueRadiusFraction * nearest;
    ComplexValue sum{};
    for (std::size_t k = 0; k < kResiduePoints; ++k) {
      const SinCosValue turn = SinCosTurns(static_cast<double>(k) /
                                           static_cast<double>(kResiduePoints));
      const ComplexValue offset{.re = radius * turn.cos,
                                .im = radius * turn.sin};
      sum = sum + (At(pole + offset) * offset);
    }
    mode.residue_per_s = (1.0 / static_cast<double>(kResiduePoints)) * sum;
    if (!mode.paired) {
      mode.residue_per_s.im = 0.0;
    }
    slowest_s_ = std::max(slowest_s_, -1.0 / pole.re);
  }
  modes_ = std::move(modes);
  gain_per_s_ = 0.0;
  for (const EfmShaperMode& mode : modes_) {
    gain_per_s_ += (mode.paired ? 2.0 : 1.0) * mode.residue_per_s.re;
  }
  // The partial fractions must reproduce the factors.
  for (const double frequency_hz : kCheckFrequenciesHz) {
    const ComplexValue s{.re = 0.0, .im = kTwoPi * frequency_hz};
    ComplexValue sum{};
    for (const EfmShaperMode& mode : modes_) {
      sum = sum + (mode.residue_per_s / (s - mode.pole_per_s));
      if (mode.paired) {
        sum = sum + (Conjugate(mode.residue_per_s) /
                     (s - Conjugate(mode.pole_per_s)));
      }
    }
    const ComplexValue direct = At(s);
    if (!(Norm(sum - direct) <= kReconstructionTolerance *
                                    kReconstructionTolerance *
                                    std::max(Norm(direct), kSmallestNorm))) {
      throw std::invalid_argument(
          "efm_signal_shaper: the EFM filters' partial fractions do not "
          "reproduce H_E at " +
          std::to_string(frequency_hz) + " Hz");
    }
  }
}

ComplexValue EfmShaperResponse::At(ComplexValue s) const {
  const ComplexValue one{.re = 1.0, .im = 0.0};
  const ComplexValue low_pass =
      EfmLowPassNormalisedResponse((1.0 / unit_rad_per_s_) * s);
  // IEC 60857-1986 Amendment 2 Figure 24: the high-pass jωt₁/(1 + jωt₁) and
  // the shelf (1 + jωt₃)/(1 + jωt₂).
  const ComplexValue high_pass = (t1_s_ * s) / (one + (t1_s_ * s));
  const ComplexValue shelf = (one + (t3_s_ * s)) / (one + (t2_s_ * s));
  return low_pass * high_pass * shelf;
}

ComplexValue EfmShaperResponse::AtFrequency(double frequency_hz) const {
  return At({.re = 0.0, .im = kTwoPi * frequency_hz});
}

EfmSignalShaper::EfmSignalShaper(
    const EfmShaperResponse& response, const StandardTiming& timing,
    std::int64_t first_frame, IEfmRunSource* runs,
    std::vector<std::unique_ptr<SampledTapWriter>> taps)
    : grid_(EfmGridFor(timing)),
      first_frame_(first_frame),
      runs_(runs),
      taps_(std::move(taps)) {
  assert(runs_ != nullptr);
  const double interval_s = grid_.sample_interval_s;
  for (const EfmShaperMode& source : response.Modes()) {
    Mode mode;
    mode.pole = source.pole_per_s;
    mode.residue = source.residue_per_s;
    mode.residue_pole = source.residue_per_s * source.pole_per_s;
    mode.weight = source.paired ? 2.0 : 1.0;
    const StepFactors step = Step(mode.pole, interval_s);
    mode.step_decay = step.decay;
    mode.step_input = step.input;
    modes_.push_back(mode);
  }
  state_.assign(modes_.size(), ComplexValue{});
  FetchNextChange();
}

void EfmSignalShaper::FetchNextChange() {
  have_change_ = false;
  for (;;) {
    if (buffer_next_ < buffer_.size()) {
      const EfmRun run = buffer_[buffer_next_++];
      last_end_bit_ = run.start_bit + run.length_bits;
      started_ = true;
      // Runs are contiguous, so a run starts where the last ended; one at
      // the level already scheduled changes nothing.
      const auto level = static_cast<double>(run.level);
      if (level != scheduled_level_) {
        have_change_ = true;
        change_position_ = EfmGridPosition(grid_, run.start_bit, first_frame_);
        change_level_ = level;
        scheduled_level_ = level;
        return;
      }
      continue;
    }
    if (!source_done_) {
      buffer_next_ = 0;
      if (!runs_->ReadRuns(&buffer_)) {
        source_done_ = true;
        buffer_.clear();
      }
      continue;
    }
    // The source is exhausted: the level returns to 0 after the last run.
    if (started_ && scheduled_level_ != 0.0) {
      have_change_ = true;
      change_position_ = EfmGridPosition(grid_, last_end_bit_, first_frame_);
      change_level_ = 0.0;
      scheduled_level_ = 0.0;
    }
    return;
  }
}

void EfmSignalShaper::AdvanceTo(std::int64_t position) {
  if (at_rest_) {
    position_ = position;
    return;
  }
  const std::int64_t distance = position - position_;
  assert(distance >= 0);
  if (distance == 0) {
    return;
  }
  if (distance == grid_.per_sample) {
    for (std::size_t index = 0; index < modes_.size(); ++index) {
      const Mode& mode = modes_[index];
      state_[index] =
          (mode.step_decay * state_[index]) + (level_ * mode.step_input);
    }
  } else {
    const double interval_s = static_cast<double>(distance) * grid_.interval_s;
    for (std::size_t index = 0; index < modes_.size(); ++index) {
      const StepFactors step = Step(modes_[index].pole, interval_s);
      state_[index] = (step.decay * state_[index]) + (level_ * step.input);
    }
  }
  position_ = position;
}

double EfmSignalShaper::Value() const {
  double value = 0.0;
  for (std::size_t index = 0; index < modes_.size(); ++index) {
    value += modes_[index].weight * (modes_[index].residue * state_[index]).re;
  }
  return value;
}

double EfmSignalShaper::Slope() const {
  double slope = 0.0;
  for (std::size_t index = 0; index < modes_.size(); ++index) {
    const Mode& mode = modes_[index];
    slope += mode.weight * ((mode.residue_pole * state_[index]).re +
                            (level_ * mode.residue.re));
  }
  return slope;
}

void EfmSignalShaper::Render(std::int64_t first_sample, std::int64_t count,
                             EfmSignalBlock* block) {
  assert(block != nullptr);
  assert(first_sample == next_sample_);
  assert(count >= 0);
  block->first_sample = first_sample;
  block->value.resize(static_cast<std::size_t>(count));
  block->slope_per_s.resize(static_cast<std::size_t>(count));
  block->transitions.clear();
  for (std::int64_t offset = 0; offset < count; ++offset) {
    const std::int64_t sample = first_sample + offset;
    const std::int64_t sample_position = grid_.per_sample * sample;
    while (have_change_ && change_position_ <= sample_position) {
      AdvanceTo(change_position_);
      const double before = Slope();
      level_ = change_level_;
      at_rest_ = false;
      const double after = Slope();
      // The interval (t_n, t_{n+1}] that holds the change.
      const std::int64_t interval =
          ((change_position_ + grid_.per_sample - 1) / grid_.per_sample) - 1;
      if (interval >= 0 && interval >= first_sample - 1) {
        block->transitions.push_back(
            {.interval = interval,
             .fraction = static_cast<double>(change_position_ -
                                             (grid_.per_sample * interval)) /
                         static_cast<double>(grid_.per_sample),
             .value = Value(),
             .slope_before_per_s = before,
             .slope_after_per_s = after});
      }
      FetchNextChange();
    }
    AdvanceTo(sample_position);
    block->value[static_cast<std::size_t>(offset)] = Value();
    block->slope_per_s[static_cast<std::size_t>(offset)] = Slope();
  }
  next_sample_ = first_sample + count;
  for (const auto& tap : taps_) {
    tap->Write(first_sample, block->value);
  }
}

void EfmSignalShaper::Finish() {
  for (const auto& tap : taps_) {
    tap->Finish();
  }
  taps_.clear();
}

}  // namespace ld_creator
