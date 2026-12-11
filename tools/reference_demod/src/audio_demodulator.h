/*
 * File:        audio_demodulator.h
 * Module:      reference_demod
 * Purpose:     Demodulates the §8 analogue audio subcarriers from RF
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "laservision_standard.h"

namespace reference_demod {

// IEC 60857/60856 §8.1: 100 % modulation is ±100 kHz.
inline constexpr double kAudioFullScaleHz = 100e3;
// IEC 60857/60856 §8.3, Figure 5: the pre-emphasis time constant t1.
inline constexpr double kAudioT1S = 75e-6;
// The WAV's rate (CVBS spec, audio data).
inline constexpr int kAudioRateHz = 48'000;
// 40 MHz to 1.6 MHz, then to 64 kHz (4/3 of 48 kHz).
inline constexpr int kFirstDecimation = 25;
inline constexpr int kSecondDecimation = 25;
// Zero from 24 kHz, so the resampling to 48 kHz truncates nothing and rings
// nowhere; flat over the 20 kHz audio band.
inline constexpr double kAudioPassHz = 21e3;
inline constexpr double kAudioStopHz = 24e3;
// Block and overlap are whole numbers of 64 kHz samples (625 RF samples), so
// every block's output falls on one grid, k/64 kHz from the run's start:
// 0.21 s blocks, 1.6 ms each side (every filter settles in < 0.2 ms).
inline constexpr std::size_t kAudioChunk = std::size_t{625} * 13'440;
inline constexpr std::size_t kAudioOverlap = std::size_t{625} * 105;

// The subcarrier numerator/denominator·40 MHz's deviation in Hz at 64 kHz;
// sample k at k/64 kHz from the RF's first sample. Each subcarrier is mixed
// to 0 Hz with its exact phase, band-limited, and its instantaneous
// frequency taken from z and its exact derivative at 1.6 MHz, then low-passed
// to the audio band. Blocks are processed on up to `threads` threads; the
// result does not depend on the count.
std::vector<double> SubcarrierDeviation(std::span<const double> rf,
                                        const Subcarrier& subcarrier,
                                        const Standard& standard,
                                        unsigned threads);

// Channels I and II on the run's WAV grid: sample j of each is WAV sample
// m0 + j. `deviation` is before de-emphasis (Hz), `audio` after it as a
// fraction of full scale.
struct AudioDecode {
  std::int64_t m0 = 0;
  std::array<std::vector<double>, 2> deviation;
  std::array<std::vector<double>, 2> audio;
};
AudioDecode DemodulateAudio(std::span<const double> rf,
                            std::int64_t first_frame, const Standard& standard,
                            unsigned threads);

}  // namespace reference_demod
