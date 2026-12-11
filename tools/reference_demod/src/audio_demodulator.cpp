/*
 * File:        audio_demodulator.cpp
 * Module:      reference_demod
 * Purpose:     Demodulates the §8 analogue audio subcarriers from RF
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "audio_demodulator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "numeric.h"
#include "spectrum.h"
#include "worker_pool.h"

namespace reference_demod {
namespace {

constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr double kLeastPower = 1e-300;
constexpr std::size_t kRfPer64k =
    static_cast<std::size_t>(kFirstDecimation) * kSecondDecimation;

// One block's deviation: `keep` samples skipped, `count` kept.
std::vector<double> BlockDeviation(
    std::span<const double> rf, std::int64_t start,
    const Subcarrier& subcarrier, std::span<const double> band,
    std::span<const double> full_frequencies, std::span<const Complex> mixer,
    std::span<const double> audio_band, std::size_t count) {
  const std::size_t n = kAudioChunk;
  const std::int64_t size = static_cast<std::int64_t>(rf.size());
  std::vector<Complex> mixed(n, 0.0);
  for (std::size_t i = 0; i < n; ++i) {
    const std::int64_t index = start + static_cast<std::int64_t>(i);
    if (index < 0 || index >= size) {
      continue;
    }
    // The exact carrier phase: (index·numerator) mod denominator cycles.
    std::int64_t cycles =
        (index * subcarrier.numerator) % subcarrier.denominator;
    cycles += cycles < 0 ? subcarrier.denominator : 0;
    mixed[i] = rf[static_cast<std::size_t>(index)] *
               mixer[static_cast<std::size_t>(cycles)];
  }
  const std::vector<Complex> z_spec = Fft(mixed);
  // Every 25th sample of ifft_n(Z) is ifft_{n/25} of Z folded onto n/25 bins,
  // divided by 25.
  const std::size_t folded_size = n / kFirstDecimation;
  std::vector<Complex> folded(folded_size, 0.0);
  std::vector<Complex> folded_derivative(folded_size, 0.0);
  for (std::size_t k = 0; k < n; ++k) {
    if (band[k] == 0.0) {
      continue;
    }
    const Complex zk = z_spec[k] * band[k];
    folded[k % folded_size] += zk;
    folded_derivative[k % folded_size] +=
        Complex(0.0, kTwoPi * full_frequencies[k]) * zk;
  }
  const std::vector<Complex> z = Ifft(folded);
  const std::vector<Complex> dz = Ifft(folded_derivative);
  std::vector<double> inst(folded_size);
  for (std::size_t i = 0; i < folded_size; ++i) {
    // The 1/25 of both cancels in conj(z)·dz/|z|² only up to rounding, so it
    // is applied, as the full-length transform would.
    const Complex zi = z[i] / static_cast<double>(kFirstDecimation);
    const Complex dzi = dz[i] / static_cast<double>(kFirstDecimation);
    inst[i] = std::imag(std::conj(zi) * dzi) /
              (kTwoPi * std::max(std::norm(zi), kLeastPower));
  }
  std::vector<Complex> inst_spec = Rfft(inst);
  for (std::size_t k = 0; k < inst_spec.size(); ++k) {
    inst_spec[k] *= audio_band[k];
  }
  const std::vector<double> smooth = Irfft(inst_spec, folded_size);
  const std::size_t keep = kAudioOverlap / kRfPer64k;
  std::vector<double> out(count);
  for (std::size_t j = 0; j < count; ++j) {
    out[j] = smooth[(keep + j) * kSecondDecimation];
  }
  return out;
}

}  // namespace

std::vector<double> SubcarrierDeviation(std::span<const double> rf,
                                        const Subcarrier& subcarrier,
                                        const Standard& standard,
                                        unsigned threads) {
  const std::size_t step = kAudioChunk - 2 * kAudioOverlap;
  const std::vector<double> f = FftFrequencies(kAudioChunk, kRfRateHz);
  std::vector<double> band(kAudioChunk);
  for (std::size_t k = 0; k < kAudioChunk; ++k) {
    band[k] = RaisedCosineLowpass(f[k], standard.subcarrier_pass_hz,
                                  standard.subcarrier_stop_hz);
  }
  const double mid_rate = kRfRateHz / kFirstDecimation;
  const std::vector<double> f_mid =
      RfftFrequencies(kAudioChunk / kFirstDecimation, mid_rate);
  std::vector<double> audio_band(f_mid.size());
  for (std::size_t k = 0; k < f_mid.size(); ++k) {
    audio_band[k] = RaisedCosineLowpass(f_mid[k], kAudioPassHz, kAudioStopHz);
  }
  std::vector<Complex> mixer(static_cast<std::size_t>(subcarrier.denominator));
  for (std::size_t c = 0; c < mixer.size(); ++c) {
    mixer[c] = std::polar(
        1.0, -kTwoPi * static_cast<double>(c) / subcarrier.denominator);
  }
  std::vector<std::size_t> firsts;
  for (std::size_t first = 0; first < rf.size(); first += step) {
    firsts.push_back(first);
  }
  std::vector<std::vector<double>> blocks(firsts.size());
  ForEachIndex(threads, firsts.size(), [&](std::size_t b) {
    const std::size_t first = firsts[b];
    const std::size_t count = std::min(step, rf.size() - first) / kRfPer64k;
    blocks[b] = BlockDeviation(rf,
                               static_cast<std::int64_t>(first) -
                                   static_cast<std::int64_t>(kAudioOverlap),
                               subcarrier, band, f, mixer, audio_band, count);
  });
  std::vector<double> out;
  for (const std::vector<double>& block : blocks) {
    out.insert(out.end(), block.begin(), block.end());
  }
  return out;
}

AudioDecode DemodulateAudio(std::span<const double> rf,
                            std::int64_t first_frame, const Standard& standard,
                            unsigned threads) {
  const double rate64 = kRfRateHz / static_cast<double>(kRfPer64k);
  // WAV sample m at (m + origin)/48 kHz.
  const double origin =
      -(static_cast<double>(standard.audio_per_frame_numerator * first_frame) /
        static_cast<double>(standard.audio_per_frame_denominator)) +
      kAudioRateHz * standard.origin_s;
  AudioDecode decode;
  decode.m0 = static_cast<std::int64_t>(std::ceil(-origin));
  const double advance =
      (static_cast<double>(decode.m0) + origin) / kAudioRateHz;
  for (std::size_t c = 0; c < standard.subcarriers.size(); ++c) {
    std::vector<double> d =
        SubcarrierDeviation(rf, standard.subcarriers[c], standard, threads);
    const std::size_t n = d.size() - d.size() % 4;
    d.resize(n);
    std::vector<Complex> spectrum = Rfft(d);
    const std::vector<double> f = RfftFrequencies(n, rate64);
    // 48 kHz is 3/4 of 64 kHz.
    const std::size_t out_n = 3 * n / 4;
    const std::size_t out_bins = out_n / 2 + 1;
    std::vector<Complex> kept(out_bins);
    std::vector<Complex> de_emphasised(out_bins);
    for (std::size_t k = 0; k < out_bins; ++k) {
      // The same smooth edge again: the record's ends do not join, and a hard
      // cut at 24 kHz would ring from them across the record.
      kept[k] = spectrum[k] * std::polar(1.0, kTwoPi * f[k] * advance) *
                (static_cast<double>(out_n) / static_cast<double>(n)) *
                RaisedCosineLowpass(f[k], kAudioPassHz, kAudioStopHz);
      // IEC 60857/60856 §8.3: the exact inverse of the pre-emphasis.
      de_emphasised[k] =
          kept[k] / (1.0 + Complex(0.0, kTwoPi * f[k] * kAudioT1S));
    }
    decode.deviation[c] = Irfft(kept, out_n);
    decode.audio[c] = Irfft(de_emphasised, out_n);
    for (double& v : decode.audio[c]) {
      v /= kAudioFullScaleHz;
    }
  }
  return decode;
}

}  // namespace reference_demod
