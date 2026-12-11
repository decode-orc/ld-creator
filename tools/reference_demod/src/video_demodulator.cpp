/*
 * File:        video_demodulator.cpp
 * Module:      reference_demod
 * Purpose:     Fits the carrier's phase and amplitude to demodulate video
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "video_demodulator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "numeric.h"
#include "spectrum.h"

namespace reference_demod {
namespace {

constexpr double kTwoPi = 2.0 * std::numbers::pi;
// The least |z|² the instantaneous frequency divides by (0/0 where there is
// no carrier is faded out afterwards).
constexpr double kLeastPower = 1e-300;
// The amplitude step's ε: a tenth of the carrier's level.
constexpr double kAmplitudeFloorShare = 0.1;
// The carrier's level is the median of |z| where it is above half its peak.
constexpr double kLevelShare = 0.5;
// CVBS codes are clamped to 4-1019 (CVBS spec, 10-bit codes), stored as
// (code − blanking)·32 in 16 bits.
constexpr double kLowestCode = 4.0;
constexpr double kHighestCode = 1019.0;
constexpr int kS16Scale = 32;

// The smoothstep 3x² − 2x³ on [0, 1].
double Smoothstep(double x) {
  constexpr double kCubic = 3.0;
  return x * x * (kCubic - 2.0 * x);
}

// The least even length ≥ `needed` whose only prime factors are 2, 3 and 5,
// which FFTW transforms fastest.
std::size_t FitLength(std::size_t needed) {
  constexpr std::array<std::size_t, 3> kPrimes = {2, 3, 5};
  for (std::size_t length = needed + needed % 2;; length += 2) {
    std::size_t rest = length;
    for (std::size_t p : kPrimes) {
      while (rest % p == 0) {
        rest /= p;
      }
    }
    if (rest == 1) {
      return length;
    }
  }
}

// cos(mθ) from c = cos θ: T_m(c), by T_{k+1} = 2c·T_k − T_{k−1}.
double Chebyshev(double c, int m) {
  double previous = 1.0;
  double current = c;
  for (int i = 0; i < m - 1; ++i) {
    const double next = 2.0 * c * current - previous;
    previous = current;
    current = next;
  }
  return current;
}

// The pit train's harmonic m relative to the fundamental: (−1)^((m−1)/2)/m.
double PitCoefficient(int m) {
  return (((m - 1) / 2) % 2 == 0 ? 1.0 : -1.0) / static_cast<double>(m);
}

double Norm(std::span<const Complex> v) {
  double sum = 0.0;
  for (const Complex& c : v) {
    sum += std::norm(c);
  }
  return std::sqrt(sum);
}

// arg Σ z·e^{−jθ}: the carrier's mean phase against θ.
double MeanPhase(std::span<const Complex> z, std::span<const double> theta) {
  Complex sum = 0.0;
  for (std::size_t i = 0; i < z.size(); ++i) {
    sum += z[i] * std::polar(1.0, -theta[i]);
  }
  return std::arg(sum);
}

std::vector<double> Theta(std::span<const double> ramp,
                          std::span<const Complex> phase_spec, std::size_t n) {
  std::vector<double> theta = Irfft(phase_spec, n);
  for (std::size_t i = 0; i < n; ++i) {
    theta[i] = ramp[i] + theta[i];
  }
  return theta;
}

}  // namespace

namespace {

// PredictedRfSpectrum; `amplitude_out`, when not null, receives a(t) at the n
// samples (the first oversampling phase's, which is irfft(amplitude_spec)
// where the bin at n/2 is 0).
std::vector<Complex> Predict(double mean_hz,
                             std::span<const Complex> phase_spec,
                             std::span<const Complex> amplitude_spec,
                             std::size_t n, double rate_hz, bool pit_train,
                             std::vector<double>* amplitude_out) {
  const int factor = pit_train ? kOversample : 1;
  const std::size_t bins = n / 2 + 1;
  const std::size_t below = (n + 1) / 2;  // the bins below n/2
  const double step = kTwoPi * mean_hz / rate_hz;
  std::vector<Complex> spec(bins, 0.0);
  std::vector<Complex> phase(bins);
  std::vector<Complex> amplitude(bins);
  std::vector<Complex> shift(bins);
  for (int r = 0; r < factor; ++r) {
    for (std::size_t k = 0; k < bins; ++k) {
      shift[k] = std::polar(
          1.0, kTwoPi * static_cast<double>(k) * r /
                   (static_cast<double>(factor) * static_cast<double>(n)));
      phase[k] = k < below ? phase_spec[k] * shift[k] : 0.0;
      amplitude[k] = k < below ? amplitude_spec[k] * shift[k] : 0.0;
    }
    const std::vector<double> deviation = Irfft(phase, n);
    std::vector<double> a = Irfft(amplitude, n);
    if (r == 0 && amplitude_out != nullptr) {
      *amplitude_out = a;
    }
    const double offset = step * r / factor;
    for (std::size_t i = 0; i < n; ++i) {
      const double theta =
          step * static_cast<double>(i) + offset + deviation[i];
      const double c = std::cos(theta);
      double w = c;
      if (pit_train) {
        for (int m : kPitHarmonics) {
          w += PitCoefficient(m) * Chebyshev(c, m);
        }
      }
      a[i] *= w;
    }
    const std::vector<Complex> part = Rfft(a);
    for (std::size_t k = 0; k < bins; ++k) {
      spec[k] += part[k] * std::conj(shift[k]);
    }
  }
  for (Complex& s : spec) {
    s /= static_cast<double>(factor);
  }
  return spec;
}

}  // namespace

std::vector<Complex> PredictedRfSpectrum(
    double mean_hz, std::span<const Complex> phase_spec,
    std::span<const Complex> amplitude_spec, std::size_t n, double rate_hz,
    bool pit_train) {
  return Predict(mean_hz, phase_spec, amplitude_spec, n, rate_hz, pit_train,
                 nullptr);
}

std::vector<double> Demodulate(std::span<const double> x, double rate_hz,
                               std::span<const Complex> gain,
                               const Standard& standard, bool pit_train) {
  const std::size_t n = x.size();
  if (n < 2) {
    throw std::invalid_argument("Demodulate: too few samples");
  }
  const std::vector<double> f = RfftFrequencies(n, rate_hz);
  const std::size_t bins = f.size();
  if (!gain.empty() && gain.size() != bins) {
    throw std::invalid_argument("Demodulate: the gain is not n/2 + 1 values");
  }
  const std::size_t top =
      (n + 1) / 2;  // the positive frequencies are bins 1 … top − 1

  // The FM band, with the inverse readout where it passes.
  std::vector<Complex> band(bins);
  std::vector<double> band_read(bins);
  for (std::size_t k = 0; k < bins; ++k) {
    const double b = RaisedCosineBand(f[k], standard.rf_band_low_hz,
                                      standard.rf_band_high_hz, kRfEdgeHz);
    if (gain.empty()) {
      band[k] = b;
      band_read[k] = b;
    } else {
      band[k] = b * gain[k];
      band_read[k] = std::abs(gain[k]) > 0 ? b : 0.0;
    }
  }
  double mean_x = 0.0;
  for (double v : x) {
    mean_x += v;
  }
  mean_x /= static_cast<double>(n);
  std::vector<double> centred(x.begin(), x.end());
  for (double& v : centred) {
    v -= mean_x;
  }
  std::vector<Complex> measured = Rfft(centred);
  centred = {};
  for (std::size_t k = 0; k < bins; ++k) {
    const bool positive = k >= 1 && k < top;
    measured[k] = positive ? measured[k] * band[k] * 2.0 : 0.0;
  }

  // The analytic band and its instantaneous frequency (the band's
  // transforms are freed once used: a PAL frame's are 26 MB each).
  std::vector<Complex> z;
  std::vector<double> inst(n);
  std::vector<double> magnitude(n);
  {
    std::vector<Complex> analytic(n, 0.0);
    std::copy(measured.begin(),
              measured.begin() + static_cast<std::ptrdiff_t>(top),
              analytic.begin());
    std::vector<Complex> derivative(n);
    {
      const std::vector<double> f_full = FftFrequencies(n, rate_hz);
      for (std::size_t k = 0; k < n; ++k) {
        derivative[k] = Complex(0.0, kTwoPi * f_full[k]) * analytic[k];
      }
    }
    z = Ifft(analytic);
    analytic = {};
    const std::vector<Complex> dz = Ifft(derivative);
    derivative = {};
    for (std::size_t i = 0; i < n; ++i) {
      inst[i] = std::imag(std::conj(z[i]) * dz[i]) /
                (kTwoPi * std::max(std::norm(z[i]), kLeastPower));
      magnitude[i] = std::abs(z[i]);
    }
  }

  std::vector<double> video_band(bins);
  std::vector<double> amplitude_band(bins);
  std::vector<double> fit(bins);
  for (std::size_t k = 0; k < bins; ++k) {
    video_band[k] = VideoLowpass(f[k], standard);
    amplitude_band[k] =
        RaisedCosineLowpass(f[k], kAmplitudePassHz, kAmplitudeStopHz);
    const bool positive = k >= 1 && k < top;
    fit[k] = positive ? RaisedCosineBand(f[k], kFitBandLowHz, kFitBandHighHz,
                                         kRfEdgeHz) *
                            band_read[k]
                      : 0.0;
  }

  // Step 1. Where there is no carrier (the record's padding beyond the RF, a
  // dropout) the frequency is 0/0; it is faded to the mean carrier there
  // before the low-pass spreads it: a smoothstep from kFadeAbsent to
  // kFadePresent of the carrier's level, exactly 1 above. A fade below 1 at
  // the level would remove a share of the deviation, and where the level
  // follows the frequency (the inverse readout's gain) that share drifts θ off
  // the carrier by cycles a frame.
  std::vector<Complex> amplitude_spec = Rfft(magnitude);
  for (std::size_t k = 0; k < bins; ++k) {
    amplitude_spec[k] *= amplitude_band[k];
  }
  const std::vector<double> level = Irfft(amplitude_spec, n);
  const double peak = *std::max_element(level.begin(), level.end());
  std::vector<double> high;
  for (double v : level) {
    if (v > kLevelShare * peak) {
      high.push_back(v);
    }
  }
  const double carrier_level = Median(high);
  const double floor = std::pow(kAmplitudeFloorShare * carrier_level, 2);
  std::vector<double> present(n);
  double weighted_sum = 0.0;
  double present_sum = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    const double ramp_up = std::clamp(
        (level[i] / carrier_level - kFadeAbsent) / (kFadePresent - kFadeAbsent),
        0.0, 1.0);
    present[i] = Smoothstep(ramp_up);
    weighted_sum += inst[i] * present[i];
    present_sum += present[i];
  }
  const double mean_hz = weighted_sum / present_sum;
  for (std::size_t i = 0; i < n; ++i) {
    inst[i] = mean_hz + (inst[i] - mean_hz) * present[i];
  }
  std::vector<Complex> inst_spec = Rfft(inst);
  for (std::size_t k = 0; k < bins; ++k) {
    inst_spec[k] *= video_band[k];
  }
  inst = Irfft(inst_spec, n);
  for (double& v : inst) {
    v -= mean_hz;
  }
  std::vector<Complex> phase_spec = Rfft(inst);
  for (std::size_t k = 1; k < bins; ++k) {
    phase_spec[k] /= Complex(0.0, f[k]);
  }
  phase_spec[0] = 0.0;
  const double step = kTwoPi * mean_hz / rate_hz;
  std::vector<double> ramp(n);
  for (std::size_t i = 0; i < n; ++i) {
    ramp[i] = step * static_cast<double>(i);
  }
  std::vector<double> theta = Theta(ramp, phase_spec, n);
  phase_spec[0] = MeanPhase(z, theta) * static_cast<double>(n);

  // Where the read jumps to another track the carrier's phase steps, and if
  // the level dips to near 0 within a sample there, the sampled frequency
  // misses the turn: the integrated θ is then off by near π past the step,
  // the RF it predicts is inverted, and the passes cannot recover (a PAL
  // slow-motion read). Such a start misfits the band by about as much as the
  // band itself; θ is then moved onto the band's own phase, sample to sample
  // where there is carrier, limited to the video band. Elsewhere that phase
  // can take the wrong turn at a noisy dip, so a start that fits is kept.
  std::vector<Complex> weighted(top - 1);
  for (std::size_t k = 1; k < top; ++k) {
    weighted[k - 1] = measured[k] * fit[k];
  }
  const double weighted_norm = Norm(weighted);
  // The start's prediction is the first pass's unless θ is moved below.
  std::vector<double> amplitude;
  std::vector<Complex> predicted = Predict(mean_hz, phase_spec, amplitude_spec,
                                           n, rate_hz, pit_train, &amplitude);
  double start_misfit = 0.0;
  {
    std::vector<Complex> r(top - 1);
    for (std::size_t k = 1; k < top; ++k) {
      r[k - 1] = weighted[k - 1] - predicted[k] * band_read[k] * 2.0 * fit[k];
    }
    start_misfit = Norm(r) / weighted_norm;
  }
  weighted = {};
  bool predicted_current = true;
  if (start_misfit > kStartMisfitLimit) {
    predicted_current = false;
    std::vector<double> turned(n, 0.0);
    double sum = 0.0;
    for (std::size_t i = 1; i < n; ++i) {
      const Complex step_phase = z[i] * std::conj(z[i - 1]) *
                                 std::polar(1.0, -(theta[i] - theta[i - 1]));
      sum += std::arg(step_phase) * present[i];
      turned[i] = sum;
    }
    const std::vector<Complex> correction = Rfft(turned);
    for (std::size_t k = 0; k < bins; ++k) {
      phase_spec[k] += correction[k] * video_band[k];
    }
    phase_spec[0] = 0.0;
    theta = Theta(ramp, phase_spec, n);
    phase_spec[0] = MeanPhase(z, theta) * static_cast<double>(n);
  }

  // Step 2. The phase step fades out where there is no carrier:
  // Im(r·e^{−jθ})·a/(a² + ε²). A phase error at frequency f_e moves the RF at
  // f_c ± f_e, so the step is divided by the mean weight of the two (at least
  // kPreconditionFloor, so no step more than doubles).
  const std::vector<double> fit_frequencies(
      f.begin() + 1, f.begin() + static_cast<std::ptrdiff_t>(top));
  std::vector<double> weight(top - 1);
  for (std::size_t k = 1; k < top; ++k) {
    weight[k - 1] = fit[k] * fit[k];
  }
  std::vector<double> phase_gain(bins);
  for (std::size_t k = 0; k < bins; ++k) {
    const double share =
        0.5 * (Interp(mean_hz + f[k], fit_frequencies, weight, 0.0, 0.0) +
               Interp(mean_hz - f[k], fit_frequencies, weight, 0.0, 0.0));
    phase_gain[k] = video_band[k] / std::max(share, kPreconditionFloor);
  }
  std::vector<Complex> residual(n, 0.0);
  std::vector<double> phase_step(n);
  std::vector<double> amplitude_step(n);
  for (int pass = 0; pass < kFitPasses; ++pass) {
    const std::vector<double> theta_now = Theta(ramp, phase_spec, n);
    if (!predicted_current) {
      predicted = Predict(mean_hz, phase_spec, amplitude_spec, n, rate_hz,
                          pit_train, &amplitude);
    }
    predicted_current = false;
    for (std::size_t k = 1; k < top; ++k) {
      residual[k] = (measured[k] - predicted[k] * band_read[k] * 2.0) * fit[k];
    }
    const std::vector<Complex> q_unrotated = Ifft(residual);
    for (std::size_t i = 0; i < n; ++i) {
      const Complex q = q_unrotated[i] * std::polar(1.0, -theta_now[i]);
      phase_step[i] =
          std::imag(q) * amplitude[i] / (amplitude[i] * amplitude[i] + floor);
      amplitude_step[i] = std::real(q);
    }
    const std::vector<Complex> phase_update = Rfft(phase_step);
    const std::vector<Complex> amplitude_update = Rfft(amplitude_step);
    for (std::size_t k = 0; k < bins; ++k) {
      phase_spec[k] += phase_update[k] * phase_gain[k];
      amplitude_spec[k] += amplitude_update[k] * amplitude_band[k];
    }
  }

  // Step 3.
  std::vector<Complex> frequency_spec(bins);
  for (std::size_t k = 0; k < bins; ++k) {
    frequency_spec[k] = Complex(0.0, f[k]) * phase_spec[k];
  }
  std::vector<double> video = Irfft(frequency_spec, n);
  for (double& v : video) {
    v = (mean_hz + v - standard.blanking_hz) / standard.hz_per_unit;
  }
  return video;
}

std::vector<double> DecodeFrame(std::span<const std::int16_t> rf,
                                std::int64_t frame, bool equalise,
                                const ReadoutInverse* readout,
                                const Standard& standard) {
  const auto pad_out =
      static_cast<std::int64_t>(std::nearbyint(kPadS * standard.out_rate_hz));
  const double start_s = static_cast<double>(frame) * standard.frame_period_s +
                         standard.origin_s -
                         static_cast<double>(pad_out) / standard.out_rate_hz;
  const auto n0 = static_cast<std::int64_t>(std::floor(start_s * kRfRateHz));
  const double delta = start_s - static_cast<double>(n0) / kRfRateHz;
  auto blocks = static_cast<std::int64_t>(
      std::ceil(static_cast<double>(standard.frame_samples + 2 * pad_out) *
                static_cast<double>(standard.block_rf) /
                static_cast<double>(standard.block_out) /
                static_cast<double>(standard.block_rf)));
  blocks += blocks % 2;
  const auto n = static_cast<std::size_t>(standard.block_rf * blocks);
  const auto m = static_cast<std::size_t>(standard.block_out * blocks);
  // The fit runs over the RF the frame and its pads span, when that is
  // shorter than the resampling's whole blocks.
  const auto spanned = static_cast<std::size_t>(
      std::ceil(static_cast<double>(standard.frame_samples + 2 * pad_out) *
                static_cast<double>(standard.block_rf) /
                static_cast<double>(standard.block_out)));
  const std::size_t n_fit = std::min(n, FitLength(spanned + 1));
  std::vector<double> x(n_fit, 0.0);
  const std::int64_t size = static_cast<std::int64_t>(rf.size());
  const std::int64_t lo = std::max(n0, std::int64_t{0});
  const std::int64_t hi = std::min(n0 + static_cast<std::int64_t>(n_fit), size);
  for (std::int64_t i = lo; i < hi; ++i) {
    x[static_cast<std::size_t>(i - n0)] = rf[static_cast<std::size_t>(i)];
  }
  const double t_mid =
      (static_cast<double>(frame) + 0.5) * standard.frame_period_s;
  std::vector<Complex> gain;
  if (readout != nullptr) {
    gain = readout->Gain(RfftFrequencies(n_fit, kRfRateHz), t_mid);
  }
  std::vector<double> video =
      Demodulate(x, kRfRateHz, gain, standard, readout != nullptr);
  x = {};
  if (n_fit < n) {
    // Beyond the fit the video is eased from its last value back to its
    // first, so the resampling's period has no step.
    const double last = video.back();
    const double first = video.front();
    const std::size_t gap = n - n_fit;
    video.resize(n);
    for (std::size_t i = 0; i < gap; ++i) {
      const double t =
          static_cast<double>(i + 1) / static_cast<double>(gap + 1);
      video[n_fit + i] = last + (first - last) * Smoothstep(t);
    }
  }
  const std::vector<double> f = RfftFrequencies(n, kRfRateHz);
  std::vector<Complex> v = Rfft(video);
  video = {};
  const std::vector<Complex> filter = VideoFilter(f, equalise, standard);
  const std::size_t half = m / 2;
  std::vector<Complex> out(half + 1, 0.0);
  for (std::size_t k = 0; k < half; ++k) {
    out[k] = v[k] * filter[k] * std::polar(1.0, kTwoPi * f[k] * delta);
  }
  std::vector<double> samples = Irfft(out, m);
  const double scale = static_cast<double>(m) / static_cast<double>(n);
  std::vector<double> frame_samples(
      static_cast<std::size_t>(standard.frame_samples));
  for (std::size_t i = 0; i < frame_samples.size(); ++i) {
    frame_samples[i] = samples[static_cast<std::size_t>(pad_out) + i] * scale;
  }
  return frame_samples;
}

std::int64_t FrameCount(std::size_t rf_samples, const Standard& standard) {
  // A whole frame to within 1e-9 of one counts.
  constexpr double kFrameSlack = 1e-9;
  return static_cast<std::int64_t>(static_cast<double>(rf_samples) / kRfRateHz /
                                       standard.frame_period_s +
                                   kFrameSlack);
}

std::vector<std::int16_t> CvbsWords(std::span<const double> level,
                                    const Standard& standard) {
  std::vector<std::int16_t> words(level.size());
  for (std::size_t i = 0; i < level.size(); ++i) {
    const double code =
        std::clamp(std::nearbyint(standard.blanking_code +
                                  standard.codes_per_unit * level[i]),
                   kLowestCode, kHighestCode);
    words[i] =
        static_cast<std::int16_t>((code - standard.blanking_code) * kS16Scale);
  }
  return words;
}

}  // namespace reference_demod
