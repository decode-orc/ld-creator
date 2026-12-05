/*
 * File:        test_recording_signal_combiner.cpp
 * Module:      tests
 * Purpose:     Unit tests for S6, the recording signal combiner
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio_sources.h"
#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/recording_limiter/recording_limiter.h"
#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"
#include "ld_creator/standards/standard_timing.h"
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
  const EfmReferenceStatistics& ntsc =
      ReferenceEfmStatisticsFor(VideoStandard::kNtsc);
  const std::optional<RecordingAmplitudes> both =
      RecordingAmplitudesFor(ntsc, -30.0, -27.0);
  ASSERT_TRUE(both.has_value());
  const RecordingAmplitudes amplitudes = both.value_or(RecordingAmplitudes{});
  const RecordingLevelsDb levels =
      LevelsWithEfmDb(ntsc, amplitudes.subcarrier, amplitudes.efm);
  EXPECT_NEAR(levels.analogue_db, -30.0, 1e-9);
  EXPECT_NEAR(levels.efm_db, -27.0, 1e-9);
  // The EFM lowers both below their first-order values (S6 note).
  EXPECT_LT(amplitudes.subcarrier, 0.063025);
  EXPECT_LT(amplitudes.efm, 1.94734);
  // Register S6.a_A and S6.a_E with −30 dB analogue audio.
  EXPECT_NEAR(amplitudes.subcarrier, 0.059260, 5e-7);
  EXPECT_NEAR(amplitudes.efm, 1.836891, 5e-7);

  const std::optional<RecordingAmplitudes> efm_only =
      RecordingAmplitudesFor(ntsc, std::nullopt, -27.0);
  ASSERT_TRUE(efm_only.has_value());
  EXPECT_EQ(efm_only.value_or(RecordingAmplitudes{}).subcarrier, 0.0);
  EXPECT_NEAR(efm_only.value_or(RecordingAmplitudes{}).efm, 1.843791, 5e-7);
  EXPECT_NEAR(
      LevelsWithEfmDb(ntsc, 0.0, efm_only.value_or(RecordingAmplitudes{}).efm)
          .efm_db,
      -27.0, 1e-9);

  // Without EFM the analogue solve is unchanged.
  const std::optional<RecordingAmplitudes> analogue =
      RecordingAmplitudesFor(ntsc, -26.0, std::nullopt);
  ASSERT_TRUE(analogue.has_value());
  EXPECT_EQ(analogue.value_or(RecordingAmplitudes{}).subcarrier,
            AnalogueSubcarrierAmplitude(-26.0).value_or(0.0));
  EXPECT_EQ(analogue.value_or(RecordingAmplitudes{}).efm, 0.0);
  // A level the slice limit cannot reach.
  EXPECT_FALSE(RecordingAmplitudesFor(ntsc, -30.0, -20.0).has_value());
}

// PAL records the EFM alone (IEC 60856 Amendment 2 13.4), calibrated on its
// own digital-silence stream (S6 note, "PAL"): a_E = 1.835808 for −27 dB,
// and the closed form gives the level back.
TEST(RecordingSignalCombinerTest, SolvesTheEfmAloneOnThePalReference) {
  const EfmReferenceStatistics& pal =
      ReferenceEfmStatisticsFor(VideoStandard::kPal);
  EXPECT_EQ(pal.band_power, 1.062501e-3);
  EXPECT_EQ(pal.magnitudes.back(), 0.283984);
  EXPECT_TRUE(std::is_sorted(pal.magnitudes.begin(), pal.magnitudes.end()));
  const std::optional<RecordingAmplitudes> solved =
      RecordingAmplitudesFor(pal, std::nullopt, -27.0);
  ASSERT_TRUE(solved.has_value());
  const RecordingAmplitudes amplitudes = solved.value_or(RecordingAmplitudes{});
  EXPECT_EQ(amplitudes.subcarrier, 0.0);
  EXPECT_NEAR(amplitudes.efm, 1.835808, 5e-7);
  EXPECT_NEAR(LevelsWithEfmDb(pal, 0.0, amplitudes.efm).efm_db, -27.0, 1e-9);

  // NTSC's a_E on the PAL stream reads 0.042 dB high: inside §13.1.5's
  // ±1 dB, but the reason PAL has its own reference.
  const double ntsc_efm =
      RecordingAmplitudesFor(ReferenceEfmStatisticsFor(VideoStandard::kNtsc),
                             std::nullopt, -27.0)
          .value_or(RecordingAmplitudes{})
          .efm;
  EXPECT_NEAR(LevelsWithEfmDb(pal, 0.0, ntsc_efm).efm_db, -26.958, 1e-3);

  // The calibration limit alone: a_E ≤ 0.999/0.283984, −19.44 dB at most.
  EXPECT_NEAR(LevelsWithEfmDb(
                  pal, 0.0, kLevelCalibrationSliceLimit / pal.magnitudes.back())
                  .efm_db,
              -19.44, 5e-3);
  EXPECT_TRUE(RecordingAmplitudesFor(pal, std::nullopt, -19.5).has_value());
  EXPECT_FALSE(RecordingAmplitudesFor(pal, std::nullopt, -19.4).has_value());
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

// The pit pattern b(t) = ±1 (pit +1, land −1) between `edges`, over
// [0, period): the amplitude 2|c(f)| of its Fourier line at f, with
// c(f) = (1/T)∫ b(t)·e^{−j2πft} dt integrated exactly piece by piece.
double PitPatternLine(const std::vector<RecordedEdge>& edges, double period,
                      double frequency) {
  const double omega = 2.0 * std::numbers::pi * frequency;
  const auto rotor = [omega](double t) {
    return std::complex<double>(std::cos(omega * t), -std::sin(omega * t));
  };
  std::complex<double> sum;
  double start = 0.0;
  // A pit end closes a pit, so the piece before it is a pit.
  double level = edges.front().polarity == EdgePolarity::kPitEnd ? 1.0 : -1.0;
  for (const RecordedEdge& edge : edges) {
    if (edge.time_s >= period) {
      break;
    }
    sum += level * (rotor(edge.time_s) - rotor(start));
    start = edge.time_s;
    level = -level;
  }
  sum += level * (rotor(period) - rotor(start));
  return 2.0 * std::abs(sum / std::complex<double>(0.0, -omega)) / period;
}

struct CutPitPatternCase {
  VideoStandard standard;
  const char* name;
};

class CutPitPatternLevelTest
    : public ::testing::TestWithParam<CutPitPatternCase> {};

// PAL parity plan Task 4.4 (S6 note, PAL, "Numerical check"): A4 on
// silence, S6 at the a_A solved for −26 dB and S7 cutting the unmodulated
// carrier at blanking give a pit pattern whose subcarrier lines are
// −26 dB re its carrier line to 10⁻⁴ dB. The lines are integrated exactly
// from the edges over 20 lines, a common period of the carrier and both
// subcarriers on each standard (PAL: 9088 carrier, 875 and 1365 subcarrier
// cycles; NTSC: 10 296, 2925 and 3575). The closed form holds no frequency,
// so PAL records with NTSC's a_A.
TEST_P(CutPitPatternLevelTest, SubcarrierLinesReadMinus26Db) {
  const StandardTiming& timing = TimingFor(GetParam().standard);
  const double rate = timing.modelling_rate_hz_value;
  const double carrier =
      LaserVisionValuesFor(GetParam().standard).blanking_carrier_hz;
  const double period = 20.0 / timing.line_frequency_hz_value;
  const auto samples = static_cast<std::int64_t>(period * rate) + 200;
  const std::optional<double> amplitude = AnalogueSubcarrierAmplitude(-26.0);
  ASSERT_TRUE(amplitude.has_value());

  test::VectorAudioSource silence(std::vector<double>(100, 0.0),
                                  std::vector<double>(100, 0.0), 0, 100);
  AudioPreEmphasis pre_emphasis(75e-6, &silence);
  AudioSubcarrierModulator modulator(AudioSubcarrierModulatorConfig{}, timing,
                                     false, 0, &pre_emphasis, {});
  SliceLevelCombiner combiner(
      {.subcarrier = amplitude.value_or(0.0), .efm = 0.0}, &modulator, nullptr,
      rate);
  RecordingLimiter limiter(timing);
  std::vector<RecordedEdge> edges;
  CarrierPhaseBlock input;
  CarrierPhaseBlock sliced;
  RecordedEdgeBlock cut;
  constexpr std::int64_t kBlock = 4096;
  for (std::int64_t first = 0; first < samples; first += kBlock) {
    const std::int64_t count = std::min(kBlock, samples - first);
    input = CarrierPhaseBlock{};
    input.first_sample = first;
    for (std::int64_t m = first; m < first + count; ++m) {
      const long double t =
          static_cast<long double>(m) / static_cast<long double>(rate);
      input.phase_rad.push_back(static_cast<double>(
          2.0L * std::numbers::pi_v<long double> * carrier * t));
      input.frequency_hz.push_back(carrier);
      input.slice_level.push_back(0.0);
      input.slice_slope_per_s.push_back(0.0);
    }
    combiner.Process(input, &sliced);
    limiter.Process(sliced, &cut);
    edges.insert(edges.end(), cut.edges.begin(), cut.edges.end());
  }
  ASSERT_GT(edges.back().time_s, period);

  const double carrier_line = PitPatternLine(edges, period, carrier);
  for (const std::int64_t quarter_lines :
       {timing.audio_channel_i_quarter_lines,
        timing.audio_channel_ii_quarter_lines}) {
    const double frequency = SubcarrierFrequencyHz(timing, quarter_lines);
    const double level_db =
        20.0 *
        std::log10(PitPatternLine(edges, period, frequency) / carrier_line);
    RecordProperty("level_db_" + std::to_string(quarter_lines),
                   std::to_string(level_db));
    EXPECT_NEAR(level_db, -26.0, 1e-4) << frequency;
  }
  // The S6 note's 2f_I − f_II line, −84.04 dB, from the same pattern.
  const double intermodulation =
      (2.0 *
       SubcarrierFrequencyHz(timing, timing.audio_channel_i_quarter_lines)) -
      SubcarrierFrequencyHz(timing, timing.audio_channel_ii_quarter_lines);
  EXPECT_NEAR(20.0 * std::log10(PitPatternLine(edges, period,
                                               std::abs(intermodulation)) /
                                carrier_line),
              -84.0417, 0.01);
}

INSTANTIATE_TEST_SUITE_P(
    Standards, CutPitPatternLevelTest,
    ::testing::Values(CutPitPatternCase{VideoStandard::kNtsc, "Ntsc"},
                      CutPitPatternCase{VideoStandard::kPal, "Pal"}),
    [](const ::testing::TestParamInfo<CutPitPatternCase>& info) {
      return std::string(info.param.name);
    });

}  // namespace
}  // namespace ld_creator
