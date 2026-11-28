/*
 * File:        hermitian_eigen.cpp
 * Module:      dsp
 * Purpose:     Low-rank factors and eigen-decomposition of Hermitian matrices
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/dsp/hermitian_eigen.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace ld_creator {

namespace {

// Sweep limit: Jacobi converges quadratically, in well under this.
constexpr int kMaximumSweeps = 60;
// Convergence: off-diagonal Frobenius norm against the matrix's.
constexpr double kOffDiagonalTolerance = 1e-15;
// Least squared norm the tolerance is taken against, so that a zero matrix
// stops at once: tiny, but above the smallest normal double (2.2e-308).
constexpr double kNormFloor = 1e-300;

double SquaredMagnitude(ComplexValue a) {
  return (a.re * a.re) + (a.im * a.im);
}

}  // namespace

HermitianEigenSystem HermitianEigen(HermitianMatrix matrix) {
  const std::size_t n = matrix.size;
  std::vector<ComplexValue> vectors(n * n);
  for (std::size_t i = 0; i < n; ++i) {
    vectors[(i * n) + i] = {.re = 1.0, .im = 0.0};
  }
  double total = 0.0;
  for (const ComplexValue& value : matrix.values) {
    total += SquaredMagnitude(value);
  }
  const double floor = kOffDiagonalTolerance * kOffDiagonalTolerance *
                       std::max(total, kNormFloor);
  for (int sweep = 0; sweep < kMaximumSweeps; ++sweep) {
    // Squared off-diagonal norm: each |a_pq|² above the diagonal counts
    // twice, once for its conjugate below.
    double off = 0.0;
    for (std::size_t p = 0; p < n; ++p) {
      for (std::size_t q = p + 1; q < n; ++q) {
        off += 2.0 * SquaredMagnitude(matrix.At(p, q));
      }
    }
    if (off <= floor) {
      break;
    }
    for (std::size_t p = 0; p < n; ++p) {
      for (std::size_t q = p + 1; q < n; ++q) {
        const ComplexValue apq = matrix.At(p, q);
        const double r = std::sqrt(SquaredMagnitude(apq));
        if (r == 0.0) {
          continue;
        }
        // e^{iα} = a_pq/|a_pq|; the phase diag(1, e^{−iα}) makes a_pq real.
        const ComplexValue phase{.re = apq.re / r, .im = apq.im / r};
        const ComplexValue unphase = Conjugate(phase);
        const double a = matrix.At(p, p).re;
        const double b = matrix.At(q, q).re;
        const double theta = (b - a) / (2.0 * r);
        const double t =
            theta == 0.0
                ? 1.0
                : (theta > 0.0 ? 1.0 : -1.0) /
                      (std::abs(theta) + std::sqrt((theta * theta) + 1.0));
        const double c = 1.0 / std::sqrt((t * t) + 1.0);
        const double s = t * c;
        // U = diag(1, e^{−iα})·[[c, s], [−s, c]]: column p ← c·p − s·e^{−iα}·q,
        // column q ← s·p + c·e^{−iα}·q; rows follow as the conjugates.
        for (std::size_t k = 0; k < n; ++k) {
          if (k == p || k == q) {
            continue;
          }
          const ComplexValue akp = matrix.At(k, p);
          const ComplexValue akq_turned = unphase * matrix.At(k, q);
          const ComplexValue new_p = (c * akp) - (s * akq_turned);
          const ComplexValue new_q = (s * akp) + (c * akq_turned);
          matrix.At(k, p) = new_p;
          matrix.At(p, k) = Conjugate(new_p);
          matrix.At(k, q) = new_q;
          matrix.At(q, k) = Conjugate(new_q);
        }
        matrix.At(p, p) = {.re = a - (t * r), .im = 0.0};
        matrix.At(q, q) = {.re = b + (t * r), .im = 0.0};
        matrix.At(p, q) = {};
        matrix.At(q, p) = {};
        for (std::size_t k = 0; k < n; ++k) {
          const ComplexValue vkp = vectors[(k * n) + p];
          const ComplexValue vkq_turned = unphase * vectors[(k * n) + q];
          vectors[(k * n) + p] = (c * vkp) - (s * vkq_turned);
          vectors[(k * n) + q] = (s * vkp) + (c * vkq_turned);
        }
      }
    }
  }
  std::vector<std::size_t> order(n);
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::stable_sort(order.begin(), order.end(),
                   [&matrix](std::size_t left, std::size_t right) {
                     return matrix.At(left, left).re >
                            matrix.At(right, right).re;
                   });
  HermitianEigenSystem system;
  for (const std::size_t j : order) {
    system.values.push_back(matrix.At(j, j).re);
    std::vector<ComplexValue> vector(n);
    for (std::size_t k = 0; k < n; ++k) {
      vector[k] = vectors[(k * n) + j];
    }
    system.vectors.push_back(std::move(vector));
  }
  return system;
}

std::vector<std::vector<ComplexValue>> PivotedCholesky(
    const HermitianMatrix& matrix, double relative_tolerance) {
  const std::size_t n = matrix.size;
  std::vector<double> diagonal(n);
  double largest = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    diagonal[i] = matrix.At(i, i).re;
    largest = std::max(largest, diagonal[i]);
  }
  std::vector<std::vector<ComplexValue>> columns;
  const double stop = relative_tolerance * largest;
  while (columns.size() < n) {
    std::size_t pivot = 0;
    for (std::size_t i = 1; i < n; ++i) {
      if (diagonal[i] > diagonal[pivot]) {
        pivot = i;
      }
    }
    if (!(diagonal[pivot] > stop)) {
      break;
    }
    const double root = std::sqrt(diagonal[pivot]);
    std::vector<ComplexValue> column(n);
    for (std::size_t i = 0; i < n; ++i) {
      ComplexValue value = matrix.At(i, pivot);
      for (const std::vector<ComplexValue>& previous : columns) {
        value = value - (previous[i] * Conjugate(previous[pivot]));
      }
      column[i] = {.re = value.re / root, .im = value.im / root};
    }
    for (std::size_t i = 0; i < n; ++i) {
      diagonal[i] -= SquaredMagnitude(column[i]);
    }
    diagonal[pivot] = 0.0;
    columns.push_back(std::move(column));
  }
  return columns;
}

std::vector<std::vector<ComplexValue>> LeadingFactors(
    const std::vector<std::vector<ComplexValue>>& factor,
    double relative_floor) {
  if (factor.empty()) {
    return {};
  }
  const std::size_t rank = factor.size();
  const std::size_t n = factor.front().size();
  // S = CᴴC: S_ab = Σ_i conj(c_a[i])·c_b[i].
  HermitianMatrix small(rank);
  for (std::size_t a = 0; a < rank; ++a) {
    for (std::size_t b = a; b < rank; ++b) {
      ComplexValue sum;
      for (std::size_t i = 0; i < n; ++i) {
        sum = sum + (Conjugate(factor[a][i]) * factor[b][i]);
      }
      small.At(a, b) = sum;
      small.At(b, a) = Conjugate(sum);
    }
    small.At(a, a).im = 0.0;
  }
  const HermitianEigenSystem system = HermitianEigen(std::move(small));
  if (system.values.empty() || !(system.values.front() > 0.0)) {
    throw std::runtime_error("LeadingFactors: the matrix has no positive part");
  }
  const double floor = relative_floor * system.values.front();
  std::vector<std::vector<ComplexValue>> leading;
  for (std::size_t j = 0; j < rank && system.values[j] >= floor; ++j) {
    std::vector<ComplexValue> mode(n);
    for (std::size_t i = 0; i < n; ++i) {
      ComplexValue sum;
      for (std::size_t a = 0; a < rank; ++a) {
        sum = sum + (factor[a][i] * system.vectors[j][a]);
      }
      mode[i] = sum;
    }
    leading.push_back(std::move(mode));
  }
  return leading;
}

}  // namespace ld_creator
