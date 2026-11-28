// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Simon Inns
//
// Development probe: evaluates ld-creator's S11 readout at arbitrary
// parameters for scripts/compare_bouwhuis.py (validation plan Task 2.4).
// Not part of the build; compiled against build/libld_creator_core.a by that
// script. Reads one command per line on stdin and writes one line per
// command:
//
//   transfer NA RIM FOCUS_M RTILT TTILT F...      linear H(ν): re im per F
//   wavefront NA FOCUS_M RTILT TTILT ALONG ACROSS  W(η) in metres
//   train NA RIM WIDTH_M WALLRUN_M PHASE FOCUS_M RTILT TTILT DUTY
//         NTRACKS OFFSET_M... F...                 mean fund min max |I2|
//   check NA RIM WIDTH_M WALLRUN_M PHASE F        model's own 50 % response
//
// `train` reads a train of duty DUTY, the same and in phase on every track
// at the given offsets, through the model's PhasePitPupilField (Incident,
// Diffracted, WallTransfer, FloorContrast, IncidentPower) with this
// program's own pupil quadrature; at DUTY = 0.5 it must reproduce
// PhasePitPeriodicResponse (`check`).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/readout_optics.h"

using namespace ld_creator;

namespace {

struct Rule {
  std::vector<double> x;
  std::vector<double> w;
};

Rule GaussLegendre(int n) {
  Rule rule;
  for (int i = 1; i <= n; ++i) {
    double z = std::cos(std::numbers::pi * (i - 0.25) / (n + 0.5));
    double dp = 0.0;
    for (int it = 0; it < 100; ++it) {
      double p0 = 1.0;
      double p1 = z;
      for (int k = 2; k <= n; ++k) {
        const double p2 = ((2.0 * k - 1.0) * z * p1 - (k - 1.0) * p0) / k;
        p0 = p1;
        p1 = p2;
      }
      dp = n * (z * p1 - p0) / (z * z - 1.0);
      const double dz = p1 / dp;
      z -= dz;
      if (std::abs(dz) < 1e-16) {
        break;
      }
    }
    rule.x.push_back(z);
    rule.w.push_back(2.0 / ((1.0 - z * z) * dp * dp));
  }
  return rule;
}

ComplexValue Mul(ComplexValue a, ComplexValue b) {
  return {.re = a.re * b.re - a.im * b.im, .im = a.re * b.im + a.im * b.re};
}

struct Train {
  double mean;
  double fundamental;
  double minimum;
  double maximum;
  double second;
};

Train ReadTrain(const PhasePitPupilField& field, double frequency_per_m,
                double duty) {
  const double nu = frequency_per_m / field.UnitPerM();
  const int top = static_cast<int>(std::ceil(2.0 / nu)) - 1;
  std::vector<double> breaks = {-1.0, 1.0};
  for (int m = -top; m <= top; ++m) {
    for (const double side : {-1.0, 1.0}) {
      const double b = m * nu + side;
      if (b > -1.0 && b < 1.0) {
        breaks.push_back(b);
      }
    }
  }
  std::sort(breaks.begin(), breaks.end());
  breaks.erase(std::unique(breaks.begin(), breaks.end(),
                           [](double a, double b) { return b - a < 1e-12; }),
               breaks.end());
  const std::size_t count = 2 * static_cast<std::size_t>(top) + 1;
  // p(x) = 1 on [0, D·L): a₀ = D, a_m = (1 − e^{−2πimD})/(2πim).
  std::vector<ComplexValue> coefficient(count);
  for (std::size_t index = 0; index < count; ++index) {
    const int m = static_cast<int>(index) - top;
    ComplexValue a;
    if (m == 0) {
      a = {.re = duty, .im = 0.0};
    } else {
      const double t = 2.0 * std::numbers::pi * m * duty;
      // (1 − cos t + i sin t)/(2πim) = (sin t − i(1 − cos t))/(2πm)
      a = {.re = std::sin(t) / (2.0 * std::numbers::pi * m),
           .im = -(1.0 - std::cos(t)) / (2.0 * std::numbers::pi * m)};
    }
    coefficient[index] = Mul(Mul(field.FloorContrast(), a), field.WallTransfer(m * nu));
  }
  const Rule along_rule = GaussLegendre(24);
  const Rule across_rule = GaussLegendre(96);
  std::vector<ComplexValue> diffracted(field.TrackCount());
  std::vector<ComplexValue> amplitude(count);
  std::vector<ComplexValue> harmonics(count);
  for (std::size_t panel = 0; panel + 1 < breaks.size(); ++panel) {
    const double a = breaks[panel];
    const double b = breaks[panel + 1];
    for (std::size_t i = 0; i < along_rule.x.size(); ++i) {
      const double theta = std::numbers::pi * (along_rule.x[i] + 1.0) / 2.0;
      const double xa = a + (b - a) * (1.0 - std::cos(theta)) / 2.0;
      const double wa = along_rule.w[i] * (std::numbers::pi / 2.0) * (b - a) / 2.0 *
                        std::sin(theta);
      const double half = std::sqrt(std::max(0.0, 1.0 - xa * xa));
      for (std::size_t j = 0; j < across_rule.x.size(); ++j) {
        const double t = across_rule.x[j] * std::numbers::pi / 2.0;
        const double xc = half * std::sin(t);
        const double weight = wa * across_rule.w[j] * (std::numbers::pi / 2.0) * half *
                              std::cos(t);
        for (std::size_t index = 0; index < count; ++index) {
          const int m = static_cast<int>(index) - top;
          ComplexValue sum;
          if (coefficient[index].re != 0.0 || coefficient[index].im != 0.0) {
            field.Diffracted(xa, xc, m * nu, diffracted.data());
            for (const ComplexValue& value : diffracted) {
              sum = {.re = sum.re + value.re, .im = sum.im + value.im};
            }
          }
          amplitude[index] = Mul(coefficient[index], sum);
        }
        const ComplexValue incident = field.Incident(xa, xc);
        amplitude[top].re += incident.re;
        amplitude[top].im += incident.im;
        for (std::size_t n = 0; n < count; ++n) {
          double re = 0.0;
          double im = 0.0;
          for (std::size_t m = n; m < count; ++m) {
            const ComplexValue p = amplitude[m];
            const ComplexValue q = amplitude[m - n];
            re += p.re * q.re + p.im * q.im;
            im += p.im * q.re - p.re * q.im;
          }
          harmonics[n].re += weight * re;
          harmonics[n].im += weight * im;
        }
      }
    }
  }
  const double norm = 1.0 / field.IncidentPower();
  for (ComplexValue& value : harmonics) {
    value.re *= norm;
    value.im *= norm;
  }
  Train train{};
  train.mean = harmonics[0].re;
  train.fundamental = count > 1 ? 2.0 * std::hypot(harmonics[1].re, harmonics[1].im) : 0.0;
  train.second = count > 2 ? 2.0 * std::hypot(harmonics[2].re, harmonics[2].im) : 0.0;
  train.minimum = std::numeric_limits<double>::infinity();
  train.maximum = -std::numeric_limits<double>::infinity();
  for (int j = 0; j < 4096; ++j) {
    double level = harmonics[0].re;
    for (std::size_t n = 1; n < count; ++n) {
      const double turn = 2.0 * std::numbers::pi * static_cast<double>(n * j) / 4096.0;
      level += 2.0 * (harmonics[n].re * std::cos(turn) - harmonics[n].im * std::sin(turn));
    }
    train.minimum = std::min(train.minimum, level);
    train.maximum = std::max(train.maximum, level);
  }
  return train;
}

}  // namespace

