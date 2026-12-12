/*
 * File:        standard_timing.cpp
 * Module:      standards
 * Purpose:     The video standard of a run and its exact timing, as rationals
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/standards/standard_timing.h"

#include <numeric>
#include <stdexcept>

#include "ld_creator/standards/iec_60856.h"
#include "ld_creator/standards/iec_60857.h"

namespace ld_creator {

namespace {

// SMPTE 170M-2004: fH = 4.5 MHz / 286, 525 lines, fsc = 455/2 · fH
// (registers S1.fh, S1.fsc).
constexpr std::int64_t kNtscLineFrequencyNumeratorHz = 4'500'000;
constexpr std::int64_t kNtscLineFrequencyDenominator = 286;
constexpr std::int64_t kNtscLinesPerFrame = 525;
constexpr std::int64_t kNtscSubcarrierPerLineNumerator = 455;
constexpr std::int64_t kNtscSubcarrierPerLineDenominator = 2;
// CVBS spec NTSC preset: 910 samples per line, orthogonal (register
// S1.line_samples), and 0H 57/90 of a sample before stored sample 0 of each
// line (register S1.h_origin).
constexpr std::int64_t kNtscSamplesPerLine = 910;
constexpr std::int64_t kNtscOriginNumerator = 57;
constexpr std::int64_t kNtscOriginDenominator = 90;
// SMPTE 244M-2003 4.2.1: blanking 240 and white 800 in 10 bits, 100 IRE
// apart (registers S1.blanking_code, S1.white_code, S1.ire_scale).
constexpr double kNtscBlankingCode = 240.0;
constexpr double kNtscWhiteCode = 800.0;
constexpr double kNtscIreAtWhite = 100.0;
// SMPTE 170M-2004: the NTSC luminance band, 4.2 MHz (register
// S9.video_snr_band).
constexpr double kNtscVideoBandHz = 4.2e6;
// ITU-R BT.1700 Table 2 item j (525 lines): the field-blanking interval,
// 20H + 1.5 µs (1 272.62 µs).
constexpr double kNtscFieldBlankingLines = 20.0;
constexpr double kNtscFieldBlankingExtraS = 1.5e-6;
// CVBS spec, "Synchronous Audio": 8008 samples every 5 NTSC frames.
constexpr std::int64_t kNtscAudioSamplesPerSequence = 8008;
constexpr std::int64_t kNtscAudioFramesPerSequence = 5;
// E1 note, rule 2 (videosynth .efm timing contract): 147 147 samples of
// 44.1 kHz in 100 frames; frame j holds 1472 for odd j except 23, 47 and
// 71, and 1471 otherwise.
constexpr std::int64_t kNtscEfmSequenceFrames = 100;
constexpr std::int64_t kNtscEfmSequenceSamples = 147'147;
constexpr std::int64_t kNtscEfmLongFrameSamples = 1472;
constexpr std::int64_t kNtscEfmShortFrameSamples = 1471;
constexpr std::int64_t kNtscEfmShortOddFrameA = 23;
constexpr std::int64_t kNtscEfmShortOddFrameB = 47;
constexpr std::int64_t kNtscEfmShortOddFrameC = 71;

// CVBS spec PAL preset: fH = 15 625 Hz, 625 lines, fsc = (1135/4 + 1/625) ·
// fH = 709 379/2500 · fH, 709 379 samples per frame (non-orthogonal), and
// 0H ½ sample before stored sample 0 of frame line 1 (registers S1.fh (PAL),
// S1.fsc (PAL), S1.frame_samples (PAL), S1.h_origin (PAL)).
constexpr std::int64_t kPalLineFrequencyHz = 15'625;
constexpr std::int64_t kPalLinesPerFrame = 625;
constexpr std::int64_t kPalSubcarrierPerLineNumerator = 709'379;
constexpr std::int64_t kPalSubcarrierPerLineDenominator = 2'500;
constexpr std::int64_t kPalSamplesPerFrame = 709'379;
constexpr std::int64_t kPalOriginNumerator = 1;
constexpr std::int64_t kPalOriginDenominator = 2;
// EBU Tech. 3280-E, through the CVBS spec PAL preset: blanking 256 and white
// 844; the level unit is mV, white at 700 mV (registers S1.blanking_code
// (PAL), S1.white_code (PAL), S1.level_unit (PAL); plan Task 1.5,
// decision 1).
constexpr double kPalBlankingCode = 256.0;
constexpr double kPalWhiteCode = 844.0;
constexpr double kPalMillivoltsAtWhite = 700.0;
// ITU-R BT.1700 (System I): the PAL luminance band, 5.5 MHz (register
// S9.video_snr_band (PAL); plan Task 1.5, decision 3).
constexpr double kPalVideoBandHz = 5.5e6;
// ITU-R BT.1700 Table 2 item j: the field-blanking interval, 25H + a, with
// the line-blanking interval a = 12 µs (Table 1 item a).
constexpr double kPalFieldBlankingLines = 25.0;
constexpr double kPalLineBlankingS = 12e-6;
// CVBS spec, audio data: 1920 samples in every PAL frame.
constexpr std::int64_t kPalAudioSamplesPerFrame = 1920;
// IEC 60856-1986 Amendment 2 13.2: Fs = 1764/625 fH = 44 100 Hz, so 1764
// samples in every frame (register E1.frame_samples_44k (PAL)).
constexpr std::int64_t kPalEfmSamplesPerFrame = 1764;

// Register S2.modelling_rate: Fm = 6 × 4fsc on both standards.
constexpr std::int64_t kModellingRateMultiple = 6;
// 4fsc = 4 × fsc.
constexpr std::int64_t kSamplesPerSubcarrierCycle = 4;
// IEC 60908: the EFM channel bit rate, 98 × 44 100 Hz (register
// E1.bit_rate).
constexpr std::int64_t kEfmChannelBitRateHz = 4'321'800;

std::int64_t Gcd(std::int64_t a, std::int64_t b) { return std::gcd(a, b); }

StandardTiming BuildTiming(VideoStandard standard, Rational line_frequency_hz,
                           std::int64_t lines_per_frame,
                           Rational subcarrier_per_line,
                           std::int64_t samples_per_frame,
                           Rational stored_origin_samples) {
  StandardTiming timing;
  timing.standard = standard;
  timing.line_frequency_hz = line_frequency_hz;
  timing.line_frequency_hz_value = line_frequency_hz.Value();
  timing.lines_per_frame = lines_per_frame;
  timing.subcarrier_per_line = subcarrier_per_line;
  const Rational subcarrier_hz =
      Multiply(subcarrier_per_line, line_frequency_hz);
  timing.subcarrier_frequency_hz = subcarrier_hz.Value();
  timing.sample_rate_hz =
      Multiply(MakeRational(kSamplesPerSubcarrierCycle, 1), subcarrier_hz);
  timing.sample_rate_hz_value = timing.sample_rate_hz.Value();
  timing.samples_per_frame = samples_per_frame;
  timing.frame_rate_hz =
      Divide(line_frequency_hz, MakeRational(lines_per_frame, 1));
  timing.frame_rate_hz_value = timing.frame_rate_hz.Value();
  // The stored frame spans exactly one frame period.
  if (Divide(timing.sample_rate_hz, timing.frame_rate_hz) !=
      MakeRational(samples_per_frame, 1)) {
    throw std::logic_error("StandardTiming: 4fsc / frame rate is not " +
                           std::to_string(samples_per_frame));
  }
  timing.stored_origin_samples = stored_origin_samples;
  timing.stored_origin_samples_value = stored_origin_samples.Value();
  timing.modelling_rate_multiple = kModellingRateMultiple;
  timing.modelling_rate_hz =
      Multiply(MakeRational(kModellingRateMultiple, 1), timing.sample_rate_hz);
  timing.modelling_rate_hz_value = timing.modelling_rate_hz.Value();
  timing.modelling_samples_per_frame =
      CheckedMultiply(kModellingRateMultiple, samples_per_frame);
  timing.efm_bits_per_frame =
      Divide(MakeRational(kEfmChannelBitRateHz, 1), timing.frame_rate_hz);
  // Headroom: the longest run's Fm samples and EFM bits.
  CheckedMultiply(timing.modelling_samples_per_frame, kMaximumRunFrames);
  CheckedMultiply(timing.efm_bits_per_frame.numerator, kMaximumRunFrames);
  return timing;
}

StandardTiming BuildNtscTiming() {
  StandardTiming timing =
      BuildTiming(VideoStandard::kNtsc,
                  MakeRational(kNtscLineFrequencyNumeratorHz,
                               kNtscLineFrequencyDenominator),
                  kNtscLinesPerFrame,
                  MakeRational(kNtscSubcarrierPerLineNumerator,
                               kNtscSubcarrierPerLineDenominator),
                  kNtscLinesPerFrame * kNtscSamplesPerLine,
                  MakeRational(kNtscOriginNumerator, kNtscOriginDenominator));
  timing.field_blanking_s =
      (kNtscFieldBlankingLines / timing.line_frequency_hz_value) +
      kNtscFieldBlankingExtraS;
  timing.blanking_code = kNtscBlankingCode;
  timing.white_code = kNtscWhiteCode;
  timing.level_unit = "IRE";
  timing.level_at_white = kNtscIreAtWhite;
  timing.video_band_hz = kNtscVideoBandHz;
  timing.audio_samples_per_sequence = kNtscAudioSamplesPerSequence;
  timing.audio_frames_per_sequence = kNtscAudioFramesPerSequence;
  timing.efm_sample_sequence = {
      .frames = kNtscEfmSequenceFrames,
      .samples = kNtscEfmSequenceSamples,
      .long_frame_samples = kNtscEfmLongFrameSamples,
      .short_frame_samples = kNtscEfmShortFrameSamples,
      .short_odd_frames = {kNtscEfmShortOddFrameA, kNtscEfmShortOddFrameB,
                           kNtscEfmShortOddFrameC}};
  timing.audio_channel_i_quarter_lines = iec60857::kAudioChannelIQuarterLines;
  timing.audio_channel_ii_quarter_lines = iec60857::kAudioChannelIIQuarterLines;
  return timing;
}

StandardTiming BuildPalTiming() {
  StandardTiming timing =
      BuildTiming(VideoStandard::kPal, MakeRational(kPalLineFrequencyHz, 1),
                  kPalLinesPerFrame,
                  MakeRational(kPalSubcarrierPerLineNumerator,
                               kPalSubcarrierPerLineDenominator),
                  kPalSamplesPerFrame,
                  MakeRational(kPalOriginNumerator, kPalOriginDenominator));
  timing.field_blanking_s =
      (kPalFieldBlankingLines / timing.line_frequency_hz_value) +
      kPalLineBlankingS;
  timing.blanking_code = kPalBlankingCode;
  timing.white_code = kPalWhiteCode;
  timing.level_unit = "mV";
  timing.level_at_white = kPalMillivoltsAtWhite;
  timing.video_band_hz = kPalVideoBandHz;
  timing.audio_samples_per_sequence = kPalAudioSamplesPerFrame;
  timing.audio_frames_per_sequence = 1;
  timing.efm_sample_sequence = {.frames = 1,
                                .samples = kPalEfmSamplesPerFrame,
                                .long_frame_samples = kPalEfmSamplesPerFrame,
                                .short_frame_samples = kPalEfmSamplesPerFrame,
                                .short_odd_frames = {}};
  timing.audio_channel_i_quarter_lines = iec60856::kAudioChannelIQuarterLines;
  timing.audio_channel_ii_quarter_lines = iec60856::kAudioChannelIIQuarterLines;
  return timing;
}

LaserVisionValues BuildNtscValues() {
  return {.pre_emphasis_t1_ns = iec60857::kPreEmphasisT1Ns,
          .pre_emphasis_t2_ns = iec60857::kPreEmphasisT2Ns,
          .blanking_carrier_hz = iec60857::kBlankingCarrierHz,
          .deviation_hz = iec60857::kSyncToWhiteDeviationHz,
          .deviation_span = iec60857::kDeviationSpanIre,
          .readout_numerical_aperture = iec60857::kReadoutNumericalAperture,
          .readout_rim_intensity = iec60857::kReadoutRimIntensity,
          .time_base_error_corner_hz = iec60857::kTimeBaseErrorCornerHz,
          .audio_pre_emphasis_t1_us = iec60857::kAudioPreEmphasisT1Us,
          .audio_deviation_at_full_scale_khz =
              iec60857::kAudioDeviationAtFullScaleKhz,
          .audio_peak_deviation_limit_hz = iec60857::kAudioPeakDeviationLimitHz,
          .analogue_audio_level_db = iec60857::kAnalogueAudioLevelDb,
          .analogue_audio_with_efm = true,
          .analogue_audio_level_with_efm_db =
              iec60857::kAnalogueAudioLevelWithEfmDb,
          .analogue_audio_level_tolerance_db =
              iec60857::kAnalogueAudioLevelToleranceDb,
          .efm_level_db = iec60857::kEfmLevelDb,
          .efm_high_pass_t1_us = iec60857::kEfmHighPassT1Us,
          .efm_pre_emphasis_t2_us = iec60857::kEfmPreEmphasisT2Us,
          .efm_pre_emphasis_t3_ns = iec60857::kEfmPreEmphasisT3Ns,
          .efm_low_pass_cutoff_mhz = iec60857::kEfmLowPassCutoffMhz};
}

LaserVisionValues BuildPalValues() {
  return {.pre_emphasis_t1_ns = iec60856::kPreEmphasisT1Ns,
          .pre_emphasis_t2_ns = iec60856::kPreEmphasisT2Ns,
          .blanking_carrier_hz = iec60856::kBlankingCarrierHz,
          .deviation_hz = iec60856::kBlankingToWhiteDeviationHz,
          .deviation_span = iec60856::kDeviationSpanMv,
          .readout_numerical_aperture = iec60856::kReadoutNumericalAperture,
          .readout_rim_intensity = iec60856::kReadoutRimIntensity,
          .time_base_error_corner_hz = iec60856::kTimeBaseErrorCornerHz,
          .audio_pre_emphasis_t1_us = iec60856::kAudioPreEmphasisT1Us,
          .audio_deviation_at_full_scale_khz =
              iec60856::kAudioDeviationAtFullScaleKhz,
          .audio_peak_deviation_limit_hz = iec60856::kAudioPeakDeviationLimitHz,
          .analogue_audio_level_db = iec60856::kAnalogueAudioLevelDb,
          .analogue_audio_with_efm = false,
          .analogue_audio_level_with_efm_db = 0.0,
          .analogue_audio_level_tolerance_db =
              iec60856::kAnalogueAudioLevelToleranceDb,
          .efm_level_db = iec60856::kEfmLevelDb,
          .efm_high_pass_t1_us = iec60856::kEfmHighPassT1Us,
          .efm_pre_emphasis_t2_us = iec60856::kEfmPreEmphasisT2Us,
          .efm_pre_emphasis_t3_ns = iec60856::kEfmPreEmphasisT3Ns,
          .efm_low_pass_cutoff_mhz = iec60856::kEfmLowPassCutoffMhz};
}

}  // namespace

std::string VideoStandardName(VideoStandard standard) {
  return standard == VideoStandard::kPal ? "PAL" : "NTSC";
}

std::string LaserVisionStandardName(VideoStandard standard) {
  return standard == VideoStandard::kPal ? "IEC 60856" : "IEC 60857";
}

double Rational::Value() const {
  return static_cast<double>(numerator) / static_cast<double>(denominator);
}

std::int64_t CheckedMultiply(std::int64_t a, std::int64_t b) {
  std::int64_t product = 0;
  if (__builtin_mul_overflow(a, b, &product)) {
    throw std::overflow_error("int64 overflow in " + std::to_string(a) + " × " +
                              std::to_string(b));
  }
  return product;
}

std::int64_t CheckedAdd(std::int64_t a, std::int64_t b) {
  std::int64_t sum = 0;
  if (__builtin_add_overflow(a, b, &sum)) {
    throw std::overflow_error("int64 overflow in " + std::to_string(a) + " + " +
                              std::to_string(b));
  }
  return sum;
}

Rational MakeRational(std::int64_t numerator, std::int64_t denominator) {
  if (denominator == 0) {
    throw std::invalid_argument("MakeRational: zero denominator");
  }
  if (denominator < 0) {
    numerator = CheckedMultiply(numerator, -1);
    denominator = CheckedMultiply(denominator, -1);
  }
  const std::int64_t common = Gcd(numerator, denominator);
  return {.numerator = numerator / common, .denominator = denominator / common};
}

Rational Multiply(const Rational& a, const Rational& b) {
  // Cross-cancel first, so that the products stay as small as possible.
  const std::int64_t g1 = Gcd(a.numerator, b.denominator);
  const std::int64_t g2 = Gcd(b.numerator, a.denominator);
  const std::int64_t s1 = g1 == 0 ? 1 : g1;
  const std::int64_t s2 = g2 == 0 ? 1 : g2;
  return MakeRational(CheckedMultiply(a.numerator / s1, b.numerator / s2),
                      CheckedMultiply(a.denominator / s2, b.denominator / s1));
}

Rational Divide(const Rational& a, const Rational& b) {
  if (b.numerator == 0) {
    throw std::invalid_argument("Divide: division by zero");
  }
  return Multiply(a, MakeRational(b.denominator, b.numerator));
}

Rational Add(const Rational& a, const Rational& b) {
  const std::int64_t common = Gcd(a.denominator, b.denominator);
  const std::int64_t scale_a = b.denominator / common;
  const std::int64_t scale_b = a.denominator / common;
  return MakeRational(CheckedAdd(CheckedMultiply(a.numerator, scale_a),
                                 CheckedMultiply(b.numerator, scale_b)),
                      CheckedMultiply(a.denominator, scale_a));
}

Rational Subtract(const Rational& a, const Rational& b) {
  return Add(a, MakeRational(CheckedMultiply(b.numerator, -1), b.denominator));
}

Rational StandardTiming::ModellingRatioOf(std::int64_t rate_hz) const {
  return Divide(MakeRational(rate_hz, 1), modelling_rate_hz);
}

double StandardTiming::StoredOriginTimeS() const {
  return stored_origin_samples_value / sample_rate_hz_value;
}

const StandardTiming& TimingFor(VideoStandard standard) {
  static const StandardTiming ntsc = BuildNtscTiming();
  static const StandardTiming pal = BuildPalTiming();
  return standard == VideoStandard::kPal ? pal : ntsc;
}

const LaserVisionValues& LaserVisionValuesFor(VideoStandard standard) {
  static const LaserVisionValues ntsc = BuildNtscValues();
  static const LaserVisionValues pal = BuildPalValues();
  return standard == VideoStandard::kPal ? pal : ntsc;
}

}  // namespace ld_creator
