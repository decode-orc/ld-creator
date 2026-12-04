/*
 * File:        test_standard_timing.cpp
 * Module:      standards
 * Purpose:     Unit tests for the standards' exact timing and IEC values
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <stdexcept>

#include "ld_creator/standards/iec_60856.h"
#include "ld_creator/standards/iec_60857.h"
#include "ld_creator/standards/standard_timing.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

Rational R(std::int64_t n, std::int64_t d) { return MakeRational(n, d); }

// The NTSC timing reproduces the compile-time constants the stages have
// always used, bit for bit (PAL parity plan Task 2.2): the expressions
// below are those constants' definitions.
TEST(StandardTimingTest, NtscDoublesEqualTheConstantsTheyReplace) {
  const StandardTiming& t = TimingFor(VideoStandard::kNtsc);
  const double line_hz = 4'500'000.0 / 286.0;
  const double subcarrier_hz = 455.0 / 2.0 * line_hz;
  const double sample_rate_hz = 4.0 * subcarrier_hz;
  EXPECT_EQ(t.line_frequency_hz_value, line_hz);
  EXPECT_EQ(t.subcarrier_frequency_hz, subcarrier_hz);
  EXPECT_EQ(t.sample_rate_hz_value, sample_rate_hz);
  EXPECT_EQ(t.frame_rate_hz_value, 30000.0 / 1001.0);
  EXPECT_EQ(t.stored_origin_samples_value, 57.0 / 90.0);
  EXPECT_EQ(t.modelling_rate_hz_value, 6.0 * sample_rate_hz);
  EXPECT_EQ(t.StoredOriginTimeS(), (57.0 / 90.0) / sample_rate_hz);
}

// The same against the constants themselves (tests/support/ntsc_constants.h,
// the former include/ld_creator/standards/ntsc_timing.h).
TEST(StandardTimingTest, NtscTimingEqualsTheFormerConstants) {
  const StandardTiming& t = TimingFor(VideoStandard::kNtsc);
  EXPECT_EQ(t.line_frequency_hz_value, ntsc::kLineFrequencyHz);
  EXPECT_EQ(t.line_frequency_hz, R(ntsc::kLineFrequencyNumeratorHz,
                                   ntsc::kLineFrequencyDenominator));
  EXPECT_EQ(t.subcarrier_frequency_hz, ntsc::kSubcarrierFrequencyHz);
  EXPECT_EQ(t.sample_rate_hz_value, ntsc::kSampleRateHz);
  EXPECT_EQ(t.lines_per_frame, ntsc::kLinesPerFrame);
  EXPECT_EQ(t.samples_per_frame, ntsc::kSamplesPerFrame);
  EXPECT_EQ(t.frame_rate_hz_value, ntsc::kFrameRateHz);
  EXPECT_EQ(t.stored_origin_samples_value, ntsc::kStoredOriginSamples);
  EXPECT_EQ(t.modelling_rate_multiple, kModellingRateMultiple);
  EXPECT_EQ(t.modelling_rate_hz_value, kModellingRateHz);
  EXPECT_EQ(t.modelling_samples_per_frame, kModellingSamplesPerFrame);
  EXPECT_EQ(t.audio_samples_per_sequence, kAudioSamplesPerSequence);
  EXPECT_EQ(t.audio_frames_per_sequence, kAudioFramesPerSequence);
  EXPECT_EQ(t.blanking_code, kNtscBlankingCode);
  EXPECT_EQ(t.white_code, kNtscWhiteCode);
  EXPECT_EQ(LaserVisionValuesFor(VideoStandard::kNtsc).deviation_span,
            kDeviationSpanIre);
}

TEST(StandardTimingTest, NtscRationalsAreExact) {
  const StandardTiming& t = TimingFor(VideoStandard::kNtsc);
  EXPECT_EQ(t.standard, VideoStandard::kNtsc);
  EXPECT_EQ(t.line_frequency_hz, R(4'500'000, 286));
  EXPECT_EQ(t.lines_per_frame, 525);
  EXPECT_EQ(t.subcarrier_per_line, R(455, 2));
  EXPECT_EQ(t.sample_rate_hz,
            R(std::int64_t{4} * 455 * 4'500'000, std::int64_t{2} * 286));
  EXPECT_EQ(t.samples_per_frame, 477'750);
  EXPECT_EQ(t.frame_rate_hz, R(30'000, 1001));
  EXPECT_EQ(t.stored_origin_samples, R(57, 90));
  EXPECT_EQ(t.modelling_rate_multiple, 6);
  // Fm = 945/11 MHz (register S2.modelling_rate).
  EXPECT_EQ(t.modelling_rate_hz, R(945'000'000, 11));
  EXPECT_EQ(t.modelling_samples_per_frame, 2'866'500);
}

TEST(StandardTimingTest, NtscAudioEfmAndLevelsMatchTheRegister) {
  const StandardTiming& t = TimingFor(VideoStandard::kNtsc);
  EXPECT_EQ(t.blanking_code, 240.0);
  EXPECT_EQ(t.white_code, 800.0);
  EXPECT_EQ(t.level_unit, "IRE");
  EXPECT_EQ(t.level_at_white, 100.0);
  EXPECT_EQ(t.audio_samples_per_sequence, 8008);
  EXPECT_EQ(t.audio_frames_per_sequence, 5);
  // f_bit · 1001/30 000 = 7 210 203/50 (E1 note, "Run times").
  EXPECT_EQ(t.efm_bits_per_frame, R(7'210'203, 50));
  EXPECT_EQ(t.efm_sample_sequence.frames, 100);
  EXPECT_EQ(t.efm_sample_sequence.samples, 147'147);
  EXPECT_EQ(t.efm_sample_sequence.long_frame_samples, 1472);
  EXPECT_EQ(t.efm_sample_sequence.short_frame_samples, 1471);
  EXPECT_EQ(t.efm_sample_sequence.short_odd_frames,
            (std::vector<std::int64_t>{23, 47, 71}));
  EXPECT_EQ(t.audio_channel_i_quarter_lines, 585);
  EXPECT_EQ(t.audio_channel_ii_quarter_lines, 715);
  // The disc run's readout ratio Fr/Fm = 176/189 at 80 MHz.
  EXPECT_EQ(t.ModellingRatioOf(80'000'000), R(176, 189));
}

// PAL against the PAL parity plan, Task 1.2, and the register's (PAL) rows.
TEST(StandardTimingTest, PalTimingMatchesThePlan) {
  const StandardTiming& t = TimingFor(VideoStandard::kPal);
  EXPECT_EQ(t.standard, VideoStandard::kPal);
  EXPECT_EQ(t.line_frequency_hz, R(15'625, 1));
  EXPECT_EQ(t.lines_per_frame, 625);
  EXPECT_EQ(t.subcarrier_per_line, R(709'379, 2'500));
  EXPECT_EQ(t.subcarrier_frequency_hz, 4'433'618.75);
  EXPECT_EQ(t.sample_rate_hz, R(17'734'475, 1));
  EXPECT_EQ(t.sample_rate_hz_value, 17'734'475.0);
  EXPECT_EQ(t.samples_per_frame, 709'379);
  EXPECT_EQ(t.frame_rate_hz, R(25, 1));
  EXPECT_EQ(t.stored_origin_samples, R(1, 2));
  EXPECT_EQ(t.modelling_rate_hz, R(106'406'850, 1));
  EXPECT_EQ(t.modelling_rate_hz_value, 106'406'850.0);
  EXPECT_EQ(t.modelling_samples_per_frame, 4'256'274);
  // Fr/Fm and 40 MHz/Fm (Task 1.2).
  EXPECT_EQ(t.ModellingRatioOf(80'000'000), R(1'600'000, 2'128'137));
  EXPECT_EQ(t.ModellingRatioOf(40'000'000), R(800'000, 2'128'137));
}

TEST(StandardTimingTest, PalAudioEfmAndLevelsMatchThePlan) {
  const StandardTiming& t = TimingFor(VideoStandard::kPal);
  EXPECT_EQ(t.blanking_code, 256.0);
  EXPECT_EQ(t.white_code, 844.0);
  EXPECT_EQ(t.level_unit, "mV");
  EXPECT_EQ(t.level_at_white, 700.0);
  EXPECT_EQ(t.audio_samples_per_sequence, 1920);
  EXPECT_EQ(t.audio_frames_per_sequence, 1);
  // 294 EFM frames × 588 channel bits per video frame.
  EXPECT_EQ(t.efm_bits_per_frame, R(172'872, 1));
  EXPECT_EQ(t.efm_sample_sequence.frames, 1);
  EXPECT_EQ(t.efm_sample_sequence.samples, 1764);
  EXPECT_EQ(t.audio_channel_i_quarter_lines, 175);
  EXPECT_EQ(t.audio_channel_ii_quarter_lines, 273);
  // f_I/Fm = 109 375/17 025 096 and f_II/Fm = 56 875/5 675 032 (Task 1.2).
  const Rational quarter_line = Divide(t.line_frequency_hz, R(4, 1));
  EXPECT_EQ(
      Divide(Multiply(R(t.audio_channel_i_quarter_lines, 1), quarter_line),
             t.modelling_rate_hz),
      R(109'375, 17'025'096));
  EXPECT_EQ(
      Divide(Multiply(R(t.audio_channel_ii_quarter_lines, 1), quarter_line),
             t.modelling_rate_hz),
      R(56'875, 5'675'032));
  // Fm/f_bit = 709 379/28 812 (E2's event grid).
  EXPECT_EQ(Divide(Multiply(t.modelling_rate_hz, R(1, 1)),
                   Multiply(t.efm_bits_per_frame, t.frame_rate_hz)),
            R(709'379, 28'812));
}

TEST(StandardTimingTest, EachStandardHoldsTheLongestRunInInt64) {
  for (const VideoStandard standard :
       {VideoStandard::kNtsc, VideoStandard::kPal}) {
    const StandardTiming& t = TimingFor(standard);
    // Fm samples and scaled EFM bit counts of the longest run, with room
    // for the stages' further factors (E2's grid, A3's positions).
    const std::int64_t samples =
        t.modelling_samples_per_frame * kMaximumRunFrames;
    EXPECT_LT(samples, std::numeric_limits<std::int64_t>::max() / 100'000)
        << VideoStandardName(standard);
    EXPECT_LT(t.efm_bits_per_frame.numerator * kMaximumRunFrames,
              std::numeric_limits<std::int64_t>::max() / 100'000)
        << VideoStandardName(standard);
  }
}

TEST(StandardTimingTest, NamesTheStandards) {
  EXPECT_EQ(VideoStandardName(VideoStandard::kNtsc), "NTSC");
  EXPECT_EQ(VideoStandardName(VideoStandard::kPal), "PAL");
  EXPECT_EQ(LaserVisionStandardName(VideoStandard::kNtsc), "IEC 60857");
  EXPECT_EQ(LaserVisionStandardName(VideoStandard::kPal), "IEC 60856");
}

TEST(RationalTest, KeepsLowestTermsAndAPositiveDenominator) {
  EXPECT_EQ(R(6, -4), (Rational{.numerator = -3, .denominator = 2}));
  EXPECT_EQ(Add(R(1, 6), R(1, 3)), R(1, 2));
  EXPECT_EQ(Subtract(R(1, 2), R(1, 3)), R(1, 6));
  EXPECT_EQ(Multiply(R(2, 3), R(9, 4)), R(3, 2));
  EXPECT_EQ(Divide(R(2, 3), R(4, 9)), R(3, 2));
  EXPECT_EQ(R(1, 3).Value(), 1.0 / 3.0);
}

TEST(RationalTest, RejectsOverflowAndZeroDenominators) {
  const std::int64_t big = std::numeric_limits<std::int64_t>::max() / 2;
  EXPECT_THROW(CheckedMultiply(big, 3), std::overflow_error);
  EXPECT_THROW(CheckedAdd(big, big + 10), std::overflow_error);
  EXPECT_THROW(Multiply(R(big, 1), R(3, 1)), std::overflow_error);
  EXPECT_THROW(MakeRational(1, 0), std::invalid_argument);
  EXPECT_THROW(Divide(R(1, 2), R(0, 1)), std::invalid_argument);
}

TEST(LaserVisionValuesTest, NtscValuesAreIec60857s) {
  const LaserVisionValues& v = LaserVisionValuesFor(VideoStandard::kNtsc);
  EXPECT_EQ(v.pre_emphasis_t1_ns, iec60857::kPreEmphasisT1Ns);
  EXPECT_EQ(v.pre_emphasis_t2_ns, iec60857::kPreEmphasisT2Ns);
  EXPECT_EQ(v.blanking_carrier_hz, 8.1e6);
  EXPECT_EQ(v.deviation_hz, 1.7e6);
  EXPECT_EQ(v.readout_numerical_aperture, 0.40);
  EXPECT_EQ(v.readout_rim_intensity, 0.23);
  EXPECT_EQ(v.time_base_error_corner_hz, 30.0);
  EXPECT_EQ(v.audio_pre_emphasis_t1_us, 75.0);
  EXPECT_EQ(v.audio_deviation_at_full_scale_khz, 100.0);
  EXPECT_EQ(v.audio_peak_deviation_limit_hz, 150e3);
  EXPECT_EQ(v.analogue_audio_level_db, -26.0);
  EXPECT_TRUE(v.analogue_audio_with_efm);
  EXPECT_EQ(v.analogue_audio_level_with_efm_db, -30.0);
  EXPECT_EQ(v.analogue_audio_level_tolerance_db, 1.0);
  EXPECT_EQ(v.efm_level_db, -27.0);
  EXPECT_EQ(v.efm_high_pass_t1_us, 75.0);
  EXPECT_EQ(v.efm_pre_emphasis_t2_us, 5.0);
  EXPECT_EQ(v.efm_pre_emphasis_t3_ns, 318.0);
  EXPECT_EQ(v.efm_low_pass_cutoff_mhz, 1.75);
}

TEST(LaserVisionValuesTest, PalValuesAreIec60856s) {
  const LaserVisionValues& v = LaserVisionValuesFor(VideoStandard::kPal);
  EXPECT_EQ(v.pre_emphasis_t1_ns, 400.0);
  EXPECT_EQ(v.pre_emphasis_t2_ns, 100.0);
  EXPECT_EQ(v.blanking_carrier_hz, 7.1e6);
  EXPECT_EQ(v.deviation_hz, 0.8e6);
  EXPECT_EQ(v.readout_numerical_aperture, 0.40);
  EXPECT_EQ(v.readout_rim_intensity, 0.23);
  EXPECT_EQ(v.time_base_error_corner_hz, 25.0);
  EXPECT_EQ(v.audio_pre_emphasis_t1_us, 75.0);
  EXPECT_EQ(v.audio_deviation_at_full_scale_khz, 100.0);
  EXPECT_EQ(v.audio_peak_deviation_limit_hz, 150e3);
  EXPECT_EQ(v.analogue_audio_level_db, -26.0);
  // IEC 60856 Amendment 2 13.4: no subcarriers with EFM.
  EXPECT_FALSE(v.analogue_audio_with_efm);
  EXPECT_EQ(v.analogue_audio_level_tolerance_db, 1.0);
  EXPECT_EQ(v.efm_level_db, -27.0);
  EXPECT_EQ(v.efm_high_pass_t1_us, 75.0);
  EXPECT_EQ(v.efm_pre_emphasis_t2_us, 5.0);
  EXPECT_EQ(v.efm_pre_emphasis_t3_ns, 318.0);
  EXPECT_EQ(v.efm_low_pass_cutoff_mhz, 1.75);
  // The CX values are IEC 60857's (A2 note, PAL section).
  EXPECT_EQ(iec60856::kCxHighPassHz, iec60857::kCxHighPassHz);
  EXPECT_EQ(iec60856::kCxIntegratorS, iec60857::kCxIntegratorS);
  EXPECT_EQ(iec60856::kCxKneeOfFullScale, iec60857::kCxKneeOfFullScale);
}

}  // namespace
}  // namespace ld_creator
