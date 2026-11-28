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
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"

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
  AudioSignalCombiner combiner(a, &audio);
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

TEST(RecordingSignalCombinerTest, StopsWhenTheSliceLevelReachesTheLimit) {
  // Both subcarriers at phase 0 with a = 0.48: s = −0.96.
  FixedSubcarriers audio(0.0, 0.0);
  AudioSignalCombiner combiner(0.48, &audio);
  CarrierPhaseBlock output;
  EXPECT_THROW(combiner.Process(VideoBlock(0, 3), &output), std::runtime_error);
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
  const double highest = MaximumAnalogueSubcarrierLevelDb();
  // −10.14 dB, just inside the key's −10 dB range limit.
  EXPECT_GT(highest, -10.2);
  EXPECT_LT(highest, -10.0);
  EXPECT_FALSE(AnalogueSubcarrierAmplitude(highest + 0.01).has_value());
  EXPECT_TRUE(AnalogueSubcarrierAmplitude(highest - 0.01).has_value());
}

}  // namespace
}  // namespace ld_creator
