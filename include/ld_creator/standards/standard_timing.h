/*
 * File:        standard_timing.h
 * Module:      standards
 * Purpose:     The video standard of a run and its exact timing, as rationals
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ld_creator {

// The video standard of a run, read from the input .meta preset (HLD §2.2).
// A project cannot set it.
enum class VideoStandard { kNtsc, kPal };

// "NTSC" or "PAL": the CVBS spec's preset name, as the resolved project and
// the messages write it.
std::string VideoStandardName(VideoStandard standard);

// "IEC 60857" (NTSC) or "IEC 60856" (PAL): the LaserVision standard the
// run's values are judged against.
std::string LaserVisionStandardName(VideoStandard standard);

// An exact ratio of integers, kept in lowest terms with a positive
// denominator.
struct Rational {
  std::int64_t numerator = 0;
  std::int64_t denominator = 1;

  // numerator / denominator, correctly rounded.
  [[nodiscard]] double Value() const;
  bool operator==(const Rational&) const = default;
};

// Rational arithmetic, exact, in lowest terms. Each throws
// std::overflow_error when an intermediate leaves int64, and
// std::invalid_argument on a zero denominator.
Rational MakeRational(std::int64_t numerator, std::int64_t denominator);
Rational Multiply(const Rational& a, const Rational& b);
Rational Divide(const Rational& a, const Rational& b);
Rational Add(const Rational& a, const Rational& b);
Rational Subtract(const Rational& a, const Rational& b);
// a · b, throwing std::overflow_error when it leaves int64.
std::int64_t CheckedMultiply(std::int64_t a, std::int64_t b);
// a + b, throwing std::overflow_error when it leaves int64.
std::int64_t CheckedAdd(std::int64_t a, std::int64_t b);

// The longest run, in frames, whose exact sample and bit counts every stage
// must hold in int64: a bound well above any disc the validator accepts
// (a CLV side from 50 to 145 mm at the tightest 1.4 µm pitch, at IEC
// 60856's slowest 8.4 m/s or IEC 60857's 10.1 m/s, is about 1.2 × 10⁵
// frames). Each stage that forms an exact count checks it at this length
// when it is built.
inline constexpr std::int64_t kMaximumRunFrames = 1'000'000;

// How the 44.1 kHz EFM audio samples are spread over video frames (E1 note,
// rule 2; the videosynth .efm timing contract): a sequence of `frames`
// video frames holds `samples` samples; frame j of a sequence (j = 1 …
// frames − 1 after its first) holds `long_frame_samples`, unless j is even
// or listed in `short_odd_frames`, when it holds `short_frame_samples`.
// NTSC: 147 147 samples in 100 frames (1471 or 1472 each); PAL: 1764 in
// every frame.
struct EfmSampleSequence {
  std::int64_t frames = 1;
  std::int64_t samples = 0;
  std::int64_t long_frame_samples = 0;
  std::int64_t short_frame_samples = 0;
  std::vector<std::int64_t> short_odd_frames;
};

// The exact timing of a video standard. Every clock is an exact rational
// multiple of the line frequency fH; the doubles are formed from the
// rationals in the order the stages have always used, so that NTSC runs
// are bit-identical to the compile-time constants they replace.
//
// Immutable after construction; thread-safe to share.
struct StandardTiming {
  VideoStandard standard = VideoStandard::kNtsc;

  // Line frequency fH (register S1.fh): NTSC 4.5 MHz/286 (SMPTE 170M-2004),
  // PAL 15 625 Hz (CVBS spec PAL preset).
  Rational line_frequency_hz;
  double line_frequency_hz_value = 0.0;
  // Lines per frame: 525 or 625.
  std::int64_t lines_per_frame = 0;
  // The field-blanking interval in seconds (ITU-R BT.1700 Table 2 item j):
  // NTSC 20H + 1.5 µs, PAL 25H + a with the line blanking a = 12 µs.
  double field_blanking_s = 0.0;
  // Colour subcarrier as a multiple of fH (register S1.fsc): NTSC 455/2,
  // PAL 1135/4 + 1/625 = 709 379/2500.
  Rational subcarrier_per_line;
  double subcarrier_frequency_hz = 0.0;
  // The stored sample rate, 4fsc (register S1.sample_rate).
  Rational sample_rate_hz;
  double sample_rate_hz_value = 0.0;
  // Stored samples per frame (register S1.frame_samples): NTSC 477 750
  // (525 × 910), PAL 709 379 (non-orthogonal).
  std::int64_t samples_per_frame = 0;
  // Frame rate fH / lines (register S1.frame_rate): 30000/1001 or 25.
  Rational frame_rate_hz;
  double frame_rate_hz_value = 0.0;
  // 0H of the frame's first line falls this many 4fsc sample periods before
  // stored sample 0 (register S1.h_origin): NTSC 57/90, PAL 1/2.
  Rational stored_origin_samples;
  double stored_origin_samples_value = 0.0;

  // The modelling rate Fm = M × 4fsc (register S2.modelling_rate), M = 6
  // on both standards.
  std::int64_t modelling_rate_multiple = 0;
  Rational modelling_rate_hz;
  double modelling_rate_hz_value = 0.0;
  // Fm samples per frame: M × samples_per_frame.
  std::int64_t modelling_samples_per_frame = 0;

  // The video level unit: 10-bit codes at blanking and white (registers
  // S1.blanking_code, S1.white_code), the unit's name and its value at
  // white. NTSC: 240, 800, IRE, 100; PAL: 256, 844, mV, 700.
  double blanking_code = 0.0;
  double white_code = 0.0;
  std::string level_unit;
  double level_at_white = 0.0;

  // The luminance video band (register S9.video_snr_band; plan Task 1.5,
  // decision 3): NTSC 4.2 MHz (SMPTE 170M), PAL 5.5 MHz (System I). S3
  // keeps its magnitude flat across it and S9 predicts the video
  // signal-to-noise ratio in it.
  double video_band_hz = 0.0;

  // 48 kHz audio samples per video frame, as a sequence (register
  // A1.sample_rate): NTSC 8008 in 5 frames, PAL 1920 in 1.
  std::int64_t audio_samples_per_sequence = 0;
  std::int64_t audio_frames_per_sequence = 0;

  // EFM channel bits per video frame, f_bit / frame rate: NTSC
  // 7 210 203/50, PAL 172 872 (register E1.bit_rate).
  Rational efm_bits_per_frame;
  // The 44.1 kHz sample sequence (register E1.frame_samples_44k).
  EfmSampleSequence efm_sample_sequence;

  // The analogue audio subcarriers as quarters of fH (registers A4.f1,
  // A4.f2): NTSC 585 and 715 (146.25 and 178.75 fH), PAL 175 and 273
  // (43.75 and 68.25 fH).
  std::int64_t audio_channel_i_quarter_lines = 0;
  std::int64_t audio_channel_ii_quarter_lines = 0;

  // rate / Fm, exact, for a rate in whole hertz (the readout and capture
  // clocks).
  [[nodiscard]] Rational ModellingRatioOf(std::int64_t rate_hz) const;
  // The time of 4fsc stored sample 0 after 0H of the frame's first line,
  // origin / 4fsc, in seconds.
  [[nodiscard]] double StoredOriginTimeS() const;
};

// The timing of a standard, built once on first use from its exact values
// (thread-safe). Throws std::overflow_error if a derived value leaves int64.
const StandardTiming& TimingFor(VideoStandard standard);

// The LaserVision nominal values of a standard (IEC 60857 for NTSC,
// IEC 60856 for PAL), as named in standards/iec_60857.h and iec_60856.h.
// A value one standard lacks is noted on its field.
struct LaserVisionValues {
  // Video pre-emphasis (registers S4.t1, S4.t2).
  double pre_emphasis_t1_ns = 0.0;
  double pre_emphasis_t2_ns = 0.0;
  // Main carrier at blanking and its deviation (registers
  // S5.blanking_frequency, S5.deviation). The deviation spans sync tip to
  // white on NTSC and blanking to white on PAL.
  double blanking_carrier_hz = 0.0;
  double deviation_hz = 0.0;
  // The deviation's span in the level unit (register S5.deviation_span):
  // NTSC 140 IRE (sync tip −40 to white +100), PAL 700 mV (blanking to
  // white).
  double deviation_span = 0.0;
  // Reference readout (registers S11.numerical_aperture,
  // S11.rim_intensity).
  double readout_numerical_aperture = 0.0;
  double readout_rim_intensity = 0.0;
  // Time-base error roll-off corner (register S10.time_base_error).
  double time_base_error_corner_hz = 0.0;
  // Audio pre-emphasis (register A3.t1).
  double audio_pre_emphasis_t1_us = 0.0;
  // Audio deviation at full scale and its peak limit (registers
  // A4.deviation, A4.peak_limit).
  double audio_deviation_at_full_scale_khz = 0.0;
  double audio_peak_deviation_limit_hz = 0.0;
  // Analogue audio level, without EFM and its tolerance (register
  // S6.analogue_level). With EFM: NTSC −30 dB; PAL does not record the
  // subcarriers (IEC 60856 Amendment 2 13.4), so the field is unset.
  double analogue_audio_level_db = 0.0;
  bool analogue_audio_with_efm = false;
  double analogue_audio_level_with_efm_db = 0.0;
  double analogue_audio_level_tolerance_db = 0.0;
  // EFM level and its filters (registers S6.efm_level, E2.*).
  double efm_level_db = 0.0;
  double efm_high_pass_t1_us = 0.0;
  double efm_pre_emphasis_t2_us = 0.0;
  double efm_pre_emphasis_t3_ns = 0.0;
  double efm_low_pass_cutoff_mhz = 0.0;
};

const LaserVisionValues& LaserVisionValuesFor(VideoStandard standard);

}  // namespace ld_creator
