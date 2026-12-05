/*
 * File:        test_efm_signal_shaper.cpp
 * Module:      tests
 * Purpose:     Unit tests for E2, the EFM low-pass and signal shaper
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
#include <map>
#include <numbers>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/efm_signal_shaper/efm_low_pass.h"
#include "ld_creator/efm_signal_shaper/efm_signal_shaper.h"
#include "ld_creator/standards/standard_timing.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

using Complex = std::complex<double>;
constexpr double kPi = std::numbers::pi;

// --- An independent nodal analysis of the Figure 23 netlist. -------------
//
// IEC 60857 Amendment 2 Figure 23, transcribed here separately from the
// library. A centre-tapped coil of total inductance T with k = 1 is its
// T-equivalent: T/2 from each end to an inner node and −T/4 from that node
// to the tap.
struct Element {
  char kind;  // 'R', 'L' or 'C'
  std::string a;
  std::string b;
  double value;
};

std::map<std::string, double> Parts(bool ideal_duals) {
  std::map<std::string, double> p = {
      {"C1", .7436},   {"C2", .1272},    {"C3", 1.5438},  {"C4", .3534},
      {"C5", 1.3275},  {"C6", .8921},    {"C7", .2969},   {"C8", 15.201},
      {"C9", 1.2480},  {"C10", 17.4938}, {"C11", 1.2598}, {"C12", 8.7066},
      {"C13", 1.2668}, {"C14", 4.2967},  {"C15", 1.2761}, {"C16", 2.4248},
      {"C17", .9335},  {"C18", .7558},   {"C19", .7558},  {"C20", 1.1887},
      {"C21", .4792},  {"C22", .4792},   {"L1", 1.3817},  {"L2", 1.3645},
      {"L3", .7020},   {"L4", 15.201},   {"L5", 1.248},   {"L6", 1.2599},
      {"L7", 1.2668},  {"L8", 1.2761},   {"L9", 1.5116},  {"L10", 1.3114},
      {"L11", .9584},  {"L12", 1.4283},  {"T1", 17.4938}, {"T2", 8.7065},
      {"T3", 4.2967},  {"T4", 2.4248},   {"R1", .0575},   {"R2", .0575},
      {"R3", 8.266}};
  if (ideal_duals) {
    // The constant-resistance relations exactly: L5 = C9, C10 = T1 …,
    // C18 = C19 = L9/2, L10 = L9/4 + C17 and likewise for L11.
    const std::vector<
        std::tuple<std::string, std::string, std::string, std::string>>
        type_a = {{"C9", "C10", "L5", "T1"},
                  {"C11", "C12", "L6", "T2"},
                  {"C13", "C14", "L7", "T3"},
                  {"C15", "C16", "L8", "T4"}};
    for (const auto& [bridge, shunt_c, shunt_l, coil] : type_a) {
      p[shunt_l] = p[bridge];
      p[shunt_c] = p[coil];
    }
    p["C18"] = p["C19"] = p["L9"] / 2.0;
    p["L10"] = (p["L9"] / 4.0) + p["C17"];
    p["C21"] = p["C22"] = p["L11"] / 2.0;
    p["L12"] = (p["L11"] / 4.0) + p["C20"];
  }
  return p;
}

std::vector<Element> Netlist(bool ideal_duals) {
  auto p = Parts(ideal_duals);
  std::vector<Element> e = {
      {'C', "in", "0", p["C1"]}, {'L', "in", "b", p["L1"]},
      {'C', "in", "b", p["C2"]}, {'C', "b", "0", p["C3"]},
      {'L', "b", "c", p["L2"]},  {'C', "b", "c", p["C4"]},
      {'C', "c", "0", p["C5"]},  {'L', "c", "d", p["L3"]},
      {'C', "c", "d", p["C6"]},  {'C', "d", "0", p["C7"]},
      {'C', "d", "e", p["C8"]},  {'R', "d", "m", p["R1"]},
      {'R', "m", "e", p["R2"]},  {'R', "m", "n", p["R3"]},
      {'L', "n", "0", p["L4"]}};
  std::string previous = "e";
  const std::vector<
      std::tuple<std::string, std::string, std::string, std::string>>
      type_a = {{"C9", "C10", "L5", "T1"},
                {"C11", "C12", "L6", "T2"},
                {"C13", "C14", "L7", "T3"},
                {"C15", "C16", "L8", "T4"}};
  int index = 0;
  for (const auto& [bridge, shunt_c, shunt_l, coil] : type_a) {
    const std::string next = "p" + std::to_string(index);
    const std::string inner = "x" + std::to_string(index);
    const std::string tap = "t" + std::to_string(index);
    const std::string low = "u" + std::to_string(index);
    e.push_back({'C', previous, next, p[bridge]});
    e.push_back({'L', previous, inner, p[coil] / 2.0});
    e.push_back({'L', inner, next, p[coil] / 2.0});
    e.push_back({'L', inner, tap, -p[coil] / 4.0});
    e.push_back({'C', tap, low, p[shunt_c]});
    e.push_back({'L', low, "0", p[shunt_l]});
    previous = next;
    ++index;
  }
  e.push_back({'L', previous, "g", p["L9"]});
  e.push_back({'C', previous, "g", p["C17"]});
  e.push_back({'C', previous, "y1", p["C18"]});
  e.push_back({'C', "g", "y1", p["C19"]});
  e.push_back({'L', "y1", "0", p["L10"]});
  e.push_back({'L', "g", "out", p["L11"]});
  e.push_back({'C', "g", "out", p["C20"]});
  e.push_back({'C', "g", "y2", p["C21"]});
  e.push_back({'C', "out", "y2", p["C22"]});
  e.push_back({'L', "y2", "0", p["L12"]});
  return e;
}

// Modified nodal analysis with a 1 V source behind 1 Ω and a 1 Ω load;
// returns 2·v_out (0 dB in the passband).
Complex Nodal(const std::vector<Element>& elements, Complex s) {
  std::map<std::string, std::size_t> node;
  for (const Element& e : elements) {
    for (const std::string& n : {e.a, e.b}) {
      if (n != "0" && !node.contains(n)) {
        node[n] = node.size();
      }
    }
  }
  std::size_t inductors = 0;
  for (const Element& e : elements) {
    inductors += e.kind == 'L' ? 1 : 0;
  }
  const std::size_t size = node.size() + inductors;
  std::vector<Complex> a(size * size);
  std::vector<Complex> b(size);
  const auto at = [&](std::size_t r, std::size_t c) -> Complex& {
    return a[(r * size) + c];
  };
  const auto admit = [&](const std::string& p, const std::string& q,
                         Complex y) {
    if (p != "0") {
      at(node[p], node[p]) += y;
    }
    if (q != "0") {
      at(node[q], node[q]) += y;
    }
    if (p != "0" && q != "0") {
      at(node[p], node[q]) -= y;
      at(node[q], node[p]) -= y;
    }
  };
  // Norton source: 1 V behind 1 Ω is 1 A into "in" with 1 S to ground.
  admit("in", "0", 1.0);
  b[node["in"]] = 1.0;
  admit("out", "0", 1.0);
  std::size_t branch = node.size();
  for (const Element& e : elements) {
    if (e.kind == 'R') {
      admit(e.a, e.b, 1.0 / e.value);
    } else if (e.kind == 'C') {
      admit(e.a, e.b, s * e.value);
    } else {
      if (e.a != "0") {
        at(node[e.a], branch) += 1.0;
        at(branch, node[e.a]) += 1.0;
      }
      if (e.b != "0") {
        at(node[e.b], branch) -= 1.0;
        at(branch, node[e.b]) -= 1.0;
      }
      at(branch, branch) -= s * e.value;
      ++branch;
    }
  }
  // Gaussian elimination with partial pivoting.
  for (std::size_t k = 0; k < size; ++k) {
    std::size_t best = k;
    for (std::size_t r = k + 1; r < size; ++r) {
      if (std::abs(at(r, k)) > std::abs(at(best, k))) {
        best = r;
      }
    }
    for (std::size_t c = 0; c < size; ++c) {
      std::swap(at(k, c), at(best, c));
    }
    std::swap(b[k], b[best]);
    for (std::size_t r = k + 1; r < size; ++r) {
      const Complex f = at(r, k) / at(k, k);
      for (std::size_t c = k; c < size; ++c) {
        at(r, c) -= f * at(k, c);
      }
      b[r] -= f * b[k];
    }
  }
  for (std::size_t r = size; r-- > 0;) {
    for (std::size_t c = r + 1; c < size; ++c) {
      b[r] -= at(r, c) * b[c];
    }
    b[r] /= at(r, r);
  }
  return 2.0 * b[node["out"]];
}

Complex ToStd(ComplexValue v) { return {v.re, v.im}; }

Complex NodalAt(bool ideal_duals, double frequency_hz) {
  static const std::vector<Element> drawn = Netlist(false);
  static const std::vector<Element> ideal = Netlist(true);
  return Nodal(ideal_duals ? ideal : drawn,
               {0.0, frequency_hz / EfmLowPassUnitFrequencyHz()});
}

double Db(double ratio) { return 20.0 * std::log10(ratio); }

// Group delay −dφ/dω at f (s), by a central difference.
double GroupDelayS(double frequency_hz) {
  constexpr double kStepHz = 10.0;
  const Complex above = ToStd(EfmLowPassResponse(frequency_hz + kStepHz));
  const Complex below = ToStd(EfmLowPassResponse(frequency_hz - kStepHz));
  return -std::arg(above / below) / (2.0 * kPi * 2.0 * kStepHz);
}

TEST(EfmLowPassTest, MatchesTheNodalAnalysisOfTheNetlist) {
  double worst_ideal = 0.0;
  double worst_drawn = 0.0;
  for (double f = 0.1e6; f <= 6.0e6; f += 0.05e6) {
    const Complex model = ToStd(EfmLowPassResponse(f));
    worst_ideal = std::max(worst_ideal, std::abs(model - NodalAt(true, f)));
    worst_drawn = std::max(worst_drawn, std::abs(model - NodalAt(false, f)));
  }
  // With the dual pairs exact, the factorisation is exact.
  EXPECT_LT(worst_ideal, 1e-12);
  // As drawn, the four-digit duals leave the type-A sections all-pass only
  // to about 10⁻⁴ (E2 note): −83 dB.
  EXPECT_LT(worst_drawn, 1e-4);
}

TEST(EfmLowPassTest, UnitFrequencyPutsMinusThreeDecibelsAtTheCorner) {
  EXPECT_NEAR(EfmLowPassUnitFrequencyHz(), 1.7302e6, 50.0);
  const double reference = std::abs(ToStd(EfmLowPassResponse(0.5e6)));
  EXPECT_NEAR(Db(std::abs(ToStd(EfmLowPassResponse(1.75e6))) / reference), -3.0,
              1e-9);
}

// IEC 60857 Amendment 2 13.1.2, relative to 0.5 MHz, with the two marginal
// departures of the drawn network recorded in the E2 note.
TEST(EfmLowPassTest, MeetsTheSection1312Table) {
  const double reference = std::abs(ToStd(EfmLowPassResponse(0.5e6)));
  const auto level = [&](double f) {
    return Db(std::abs(ToStd(EfmLowPassResponse(f))) / reference);
  };
  double lowest = 0.0;
  double highest = -1e9;
  for (double f = 0.01e6; f <= 1.6e6; f += 1e3) {
    lowest = std::min(lowest, level(f));
    highest = std::max(highest, level(f));
  }
  EXPECT_GT(lowest, -0.5);
  // Departure: the passband peaks at +0.509 dB near 1.55 MHz.
  EXPECT_NEAR(highest, 0.509, 0.002);
  EXPECT_NEAR(level(2.0e6), -26.0, 2.0);
  double stop_band = -1e9;
  for (double f = 2.3e6; f <= 40e6; f += 2e3) {
    stop_band = std::max(stop_band, level(f));
  }
  // Departure: the stop band reaches −49.6 dB (7.8 MHz).
  EXPECT_NEAR(stop_band, -49.63, 0.03);
  const double delay_reference = GroupDelayS(0.5e6);
  const std::vector<std::tuple<double, double, double>> delays = {
      {0.1e6, 0.0, 20.0},
      {0.8e6, -50.0, 20.0},
      {1.0e6, -100.0, 50.0},
      {1.2e6, -180.0, 50.0},
      {1.4e6, -350.0, 75.0}};
  for (const auto& [f, nominal_ns, tolerance_ns] : delays) {
    EXPECT_NEAR((GroupDelayS(f) - delay_reference) * 1e9, nominal_ns,
                tolerance_ns)
        << f;
  }
}

// --- The shaper. -----------------------------------------------------------

EfmSignalShaperConfig NominalShaper() { return EfmSignalShaperConfig{}; }

// H_E from the independent nodal analysis (ideal duals) and Figure 24.
Complex ReferenceShaper(Complex s) {
  const double unit = 2.0 * kPi * EfmLowPassUnitFrequencyHz();
  static const std::vector<Element> ideal = Netlist(true);
  const Complex low_pass = Nodal(ideal, s / unit);
  const double t1 = 75e-6;
  const double t2 = 5e-6;
  const double t3 = 318e-9;
  return low_pass * (s * t1 / (1.0 + (s * t1))) *
         ((1.0 + (s * t3)) / (1.0 + (s * t2)));
}

TEST(EfmShaperResponseTest, PartialFractionsReproduceTheFilters) {
  const EfmShaperResponse response(NominalShaper());
  EXPECT_EQ(response.Modes().size(), 13U);
  for (const double f : {1e3, 3e4, 4.5e5, 1.2e6, 2.2e6, 5e6}) {
    const Complex s{0.0, 2.0 * kPi * f};
    Complex sum = 0.0;
    for (const EfmShaperMode& mode : response.Modes()) {
      const Complex p = ToStd(mode.pole_per_s);
      const Complex r = ToStd(mode.residue_per_s);
      sum += r / (s - p);
      if (mode.paired) {
        sum += std::conj(r) / (s - std::conj(p));
      }
    }
    EXPECT_LT(std::abs(sum - ReferenceShaper(s)), 1e-12) << f;
  }
  // g = lim s·H_E(s) (E2 note: 1.45 × 10⁴ s⁻¹).
  const Complex far{0.0, 2.0 * kPi * 1e13};
  EXPECT_NEAR(response.HighFrequencyGainPerS(),
              (far * ReferenceShaper(far)).real(), 1e-4);
  EXPECT_NEAR(response.HighFrequencyGainPerS(), 14500.7, 0.1);
  EXPECT_NEAR(response.SlowestTimeConstantS(), 75e-6, 1e-15);
}

// low_pass_cutoff_mhz scales the low-pass in frequency and nothing else.
TEST(EfmShaperResponseTest, CutoffScalesTheLowPassInFrequency) {
  EfmSignalShaperConfig scaled;
  scaled.low_pass_cutoff_mhz = 1.757;
  const EfmShaperResponse nominal(NominalShaper());
  const EfmShaperResponse moved(scaled);
  const double ratio = 1.757 / 1.75;
  const auto low_pass = [](const EfmShaperResponse& r, double f) {
    // H_E with the Figure 24 factors divided out at frequency f.
    const Complex s{0.0, 2.0 * kPi * f};
    const double t1 = 75e-6;
    const double t2 = 5e-6;
    const double t3 = 318e-9;
    return ToStd(r.AtFrequency(f)) / ((s * t1 / (1.0 + (s * t1))) *
                                      ((1.0 + (s * t3)) / (1.0 + (s * t2))));
  };
  for (const double f : {3e5, 1.2e6, 1.75e6, 2.2e6}) {
    EXPECT_LT(std::abs(low_pass(moved, f * ratio) - low_pass(nominal, f)),
              1e-12)
        << f;
  }
  // 1.75 MHz then reads −2.553 dB re 0.5 MHz, inside the 13.1.2 tolerance's
  // −2.5 dB edge at 1.75788 MHz (scripts/audio_efm_derivations.py
  // lowpass-cutoff).
  const double level = 20.0 * std::log10(std::abs(low_pass(moved, 1.75e6)) /
                                         std::abs(low_pass(moved, 0.5e6)));
  EXPECT_NEAR(level, -2.553, 0.001);
}

// At the edges of the cutoff tolerance, the 13.1.2 point that sets each edge
// is just inside its limit: 2 MHz at −28 dB at the lower edge, 1.75 MHz at
// −2.5 dB at the upper (scripts/audio_efm_derivations.py lowpass-cutoff).
TEST(EfmShaperResponseTest, CutoffToleranceEdgesKeepTheirLimitingPoints) {
  const auto level_db = [](double cutoff_mhz, double f) {
    EfmSignalShaperConfig config;
    config.low_pass_cutoff_mhz = cutoff_mhz;
    const EfmShaperResponse r(config);
    // The low-pass alone: the Figure 24 factors divided out, as above.
    const auto low_pass = [&r](double freq) {
      const Complex s{0.0, 2.0 * kPi * freq};
      const double t1 = 75e-6;
      const double t2 = 5e-6;
      const double t3 = 318e-9;
      return ToStd(r.AtFrequency(freq)) /
             ((s * t1 / (1.0 + (s * t1))) *
              ((1.0 + (s * t3)) / (1.0 + (s * t2))));
    };
    return 20.0 * std::log10(std::abs(low_pass(f)) / std::abs(low_pass(0.5e6)));
  };
  EXPECT_NEAR(level_db(1.7497, 2.0e6), -27.9973, 0.001);
  EXPECT_NEAR(level_db(1.7496, 2.0e6), -28.0106, 0.001);
  EXPECT_NEAR(level_db(1.7578, 1.75e6), -2.5046, 0.001);
  EXPECT_NEAR(level_db(1.7579, 1.75e6), -2.4985, 0.001);
  // The nominal network's 2 MHz point is only 0.04 dB inside its limit.
  EXPECT_NEAR(level_db(1.75, 2.0e6), -27.957, 0.001);
}

TEST(EfmShaperResponseTest, RejectsCoincidentTimeConstants) {
  EfmSignalShaperConfig config;
  config.high_pass_t1_us = 5.0;
  config.pre_emphasis_t2_us = 5.0;
  EXPECT_THROW(EfmShaperResponse{config}, std::invalid_argument);
}

// Gives fixed runs in chunks.
class VectorRunSource final : public IEfmRunSource {
 public:
  VectorRunSource(std::vector<EfmRun> runs, std::size_t chunk)
      : runs_(std::move(runs)), chunk_(chunk) {}
  bool ReadRuns(std::vector<EfmRun>* runs) override {
    runs->clear();
    while (next_ < runs_.size() && runs->size() < chunk_) {
      runs->push_back(runs_[next_++]);
    }
    return !runs->empty();
  }

 private:
  std::vector<EfmRun> runs_;
  std::size_t chunk_;
  std::size_t next_ = 0;
};

// Runs of alternating level from bit 0, repeating `pattern` (an even number
// of t-values, so the level pattern repeats) `repeats` times.
std::vector<EfmRun> Repeated(const std::vector<int>& pattern, int repeats) {
  std::vector<EfmRun> runs;
  std::int64_t bit = 0;
  std::int8_t level = 1;
  for (int r = 0; r < repeats; ++r) {
    for (const int t : pattern) {
      runs.push_back({.start_bit = bit, .length_bits = t, .level = level});
      bit += t;
      level = static_cast<std::int8_t>(-level);
    }
  }
  return runs;
}

// Time of grid position `position`, in channel bits after bit 0.
double BitsAt(std::int64_t position,
              const EfmGrid& grid = EfmGridFor(NtscTiming())) {
  return static_cast<double>(position - grid.origin) /
         static_cast<double>(grid.per_bit);
}

// The periodic steady state of e for NRZ `pattern` (period P bits) at time
// `bits`, as a Fourier series with H_E from the reference: the g/s term of
// H_E is summed in closed form, g·(I(t) − mean I), I = ∫(u − ū), and the
// remainder H_E − g/s, which falls as 1/f², harmonic by harmonic.
class PeriodicReference {
 public:
  PeriodicReference(const std::vector<int>& pattern, double gain, int harmonics)
      : gain_(gain) {
    double level = 1.0;
    double bit = 0.0;
    for (const int t : pattern) {
      edges_.push_back({bit, level});
      bit += t;
      level = -level;
    }
    period_ = bit;
    double sum = 0.0;
    for (std::size_t i = 0; i < edges_.size(); ++i) {
      const double end = i + 1 < edges_.size() ? edges_[i + 1].first : period_;
      sum += edges_[i].second * (end - edges_[i].first);
    }
    mean_ = sum / period_;
    // Mean of I over the period, from I's piecewise-linear form.
    double integral = 0.0;
    double area = 0.0;
    for (std::size_t i = 0; i < edges_.size(); ++i) {
      const double end = i + 1 < edges_.size() ? edges_[i + 1].first : period_;
      const double length = end - edges_[i].first;
      const double slope = edges_[i].second - mean_;
      area += (integral * length) + (0.5 * slope * length * length);
      integral += slope * length;
    }
    mean_integral_ = area / period_;
    const double bit_s = 1.0 / static_cast<double>(kEfmChannelBitRateHz);
    for (int k = 1; k <= harmonics; ++k) {
      const double omega = 2.0 * kPi * k / (period_ * bit_s);
      // U_k = (1/P)·Σ level·∫ e^{−jωt} over each run.
      Complex u = 0.0;
      for (std::size_t i = 0; i < edges_.size(); ++i) {
        const double a = edges_[i].first * bit_s;
        const double b =
            (i + 1 < edges_.size() ? edges_[i + 1].first : period_) * bit_s;
        u += edges_[i].second *
             (std::exp(Complex(0.0, -omega * a)) -
              std::exp(Complex(0.0, -omega * b))) /
             Complex(0.0, omega);
      }
      u /= period_ * bit_s;
      const Complex s{0.0, omega};
      terms_.push_back({omega, u * (ReferenceShaper(s) - (gain_ / s))});
    }
  }

  [[nodiscard]] double At(double bits) const {
    const double bit_s = 1.0 / static_cast<double>(kEfmChannelBitRateHz);
    const double phase = bits - (std::floor(bits / period_) * period_);
    double integral = 0.0;
    for (std::size_t i = 0; i < edges_.size(); ++i) {
      const double end = i + 1 < edges_.size() ? edges_[i + 1].first : period_;
      const double slope = edges_[i].second - mean_;
      if (phase < end) {
        integral += slope * (phase - edges_[i].first);
        break;
      }
      integral += slope * (end - edges_[i].first);
    }
    double value = gain_ * (integral - mean_integral_) * bit_s;
    const double t = phase * bit_s;
    for (const auto& [omega, coefficient] : terms_) {
      value += 2.0 * (coefficient * std::exp(Complex(0.0, omega * t))).real();
    }
    return value;
  }

 private:
  double gain_;
  std::vector<std::pair<double, double>> edges_;
  double period_ = 0.0;
  double mean_ = 0.0;
  double mean_integral_ = 0.0;
  std::vector<std::pair<double, Complex>> terms_;
};

// Renders `samples` Fm samples from sample 0 in blocks of `block`, for a run
// from `first_frame` of `timing`'s standard.
EfmSignalBlock RenderAll(const EfmShaperResponse& response,
                         std::vector<EfmRun> runs, std::int64_t samples,
                         std::int64_t block, std::size_t chunk = 64,
                         const StandardTiming& timing = NtscTiming(),
                         std::int64_t first_frame = 0) {
  VectorRunSource source(std::move(runs), chunk);
  EfmSignalShaper shaper(response, timing, first_frame, &source);
  EfmSignalBlock all;
  EfmSignalBlock part;
  for (std::int64_t first = 0; first < samples; first += block) {
    shaper.Render(first, std::min(block, samples - first), &part);
    all.value.insert(all.value.end(), part.value.begin(), part.value.end());
    all.slope_per_s.insert(all.slope_per_s.end(), part.slope_per_s.begin(),
                           part.slope_per_s.end());
    all.transitions.insert(all.transitions.end(), part.transitions.begin(),
                           part.transitions.end());
  }
  shaper.Finish();
  return all;
}

TEST(EfmSignalShaperTest, AnIsolatedStepGivesTheStepResponse) {
  const EfmShaperResponse response(NominalShaper());
  const std::int64_t samples = 400'000;  // 4.7 ms
  const EfmSignalBlock out = RenderAll(
      response, {{.start_bit = 0, .length_bits = 1'000'000, .level = 1}},
      samples, 4096);
  // Bit 0 lies 0.8 of the way through interval 3 (19/5 samples after 0H).
  ASSERT_EQ(out.transitions.size(), 1U);
  EXPECT_EQ(out.transitions[0].interval, 3);
  EXPECT_NEAR(out.transitions[0].fraction, 0.8, 1e-15);
  EXPECT_EQ(out.transitions[0].value, 0.0);
  EXPECT_EQ(out.transitions[0].slope_before_per_s, 0.0);
  EXPECT_NEAR(out.transitions[0].slope_after_per_s,
              response.HighFrequencyGainPerS(), 1e-9);
  // e(t) = Σ w·Re(r·(e^{pt} − 1)/p) after the step.
  double worst = 0.0;
  for (std::int64_t n = 0; n < samples; n += 997) {
    const double t = (static_cast<double>(n) - 3.8) / kModellingRateHz;
    Complex expected = 0.0;
    if (t > 0.0) {
      for (const EfmShaperMode& mode : response.Modes()) {
        const Complex p = ToStd(mode.pole_per_s);
        const Complex r = ToStd(mode.residue_per_s);
        expected += (mode.paired ? 2.0 : 1.0) *
                    (r * (std::exp(p * t) - 1.0) / p).real();
      }
    }
    worst = std::max(worst, std::abs(out.value[static_cast<std::size_t>(n)] -
                                     expected.real()));
  }
  // Rounding: the modes' terms, up to 14 times |e|, cancel to H(0) = 0.
  EXPECT_LT(worst, 1e-12);
  // The high-pass returns e to 0: after 4.7 ms (63 t₁), to rounding.
  EXPECT_LT(std::abs(out.value.back()), 1e-12);
}

void ExpectPeriodicSteadyState(const std::vector<int>& pattern, int harmonics,
                               double tolerance,
                               const StandardTiming& timing = NtscTiming()) {
  const EfmShaperResponse response(NominalShaper());
  const EfmGrid grid = EfmGridFor(timing);
  // Fm samples per channel bit: NTSC 75 000/3773, PAL 709 379/28 812.
  const double samples_per_bit =
      static_cast<double>(grid.per_bit) / static_cast<double>(grid.per_sample);
  int period_bits = 0;
  for (const int t : pattern) {
    period_bits += t;
  }
  // 45 t₁ of warm-up, then one period checked.
  const int repeats = 2 + static_cast<int>(45.0 * 75e-6 * 4321800.0 /
                                           static_cast<double>(period_bits));
  const auto samples = static_cast<std::int64_t>(
      (static_cast<double>(repeats) * period_bits * samples_per_bit));
  const EfmSignalBlock out = RenderAll(response, Repeated(pattern, repeats),
                                       samples, 4096, 64, timing);
  const PeriodicReference reference(pattern, response.HighFrequencyGainPerS(),
                                    harmonics);
  const std::int64_t check_from =
      samples - static_cast<std::int64_t>(2.0 * period_bits * samples_per_bit);
  double worst = 0.0;
  const std::int64_t stride =
      std::max<std::int64_t>(1, (samples - check_from) / 1500);
  for (std::int64_t n = check_from; n < samples - 100; n += stride) {
    const double bits = BitsAt(grid.per_sample * n, grid);
    worst = std::max(worst, std::abs(out.value[static_cast<std::size_t>(n)] -
                                     reference.At(bits)));
  }
  EXPECT_LT(worst, tolerance);
}

TEST(EfmSignalShaperTest, PeriodicT3T11PatternMatchesItsFourierSeries) {
  ExpectPeriodicSteadyState({3, 11}, 20000, 1e-10);
}

// The series' remainder falls as h₂/f² harmonic by harmonic, so with 40 000
// harmonics of a 40-run pattern (about 15 kHz apart) its truncation is about
// 2 × 10⁻⁸; the shaper itself is exact to rounding (the T3/T11 test).
TEST(EfmSignalShaperTest, LongRandomRunMatchesItsFourierSeries) {
  std::mt19937 generator(1234);
  std::uniform_int_distribution<int> run(3, 11);
  std::vector<int> pattern(40);
  for (int& t : pattern) {
    t = run(generator);
  }
  ExpectPeriodicSteadyState(pattern, 40000, 5e-8);
}

TEST(EfmSignalShaperTest, OutputDoesNotDependOnTheSplit) {
  const EfmShaperResponse response(NominalShaper());
  std::mt19937 generator(99);
  std::uniform_int_distribution<int> run(3, 11);
  std::vector<int> pattern(5000);
  for (int& t : pattern) {
    t = run(generator);
  }
  const std::vector<EfmRun> runs = Repeated(pattern, 1);
  const EfmSignalBlock whole =
      RenderAll(response, runs, 200'000, 200'000, 5000);
  for (const auto& [block, chunk] :
       std::vector<std::pair<std::int64_t, std::size_t>>{
           {1, 1}, {7, 3}, {4096, 64}}) {
    const EfmSignalBlock split =
        RenderAll(response, runs, 200'000, block, chunk);
    EXPECT_EQ(split.value, whole.value) << block;
    EXPECT_EQ(split.slope_per_s, whole.slope_per_s) << block;
    ASSERT_EQ(split.transitions.size(), whole.transitions.size());
    for (std::size_t i = 0; i < whole.transitions.size(); ++i) {
      EXPECT_EQ(split.transitions[i].interval, whole.transitions[i].interval);
      EXPECT_EQ(split.transitions[i].value, whole.transitions[i].value);
      EXPECT_EQ(split.transitions[i].slope_after_per_s,
                whole.transitions[i].slope_after_per_s);
    }
  }
}

TEST(EfmSignalShaperTest, TransitionsCarryTheKink) {
  const EfmShaperResponse response(NominalShaper());
  const EfmSignalBlock out =
      RenderAll(response, Repeated({3, 5, 11, 4}, 40), 20'000, 333);
  ASSERT_GT(out.transitions.size(), 100U);
  for (std::size_t i = 1; i + 1 < out.transitions.size(); ++i) {
    const EfmTransition& t = out.transitions[i];
    EXPECT_GT(t.fraction, 0.0);
    EXPECT_LE(t.fraction, 1.0);
    EXPECT_GT(t.interval, out.transitions[i - 1].interval);
    // e′ jumps by g·Δu, |Δu| = 2 inside a stretch.
    EXPECT_NEAR(std::abs(t.slope_after_per_s - t.slope_before_per_s),
                2.0 * response.HighFrequencyGainPerS(), 1e-6);
  }
  // Level 0 after the last run: the final change is by g·1.
  EXPECT_NEAR(std::abs(out.transitions.back().slope_after_per_s -
                       out.transitions.back().slope_before_per_s),
              response.HighFrequencyGainPerS(), 1e-6);
}

// --- PAL (E2 note, PAL): the same filters on the PAL event grid. ---------

// IEC 60856 Amendment 2 Figures 24 and 25 equal IEC 60857 Amendment 2
// Figures 23 and 24, so the PAL defaults give the NTSC response exactly.
TEST(EfmSignalShaperTest, PalResponseIsTheNtscResponse) {
  const LaserVisionValues& pal = LaserVisionValuesFor(VideoStandard::kPal);
  const EfmSignalShaperConfig config{
      .high_pass_t1_us = pal.efm_high_pass_t1_us,
      .pre_emphasis_t2_us = pal.efm_pre_emphasis_t2_us,
      .pre_emphasis_t3_ns = pal.efm_pre_emphasis_t3_ns,
      .low_pass_cutoff_mhz = pal.efm_low_pass_cutoff_mhz};
  const EfmShaperResponse pal_response(config);
  const EfmShaperResponse ntsc_response(NominalShaper());
  EXPECT_EQ(pal_response.HighFrequencyGainPerS(),
            ntsc_response.HighFrequencyGainPerS());
  EXPECT_EQ(pal_response.SlowestTimeConstantS(),
            ntsc_response.SlowestTimeConstantS());
  ASSERT_EQ(pal_response.Modes().size(), ntsc_response.Modes().size());
  for (double f = 1e3; f < 3e6; f *= 1.1) {
    const Complex a = ToStd(pal_response.AtFrequency(f));
    const Complex b = ToStd(ntsc_response.AtFrequency(f));
    EXPECT_EQ(a, b) << f;
  }
}

// Bit 0 lies 3 Fm samples after 0H on the PAL grid (M·o = 6 × ½), at the
// end of interval 2; the step response follows at PAL's Fm.
TEST(EfmSignalShaperTest, PalStepGivesTheStepResponse) {
  const EfmShaperResponse response(NominalShaper());
  const double rate_hz = PalTiming().modelling_rate_hz_value;
  const std::int64_t samples = 400'000;
  const EfmSignalBlock out = RenderAll(
      response, {{.start_bit = 0, .length_bits = 1'000'000, .level = 1}},
      samples, 4096, 64, PalTiming());
  ASSERT_EQ(out.transitions.size(), 1U);
  EXPECT_EQ(out.transitions[0].interval, 2);
  EXPECT_EQ(out.transitions[0].fraction, 1.0);
  EXPECT_NEAR(out.transitions[0].slope_after_per_s,
              response.HighFrequencyGainPerS(), 1e-9);
  double worst = 0.0;
  for (std::int64_t n = 0; n < samples; n += 997) {
    const double t = (static_cast<double>(n) - 3.0) / rate_hz;
    double expected = 0.0;
    if (t > 0.0) {
      for (const EfmShaperMode& mode : response.Modes()) {
        const Complex p = ToStd(mode.pole_per_s);
        const Complex r = ToStd(mode.residue_per_s);
        expected += (mode.paired ? 2.0 : 1.0) *
                    (r * (std::exp(p * t) - 1.0) / p).real();
      }
    }
    worst = std::max(
        worst, std::abs(out.value[static_cast<std::size_t>(n)] - expected));
  }
  EXPECT_LT(worst, 1e-12);
}

// The modal propagation is exact on the PAL grid: the periodic steady state
// matches its Fourier series as on NTSC.
TEST(EfmSignalShaperTest, PalPeriodicPatternMatchesItsFourierSeries) {
  ExpectPeriodicSteadyState({3, 11}, 20000, 1e-10, PalTiming());
  std::mt19937 generator(1234);
  std::uniform_int_distribution<int> run(3, 11);
  std::vector<int> pattern(40);
  for (int& t : pattern) {
    t = run(generator);
  }
  ExpectPeriodicSteadyState(pattern, 40000, 5e-8, PalTiming());
}

TEST(EfmSignalShaperTest, PalOutputDoesNotDependOnTheSplit) {
  const EfmShaperResponse response(NominalShaper());
  std::mt19937 generator(99);
  std::uniform_int_distribution<int> run(3, 11);
  std::vector<int> pattern(5000);
  for (int& t : pattern) {
    t = run(generator);
  }
  const std::vector<EfmRun> runs = Repeated(pattern, 1);
  const EfmSignalBlock whole =
      RenderAll(response, runs, 200'000, 200'000, 5000, PalTiming());
  for (const auto& [block, chunk] :
       std::vector<std::pair<std::int64_t, std::size_t>>{
           {1, 1}, {7, 3}, {4096, 64}}) {
    const EfmSignalBlock split =
        RenderAll(response, runs, 200'000, block, chunk, PalTiming());
    EXPECT_EQ(split.value, whole.value) << block;
    EXPECT_EQ(split.slope_per_s, whole.slope_per_s) << block;
    ASSERT_EQ(split.transitions.size(), whole.transitions.size());
  }
}

// int64 headroom: a frame is exactly 172 872 bits and 4 256 274 Fm samples,
// so the same runs from the last frame of the longest run give the same
// output, bit for bit, as from frame 0.
TEST(EfmSignalShaperTest, PalRunFromTheLongestRunsLastFrameIsExact) {
  const EfmShaperResponse response(NominalShaper());
  std::vector<EfmRun> runs = Repeated({3, 7, 11, 4, 5, 9}, 300);
  const EfmSignalBlock at_start =
      RenderAll(response, runs, 50'000, 4096, 64, PalTiming());
  const std::int64_t last_frame = kMaximumRunFrames - 1;
  for (EfmRun& run : runs) {
    run.start_bit += 172'872 * last_frame;
  }
  const EfmSignalBlock at_end =
      RenderAll(response, runs, 50'000, 4096, 64, PalTiming(), last_frame);
  EXPECT_EQ(at_end.value, at_start.value);
  EXPECT_EQ(at_end.slope_per_s, at_start.slope_per_s);
  ASSERT_EQ(at_end.transitions.size(), at_start.transitions.size());
  for (std::size_t i = 0; i < at_start.transitions.size(); ++i) {
    EXPECT_EQ(at_end.transitions[i].interval, at_start.transitions[i].interval);
    EXPECT_EQ(at_end.transitions[i].fraction, at_start.transitions[i].fraction);
  }
}

}  // namespace
}  // namespace ld_creator
