/*
 * File:        ntsc_constants.h
 * Module:      test support
 * Purpose:     The NTSC constants the stages used before the standard timing
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>

#include "ld_creator/audio_pre_emphasis/audio_pre_emphasis.h"
#include "ld_creator/standards/standard_timing.h"

// The NTSC timing as the compile-time constants the stages used before they
// took a StandardTiming (PAL parity plan, Task 2.4). Tests state their NTSC
// expectations with them; test_standard_timing.cpp checks that
// TimingFor(VideoStandard::kNtsc) equals them bit for bit.

namespace ld_creator::ntsc {

// SMPTE 170M-2004: line frequency fH = 4.5 MHz / 286 (register S1.fh), as
// an exact ratio of integers and as a double.
inline constexpr std::int64_t kLineFrequencyNumeratorHz = 4'500'000;
inline constexpr std::int64_t kLineFrequencyDenominator = 286;
inline constexpr double kLineFrequencyHz =
    static_cast<double>(kLineFrequencyNumeratorHz) /
    static_cast<double>(kLineFrequencyDenominator);

// SMPTE 170M-2004: colour subcarrier fsc = 455/2 · fH (register S1.fsc).
inline constexpr double kSubcarrierFrequencyHz = 455.0 / 2.0 * kLineFrequencyHz;

// CVBS spec NTSC preset: sample rate 4fsc (register S1.sample_rate).
inline constexpr double kSampleRateHz = 4.0 * kSubcarrierFrequencyHz;

// SMPTE 170M-2004: 525 lines per frame.
inline constexpr std::int64_t kLinesPerFrame = 525;

// CVBS spec NTSC preset: 910 samples per line, orthogonal sampling
// (register S1.line_samples).
inline constexpr std::int64_t kSamplesPerLine = 910;

// CVBS spec NTSC preset: 525 × 910 = 477 750 samples per stored frame.
inline constexpr std::int64_t kSamplesPerFrame =
    kLinesPerFrame * kSamplesPerLine;

// SMPTE 170M-2004: frame rate fH / 525 = 30000/1001 Hz (register
// S1.frame_rate).
inline constexpr double kFrameRateHz = 30000.0 / 1001.0;

// CVBS spec NTSC preset, stored line alignment: 0H falls 57/90 of a sample
// period before stored sample 0 of each line (register S1.h_origin).
inline constexpr double kStoredOriginSamples = 57.0 / 90.0;

}  // namespace ld_creator::ntsc

namespace ld_creator {

// The NTSC timing and LaserVision values, for the stages' constructors.
inline const StandardTiming& NtscTiming() {
  return TimingFor(VideoStandard::kNtsc);
}
inline const StandardTiming& PalTiming() {
  return TimingFor(VideoStandard::kPal);
}
// A3's exact position scale on NTSC.
inline const AudioPositionScale& NtscAudioPositions() {
  static const AudioPositionScale scale = AudioPositionScaleFor(NtscTiming());
  return scale;
}

// Register S2.modelling_rate on NTSC: Fm = 6 × 4fsc = 945/11 MHz.
inline constexpr std::int64_t kModellingRateMultiple = 6;
inline constexpr double kModellingRateHz =
    static_cast<double>(kModellingRateMultiple) * ntsc::kSampleRateHz;
inline constexpr std::int64_t kModellingSamplesPerFrame =
    kModellingRateMultiple * ntsc::kSamplesPerFrame;

// CVBS spec, "Synchronous Audio": 8008 samples every 5 NTSC frames.
inline constexpr std::int64_t kAudioSamplesPerSequence = 8008;
inline constexpr std::int64_t kAudioFramesPerSequence = 5;

// E2's grid on NTSC: 1/(18 865·Fm), 375 000 per bit, origin 71 687.
inline constexpr std::int64_t kEfmGridPerSample = 18'865;
inline constexpr std::int64_t kEfmGridPerBit = 375'000;
inline constexpr std::int64_t kEfmGridOrigin = 71'687;

// SMPTE 244M-2003 4.2.1: NTSC blanking and white codes.
inline constexpr double kNtscBlankingCode = 240.0;
inline constexpr double kNtscWhiteCode = 800.0;

// IEC 60857-1986 9.2.3: the deviation spans 140 IRE.
inline constexpr double kDeviationSpanIre = 140.0;

}  // namespace ld_creator
