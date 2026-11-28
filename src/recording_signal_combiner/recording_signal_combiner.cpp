/*
 * File:        recording_signal_combiner.cpp
 * Module:      recording_signal_combiner
 * Purpose:     S6: slice level for audio and EFM pulse-width modulation
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

#include "ld_creator/dsp/hermite_phase.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/project/number_format.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

// Points per period of each phase in the level quadrature (S6 note).
constexpr std::size_t kQuadraturePoints = 512;
// cos θ_j = cos θ_{512−j}, so the rule needs j = 0 … 256, with weight 1 at
// both ends and 2 between.
constexpr std::size_t kDistinctPoints = (kQuadraturePoints / 2) + 1;

// ln 10, for 10^x = e^{x·ln 10}.
constexpr double kLn10 = 2.302585092994046;
constexpr double kDecibelsPerLog = 20.0;

// False position stops when the bracket is this small relative to a, far
// below the 10⁻⁶ the register quotes.
constexpr double kAmplitudeTolerance = 1e-14;
constexpr int kMaximumSolveIterations = 200;

struct QuadratureNode {
  double cosine = 0.0;
  double weight = 0.0;
};

const std::array<QuadratureNode, kDistinctPoints>& QuadratureNodes() {
  static const std::array<QuadratureNode, kDistinctPoints> nodes = [] {
    std::array<QuadratureNode, kDistinctPoints> built{};
    for (std::size_t index = 0; index < kDistinctPoints; ++index) {
      const bool end = index == 0 || index + 1 == kDistinctPoints;
      built[index] = {
          .cosine = CosTurns(static_cast<double>(index) /
                             static_cast<double>(kQuadraturePoints)),
          .weight = end ? 1.0 : 2.0};
    }
    return built;
  }();
  return nodes;
}

double PortableAsin(double x) {
  return PortableAtan(x / std::sqrt(1.0 - (x * x)));
}

// β₁(a) / (2·E[√(1 − s²)]), the level as an amplitude ratio.
double LevelRatio(double amplitude) {
  const auto& nodes = QuadratureNodes();
  double fundamental = 0.0;
  double carrier = 0.0;
  for (const QuadratureNode& first : nodes) {
    for (const QuadratureNode& second : nodes) {
      const double weight = first.weight * second.weight;
      const double x = amplitude * (first.cosine + second.cosine);
      fundamental += weight * PortableAsin(x) * first.cosine;
      carrier += weight * std::sqrt(1.0 - (x * x));
    }
  }
  // β₁ = 2·E[·]; both expectations share the 512² normalisation.
  return (2.0 * fundamental) / (2.0 * carrier);
}

// 10^(L/20).
double LevelAsRatio(double level_db) {
  return PortableExp(level_db * kLn10 / kDecibelsPerLog);
}

// The a in (0, high] at which ratio(a) = target, for ratio increasing with
// ratio(0) = 0. False position with the Illinois modification: when the
// same end is kept twice in a row, its error is halved, so the bracket
// closes from both sides. Nothing if ratio(high) < target.
template <typename Ratio>
std::optional<double> SolveAmplitude(const Ratio& ratio, double target,
                                     double high) {
  double high_error = ratio(high) - target;
  if (high_error < 0.0) {
    return std::nullopt;
  }
  double low = 0.0;
  double low_error = -target;
  int last_moved = 0;
  double estimate = high;
  for (int iteration = 0; iteration < kMaximumSolveIterations &&
                          high - low > kAmplitudeTolerance * high;
       ++iteration) {
    estimate =
        ((low * high_error) - (high * low_error)) / (high_error - low_error);
    const double error = ratio(estimate) - target;
    if (error == 0.0) {
      break;
    }
    if (error > 0.0) {
      high = estimate;
      high_error = error;
      if (last_moved > 0) {
        low_error *= 0.5;
      }
      last_moved = 1;
    } else {
      low = estimate;
      low_error = error;
      if (last_moved < 0) {
        high_error *= 0.5;
      }
      last_moved = -1;
    }
  }
  return estimate;
}

// With EFM, the phases by a 64-point periodic rule (j = 0 … 32 by
// symmetry): for a_A ≲ 0.1 the integrands' harmonics fall faster than
// (2a_A)^n, so 64 points are exact to rounding.
constexpr std::size_t kEfmQuadraturePoints = 64;
constexpr std::size_t kEfmDistinctPoints = (kEfmQuadraturePoints / 2) + 1;

const std::array<QuadratureNode, kEfmDistinctPoints>& EfmQuadratureNodes() {
  static const std::array<QuadratureNode, kEfmDistinctPoints> nodes = [] {
    std::array<QuadratureNode, kEfmDistinctPoints> built{};
    for (std::size_t index = 0; index < kEfmDistinctPoints; ++index) {
      const bool end = index == 0 || index + 1 == kEfmDistinctPoints;
      built[index] = {
          .cosine = CosTurns(static_cast<double>(index) /
                             static_cast<double>(kEfmQuadraturePoints)),
          .weight = end ? 1.0 : 2.0};
    }
    return built;
  }();
  return nodes;
}

// The joint solve alternates until neither amplitude moves by more than
// this, relative.
constexpr double kJointTolerance = 1e-13;
constexpr int kMaximumJointRounds = 50;

}  // namespace

double AnalogueSubcarrierLevelDb(double amplitude) {
  assert(amplitude > 0.0 && amplitude < 0.5);
  return kDecibelsPerLog * PortableLog(LevelRatio(amplitude)) / kLn10;
}

double MaximumAnalogueSubcarrierLevelDb() {
  static const double level = AnalogueSubcarrierLevelDb(kSliceLevelLimit / 2.0);
  return level;
}

std::optional<double> AnalogueSubcarrierAmplitude(double level_db) {
  return SolveAmplitude(LevelRatio, LevelAsRatio(level_db),
                        kSliceLevelLimit / 2.0);
}

const std::array<double, kReferenceEfmBins>& ReferenceEfmMagnitudes() {
  // scripts/audio_efm_derivations.py efm-statistics on the reference
  // digital-silence stream (recording_signal_combiner.h): the rms of |e|
  // in each of 64 equal-probability bins, in ascending order.
  static const std::array<double, kReferenceEfmBins> bins = {
      0.001223, 0.004636, 0.007391, 0.010388, 0.014466, 0.017083, 0.019368,
      0.022690, 0.026096, 0.028585, 0.032587, 0.035173, 0.037927, 0.039568,
      0.042099, 0.045581, 0.048286, 0.051819, 0.054080, 0.056325, 0.058764,
      0.060842, 0.063558, 0.067361, 0.070230, 0.072847, 0.075604, 0.078341,
      0.081205, 0.083574, 0.086102, 0.090842, 0.094294, 0.097194, 0.101506,
      0.105792, 0.110110, 0.113127, 0.116307, 0.121563, 0.126588, 0.129832,
      0.133753, 0.136639, 0.140713, 0.147528, 0.152516, 0.155639, 0.161692,
      0.166407, 0.169887, 0.173677, 0.178479, 0.185799, 0.193011, 0.201302,
      0.210558, 0.218505, 0.229034, 0.238536, 0.250107, 0.257910, 0.263555,
      0.284312};
  return bins;
}

namespace {

// The expectations of LevelsWithEfmDb() as sums over the rule.
struct EfmExpectations {
  double carrier = 0.0;      // C
  double fundamental = 0.0;  // β₁
  double gain = 0.0;         // G
};

EfmExpectations ExpectationsWithEfm(double subcarrier_amplitude,
                                    double efm_amplitude,
                                    bool need_fundamental) {
  const auto& nodes = EfmQuadratureNodes();
  const auto& bins = ReferenceEfmMagnitudes();
  // Without subcarriers the phases do not enter: one node of weight 1.
  const std::size_t phase_nodes =
      subcarrier_amplitude == 0.0 ? 1 : nodes.size();
  double carrier = 0.0;
  double fundamental = 0.0;
  double projection = 0.0;
  double efm_power = 0.0;
  double total = 0.0;
  for (std::size_t i = 0; i < phase_nodes; ++i) {
    for (std::size_t j = 0; j < phase_nodes; ++j) {
      const double weight =
          phase_nodes == 1 ? 1.0 : nodes[i].weight * nodes[j].weight;
      const double subcarriers =
          phase_nodes == 1
              ? 0.0
              : subcarrier_amplitude * (nodes[i].cosine + nodes[j].cosine);
      for (const double magnitude : bins) {
        for (const double sign : {1.0, -1.0}) {
          const double efm = sign * efm_amplitude * magnitude;
          const double x = subcarriers + efm;
          const double arcsine = PortableAsin(x);
          carrier += weight * std::sqrt(1.0 - (x * x));
          projection += weight * efm * arcsine;
          efm_power += weight * efm * efm;
          if (need_fundamental) {
            fundamental += weight * arcsine * nodes[i].cosine;
          }
          total += weight;
        }
      }
    }
  }
  return {.carrier = carrier / total,
          .fundamental = 2.0 * fundamental / total,
          .gain = projection / efm_power};
}

// The EFM level as an amplitude ratio, a_E·G·√(P_RBW/2)/C.
double EfmRatio(double subcarrier_amplitude, double efm_amplitude) {
  const EfmExpectations e =
      ExpectationsWithEfm(subcarrier_amplitude, efm_amplitude, false);
  return efm_amplitude * e.gain * std::sqrt(0.5 * kReferenceEfmBandPower) /
         e.carrier;
}

// The analogue level as an amplitude ratio, β₁/(2C), with EFM present.
double AnalogueRatioWithEfm(double subcarrier_amplitude, double efm_amplitude) {
  const EfmExpectations e =
      ExpectationsWithEfm(subcarrier_amplitude, efm_amplitude, true);
  return e.fundamental / (2.0 * e.carrier);
}

double RatioAsDb(double ratio) {
  return kDecibelsPerLog * PortableLog(ratio) / kLn10;
}

}  // namespace

RecordingLevelsDb LevelsWithEfmDb(double subcarrier_amplitude,
                                  double efm_amplitude) {
  assert(efm_amplitude > 0.0);
  const EfmExpectations e = ExpectationsWithEfm(
      subcarrier_amplitude, efm_amplitude, subcarrier_amplitude > 0.0);
  RecordingLevelsDb levels;
  if (subcarrier_amplitude > 0.0) {
    levels.analogue_db = RatioAsDb(e.fundamental / (2.0 * e.carrier));
  }
  levels.efm_db =
      RatioAsDb(efm_amplitude * e.gain *
                std::sqrt(0.5 * kReferenceEfmBandPower) / e.carrier);
  return levels;
}

std::optional<RecordingAmplitudes> RecordingAmplitudesFor(
    std::optional<double> analogue_level_db,
    std::optional<double> efm_level_db) {
  RecordingAmplitudes amplitudes;
  if (!efm_level_db) {
    if (analogue_level_db) {
      const std::optional<double> amplitude =
          AnalogueSubcarrierAmplitude(*analogue_level_db);
      if (!amplitude) {
        return std::nullopt;
      }
      amplitudes.subcarrier = *amplitude;
    }
    return amplitudes;
  }
  const double largest_magnitude = ReferenceEfmMagnitudes().back();
  // First order: a_E = √(2·10^(L/10)/P_RBW), a_A = 2·10^(L/20) (S6 note).
  amplitudes.efm =
      LevelAsRatio(*efm_level_db) / std::sqrt(0.5 * kReferenceEfmBandPower);
  if (analogue_level_db) {
    amplitudes.subcarrier = 2.0 * LevelAsRatio(*analogue_level_db);
  }
  for (int round = 0; round < kMaximumJointRounds; ++round) {
    const RecordingAmplitudes previous = amplitudes;
    if (analogue_level_db) {
      const double efm = amplitudes.efm;
      const double high =
          0.5 * (kSliceLevelLimit -
                 (std::min(efm, kSliceLevelLimit / largest_magnitude) *
                  largest_magnitude));
      if (!(high > 0.0)) {
        return std::nullopt;
      }
      const std::optional<double> subcarrier = SolveAmplitude(
          [efm](double a) { return AnalogueRatioWithEfm(a, efm); },
          LevelAsRatio(*analogue_level_db), high);
      if (!subcarrier) {
        return std::nullopt;
      }
      amplitudes.subcarrier = *subcarrier;
    }
    const double subcarrier = amplitudes.subcarrier;
    const double high =
        (kSliceLevelLimit - (2.0 * subcarrier)) / largest_magnitude;
    if (!(high > 0.0)) {
      return std::nullopt;
    }
    const std::optional<double> efm = SolveAmplitude(
        [subcarrier](double a) { return EfmRatio(subcarrier, a); },
        LevelAsRatio(*efm_level_db), high);
    if (!efm) {
      return std::nullopt;
    }
    amplitudes.efm = *efm;
    if (std::abs(amplitudes.efm - previous.efm) <=
            kJointTolerance * amplitudes.efm &&
        std::abs(amplitudes.subcarrier - previous.subcarrier) <=
            kJointTolerance * amplitudes.subcarrier) {
      break;
    }
  }
  return amplitudes;
}

double SlicePeakBound(const RecordingAmplitudes& amplitudes) {
  return amplitudes.efm > 0.0 ? kSliceLevelLimit : 2.0 * amplitudes.subcarrier;
}

void PassThroughSignalCombiner::Process(const CarrierPhaseBlock& input,
                                        CarrierPhaseBlock* output) {
  *output = input;
}

void PassThroughSignalCombiner::Finish(CarrierPhaseBlock* output) {
  *output = CarrierPhaseBlock{};
}

namespace {

[[noreturn]] void ThrowSliceLimit(double slice, double time_s) {
  throw std::runtime_error(
      "recording_signal_combiner: the slice level reaches " +
      FormatDouble(slice) + " at t = " + FormatDouble(time_s) +
      " s; |s| must stay below 0.95 (register S6.slice_limit)");
}

}  // namespace

SliceLevelCombiner::SliceLevelCombiner(const RecordingAmplitudes& amplitudes,
                                       IAudioSubcarrierSource* audio,
                                       IEfmSignalSource* efm)
    : amplitudes_(amplitudes), audio_(audio), efm_(efm) {
  assert(audio_ != nullptr || efm_ != nullptr);
}

void SliceLevelCombiner::Process(const CarrierPhaseBlock& input,
                                 CarrierPhaseBlock* output) {
  const std::size_t size = input.phase_rad.size();
  assert(input.frequency_hz.size() == size);
  output->first_sample = input.first_sample;
  output->phase_rad = input.phase_rad;
  output->frequency_hz = input.frequency_hz;
  output->slice_level.assign(size, 0.0);
  output->slice_slope_per_s.assign(size, 0.0);
  output->slice_breaks.clear();
  if (size == 0) {
    return;
  }
  const auto count = static_cast<std::int64_t>(size);
  subcarrier_slice_.assign(size, 0.0);
  subcarrier_slope_per_s_.assign(size, 0.0);
  if (audio_ != nullptr) {
    audio_->Render(input.first_sample, count, &subcarriers_);
    const double a = amplitudes_.subcarrier;
    for (std::size_t index = 0; index < size; ++index) {
      const SinCosValue first = SinCosTurns(subcarriers_.phase_i_turns[index]);
      const SinCosValue second =
          SinCosTurns(subcarriers_.phase_ii_turns[index]);
      subcarrier_slice_[index] = -a * (first.cos + second.cos);
      subcarrier_slope_per_s_[index] =
          a * kTwoPi *
          ((subcarriers_.frequency_i_hz[index] * first.sin) +
           (subcarriers_.frequency_ii_hz[index] * second.sin));
    }
  }
  output->slice_level = subcarrier_slice_;
  output->slice_slope_per_s = subcarrier_slope_per_s_;
  if (efm_ != nullptr) {
    efm_->Render(input.first_sample, count, &efm_block_);
    const double a = amplitudes_.efm;
    for (std::size_t index = 0; index < size; ++index) {
      output->slice_level[index] -= a * efm_block_.value[index];
      output->slice_slope_per_s[index] -= a * efm_block_.slope_per_s[index];
    }
    // Each transition becomes a break, with the subcarrier term from its
    // Hermite interpolant on the interval.
    for (const EfmTransition& transition : efm_block_.transitions) {
      const std::int64_t start = transition.interval - input.first_sample;
      assert(start >= -1 && start + 1 < count);
      double s0 = previous_subcarrier_slice_;
      double slope0 = previous_subcarrier_slope_per_s_;
      if (start >= 0) {
        s0 = subcarrier_slice_[static_cast<std::size_t>(start)];
        slope0 = subcarrier_slope_per_s_[static_cast<std::size_t>(start)];
      } else {
        assert(have_previous_);
      }
      const double s1 = subcarrier_slice_[static_cast<std::size_t>(start + 1)];
      const double slope1 =
          subcarrier_slope_per_s_[static_cast<std::size_t>(start + 1)];
      const double h = 1.0 / kModellingRateHz;
      const double u = transition.fraction;
      const double subcarrier = HermiteValue(s0, s1, h * slope0, h * slope1, u);
      const double subcarrier_slope =
          HermiteValueSlope(s0, s1, h * slope0, h * slope1, u) / h;
      const SliceBreak slice_break{
          .interval = transition.interval,
          .fraction = u,
          .slice_level = subcarrier - (a * transition.value),
          .slope_before_per_s =
              subcarrier_slope - (a * transition.slope_before_per_s),
          .slope_after_per_s =
              subcarrier_slope - (a * transition.slope_after_per_s)};
      if (!(std::abs(slice_break.slice_level) < kSliceLevelLimit)) {
        ThrowSliceLimit(
            slice_break.slice_level,
            (static_cast<double>(transition.interval) + u) / kModellingRateHz);
      }
      output->slice_breaks.push_back(slice_break);
    }
  }
  for (std::size_t index = 0; index < size; ++index) {
    if (!(std::abs(output->slice_level[index]) < kSliceLevelLimit)) {
      ThrowSliceLimit(output->slice_level[index],
                      static_cast<double>(input.first_sample +
                                          static_cast<std::int64_t>(index)) /
                          kModellingRateHz);
    }
  }
  have_previous_ = true;
  previous_subcarrier_slice_ = subcarrier_slice_.back();
  previous_subcarrier_slope_per_s_ = subcarrier_slope_per_s_.back();
}

void SliceLevelCombiner::Finish(CarrierPhaseBlock* output) {
  *output = CarrierPhaseBlock{};
  if (audio_ != nullptr) {
    audio_->Finish();
  }
  if (efm_ != nullptr) {
    efm_->Finish();
  }
}

}  // namespace ld_creator
