/*
 * File:        test_reference_demod.cpp
 * Module:      tests
 * Purpose:     Unit tests for the reference demodulator on synthetic FM
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <string>
#include <vector>

#include "audio_demodulator.h"
#include "laservision_standard.h"
#include "numeric.h"
#include "readout_inverse.h"
#include "spectrum.h"
#include "video_demodulator.h"
#include "worker_pool.h"

// The helpers here are the tests' own: nothing from ld-creator's model is
// used, as the reference demodulator shares no code with it.
namespace reference_demod {
namespace {

constexpr double kRate = 40e6;
// 200 µs: every tone and the carrier are periodic in the record.
constexpr std::size_t kN = 8000;
// 35 IRE moves the NTSC carrier 425 kHz: 85 more whole cycles in 200 µs.
constexpr double kPedestal = 35.0;
constexpr double kTwoPi = 2.0 * std::numbers::pi;

struct Tone {
  double frequency_hz;
  double amplitude;
};
constexpr std::array<Tone, 3> kTones = {
    {{0.5e6, 20.0}, {2.0e6, 15.0}, {3.58e6, 20.0}}};

std::vector<double> Times(std::size_t n = kN) {
  std::vector<double> t(n);
  for (std::size_t i = 0; i < n; ++i) {
    t[i] = static_cast<double>(i) / kRate;
  }
  return t;
}

std::vector<double> NtscVideo() {
  std::vector<double> v;
  for (double t : Times()) {
    double level = kPedestal;
    for (const Tone& tone : kTones) {
      level += tone.amplitude * std::cos(kTwoPi * tone.frequency_hz * t);
    }
    v.push_back(level);
  }
  return v;
}

std::vector<double> RealPart(const std::vector<Complex>& z) {
  std::vector<double> out(z.size());
  for (std::size_t i = 0; i < z.size(); ++i) {
    out[i] = z[i].real();
  }
  return out;
}

std::vector<Complex> AsComplex(const std::vector<double>& x) {
  return {x.begin(), x.end()};
}

// x filtered by g(f) over the full DFT: real(ifft(fft(x)·g)).
std::vector<double> Filtered(const std::vector<double>& x,
                             const std::vector<Complex>& g) {
  std::vector<Complex> spectrum = Fft(AsComplex(x));
  for (std::size_t k = 0; k < spectrum.size(); ++k) {
    spectrum[k] *= g[k];
  }
  return RealPart(Ifft(spectrum));
}

// IEC FM of video v: pre-emphasis (and optionally the inverse playback
// equaliser, as the disc's pre-distortion), then the exact phase.
std::vector<double> Modulate(const std::vector<double>& v,
                             const Standard& standard,
                             bool predistort = false) {
  const std::size_t n = v.size();
  const std::vector<double> f = FftFrequencies(n, kRate);
  std::vector<Complex> g(n);
  const std::vector<Complex> equaliser = PlaybackEqualiser(f, standard);
  for (std::size_t k = 0; k < n; ++k) {
    g[k] = 1.0 / DeEmphasis(f[k], standard);
    if (predistort) {
      g[k] /= equaliser[k];
    }
  }
  std::vector<double> frequency = Filtered(v, g);
  double mean = 0.0;
  for (double& x : frequency) {
    x = standard.blanking_hz + standard.hz_per_unit * x;
    mean += x;
  }
  mean /= static_cast<double>(n);
  std::vector<Complex> ac(n);
  for (std::size_t i = 0; i < n; ++i) {
    ac[i] = frequency[i] - mean;
  }
  ac = Fft(ac);
  for (std::size_t k = 1; k < n; ++k) {
    ac[k] /= Complex(0.0, kTwoPi * f[k]);
  }
  ac[0] = 0.0;
  const std::vector<double> deviation = RealPart(Ifft(ac));
  std::vector<double> rf(n);
  const std::vector<double> t = Times(n);
  for (std::size_t i = 0; i < n; ++i) {
    rf[i] = std::cos(kTwoPi * mean * t[i] + kTwoPi * deviation[i]);
  }
  return rf;
}

double ToneAmplitude(const std::vector<double>& x, double f) {
  Complex sum = 0.0;
  for (std::size_t i = 0; i < x.size(); ++i) {
    sum += x[i] * std::polar(1.0, -kTwoPi * f * static_cast<double>(i) / kRate);
  }
  return 2.0 * std::abs(sum) / static_cast<double>(x.size());
}

// The reference's video, filtered as the frame decode filters it.
std::vector<double> Recover(const std::vector<double>& rf,
                            const Standard& standard, bool equalise = false,
                            const std::vector<Complex>& gain = {},
                            bool pit_train = false) {
  const std::vector<double> raw =
      Demodulate(rf, kRate, gain, standard, pit_train);
  return Filtered(
      raw, VideoFilter(FftFrequencies(rf.size(), kRate), equalise, standard));
}

// Least-squares amplitude of c + a·cos ωt + b·sin ωt over (t, x).
double FitAmplitude(const std::vector<double>& t, const std::vector<double>& x,
                    double f) {
  std::array<std::array<double, 3>, 3> m{};
  std::array<double, 3> r{};
  for (std::size_t i = 0; i < t.size(); ++i) {
    const double w = kTwoPi * f * (t[i] - t[0]);
    const std::array<double, 3> row = {1.0, std::cos(w), std::sin(w)};
    for (int a = 0; a < 3; ++a) {
      r[a] += row[a] * x[i];
      for (int b = 0; b < 3; ++b) {
        m[a][b] += row[a] * row[b];
      }
    }
  }
  // Gaussian elimination of the 3×3 normal equations.
  for (int c = 0; c < 3; ++c) {
    for (int row = c + 1; row < 3; ++row) {
      const double k = m[row][c] / m[c][c];
      for (int col = c; col < 3; ++col) {
        m[row][col] -= k * m[c][col];
      }
      r[row] -= k * r[c];
    }
  }
  std::array<double, 3> s{};
  for (int c = 2; c >= 0; --c) {
    double v = r[c];
    for (int col = c + 1; col < 3; ++col) {
      v -= m[c][col] * s[col];
    }
    s[c] = v / m[c][c];
  }
  return std::hypot(s[1], s[2]);
}

// --- Recovery of video through the IEC chain
// ----------------------------------

TEST(ReferenceDemodulatorTest, RecoversVideoThroughPreEmphasisAndFm) {
  const std::vector<double> out =
      Recover(Modulate(NtscVideo(), Ntsc()), Ntsc());
  double mean = 0.0;
  for (double v : out) {
    mean += v;
  }
  EXPECT_NEAR(mean / static_cast<double>(out.size()), kPedestal, 1e-3);
  for (const Tone& tone : kTones) {
    EXPECT_NEAR(ToneAmplitude(out, tone.frequency_hz) / tone.amplitude, 1.0,
                1e-3);
  }
}

TEST(ReferenceDemodulatorTest, PlaybackEqualiserUndoesThePredistortionDelay) {
  const std::vector<double> video = NtscVideo();
  const std::vector<double> out =
      Recover(Modulate(video, Ntsc(), true), Ntsc(), true);
  for (std::size_t i = 0; i < out.size(); ++i) {
    ASSERT_NEAR(out[i], video[i], 0.05) << "sample " << i;
  }
}

void ExpectEqualiserMatchesTable(const Standard& standard) {
  const double df = 1e3;
  for (std::size_t p = 2; p < standard.predistortion.size(); ++p) {
    const double f = standard.predistortion[p].frequency_mhz * 1e6;
    const std::vector<double> pair = {f - df, f + df};
    const std::vector<Complex> g = PlaybackEqualiser(pair, standard);
    double step = std::arg(g[1]) - std::arg(g[0]);
    step -= kTwoPi * std::round(step / kTwoPi);
    const double delay_ns = -step / (kTwoPi * 2.0 * df) * 1e9;
    EXPECT_NEAR(delay_ns, -standard.predistortion[p].delay_ns, 0.5) << f;
  }
}

TEST(ReferenceDemodulatorTest, NtscEqualiserGroupDelayMatchesTheIecTable) {
  ExpectEqualiserMatchesTable(Ntsc());
}

TEST(ReferenceDemodulatorTest, PalEqualiserGroupDelayMatchesTheIecTable) {
  ExpectEqualiserMatchesTable(Pal());
  const std::array<double, 5> points = {2.0, 3.0, 4.0, 4.43, 4.8};
  for (std::size_t i = 0; i < points.size(); ++i) {
    EXPECT_EQ(Pal().predistortion[i + 2].frequency_mhz, points[i]);
  }
}

TEST(ReferenceDemodulatorTest, RecoversPalVideoThroughFigure12AndFm) {
  // IEC 60856: 7.1 MHz blanking, 800 kHz/700 mV, t1 = 400 ns, t2 = 100 ns. A
  // 245 mV pedestal moves the carrier 280 kHz, 56 whole cycles in 200 µs. One
  // tone at a time: together, their intermodulation reaches below 1.5 MHz.
  const std::array<Tone, 4> tones = {
      {{0.5e6, 140.0}, {2.3e6, 105.0}, {4.43e6, 105.0}, {5.8e6, 35.0}}};
  for (const Tone& tone : tones) {
    std::vector<double> v;
    for (double t : Times()) {
      v.push_back(245.0 +
                  tone.amplitude * std::cos(kTwoPi * tone.frequency_hz * t));
    }
    const std::vector<double> out = Recover(Modulate(v, Pal()), Pal());
    double mean = 0.0;
    for (double x : out) {
      mean += x;
    }
    EXPECT_NEAR(mean / static_cast<double>(out.size()), 245.0, 1e-3);
    EXPECT_NEAR(ToneAmplitude(out, tone.frequency_hz) / tone.amplitude, 1.0,
                1e-3)
        << tone.frequency_hz;
  }
}

// Decodes frame 1 of RF whose level steps from blanking to white `after_0h`
// seconds after 0H of line 1 of frame 1, and returns the step's
// half-amplitude point in stored samples and where the CVBS lattice puts it:
// stored samples lie at (n + ½)/4fsc after 0H of line 1 (CVBS spec, PAL
// preset).
struct EdgeLanding {
  double position;
  double expected;
};
EdgeLanding PalStepLanding(double after_0h) {
  const Standard& pal = Pal();
  const std::size_t n = std::size_t{3} * 1'600'000;
  const std::vector<double> f = RfftFrequencies(n, kRate);
  const auto first_high = static_cast<std::size_t>(
      std::ceil((pal.frame_period_s + after_0h) * kRate));
  // The sampled step's band-limited half-amplitude point is half an RF sample
  // before its first high sample.
  const double edge =
      (static_cast<double>(first_high) - 0.5) / kRate - pal.frame_period_s;
  std::vector<double> level(n, 0.0);
  std::fill(level.begin() + static_cast<std::ptrdiff_t>(first_high),
            level.end(), 700.0);
  std::vector<Complex> spectrum = Rfft(level);
  for (std::size_t k = 0; k < spectrum.size(); ++k) {
    // A Gaussian edge, then the pre-emphasis.
    spectrum[k] *= std::exp(-std::pow(f[k] / 2e6, 2)) / DeEmphasis(f[k], pal);
  }
  std::vector<double> frequency = Irfft(spectrum, n);
  double mean = 0.0;
  for (double& x : frequency) {
    x = pal.blanking_hz + pal.hz_per_unit * x;
    mean += x;
  }
  mean /= static_cast<double>(n);
  std::vector<double> centred(frequency);
  for (double& x : centred) {
    x -= mean;
  }
  std::vector<Complex> ac = Rfft(centred);
  for (std::size_t k = 1; k < ac.size(); ++k) {
    ac[k] /= Complex(0.0, kTwoPi * f[k]);
  }
  ac[0] = 0.0;
  const std::vector<double> deviation = Irfft(ac, n);
  // 16-bit words, as a capture holds; the demodulator is level-independent.
  std::vector<std::int16_t> rf(n);
  for (std::size_t i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / kRate;
    rf[i] = static_cast<std::int16_t>(
        std::lround(16000.0 * std::cos(kTwoPi * (mean * t + deviation[i]))));
  }
  const std::vector<double> frame = DecodeFrame(rf, 1, false, nullptr, pal);
  EXPECT_EQ(frame.size(), 709'379U);
  // The first sample above half-way past the step's start.
  const auto from = static_cast<std::ptrdiff_t>(
      std::floor(edge * pal.out_rate_hz - 0.5) - 8.0);
  const auto above = std::find_if(frame.begin() + from, frame.end(),
                                  [](double v) { return v > 350.0; });
  if (above == frame.end()) {
    ADD_FAILURE() << "the step is not in the frame";
    return {0.0, 1.0};
  }
  const auto crossing = static_cast<std::size_t>(above - frame.begin());
  return {static_cast<double>(crossing) - 1.0 +
              (350.0 - frame[crossing - 1]) /
                  (frame[crossing] - frame[crossing - 1]),
          edge * pal.out_rate_hz - 0.5};
}

TEST(ReferenceDemodulatorTest, PalFrameLandsOnTheCvbsLattice) {
  // A step at 0H of line 2.
  const EdgeLanding landing = PalStepLanding(64e-6);
  EXPECT_NEAR(landing.position, landing.expected, 0.02);
}

TEST(ReferenceDemodulatorTest, PalFrameEndLandsOnTheCvbsLattice) {
  // A step at 0H of line 625, the frame's last: the fit spans the frame and
  // its pads, and the resampling's longer period beyond them must not move it.
  const EdgeLanding landing = PalStepLanding(624 * 64e-6);
  EXPECT_NEAR(landing.position, landing.expected, 0.02);
}

// --- The FM image and the pit train
// ---------------------------------------------

// θ(t) of IEC FM for a pedestal plus a chroma tone, in closed form: the
// pre-emphasis scales and shifts the tone, so θ = 2π·f_c·t +
// (Δf/f)·sin(2πft + ∠P) + φ0. Also dθ/dt.
struct ChromaBar {
  double carrier;
  double deviation;
  double w;
  double emphasis_phase;
  double initial_phase;
  double Theta(double t) const {
    return kTwoPi * carrier * t +
           kTwoPi * deviation / w * std::sin(w * t + emphasis_phase) +
           initial_phase;
  }
  double Rate(double t) const {
    return kTwoPi * (carrier + deviation * std::cos(w * t + emphasis_phase));
  }
};

ChromaBar MakeChromaBar(const Standard& standard, double pedestal,
                        double amplitude, double f_chroma,
                        double initial_phase) {
  const Complex emphasis = 1.0 / DeEmphasis(f_chroma, standard);
  return {standard.blanking_hz + standard.hz_per_unit * pedestal,
          standard.hz_per_unit * amplitude * std::abs(emphasis),
          kTwoPi * f_chroma, std::arg(emphasis), initial_phase};
}

// The DFT (length kN) of sign(cos θ), exactly band-limited to top_hz: the
// edges are where θ = (k + ½)π (the S7 rule); each pit contributes its
// rectangle's transform, so nothing aliases.
std::vector<Complex> PitTrainSpectrum(const ChromaBar& bar, double top_hz) {
  const double duration = static_cast<double>(kN) / kRate;
  const double first = bar.Theta(0.0);
  const double last = bar.Theta(duration);
  const auto k0 =
      static_cast<std::int64_t>(std::ceil(first / std::numbers::pi - 0.5));
  const auto k1 =
      static_cast<std::int64_t>(std::floor(last / std::numbers::pi - 0.5));
  std::vector<double> starts;
  std::vector<double> ends;
  if (std::cos(first) > 0) {
    starts.push_back(0.0);
  }
  for (std::int64_t k = k0; k <= k1; ++k) {
    const double target = (static_cast<double>(k) + 0.5) * std::numbers::pi;
    double edge = (target - first) / (last - first) * duration;
    for (int i = 0; i < 30; ++i) {
      edge -= (bar.Theta(edge) - target) / bar.Rate(edge);
    }
    // cos θ rises through odd k, falls through even k.
    (((k % 2) + 2) % 2 == 1 ? starts : ends).push_back(edge);
  }
  if (std::cos(last) > 0) {
    ends.push_back(duration);
  }
  const std::vector<double> m = FftFrequencies(kN, static_cast<double>(kN));
  std::vector<Complex> spectrum(kN, 0.0);
  for (std::size_t j = 0; j < kN; ++j) {
    if (std::abs(m[j] / duration) > top_hz) {
      continue;
    }
    const double w = kTwoPi * m[j] / duration;
    Complex total = 0.0;
    for (std::size_t p = 0; p < starts.size(); ++p) {
      if (w == 0.0) {
        total += ends[p] - starts[p];
      } else {
        total +=
            (std::polar(1.0, -w * starts[p]) - std::polar(1.0, -w * ends[p])) /
            Complex(0.0, w);
      }
    }
    total = w == 0.0 ? 2.0 * total - duration : 2.0 * total;
    spectrum[j] = total * static_cast<double>(kN) / duration;
  }
  return spectrum;
}

struct Gains {
  double whole;
  std::vector<double> windows;
};

Gains ChromaGains(const std::vector<double>& rf, const Standard& standard,
                  double amplitude, double f_chroma,
                  const std::vector<Complex>& inverse = {}) {
  const std::vector<double> out =
      Recover(rf, standard, false, inverse, !inverse.empty());
  Gains g{ToneAmplitude(out, f_chroma) / amplitude - 1.0, {}};
  const std::vector<double> t = Times();
  for (double start : {40e-6, 90e-6, 140e-6}) {
    std::vector<double> wt;
    std::vector<double> wx;
    for (std::size_t i = 0; i < t.size(); ++i) {
      if (t[i] >= start && t[i] < start + 3.2e-6) {
        wt.push_back(t[i]);
        wx.push_back(out[i]);
      }
    }
    g.windows.push_back(FitAmplitude(wt, wx, f_chroma) / amplitude - 1.0);
  }
  return g;
}

// A known readout: falling linearly to zero at 22 MHz, as an MTF does, through
// an anti-alias filter flat to 15 MHz.
double KnownReadout(double f) {
  return std::max(0.0, 1.0 - std::abs(f) / 22e6) *
         RaisedCosineLowpass(f, 15e6, 20e6);
}

// The reference's chroma gain does not depend on the FM carrier's phase. A
// chroma bar at 100 % keeps two terms in the real RF's analytic band: the FM
// image, and from a disc the pit train's harmonics. Over a 3.2 µs window
// either moved the gain by up to ±1.3 % with the carrier's phase (HLD
// open-points plan, Task 5.7). The record is periodic.
void ExpectChromaIndependentOfCarrierPhase(const Standard& standard,
                                           double pedestal, double amplitude,
                                           double f_chroma, bool disc) {
  const std::vector<double> f = FftFrequencies(kN, kRate);
  const std::vector<double> rf_f = RfftFrequencies(kN, kRate);
  std::vector<Complex> inverse(rf_f.size(), 0.0);
  for (std::size_t k = 0; k < rf_f.size(); ++k) {
    const double h = KnownReadout(rf_f[k]);
    inverse[k] = h >= kMinTransfer ? 1.0 / h : 0.0;
  }
  const std::vector<double> t = Times();
  for (int p = 0; p < 8; ++p) {
    const double phase = p * std::numbers::pi / 8;
    const ChromaBar bar =
        MakeChromaBar(standard, pedestal, amplitude, f_chroma, phase);
    Gains g;
    if (disc) {
      std::vector<Complex> spectrum = PitTrainSpectrum(bar, 20e6);
      for (std::size_t k = 0; k < kN; ++k) {
        spectrum[k] *= KnownReadout(f[k]);
      }
      g = ChromaGains(RealPart(Ifft(spectrum)), standard, amplitude, f_chroma,
                      inverse);
    } else {
      std::vector<double> rf(kN);
      for (std::size_t i = 0; i < kN; ++i) {
        rf[i] = std::cos(bar.Theta(t[i]));
      }
      g = ChromaGains(rf, standard, amplitude, f_chroma);
    }
    EXPECT_NEAR(g.whole, 0.0, 5e-4) << "phase " << phase;
    for (double w : g.windows) {
      EXPECT_NEAR(w, g.whole, 5e-4) << "phase " << phase;
    }
  }
}

TEST(ReferenceChromaTest, PalCarrierChromaDoesNotDependOnTheCarrierPhase) {
  // 7.5 MHz carrier: 1500 cycles in 200 µs; 4.43 MHz: 886.
  ExpectChromaIndependentOfCarrierPhase(Pal(), 350.0, 350.0, 4.43e6, false);
}

TEST(ReferenceChromaTest, PalPitTrainChromaDoesNotDependOnTheCarrierPhase) {
  ExpectChromaIndependentOfCarrierPhase(Pal(), 350.0, 350.0, 4.43e6, true);
}

TEST(ReferenceChromaTest, NtscCarrierChromaDoesNotDependOnTheCarrierPhase) {
  // 35 IRE: 8.525 MHz, 1705 cycles; 3.58 MHz: 716.
  ExpectChromaIndependentOfCarrierPhase(Ntsc(), kPedestal, 40.0, 3.58e6, false);
}

TEST(ReferenceChromaTest, NtscPitTrainChromaDoesNotDependOnTheCarrierPhase) {
  ExpectChromaIndependentOfCarrierPhase(Ntsc(), kPedestal, 40.0, 3.58e6, true);
}

TEST(ReferenceDemodulatorTest, RecoversVideoWhenTheLevelFollowsTheFrequency) {
  // Behind an inverse readout the carrier's level changes with its frequency;
  // a fade below 1 at the carrier's level would drift θ off the carrier until
  // the fit diverges. Here the level is 1 at 65 IRE and 0.3 at 5 IRE.
  const std::vector<double> t = Times();
  std::vector<double> square(kN);
  std::vector<double> v(kN);
  for (std::size_t i = 0; i < kN; ++i) {
    square[i] = std::clamp(3.0 * std::cos(kTwoPi * 5e3 * t[i]), -1.0, 1.0);
    v[i] = kPedestal + 30.0 * square[i];
  }
  std::vector<double> rf = Modulate(v, Ntsc());
  for (std::size_t i = 0; i < kN; ++i) {
    rf[i] *= 0.65 + 0.35 * square[i];
  }
  const std::vector<double> out = Recover(rf, Ntsc());
  const std::vector<double> f = FftFrequencies(kN, kRate);
  std::vector<Complex> lowpass(kN);
  for (std::size_t k = 0; k < kN; ++k) {
    lowpass[k] = VideoLowpass(f[k], Ntsc());
  }
  const std::vector<double> expected = Filtered(v, lowpass);
  for (std::size_t i = 0; i < kN; ++i) {
    ASSERT_NEAR(out[i], expected[i], 0.05) << "sample " << i;
  }
}

// --- The inverse readout and the capture filter
// -------------------------------

std::string Project(const std::string& profile,
                    const std::string& radius_mm = "55") {
  return "disc_cutter:\n"
         "  format: cav\n"
         "  start_radius_mm: " +
         radius_mm +
         "\n"
         "  track_pitch_um: 1.6667\n"
         "optical_readout:\n"
         "  numerical_aperture: 0.4\n"
         "  rim_intensity: 0.23\n"
         "player_front_end:\n"
         "  profile: iec_reference\n"
         "rf_capture:\n"
         "  profile: " +
         profile + "\n";
}

// NTSC VIRS chroma (40 IRE p-p) read as stripes at 55 mm CAV, then through the
// DdD's anti-alias filter and amplifier: its upper sideband lies near the
// readout's cut-off, where the filter is 0.69 against 0.87 at the carrier.
double CaptureChromaGain(const ReadoutInverse& readout, double pedestal) {
  const ReadoutInverse ddd(Project("domesday_duplicator"), Ntsc());
  const std::vector<double> f = FftFrequencies(kN, kRate);
  const ChromaBar bar = MakeChromaBar(Ntsc(), pedestal, 20.0, 3.58e6, 0.0);
  std::vector<Complex> spectrum = PitTrainSpectrum(bar, 20e6);
  for (std::size_t k = 0; k < kN; ++k) {
    const double nu =
        std::abs(f[k]) / ddd.Speed(0.0) * kReadoutWavelengthM / 0.4;
    spectrum[k] *= ReadoutTransfer(nu, 0.23) * CaptureResponse(f[k]);
  }
  const std::vector<Complex> inverse =
      readout.Gain(RfftFrequencies(kN, kRate), 0.0);
  return ChromaGains(RealPart(Ifft(spectrum)), Ntsc(), 20.0, 3.58e6, inverse)
      .whole;
}

TEST(ReferenceReadoutTest, ChromaIsRecoveredThroughTheCaptureFilter) {
  const ReadoutInverse ddd(Project("domesday_duplicator"), Ntsc());
  // 70 IRE: 8.95 MHz; 74.12 IRE: 9.00 MHz, both whole cycles in 200 µs (the
  // second as the §9.2.2 blanking edge at 8.15 MHz moves the carrier).
  for (double pedestal : {70.0, 70.0 + 0.05e6 / Ntsc().hz_per_unit}) {
    EXPECT_NEAR(CaptureChromaGain(ddd, pedestal), 0.0, 5e-4) << pedestal;
  }
}

TEST(ReferenceReadoutTest, WithoutTheCaptureInverseTheChromaReadsLow) {
  const ReadoutInverse plain(Project("none"), Ntsc());
  EXPECT_LT(CaptureChromaGain(plain, 70.0), -0.02);
}

TEST(ReferenceReadoutTest, TheStopbandAboveTheFitBandIsNotRaised) {
  // At 145 mm the readout passes the whole RF band; the filter's stopband
  // above 14 MHz is left at the gain the band's top has.
  const ReadoutInverse outer(Project("domesday_duplicator", "145"), Ntsc());
  const std::vector<double> f = {14.0e6, 16.0e6, 18.0e6, -18.0e6};
  const std::vector<Complex> gain = outer.Gain(f, 0.0);
  for (std::size_t i = 0; i < f.size(); ++i) {
    const double nu =
        std::abs(f[i]) / outer.Speed(0.0) * kReadoutWavelengthM / 0.4;
    const Complex expected =
        1.0 / (ReadoutTransfer(nu, 0.23) *
               CaptureResponse(std::copysign(14.0e6, f[i])));
    EXPECT_NEAR(std::abs(gain[i] - expected) / std::abs(expected), 0.0, 1e-6)
        << f[i];
    EXPECT_LT(std::abs(gain[i]), 4.0);
  }
}

TEST(ReferenceReadoutTest, TransferIsOneAtZeroAndZeroFromTheCutOff) {
  EXPECT_NEAR(ReadoutTransfer(0.0, 0.23), 1.0, 1e-12);
  EXPECT_EQ(ReadoutTransfer(2.0, 0.23), 0.0);
  // A uniform pupil's transfer is the circle overlap, 2/π·(acos(ν/2) −
  // (ν/2)·√(1 − ν²/4)).
  const double nu = 0.8;
  const double expected =
      2.0 / std::numbers::pi *
      (std::acos(nu / 2) - nu / 2 * std::sqrt(1 - nu * nu / 4));
  EXPECT_NEAR(ReadoutTransfer(nu, 1.0), expected, 1e-10);
}

TEST(ReferenceReadoutTest, ReadsTheResolvedProjectsKeys) {
  const std::string text = Project("domesday_duplicator") +
                           "input:\n  first_frame: 12\n" +
                           "output:\n  video_standard: \"PAL\"\n";
  EXPECT_EQ(IndentedKey(text, "start_radius_mm"),
            std::optional<std::string>("55"));
  EXPECT_EQ(IndentedKey(text, "video_standard"),
            std::optional<std::string>("PAL"));
  EXPECT_EQ(IndentedKey(text, "missing"), std::nullopt);
  EXPECT_EQ(BlockKey(text, "rf_capture", "profile"),
            std::optional<std::string>("domesday_duplicator"));
  EXPECT_EQ(BlockKey(text, "player_front_end", "profile"),
            std::optional<std::string>("iec_reference"));
  EXPECT_EQ(BlockKey(text, "input", "first_frame"),
            std::optional<std::string>("12"));
}

TEST(ReferenceReadoutTest, CavSpeedGrowsOnePitchARevolution) {
  const ReadoutInverse cav(Project("none"), Pal());
  EXPECT_NEAR(cav.Speed(0.0), kTwoPi * 0.055 / 0.04, 1e-12);
  EXPECT_NEAR(cav.Speed(0.04), kTwoPi * (0.055 + 1.6667e-6) / 0.04, 1e-12);
}

// --- Analogue audio
// ------------------------------------------------------------

// A pre-emphasised 1 kHz tone at 30 % on one subcarrier, the other silent.
std::vector<double> AudioRf(const Standard& standard, std::size_t modulated) {
  const double amplitude = 0.3;
  const double w = kTwoPi * 1000.0;
  const auto n = static_cast<std::size_t>(kRate * 0.04);
  std::vector<double> rf(n, 0.0);
  for (std::size_t i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / kRate;
    // A3/A4: θ = 2πf_c·t + 2π·k_d·(X + t1·x), x = A·cos ωt.
    const double modulation =
        amplitude * (std::sin(w * t) / w + kAudioT1S * std::cos(w * t));
    for (std::size_t c = 0; c < 2; ++c) {
      const Subcarrier& s = standard.subcarriers[c];
      const auto cycles =
          static_cast<std::int64_t>(i) * s.numerator % s.denominator;
      double phase = kTwoPi * static_cast<double>(cycles) / s.denominator;
      if (c == modulated) {
        phase += kTwoPi * kAudioFullScaleHz * modulation;
      }
      rf[i] += std::cos(phase);
    }
  }
  return rf;
}

void ExpectToneOnChannel(const AudioDecode& decode, std::size_t channel,
                         double origin_s, std::int64_t run_start) {
  const double w = kTwoPi * 1000.0;
  const std::vector<double>& audio = decode.audio[channel];
  const std::vector<double>& silent = decode.audio[1 - channel];
  // 5 ms clear of the record's ends.
  for (std::size_t j = 240; j + 240 < audio.size(); ++j) {
    const double tm = (static_cast<double>(decode.m0 - run_start +
                                           static_cast<std::int64_t>(j)) +
                       kAudioRateHz * origin_s) /
                      kAudioRateHz;
    ASSERT_NEAR(audio[j], 0.3 * std::cos(w * tm), 1e-4) << "sample " << j;
    ASSERT_LT(std::abs(silent[j]), 1e-4) << "sample " << j;
  }
}

TEST(ReferenceAudioTest, RecoversAPreEmphasisedToneOnNtscChannelOne) {
  const AudioDecode decode = DemodulateAudio(AudioRf(Ntsc(), 0), 0, Ntsc(), 2);
  EXPECT_EQ(decode.m0, 0);
  ExpectToneOnChannel(decode, 0, Ntsc().origin_s, 0);
}

TEST(ReferenceAudioTest, RecoversAPreEmphasisedToneOnPalChannelTwo) {
  // IEC 60856 §8: 68.25 fH = 273/10 240 of 40 MHz; channel I silent. Frame
  // 2's run starts at WAV sample 1920·2.
  const AudioDecode decode = DemodulateAudio(AudioRf(Pal(), 1), 2, Pal(), 2);
  EXPECT_EQ(decode.m0, 3840);
  ExpectToneOnChannel(decode, 1, Pal().origin_s, 3840);
}

TEST(ReferenceAudioTest, TheDecodeDoesNotDependOnTheThreadCount) {
  const std::vector<double> rf = AudioRf(Ntsc(), 0);
  const AudioDecode one = DemodulateAudio(rf, 0, Ntsc(), 1);
  const AudioDecode four = DemodulateAudio(rf, 0, Ntsc(), 4);
  EXPECT_EQ(one.audio[0], four.audio[0]);
  EXPECT_EQ(one.deviation[1], four.deviation[1]);
}

// --- The port's own pieces
// ------------------------------------------------------

TEST(ReferenceOutputTest, CvbsCodesRoundHalfToEvenAndClamp) {
  // NTSC: code = 240 + 5.6·IRE, stored as (code − 240)·32.
  const std::vector<double> ire = {0.0, 2.5 / 5.6, 3.5 / 5.6, -100.0, 200.0};
  const std::vector<std::int16_t> words = CvbsWords(ire, Ntsc());
  EXPECT_EQ(words[0], 0);
  EXPECT_EQ(words[1], 2 * 32);  // 242.5 → 242
  EXPECT_EQ(words[2], 4 * 32);  // 243.5 → 244
  EXPECT_EQ(words[3], (4 - 240) * 32);
  EXPECT_EQ(words[4], (1019 - 240) * 32);
}

TEST(ReferenceOutputTest, FrameCountHoldsOnlyWholeFrames) {
  EXPECT_EQ(FrameCount(1'600'000, Pal()), 1);
  EXPECT_EQ(FrameCount(1'599'999, Pal()), 0);
  EXPECT_EQ(FrameCount(std::size_t{3} * 1'334'667, Ntsc()), 3);
}

TEST(ReferenceNumericTest, InterpMatchesNumpy) {
  const std::vector<double> xp = {0.0, 1.0, 3.0};
  const std::vector<double> fp = {0.0, 2.0, 6.0};
  EXPECT_EQ(Interp(-1.0, xp, fp, -7.0, 9.0), -7.0);
  EXPECT_EQ(Interp(4.0, xp, fp, -7.0, 9.0), 9.0);
  EXPECT_EQ(Interp(3.0, xp, fp, -7.0, 9.0), 6.0);
  EXPECT_DOUBLE_EQ(Interp(2.0, xp, fp), 4.0);
  EXPECT_DOUBLE_EQ(Interp(0.5, xp, fp), 1.0);
}

TEST(ReferenceNumericTest, MedianOfAnEvenCountIsTheMiddlePairsMean) {
  std::vector<double> odd = {5.0, 1.0, 3.0};
  std::vector<double> even = {4.0, 1.0, 3.0, 2.0};
  EXPECT_EQ(Median(odd), 3.0);
  EXPECT_EQ(Median(even), 2.5);
}

TEST(ReferenceNumericTest, FrequencyGridsMatchNumpy) {
  const std::vector<double> full = FftFrequencies(5, 10.0);
  EXPECT_EQ(full, (std::vector<double>{0.0, 2.0, 4.0, -4.0, -2.0}));
  const std::vector<double> half = RfftFrequencies(4, 8.0);
  EXPECT_EQ(half, (std::vector<double>{0.0, 2.0, 4.0}));
}

TEST(ReferenceNumericTest, TransformsInvertWithNumpysScaling) {
  const std::vector<double> x = {1.0, -2.0, 0.5, 3.0, 0.25, -1.5};
  const std::vector<Complex> spectrum = Rfft(x);
  EXPECT_NEAR(spectrum[0].real(), 1.25, 1e-12);
  const std::vector<double> back = Irfft(spectrum, x.size());
  for (std::size_t i = 0; i < x.size(); ++i) {
    EXPECT_NEAR(back[i], x[i], 1e-12);
  }
  const std::vector<Complex> z = Ifft(Fft(AsComplex(x)));
  for (std::size_t i = 0; i < x.size(); ++i) {
    EXPECT_NEAR(z[i].real(), x[i], 1e-12);
  }
}

TEST(ReferenceWorkerPoolTest, RunsEveryIndexOnceAndRethrowsAFailure) {
  std::vector<std::atomic<int>> seen(100);
  ForEachIndex(4, seen.size(), [&](std::size_t i) { ++seen[i]; });
  for (const std::atomic<int>& s : seen) {
    EXPECT_EQ(s.load(), 1);
  }
  EXPECT_THROW(ForEachIndex(4, 10,
                            [](std::size_t i) {
                              if (i == 7) {
                                throw std::runtime_error("item 7");
                              }
                            }),
               std::runtime_error);
}

}  // namespace
}  // namespace reference_demod
