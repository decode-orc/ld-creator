/*
 * File:        readout_inverse.cpp
 * Module:      reference_demod
 * Purpose:     Inverse of the disc readout and of the capture filter
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "readout_inverse.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "numeric.h"

namespace reference_demod {
namespace {

// --- Quadrature ------------------------------------------------------------

// Gauss-Kronrod 7-15 nodes and weights on [-1, 1] (QUADPACK's QK15).
constexpr std::array<double, 8> kKronrodNodes = {
    0.991455371120812639206854697526329, 0.949107912342758524526189684047851,
    0.864864423359769072789712788640926, 0.741531185599394439863864773280788,
    0.586087235467691130294144845693013, 0.405845151377397166906606412076961,
    0.207784955007898467600689403773245, 0.000000000000000000000000000000000};
constexpr std::array<double, 8> kKronrodWeights = {
    0.022935322010529224963732008058970, 0.063092092629978553290700663189204,
    0.104790010322250183839876322541518, 0.140653259715525918745189590510238,
    0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
    0.204432940075298892414161999234649, 0.209482141084727828012999174891714};
// The node pairs either side of the centre (the centre is the last entry).
constexpr std::size_t kKronrodPairs = 7;
// The Gauss 7-point weights at the odd Kronrod nodes (1, 3, 5, 7 above).
constexpr std::array<double, 4> kGaussWeights = {
    0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
    0.381830050505118944950369775488975, 0.417959183673469387755102040816327};
// The accuracy asked of each integral (as rf_analysis.readout_transfer asks
// of scipy's quad), and the deepest bisection.
constexpr double kAbsoluteTolerance = 1e-14;
constexpr double kRelativeTolerance = 1e-12;
constexpr int kMaxDepth = 40;

struct Estimate {
  double kronrod;
  double error;
};

template <typename F>
Estimate GaussKronrod(const F& f, double a, double b) {
  const double centre = 0.5 * (a + b);
  const double half = 0.5 * (b - a);
  const double fc = f(centre);
  double kronrod = fc * kKronrodWeights[kKronrodPairs];
  double gauss = fc * kGaussWeights[3];
  for (std::size_t i = 0; i < kKronrodPairs; ++i) {
    const double dx = half * kKronrodNodes[i];
    const double sum = f(centre - dx) + f(centre + dx);
    kronrod += kKronrodWeights[i] * sum;
    if (i % 2 == 1) {
      gauss += kGaussWeights[i / 2] * sum;
    }
  }
  return {kronrod * half, std::abs((kronrod - gauss) * half)};
}

template <typename F>
double Adaptive(const F& f, double a, double b, double tolerance, int depth) {
  const Estimate whole = GaussKronrod(f, a, b);
  if (whole.error <= tolerance || depth >= kMaxDepth) {
    return whole.kronrod;
  }
  const double mid = 0.5 * (a + b);
  return Adaptive(f, a, mid, 0.5 * tolerance, depth + 1) +
         Adaptive(f, mid, b, 0.5 * tolerance, depth + 1);
}

template <typename F>
double Integrate(const F& f, double a, double b) {
  const double rough = GaussKronrod(f, a, b).kronrod;
  const double tolerance =
      std::max(kAbsoluteTolerance, kRelativeTolerance * std::abs(rough));
  return Adaptive(f, a, b, tolerance, 0);
}

// --- The DomesdayDuplicator's capture chain (register S13) -------------------

// Register S13.filter_fit: the effective component values the fit of the
// netlist's ladder to the measured board finds, to 4 significant figures.
constexpr double kC403 = 268.1e-12;
constexpr double kL401 = 622.7e-9;
constexpr double kC404 = 58.48e-12;
constexpr double kC405 = 444.0e-12;
constexpr double kL402 = 566.4e-9;
constexpr double kC406 = 64.30e-12;
constexpr double kC407 = 396.7e-12;
// Register S13.filter_topology: the ladder's source resistor.
constexpr double kR410Ohm = 47.0;
// The first-order input sections: the coupling's time constant, and the
// amplifier's gain network (1 + 1500/(200 + 1/(s·100 nF)))/8.5.
constexpr double kCouplingTimeConstantS = 50e-6;
constexpr double kFeedbackOhm = 1500.0;
constexpr double kGainOhm = 200.0;
constexpr double kGainCapacitanceF = 100e-9;
constexpr double kAmplifierGain = 8.5;
// Register S13.amplifier_bandwidth: the OPA690's closed-loop pole.
constexpr double kAmplifierPoleHz = 250e6 / kAmplifierGain;

Complex Parallel(Complex a, Complex b) { return a * b / (a + b); }

Complex Ladder(double f) {
  const Complex s(0.0, 2.0 * std::numbers::pi * f);
  const Complex z7 = 1.0 / (s * kC407);
  const Complex zbc = Parallel(s * kL402, 1.0 / (s * kC406));
  const Complex zb = Parallel(1.0 / (s * kC405), zbc + z7);
  const Complex zab = Parallel(s * kL401, 1.0 / (s * kC404));
  const Complex za = Parallel(1.0 / (s * kC403), zab + zb);
  const Complex va = za / (kR410Ohm + za);
  return va * zb / (zab + zb) * z7 / (zbc + z7);
}

Complex FirstOrder(double f) {
  const Complex s(0.0, 2.0 * std::numbers::pi * f);
  const Complex coupling =
      s * kCouplingTimeConstantS / (1.0 + s * kCouplingTimeConstantS);
  const Complex amplifier =
      (1.0 + kFeedbackOhm / (kGainOhm + 1.0 / (s * kGainCapacitanceF))) /
      kAmplifierGain;
  return coupling * amplifier;
}

// --- The resolved project's text -------------------------------------------

std::vector<std::string_view> Lines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.push_back(text.substr(start));
      break;
    }
    lines.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

bool IsBlank(std::string_view line) {
  return std::all_of(line.begin(), line.end(), IsSpace);
}

// `key: value` with value one run of non-blank characters to the line's end.
std::optional<std::string> ValueAfter(std::string_view rest,
                                      std::string_view key) {
  if (rest.substr(0, key.size()) != key) {
    return std::nullopt;
  }
  rest.remove_prefix(key.size());
  if (rest.substr(0, 2) != ": ") {
    return std::nullopt;
  }
  rest.remove_prefix(2);
  if (rest.empty() || std::any_of(rest.begin(), rest.end(), IsSpace)) {
    return std::nullopt;
  }
  return std::string(rest);
}

double Number(const std::optional<std::string>& value, std::string_view key) {
  if (!value) {
    throw std::runtime_error("resolved project: no '" + std::string(key) + "'");
  }
  try {
    std::size_t used = 0;
    const double v = std::stod(*value, &used);
    if (used != value->size()) {
      throw std::invalid_argument("trailing text");
    }
    return v;
  } catch (const std::exception&) {
    throw std::runtime_error("resolved project: '" + std::string(key) +
                             "' is not a number: " + *value);
  }
}

}  // namespace

double ReadoutTransfer(double nu, double rim_intensity) {
  nu = std::abs(nu);
  if (nu >= 2.0) {
    return 0.0;
  }
  const double beta = -std::log(rim_intensity);
  const auto chord = [nu, beta](double x) {
    const double half =
        std::min(std::sqrt(std::max(0.0, 1.0 - x * x)),
                 std::sqrt(std::max(0.0, 1.0 - (x - nu) * (x - nu))));
    const double along = std::exp(-0.5 * beta * (x * x + (x - nu) * (x - nu)));
    if (beta == 0.0) {
      return along * 2.0 * half;
    }
    return along * std::sqrt(std::numbers::pi / beta) *
           std::erf(std::sqrt(beta) * half);
  };
  // The chord's half-width changes form at x = ν/2.
  const double left = Integrate(chord, nu - 1.0, 0.5 * nu);
  const double right = Integrate(chord, 0.5 * nu, 1.0);
  const double power = beta == 0.0
                           ? std::numbers::pi
                           : std::numbers::pi * (-std::expm1(-beta)) / beta;
  return (left + right) / power;
}

Complex CaptureResponse(double f) {
  if (f == 0.0) {
    return 0.0;  // AC-coupled
  }
  return FirstOrder(f) * Ladder(f) / (1.0 + Complex(0.0, f / kAmplifierPoleHz));
}

Complex CaptureResponseUndone(double f) {
  return CaptureResponse(std::clamp(f, -kFitBandHighHz, kFitBandHighHz));
}

std::optional<std::string> IndentedKey(std::string_view text,
                                       std::string_view key) {
  const std::vector<std::string_view> lines = Lines(text);
  for (std::size_t i = 0; i < lines.size(); ++i) {
    std::string_view line = lines[i];
    const std::size_t indent =
        std::find_if_not(line.begin(), line.end(), IsSpace) - line.begin();
    // Leading white space, or (as a multi-line `^\s+` matches) a blank line
    // before.
    if (indent == 0 && (i == 0 || !IsBlank(lines[i - 1]))) {
      continue;
    }
    line.remove_prefix(indent);
    if (auto value = ValueAfter(line, key)) {
      if (value->size() >= 2 && value->front() == '"' && value->back() == '"') {
        return value->substr(1, value->size() - 2);
      }
      std::string& v = *value;
      v.erase(0, v.find_first_not_of('"'));
      v.erase(v.find_last_not_of('"') + 1);
      return v;
    }
  }
  return std::nullopt;
}

std::optional<std::string> BlockKey(std::string_view text,
                                    std::string_view block,
                                    std::string_view key) {
  const std::vector<std::string_view> lines = Lines(text);
  const std::string header = std::string(block) + ":";
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (lines[i] != header) {
      continue;
    }
    for (std::size_t j = i + 1; j < lines.size(); ++j) {
      const std::string_view line = lines[j];
      if (line.substr(0, 2) != "  ") {
        break;
      }
      if (line.size() > 2 && !IsSpace(line[2])) {
        if (auto value = ValueAfter(line.substr(2), key)) {
          return value;
        }
      }
    }
  }
  return std::nullopt;
}

ReadoutInverse::ReadoutInverse(std::string_view project_text,
                               const Standard& standard)
    : frame_period_s_(standard.frame_period_s) {
  format_ = IndentedKey(project_text, "format").value_or("");
  // Millimetres and micrometres to metres.
  constexpr double kMetresPerMm = 1e-3;
  constexpr double kMetresPerUm = 1e-6;
  radius_m_ =
      Number(IndentedKey(project_text, "start_radius_mm"), "start_radius_mm") *
      kMetresPerMm;
  pitch_m_ =
      Number(IndentedKey(project_text, "track_pitch_um"), "track_pitch_um") *
      kMetresPerUm;
  numerical_aperture_ = Number(IndentedKey(project_text, "numerical_aperture"),
                               "numerical_aperture");
  const double rim =
      Number(IndentedKey(project_text, "rim_intensity"), "rim_intensity");
  if (const auto velocity = IndentedKey(project_text, "linear_velocity_m_s")) {
    velocity_m_s_ = Number(velocity, "linear_velocity_m_s");
  }
  // H on ν = 0 … 2 in steps of 1/2000.
  constexpr std::size_t kTransferPoints = 4001;
  nu_ = Linspace(0.0, 2.0, kTransferPoints);
  h_.resize(nu_.size());
  for (std::size_t i = 0; i < nu_.size(); ++i) {
    h_[i] = ReadoutTransfer(nu_[i], rim);
  }
  capture_ = BlockKey(project_text, "rf_capture", "profile") ==
             std::optional<std::string>("domesday_duplicator");
}

double ReadoutInverse::Speed(double t) const {
  if (format_ == "clv") {
    if (!velocity_m_s_) {
      throw std::runtime_error(
          "resolved project: CLV without 'linear_velocity_m_s'");
    }
    return *velocity_m_s_;
  }
  // CAV: one revolution a frame, the radius growing one pitch a revolution.
  const double r = radius_m_ + pitch_m_ * t / frame_period_s_;
  return 2.0 * std::numbers::pi * r / frame_period_s_;
}

std::vector<Complex> ReadoutInverse::Gain(std::span<const double> frequencies,
                                          double t) const {
  const double speed = Speed(t);
  std::vector<Complex> g(frequencies.size());
  for (std::size_t i = 0; i < frequencies.size(); ++i) {
    const double f = frequencies[i];
    const double nu =
        std::abs(f) / speed * kReadoutWavelengthM / numerical_aperture_;
    const double h = Interp(nu, nu_, h_, h_.front(), 0.0);
    if (h < kMinTransfer) {
      g[i] = 0.0;
      continue;
    }
    g[i] = 1.0 / h;
    if (capture_ && f != 0.0) {
      g[i] /= CaptureResponseUndone(f);
    }
  }
  return g;
}

}  // namespace reference_demod
