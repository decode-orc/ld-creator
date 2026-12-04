/*
 * File:        test_recording_signal_combiner.cpp
 * Module:      tests
 * Purpose:     Unit tests for S6, the recording signal combiner
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

// Plan Task 4.1 acceptance: video only, D3 out equals D3 in.
TEST(RecordingSignalCombinerTest, PassesTheCarrierPhaseThroughUnchanged) {
  CarrierPhaseBlock input;
  input.first_sample = 1234;
  input.phase_rad = {0.0, 0.6, 1.2, 1.9};
  input.frequency_hz = {8.1e6, 8.2e6, 8.3e6, 8.4e6};
  input.slice_level = {0.0, 0.0, 0.0, 0.0};
  input.slice_slope_per_s = {0.0, 0.0, 0.0, 0.0};

  PassThroughSignalCombiner combiner;
  CarrierPhaseBlock output;
  combiner.Process(input, &output);
  EXPECT_EQ(output.first_sample, input.first_sample);
  EXPECT_EQ(output.phase_rad, input.phase_rad);
  EXPECT_EQ(output.frequency_hz, input.frequency_hz);
  EXPECT_EQ(output.slice_level, input.slice_level);

  combiner.Finish(&output);
  EXPECT_TRUE(output.phase_rad.empty());
  EXPECT_TRUE(output.frequency_hz.empty());
  EXPECT_TRUE(output.slice_level.empty());
}

// DA2 with fixed phases and frequencies, for S6.
class FixedSubcarriers final : public IAudioSubcarrierSource {
 public:
  FixedSubcarriers(double phase_i, double phase_ii)
      : phase_i_(phase_i), phase_ii_(phase_ii) {}
  void Render(std::int64_t first_sample, std::int64_t count,
              SubcarrierPhaseBlock* block) override {
    block->first_sample = first_sample;
    const auto size = static_cast<std::size_t>(count);
    block->phase_i_turns.assign(size, phase_i_);
    block->phase_ii_turns.assign(size, phase_ii_);
    block->frequency_i_hz.assign(size, 2.3e6);
    block->frequency_ii_hz.assign(size, 2.8e6);
    rendered_ += count;
  }
  void Finish() override { finished_ = true; }
  std::int64_t rendered_ = 0;
  bool finished_ = false;

 private:
  double phase_i_;
  double phase_ii_;
};

CarrierPhaseBlock VideoBlock(std::int64_t first, std::size_t size) {
  CarrierPhaseBlock block;
  block.first_sample = first;
  for (std::size_t index = 0; index < size; ++index) {
    block.phase_rad.push_back(0.1 * static_cast<double>(index));
    block.frequency_hz.push_back(8.1e6);
    block.slice_level.push_back(0.0);
    block.slice_slope_per_s.push_back(0.0);
  }
  return block;
}

TEST(RecordingSignalCombinerTest, SliceLevelIsTheNegatedSubcarrierSum) {
  const double a = 0.099367;
  FixedSubcarriers audio(0.1, 0.7);
  SliceLevelCombiner combiner({.subcarrier = a, .efm = 0.0}, &audio, nullptr,
                              kModellingRateHz);
  const CarrierPhaseBlock input = VideoBlock(40, 5);
  CarrierPhaseBlock output;
  combiner.Process(input, &output);
  EXPECT_EQ(audio.rendered_, 5);
  EXPECT_EQ(output.first_sample, 40);
  EXPECT_EQ(output.phase_rad, input.phase_rad);
  EXPECT_EQ(output.frequency_hz, input.frequency_hz);
  const double two_pi = 2.0 * std::numbers::pi;
  const double expected_s =
      -a * (std::cos(two_pi * 0.1) + std::cos(two_pi * 0.7));
  const double expected_slope =
      a * two_pi *
      ((2.3e6 * std::sin(two_pi * 0.1)) + (2.8e6 * std::sin(two_pi * 0.7)));
  for (std::size_t index = 0; index < 5; ++index) {
    EXPECT_NEAR(output.slice_level[index], expected_s, 1e-15);
    EXPECT_NEAR(output.slice_slope_per_s[index], expected_slope,
                1e-15 * std::abs(expected_slope) * 10);
  }
  combiner.Finish(&output);
  EXPECT_TRUE(audio.finished_);
  EXPECT_TRUE(output.phase_rad.empty());
}

// S6 does not limit s at run time: past ±1, S7 cuts the vanished pit or
// land (outliers plan Task 1.2).
TEST(RecordingSignalCombinerTest, PassesASliceLevelBeyondThePeak) {
  // Both subcarriers at phase 0 with a = 0.6: s = −1.2.
  FixedSubcarriers audio(0.0, 0.0);
  SliceLevelCombiner combiner({.subcarrier = 0.6, .efm = 0.0}, &audio, nullptr,
                              kModellingRateHz);
  CarrierPhaseBlock output;
  combiner.Process(VideoBlock(0, 3), &output);
  ASSERT_EQ(output.slice_level.size(), 3U);
  for (const double s : output.slice_level) {
    EXPECT_NEAR(s, -1.2, 1e-15);
  }
}

// The S6 note's table of the exact a_A, and the level it gives back.
TEST(RecordingSignalCombinerTest, SolvesTheSubcarrierAmplitudeForALevel) {
  const std::optional<double> at_26 = AnalogueSubcarrierAmplitude(-26.0);
  const std::optional<double> at_30 = AnalogueSubcarrierAmplitude(-30.0);
  ASSERT_TRUE(at_26.has_value());
  ASSERT_TRUE(at_30.has_value());
  EXPECT_NEAR(at_26.value_or(0.0), 0.099367, 5e-7);
  EXPECT_NEAR(at_30.value_or(0.0), 0.063025, 5e-7);
  EXPECT_NEAR(AnalogueSubcarrierLevelDb(at_26.value_or(0.1)), -26.0, 1e-9);
  EXPECT_NEAR(AnalogueSubcarrierLevelDb(at_30.value_or(0.1)), -30.0, 1e-9);
  // First order, a = 2·10^(L/20) gives −25.923 dB (S6 note).
  EXPECT_NEAR(AnalogueSubcarrierLevelDb(0.100237), -25.923, 5e-4);
}

TEST(RecordingSignalCombinerTest, RefusesALevelBeyondTheSliceLimit) {
  // a_max = 0.999/2 gives −9.253 dB (S6 note), above the key's −10 dB.
  const double highest =
      AnalogueSubcarrierLevelDb(kLevelCalibrationSliceLimit / 2.0);
  EXPECT_NEAR(highest, -9.2533, 1e-3);
  EXPECT_FALSE(AnalogueSubcarrierAmplitude(highest + 0.01).has_value());
  EXPECT_TRUE(AnalogueSubcarrierAmplitude(highest - 0.01).has_value());
  EXPECT_TRUE(AnalogueSubcarrierAmplitude(-10.0).has_value());
}

// With EFM, a_A and a_E solve both levels at once on the reference
// statistics (S6 note, "Levels with EFM").
TEST(RecordingSignalCombinerTest, SolvesBothAmplitudesWithEfm) {
  const std::optional<RecordingAmplitudes> both =
      RecordingAmplitudesFor(-30.0, -27.0);
  ASSERT_TRUE(both.has_value());
  const RecordingAmplitudes amplitudes = both.value_or(RecordingAmplitudes{});
  const RecordingLevelsDb levels =
      LevelsWithEfmDb(amplitudes.subcarrier, amplitudes.efm);
  EXPECT_NEAR(levels.analogue_db, -30.0, 1e-9);
  EXPECT_NEAR(levels.efm_db, -27.0, 1e-9);
  // The EFM lowers both below their first-order values (S6 note).
  EXPECT_LT(amplitudes.subcarrier, 0.063025);
  EXPECT_LT(amplitudes.efm, 1.94734);

  const std::optional<RecordingAmplitudes> efm_only =
      RecordingAmplitudesFor(std::nullopt, -27.0);
  ASSERT_TRUE(efm_only.has_value());
  EXPECT_EQ(efm_only.value_or(RecordingAmplitudes{}).subcarrier, 0.0);
  EXPECT_NEAR(
      LevelsWithEfmDb(0.0, efm_only.value_or(RecordingAmplitudes{}).efm).efm_db,
      -27.0, 1e-9);

  // Without EFM the analogue solve is unchanged.
  const std::optional<RecordingAmplitudes> analogue =
      RecordingAmplitudesFor(-26.0, std::nullopt);
  ASSERT_TRUE(analogue.has_value());
  EXPECT_EQ(analogue.value_or(RecordingAmplitudes{}).subcarrier,
            AnalogueSubcarrierAmplitude(-26.0).value_or(0.0));
  EXPECT_EQ(analogue.value_or(RecordingAmplitudes{}).efm, 0.0);
  // A level the slice limit cannot reach.
  EXPECT_FALSE(RecordingAmplitudesFor(-30.0, -20.0).has_value());
}

// DE2 with e = value0 + n·step at sample n, e′ = 1000 n, and one
// transition at fraction 0.25 of interval 41.
class RampEfm final : public IEfmSignalSource {
 public:
  void Render(std::int64_t first_sample, std::int64_t count,
              EfmSignalBlock* block) override {
    block->first_sample = first_sample;
    block->value.clear();
    block->slope_per_s.clear();
    block->transitions.clear();
    for (std::int64_t n = first_sample; n < first_sample + count; ++n) {
      block->value.push_back(0.01 + (1e-4 * static_cast<double>(n)));
      block->slope_per_s.push_back(1000.0 * static_cast<double>(n));
      if (n == 42) {
        block->transitions.push_back({.interval = 41,
                                      .fraction = 0.25,
                                      .value = 0.02,
                                      .slope_before_per_s = 3000.0,
                                      .slope_after_per_s = -5000.0});
      }
    }
  }
  void Finish() override { finished_ = true; }
  bool finished_ = false;
};

TEST(RecordingSignalCombinerTest, AddsTheEfmTermAndItsBreaks) {
  const double a = 0.06;
  const double efm_gain = 1.8;
  FixedSubcarriers audio(0.1, 0.7);
  RampEfm efm;
  SliceLevelCombiner combiner({.subcarrier = a, .efm = efm_gain}, &audio, &efm,
                              kModellingRateHz);
  const double two_pi = 2.0 * std::numbers::pi;
  const double subcarrier =
      -a * (std::cos(two_pi * 0.1) + std::cos(two_pi * 0.7));
  const double subcarrier_slope =
      a * two_pi *
      ((2.3e6 * std::sin(two_pi * 0.1)) + (2.8e6 * std::sin(two_pi * 0.7)));
  CarrierPhaseBlock output;
  // Two blocks, so the break at interval 41 joins them (42 starts block 2).
  for (const std::int64_t first : {0, 42}) {
    combiner.Process(VideoBlock(first, 42), &output);
    for (std::size_t index = 0; index < 42; ++index) {
      const double n = static_cast<double>(first) + static_cast<double>(index);
      EXPECT_NEAR(output.slice_level[index],
                  subcarrier - (efm_gain * (0.01 + (1e-4 * n))), 1e-15);
      EXPECT_NEAR(output.slice_slope_per_s[index],
                  subcarrier_slope - (efm_gain * 1000.0 * n),
                  1e-9 * std::abs(subcarrier_slope));
    }
    if (first == 0) {
      EXPECT_TRUE(output.slice_breaks.empty());
    } else {
      ASSERT_EQ(output.slice_breaks.size(), 1U);
      const SliceBreak& slice_break = output.slice_breaks[0];
      EXPECT_EQ(slice_break.interval, 41);
      EXPECT_EQ(slice_break.fraction, 0.25);
      // The subcarrier term from its cubic Hermite interpolant at u: equal
      // end values s_A, equal end slopes d = h·s_A′.
      const double u = 0.25;
      const double h = 1.0 / kModellingRateHz;
      const double d = h * subcarrier_slope;
      const double at_break =
          subcarrier +
          ((((u * u * u) - (2.0 * u * u) + u) + ((u * u * u) - (u * u))) * d);
      const double slope_at_break =
          ((((3.0 * u * u) - (4.0 * u) + 1.0) + ((3.0 * u * u) - (2.0 * u))) *
           d) /
          h;
      EXPECT_NEAR(slice_break.slice_level, at_break - (efm_gain * 0.02), 1e-15);
      EXPECT_NEAR(slice_break.slope_before_per_s,
                  slope_at_break - (efm_gain * 3000.0),
                  1e-6 * std::abs(subcarrier_slope));
      EXPECT_NEAR(slice_break.slope_after_per_s,
                  slope_at_break + (efm_gain * 5000.0),
                  1e-6 * std::abs(subcarrier_slope));
    }
  }
  combiner.Finish(&output);
  EXPECT_TRUE(audio.finished_);
  EXPECT_TRUE(efm.finished_);
}

}  // namespace
}  // namespace ld_creator
