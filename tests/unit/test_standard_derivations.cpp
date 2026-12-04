/*
 * File:        test_standard_derivations.cpp
 * Module:      standards
 * Purpose:     Unit tests of the exact ratios each stage derives from a
 * standard
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/carrier_diagnostic/carrier_diagnostic_renderer.h"
#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/efm_signal_shaper/efm_signal_shaper.h"
#include "ld_creator/pipeline/disc_run.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

// PAL parity plan Task 2.4: S2's phases, A3's positions, A4's ratios and
// E2's grid are derived from the standard's rationals when each stage is
// built. On NTSC each derivation reproduces the constants it replaced; on
// PAL it gives Task 1.2's values.

TEST(StandardDerivationsTest, RateConverterPositions) {
  // NTSC: (15m − 57)/90 in lowest terms; PAL: (m − 3)/6.
  const OutputPositionRatio ntsc = OutputPositionRatioFor(NtscTiming());
  EXPECT_EQ(ntsc.per_output, 5);
  EXPECT_EQ(ntsc.offset, 19);
  EXPECT_EQ(ntsc.denominator, 30);
  const OutputPositionRatio pal = OutputPositionRatioFor(PalTiming());
  EXPECT_EQ(pal.per_output, 1);
  EXPECT_EQ(pal.offset, 3);
  EXPECT_EQ(pal.denominator, 6);
  // Each of PAL's six phases has unit DC gain; phase 3 falls on an input
  // sample (u = 0), so it is the identity to rounding.
  const std::vector<InterpolatorPhase> phases = InterpolatorPhases(PalTiming());
  ASSERT_EQ(phases.size(), 6U);
  for (const InterpolatorPhase& phase : phases) {
    double sum = 0.0;
    for (const double weight : phase) {
      sum += weight;
    }
    EXPECT_NEAR(sum, 1.0, 1e-15);
  }
  EXPECT_NEAR(phases[3][kInterpolatorHalfWidth - 1], 1.0, 1e-12);
}

TEST(StandardDerivationsTest, AudioSampleCountsPerFrame) {
  // NTSC: 8008 per 5 frames (offsets 0, 1602, 3203, 4805, 6406); PAL: 1920
  // in every frame.
  EXPECT_EQ(AudioSamplesBefore(NtscTiming(), 4), 6406);
  EXPECT_EQ(AudioSamplesBefore(NtscTiming(), 5), 8008);
  for (const std::int64_t frame : {0, 1, 2, 7, 1000}) {
    EXPECT_EQ(AudioSamplesBefore(PalTiming(), frame), 1920 * frame);
    EXPECT_EQ(AudioSampleAtFrameStart(PalTiming(), frame), 1920 * frame);
  }
  // PAL sample m of a run from frame F at ½/4fsc + (m − 1920F)/48 000 Hz.
  const double origin = 0.5 / 17'734'475.0;
  EXPECT_NEAR(AudioSampleTimeS(PalTiming(), std::int64_t{1920} * 3, 3), origin,
              1e-15);
  EXPECT_NEAR(AudioSampleTimeS(PalTiming(), 48'000, 0), origin + 1.0, 1e-15);
}

TEST(StandardDerivationsTest, AudioPositions) {
  // PAL: 320·(n − 3) + 1920·F·709 379 over 709 379.
  const AudioPositionScale pal = AudioPositionScaleFor(PalTiming());
  EXPECT_EQ(pal.scale, 320);
  EXPECT_EQ(pal.per_sample, 1);
  EXPECT_EQ(pal.origin, 3);
  EXPECT_EQ(pal.denominator, 709'379);
  EXPECT_EQ(pal.frame_step, 1920 * 709'379);
  // Fm sample n is at 48 000·(n/Fm − ½/4fsc) + 1920·F WAV samples.
  for (const std::int64_t frame : {0, 1, 25}) {
    for (const std::int64_t sample : {0, 3, 4'256'274, 99'999'999}) {
      const double expected =
          (48'000.0 * ((static_cast<double>(sample) / 106'406'850.0) -
                       (0.5 / 17'734'475.0))) +
          (1920.0 * static_cast<double>(frame));
      const AudioPosition position =
          AudioPositionOf(pal, AudioPositionNumerator(pal, sample, frame));
      EXPECT_NEAR(
          static_cast<double>(position.interval) + (0.5 * (position.z + 1.0)),
          expected, 1e-7)
          << frame << " " << sample;
    }
  }
}

TEST(StandardDerivationsTest, AudioSubcarrierRatios) {
  // NTSC: 3/112 and 11/336 (A4 note); PAL: Task 1.2.
  const SubcarrierCycleRatio ntsc_i =
      SubcarrierCyclesPerModellingSample(NtscTiming(), 585);
  const SubcarrierCycleRatio ntsc_ii =
      SubcarrierCyclesPerModellingSample(NtscTiming(), 715);
  EXPECT_EQ(ntsc_i.numerator, 3);
  EXPECT_EQ(ntsc_i.denominator, 112);
  EXPECT_EQ(ntsc_ii.numerator, 11);
  EXPECT_EQ(ntsc_ii.denominator, 336);
  const SubcarrierCycleRatio pal_i =
      SubcarrierCyclesPerModellingSample(PalTiming(), 175);
  const SubcarrierCycleRatio pal_ii =
      SubcarrierCyclesPerModellingSample(PalTiming(), 273);
  EXPECT_EQ(pal_i.numerator, 109'375);
  EXPECT_EQ(pal_i.denominator, 17'025'096);
  EXPECT_EQ(pal_ii.numerator, 56'875);
  EXPECT_EQ(pal_ii.denominator, 5'675'032);
  // IEC 60856-1986 8: 43.75 fH and 68.25 fH.
  EXPECT_EQ(SubcarrierFrequencyHz(PalTiming(), 175), 683'593.75);
  EXPECT_EQ(SubcarrierFrequencyHz(PalTiming(), 273), 1'066'406.25);
  EXPECT_EQ(SubcarrierFrequencyHz(NtscTiming(), 715), 2'812'500.0);
}

TEST(StandardDerivationsTest, EfmSampleSequenceAndBitTimes) {
  // NTSC: 147 147 samples per 100 frames; PAL: 1764 per frame, so A_k =
  // 294k and 172 872 channel bits per frame.
  EXPECT_EQ(EfmSamplesBefore(NtscTiming(), 100), 147'147);
  for (const std::int64_t frame : {0, 1, 2, 99, 100, 101, 12'345}) {
    EXPECT_EQ(EfmSamplesBefore(PalTiming(), frame), 1764 * frame);
    EXPECT_EQ(EfmFramesBefore(PalTiming(), frame), 294 * frame);
  }
  const double origin = 0.5 / 17'734'475.0;
  EXPECT_EQ(EfmBitTimeS(PalTiming(), std::int64_t{172'872} * 7, 7), origin);
  EXPECT_NEAR(EfmBitTimeS(PalTiming(), 4'321'800, 0), origin + 1.0, 1e-15);
  EXPECT_NEAR(EfmBitTimeS(PalTiming(), 0, 25), origin - 1.0, 1e-15);
}

TEST(StandardDerivationsTest, EfmGrid) {
  // NTSC: the grid constants of the E2 note; PAL: 1/(28 812·Fm), with
  // Fm/f_bit = 709 379/28 812 and the datum 3 Fm samples after 0H.
  const EfmGrid ntsc = EfmGridFor(NtscTiming());
  EXPECT_EQ(ntsc.per_sample, kEfmGridPerSample);
  EXPECT_EQ(ntsc.per_bit, kEfmGridPerBit);
  EXPECT_EQ(ntsc.origin, kEfmGridOrigin);
  EXPECT_EQ(ntsc.per_frame, kEfmGridPerSample * kModellingSamplesPerFrame);
  const EfmGrid pal = EfmGridFor(PalTiming());
  EXPECT_EQ(pal.per_sample, 28'812);
  EXPECT_EQ(pal.per_bit, 709'379);
  EXPECT_EQ(pal.origin, 3 * 28'812);
  // A frame's bits span exactly a frame's Fm samples on the grid.
  EXPECT_EQ(EfmGridPosition(pal, 172'872, 1), EfmGridPosition(pal, 0, 0));
  EXPECT_EQ(pal.per_bit * 172'872, pal.per_frame);
  // Headroom: the last bit of the longest run stays in int64.
  EXPECT_LT(static_cast<double>(pal.per_bit) * 172'872.0 *
                static_cast<double>(kMaximumRunFrames),
            static_cast<double>(std::numeric_limits<std::int64_t>::max()));
}

TEST(StandardDerivationsTest, CaptureAndReadoutSampleCounts) {
  // NTSC Fm/40 MHz = 189/88; PAL 2 128 137/800 000.
  const CaptureToModellingRatio ntsc = CaptureToModellingRate(NtscTiming());
  EXPECT_EQ(ntsc.numerator, 189);
  EXPECT_EQ(ntsc.denominator, 88);
  const CaptureToModellingRatio pal = CaptureToModellingRate(PalTiming());
  EXPECT_EQ(pal.numerator, 2'128'137);
  EXPECT_EQ(pal.denominator, 800'000);
  // A PAL frame is 1/25 s: 3 200 000 readout and 1 600 000 capture samples.
  for (const std::int64_t frames : {1, 2, 3, 100}) {
    EXPECT_EQ(ReadoutSampleCount(PalTiming(), frames), 3'200'000 * frames);
    EXPECT_EQ(CaptureSampleCount(PalTiming(), frames), 1'600'000 * frames);
  }
}

TEST(StandardDerivationsTest, CavDiscTurnsOncePerFrame) {
  DiscCutterConfig cav;
  cav.format = DiscFormat::kCav;
  cav.start_radius_mm = 55.0;
  cav.track_pitch_um = 1.6667;
  // IEC 60856-1986 4.7.1: 25 rev/s; IEC 60857-1986 4.7.1: 30000/1001.
  const CuttingTrajectory pal(cav, PalTiming());
  const CuttingTrajectory ntsc(cav, NtscTiming());
  EXPECT_DOUBLE_EQ(pal.TurnsAt(1.0), 25.0);
  EXPECT_DOUBLE_EQ(ntsc.TurnsAt(1.001), 30.0);
  // One turn later the track is one pitch out.
  EXPECT_NEAR(pal.RadiusAt(0.04) - pal.RadiusAt(0.0), 1.6667e-6, 1e-15);
  EXPECT_NEAR(pal.SpeedAt(0.0), 2.0 * std::numbers::pi * 25.0 * 0.055, 1e-12);
}

TEST(StandardDerivationsTest, LongestRunsFitInInt64) {
  // Building each derivation runs its own headroom check at
  // kMaximumRunFrames; none throws on either standard.
  for (const VideoStandard standard :
       {VideoStandard::kNtsc, VideoStandard::kPal}) {
    const StandardTiming& timing = TimingFor(standard);
    EXPECT_NO_THROW(OutputPositionRatioFor(timing));
    EXPECT_NO_THROW(AudioPositionScaleFor(timing));
    EXPECT_NO_THROW(EfmGridFor(timing));
    EXPECT_NO_THROW(CaptureToModellingRate(timing));
    EXPECT_NO_THROW(SubcarrierCyclesPerModellingSample(
        timing, timing.audio_channel_ii_quarter_lines));
    EXPECT_NO_THROW(ReadoutSampleCount(timing, kMaximumRunFrames));
  }
}

}  // namespace
}  // namespace ld_creator