int main() {
  std::cout.precision(12);
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string command;
    in >> command;
    if (command == "transfer") {
      double na, rim, focus, rtilt, ttilt;
      in >> na >> rim >> focus >> rtilt >> ttilt;
      const ReadoutTransferModel model(
          na, rim, std::nullopt,
          {.focus_error_m = focus, .radial_tilt_rad = rtilt, .tangential_tilt_rad = ttilt});
      double f;
      while (in >> f) {
        const ComplexValue h = model(f);
        std::cout << h.re << ' ' << h.im << ' ';
      }
      std::cout << '\n';
    } else if (command == "wavefront") {
      double na, focus, rtilt, ttilt, along, across;
      in >> na >> focus >> rtilt >> ttilt >> along >> across;
      const PupilAberration w(
          na, {.focus_error_m = focus, .radial_tilt_rad = rtilt, .tangential_tilt_rad = ttilt});
      std::cout << w(along, across) << '\n';
    } else if (command == "train" || command == "check") {
      double na, rim, width, run, phase, focus = 0, rtilt = 0, ttilt = 0, duty = 0.5;
      in >> na >> rim >> width >> run >> phase;
      std::vector<double> offsets = {0.0};
      if (command == "train") {
        int tracks;
        in >> focus >> rtilt >> ttilt >> duty >> tracks;
        offsets.assign(tracks, 0.0);
        for (double& offset : offsets) {
          in >> offset;
        }
      }
      const PhasePitOptics optics{
          .numerical_aperture = na,
          .rim_intensity = rim,
          .pit = {.width_m = width, .wall_run_m = run, .floor_phase_rad = phase},
          .aberration = {.focus_error_m = focus, .radial_tilt_rad = rtilt,
                         .tangential_tilt_rad = ttilt}};
      const PhasePitPupilField field(optics, offsets);
      double f;
      while (in >> f) {
        if (command == "check") {
          const PhasePitTrainResponse r = PhasePitPeriodicResponse(field, f);
          const double second =
              r.harmonics.size() > 2 ? 2.0 * std::hypot(r.harmonics[2].re, r.harmonics[2].im) : 0.0;
          std::cout << r.mean << ' ' << r.Fundamental() << ' ' << r.minimum << ' ' << r.maximum
                    << ' ' << second << ' ';
        } else {
          const Train t = ReadTrain(field, f, duty);
          std::cout << t.mean << ' ' << t.fundamental << ' ' << t.minimum << ' ' << t.maximum
                    << ' ' << t.second << ' ';
        }
      }
      std::cout << '\n';
    } else if (!command.empty()) {
      std::cout << "error unknown command " << command << '\n';
    }
    std::cout.flush();
  }
  return 0;
}
