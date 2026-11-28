/*
 * File:        efm_low_pass.cpp
 * Module:      efm_signal_shaper
 * Purpose:     The EFM recorder low-pass of IEC 60857 Amendment 2 Figure 23
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/efm_signal_shaper/efm_low_pass.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>

#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

namespace {

// IEC 60857-1986 Amendment 2 Figure 23: the recommended part values,
// normalised to 1 Ω and ω = 1 (capacitors in F, inductors in H).
constexpr double kC1 = 0.7436;
constexpr double kC2 = 0.1272;
constexpr double kC3 = 1.5438;
constexpr double kC4 = 0.3534;
constexpr double kC5 = 1.3275;
constexpr double kC6 = 0.8921;
constexpr double kC7 = 0.2969;
constexpr double kC8 = 15.201;
constexpr double kL1 = 1.3817;
constexpr double kL2 = 1.3645;
constexpr double kL3 = 0.7020;
constexpr double kL4 = 15.201;
constexpr double kR1 = 0.0575;
constexpr double kR2 = 0.0575;
constexpr double kR3 = 8.266;

// The type-A all-pass sections: the bridge capacitor (C9, C11, C13, C15)
// and the whole centre-tapped coil (T1–T4). Their duals C10 … C16 and
// L5 … L8 equal T and C to the table's four digits.
struct TypeASection {
  double bridge_f;
  double coil_h;
};
constexpr std::array<TypeASection, 4> kTypeASections = {{
    {.bridge_f = 1.2480, .coil_h = 17.4938},  // C9, T1
    {.bridge_f = 1.2598, .coil_h = 8.7065},   // C11, T2
    {.bridge_f = 1.2668, .coil_h = 4.2967},   // C13, T3
    {.bridge_f = 1.2761, .coil_h = 2.4248},   // C15, T4
}};

// The type-B all-pass sections: the bridge L9∥C17 and L11∥C20. Their arms
// (C18 = C19 = L9/2, C21 = C22 = L11/2) and shunts (L10 = L9/4 + C17,
// L12 = L11/4 + C20) follow the constant-resistance relations to four
// digits.
struct TypeBSection {
  double bridge_h;
  double bridge_f;
};
constexpr std::array<TypeBSection, 2> kTypeBSections = {{
    {.bridge_h = 1.5116, .bridge_f = 0.9335},  // L9, C17
    {.bridge_h = 0.9584, .bridge_f = 1.1887},  // L11, C20
}};

// IEC 60857-1986 Amendment 2 13.1.2: −3 dB at F_c = 1.75 MHz, relative to
// the response at 0.5 MHz.
constexpr double kCornerFrequencyHz = 1.75e6;
constexpr double kReferenceFrequencyHz = 0.5e6;
constexpr double kCornerLevelDb = -3.0;
// The unit frequency is bracketed within ±10 % of F_c (E2 note: 1.7302 MHz)
// and bisected until the bracket is at the resolution of a double.
constexpr double kUnitBracket = 0.1;
constexpr int kBisectionSteps = 200;
constexpr double kLn10 = 2.302585092994046;
constexpr double kDecibelsPerLog = 20.0;

// The front pencil: 9 states, x = (v_in, v_b, v_c, v_d, v_e, i_L1 … i_L4).
constexpr std::size_t kFrontStates = 9;
constexpr std::size_t kOutputState = 4;  // v_e
using FrontMatrix = std::array<double, kFrontStates * kFrontStates>;

struct FrontPencil {
  FrontMatrix m{};
  FrontMatrix a{};
  std::array<double, kFrontStates> b{};
};

// Kirchhoff's laws for the front section between a 1 Ω source (input 1 V)
// and the 1 Ω presented by the all-pass cascade:
//   nodes in … e:  M_C·v′ = (currents into the node)
//   inductors:     L·i′ = (voltage across)
// Node m (R1, R2, R3) holds no state: v_m = (G1·v_d + G2·v_e − i_L4)/(G1 + G2),
// and L4 sees v_m − R3·i_L4.
const FrontPencil& Front() {
  static const FrontPencil pencil = [] {
    FrontPencil built;
    const auto at = [](FrontMatrix* matrix, std::size_t row,
                       std::size_t column) -> double& {
      return (*matrix)[(row * kFrontStates) + column];
    };
    // Node indices; i_L1 … i_L4 follow at kInductor + k.
    enum : std::size_t { kIn, kB, kC, kD, kE, kInductor };
    const auto capacitor = [&](std::size_t node, std::size_t other,
                               double farads, bool grounded) {
      at(&built.m, node, node) += farads;
      if (!grounded) {
        at(&built.m, other, other) += farads;
        at(&built.m, node, other) -= farads;
        at(&built.m, other, node) -= farads;
      }
    };
    capacitor(kIn, kIn, kC1, true);
    capacitor(kIn, kB, kC2, false);
    capacitor(kB, kB, kC3, true);
    capacitor(kB, kC, kC4, false);
    capacitor(kC, kC, kC5, true);
    capacitor(kC, kD, kC6, false);
    capacitor(kD, kD, kC7, true);
    capacitor(kD, kE, kC8, false);
    const std::array<double, 4> inductors = {kL1, kL2, kL3, kL4};
    for (std::size_t k = 0; k < inductors.size(); ++k) {
      at(&built.m, kInductor + k, kInductor + k) = inductors[k];
    }
    const double g1 = 1.0 / kR1;
    const double g2 = 1.0 / kR2;
    const double gm = g1 + g2;
    // Node in: (1 − v_in)/1 − i_L1.
    at(&built.a, kIn, kIn) = -1.0;
    at(&built.a, kIn, kInductor) = -1.0;
    built.b[kIn] = 1.0;
    // Nodes b, c: i_L(k−1) − i_Lk.
    at(&built.a, kB, kInductor) = 1.0;
    at(&built.a, kB, kInductor + 1) = -1.0;
    at(&built.a, kC, kInductor + 1) = 1.0;
    at(&built.a, kC, kInductor + 2) = -1.0;
    // Node d: i_L3 − G1·(v_d − v_m).
    at(&built.a, kD, kInductor + 2) = 1.0;
    at(&built.a, kD, kD) = -(g1 - (g1 * g1 / gm));
    at(&built.a, kD, kE) = g1 * g2 / gm;
    at(&built.a, kD, kInductor + 3) = -g1 / gm;
    // Node e: G2·(v_m − v_e) − v_e/1.
    at(&built.a, kE, kD) = g2 * g1 / gm;
    at(&built.a, kE, kE) = (g2 * g2 / gm) - g2 - 1.0;
    at(&built.a, kE, kInductor + 3) = -g2 / gm;
    // L1–L3: the voltage across each.
    at(&built.a, kInductor, kIn) = 1.0;
    at(&built.a, kInductor, kB) = -1.0;
    at(&built.a, kInductor + 1, kB) = 1.0;
    at(&built.a, kInductor + 1, kC) = -1.0;
    at(&built.a, kInductor + 2, kC) = 1.0;
    at(&built.a, kInductor + 2, kD) = -1.0;
    // L4: v_m − R3·i_L4.
    at(&built.a, kInductor + 3, kD) = g1 / gm;
    at(&built.a, kInductor + 3, kE) = g2 / gm;
    at(&built.a, kInductor + 3, kInductor + 3) = -(1.0 / gm) - kR3;
    return built;
  }();
  return pencil;
}

// Solves X from (s·M − A)·X = R for `columns` right-hand sides (row-major
// n × columns), by Gaussian elimination with partial pivoting on |·|², in a
// fixed order so every host rounds alike.
std::vector<ComplexValue> SolvePencil(ComplexValue s, const FrontPencil& pencil,
                                      std::vector<ComplexValue> rhs,
                                      std::size_t columns) {
  constexpr std::size_t n = kFrontStates;
  std::array<ComplexValue, n * n> matrix{};
  for (std::size_t row = 0; row < n; ++row) {
    for (std::size_t column = 0; column < n; ++column) {
      const std::size_t index = (row * n) + column;
      matrix[index] = (pencil.m[index] * s) -
                      ComplexValue{.re = pencil.a[index], .im = 0.0};
    }
  }
  const auto norm = [](ComplexValue value) {
    return (value.re * value.re) + (value.im * value.im);
  };
  for (std::size_t pivot = 0; pivot < n; ++pivot) {
    std::size_t best = pivot;
    for (std::size_t row = pivot + 1; row < n; ++row) {
      if (norm(matrix[(row * n) + pivot]) > norm(matrix[(best * n) + pivot])) {
        best = row;
      }
    }
    if (best != pivot) {
      for (std::size_t column = 0; column < n; ++column) {
        std::swap(matrix[(pivot * n) + column], matrix[(best * n) + column]);
      }
      for (std::size_t column = 0; column < columns; ++column) {
        std::swap(rhs[(pivot * columns) + column],
                  rhs[(best * columns) + column]);
      }
    }
    const ComplexValue diagonal = matrix[(pivot * n) + pivot];
    for (std::size_t row = pivot + 1; row < n; ++row) {
      const ComplexValue factor = matrix[(row * n) + pivot] / diagonal;
      for (std::size_t column = pivot; column < n; ++column) {
        matrix[(row * n) + column] = matrix[(row * n) + column] -
                                     (factor * matrix[(pivot * n) + column]);
      }
      for (std::size_t column = 0; column < columns; ++column) {
        rhs[(row * columns) + column] =
            rhs[(row * columns) + column] -
            (factor * rhs[(pivot * columns) + column]);
      }
    }
  }
  for (std::size_t row = n; row-- > 0;) {
    for (std::size_t column = 0; column < columns; ++column) {
      ComplexValue sum = rhs[(row * columns) + column];
      for (std::size_t k = row + 1; k < n; ++k) {
        sum = sum - (matrix[(row * n) + k] * rhs[(k * columns) + column]);
      }
      rhs[(row * columns) + column] = sum / matrix[(row * n) + row];
    }
  }
  return rhs;
}

// The front's transfer function, 2·v_e for a 1 V source (0 dB in the
// passband of a doubly terminated network).
ComplexValue FrontResponse(ComplexValue s) {
  const FrontPencil& pencil = Front();
  std::vector<ComplexValue> rhs(kFrontStates);
  for (std::size_t row = 0; row < kFrontStates; ++row) {
    rhs[row] = {.re = pencil.b[row], .im = 0.0};
  }
  const std::vector<ComplexValue> x = SolvePencil(s, pencil, rhs, 1);
  return 2.0 * x[kOutputState];
}

// d/ds ln det(s·M − A) = trace((s·M − A)⁻¹·M).
ComplexValue LogDeterminantSlope(ComplexValue s) {
  const FrontPencil& pencil = Front();
  std::vector<ComplexValue> rhs(kFrontStates * kFrontStates);
  for (std::size_t index = 0; index < rhs.size(); ++index) {
    rhs[index] = {.re = pencil.m[index], .im = 0.0};
  }
  const std::vector<ComplexValue> y =
      SolvePencil(s, pencil, std::move(rhs), kFrontStates);
  ComplexValue trace{};
  for (std::size_t index = 0; index < kFrontStates; ++index) {
    trace = trace + y[(index * kFrontStates) + index];
  }
  return trace;
}

// The type-A and type-B lattice arms (efm_low_pass.h).
ComplexValue TypeAArm(const TypeASection& section, ComplexValue s) {
  const ComplexValue one{.re = 1.0, .im = 0.0};
  return (0.5 * section.coil_h * s) /
         (one + (section.coil_h * section.bridge_f * (s * s)));
}

double TypeBQuadratic(const TypeBSection& section) {
  return (0.5 * section.bridge_h * section.bridge_h) +
         (2.0 * section.bridge_h * section.bridge_f);
}

ComplexValue TypeBArm(const TypeBSection& section, ComplexValue s) {
  const ComplexValue two{.re = 2.0, .im = 0.0};
  return (section.bridge_h * s) / (two + (TypeBQuadratic(section) * (s * s)));
}

ComplexValue AllPass(ComplexValue arm) {
  const ComplexValue one{.re = 1.0, .im = 0.0};
  return (one - arm) / (one + arm);
}

// The roots of a·s² + b·s + c with b² < 4ac: −b/2a ± j·√(4ac − b²)/2a; the
// one with positive imaginary part.
ComplexValue UpperRoot(double a, double b, double c) {
  const double discriminant = (4.0 * a * c) - (b * b);
  if (!(discriminant > 0.0)) {
    throw std::logic_error("efm_low_pass: an all-pass section is not complex");
  }
  return {.re = -b / (2.0 * a), .im = std::sqrt(discriminant) / (2.0 * a)};
}

// Aberth–Ehrlich: the nine roots of det(s·M − A) together. Starting points
// on a circle of radius 0.7 about −0.4 (the poles lie within |s| < 1.1),
// rotated off the real axis so that no two are conjugate; the iteration
// converges cubically for simple roots.
constexpr int kAberthIterations = 500;
constexpr double kAberthTolerance = 1e-15;
constexpr double kStartCentre = -0.4;
constexpr double kStartRadius = 0.7;
constexpr double kStartRotationTurns = 0.0613;
// A root this close to the real axis (relative to its magnitude) is the
// real pole of the odd-order ladder.
constexpr double kRealRootTolerance = 1e-9;
constexpr int kPolishSteps = 3;

std::vector<ComplexValue> FrontPoles() {
  std::vector<ComplexValue> roots(kFrontStates);
  for (std::size_t k = 0; k < kFrontStates; ++k) {
    const SinCosValue rotation = SinCosTurns(
        (static_cast<double>(k) / static_cast<double>(kFrontStates)) +
        kStartRotationTurns);
    roots[k] = {.re = kStartCentre + (kStartRadius * rotation.cos),
                .im = kStartRadius * rotation.sin};
  }
  const ComplexValue one{.re = 1.0, .im = 0.0};
  for (int iteration = 0; iteration < kAberthIterations; ++iteration) {
    double largest_step = 0.0;
    for (std::size_t k = 0; k < kFrontStates; ++k) {
      const ComplexValue newton = one / LogDeterminantSlope(roots[k]);
      ComplexValue repulsion{};
      for (std::size_t j = 0; j < kFrontStates; ++j) {
        if (j != k) {
          repulsion = repulsion + (one / (roots[k] - roots[j]));
        }
      }
      const ComplexValue step = newton / (one - (newton * repulsion));
      roots[k] = roots[k] - step;
      largest_step = std::max(largest_step, Magnitude(step));
    }
    if (largest_step < kAberthTolerance) {
      break;
    }
  }
  // Keep the real root and the upper member of each pair, polished.
  std::vector<ComplexValue> kept;
  for (ComplexValue root : roots) {
    if (std::abs(root.im) <= kRealRootTolerance * Magnitude(root)) {
      root.im = 0.0;
      for (int step = 0; step < kPolishSteps; ++step) {
        root.re -= (one / LogDeterminantSlope(root)).re;
      }
      kept.push_back(root);
    } else if (root.im > 0.0) {
      for (int step = 0; step < kPolishSteps; ++step) {
        root = root - (one / LogDeterminantSlope(root));
      }
      kept.push_back(root);
    }
  }
  constexpr std::size_t kFrontDistinct = (kFrontStates + 1) / 2;
  if (kept.size() != kFrontDistinct) {
    throw std::logic_error("efm_low_pass: the front's poles did not separate");
  }
  std::sort(kept.begin(), kept.end(),
            [](ComplexValue a, ComplexValue b) { return a.im < b.im; });
  return kept;
}

}  // namespace

ComplexValue EfmLowPassNormalisedResponse(ComplexValue s) {
  ComplexValue response = FrontResponse(s);
  for (const TypeASection& section : kTypeASections) {
    response = response * AllPass(TypeAArm(section, s));
  }
  for (const TypeBSection& section : kTypeBSections) {
    response = response * AllPass(TypeBArm(section, s));
  }
  return response;
}

double EfmLowPassUnitFrequencyHz() {
  static const double unit_hz = [] {
    const double target = PortableExp(kCornerLevelDb * kLn10 / kDecibelsPerLog);
    const auto ratio = [](double unit) {
      const double corner = Magnitude(EfmLowPassNormalisedResponse(
          {.re = 0.0, .im = kCornerFrequencyHz / unit}));
      const double reference = Magnitude(EfmLowPassNormalisedResponse(
          {.re = 0.0, .im = kReferenceFrequencyHz / unit}));
      return corner / reference;
    };
    // A higher unit frequency moves the corner up, so the ratio rises.
    double low = (1.0 - kUnitBracket) * kCornerFrequencyHz;
    double high = (1.0 + kUnitBracket) * kCornerFrequencyHz;
    for (int step = 0; step < kBisectionSteps; ++step) {
      const double middle = 0.5 * (low + high);
      if (middle <= low || middle >= high) {
        break;
      }
      (ratio(middle) < target ? low : high) = middle;
    }
    return 0.5 * (low + high);
  }();
  return unit_hz;
}

ComplexValue EfmLowPassResponse(double frequency_hz) {
  return EfmLowPassNormalisedResponse(
      {.re = 0.0, .im = frequency_hz / EfmLowPassUnitFrequencyHz()});
}

const std::vector<ComplexValue>& EfmLowPassNormalisedPoles() {
  static const std::vector<ComplexValue> poles = [] {
    std::vector<ComplexValue> all = FrontPoles();
    for (const TypeASection& section : kTypeASections) {
      // 1 + s·T/2 + s²·T·C = 0.
      all.push_back(UpperRoot(section.coil_h * section.bridge_f,
                              0.5 * section.coil_h, 1.0));
    }
    for (const TypeBSection& section : kTypeBSections) {
      // 2 + s·L + s²·K = 0.
      all.push_back(UpperRoot(TypeBQuadratic(section), section.bridge_h, 2.0));
    }
    return all;
  }();
  return poles;
}

}  // namespace ld_creator
