/*
 * File:        test_hermitian_eigen.cpp
 * Module:      tests
 * Purpose:     Unit tests for the Hermitian eigen-decomposition and factors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <vector>

#include "ld_creator/dsp/hermitian_eigen.h"

namespace ld_creator {
namespace {

// A fixed pseudo-random Hermitian matrix: entries from a linear
// congruential sequence, so the test is deterministic.
HermitianMatrix MakeMatrix(std::size_t n, unsigned int seed) {
  unsigned int state = seed;
  const auto next = [&state] {
    state = (state * 1103515245U) + 12345U;
    return (static_cast<double>((state >> 8U) & 0xFFFFU) / 65535.0) - 0.5;
  };
  HermitianMatrix matrix(n);
  for (std::size_t r = 0; r < n; ++r) {
    matrix.At(r, r) = {.re = next(), .im = 0.0};
    for (std::size_t c = r + 1; c < n; ++c) {
      const ComplexValue value{.re = next(), .im = next()};
      matrix.At(r, c) = value;
      matrix.At(c, r) = Conjugate(value);
    }
  }
  return matrix;
}

TEST(HermitianEigenTest, DecompositionRebuildsTheMatrix) {
  const std::size_t n = 9;
  const HermitianMatrix matrix = MakeMatrix(n, 7);
  const HermitianEigenSystem system = HermitianEigen(matrix);
  ASSERT_EQ(system.values.size(), n);
  for (std::size_t j = 1; j < n; ++j) {
    EXPECT_GE(system.values[j - 1], system.values[j]);
  }
  for (std::size_t r = 0; r < n; ++r) {
    for (std::size_t c = 0; c < n; ++c) {
      ComplexValue sum;
      ComplexValue inner;
      for (std::size_t j = 0; j < n; ++j) {
        sum = sum + (system.values[j] *
                     (system.vectors[j][r] * Conjugate(system.vectors[j][c])));
        // Orthonormality: Σ_k conj(v_r[k])·v_c[k].
        inner =
            inner + (Conjugate(system.vectors[r][j]) * system.vectors[c][j]);
      }
      EXPECT_NEAR(sum.re, matrix.At(r, c).re, 1e-13);
      EXPECT_NEAR(sum.im, matrix.At(r, c).im, 1e-13);
      EXPECT_NEAR(inner.re, r == c ? 1.0 : 0.0, 1e-13);
      EXPECT_NEAR(inner.im, 0.0, 1e-13);
    }
  }
}

TEST(HermitianEigenTest, PivotedCholeskyFactorsALowRankMatrix) {
  // A = Σ of three outer products: rank 3, positive semi-definite.
  const std::size_t n = 12;
  HermitianMatrix generators = MakeMatrix(n, 3);
  HermitianMatrix matrix(n);
  for (std::size_t g = 0; g < 3; ++g) {
    for (std::size_t r = 0; r < n; ++r) {
      for (std::size_t c = 0; c < n; ++c) {
        matrix.At(r, c) = matrix.At(r, c) + (generators.At(g, r) *
                                             Conjugate(generators.At(g, c)));
      }
    }
  }
  const std::vector<std::vector<ComplexValue>> factor =
      PivotedCholesky(matrix, 1e-14);
  EXPECT_EQ(factor.size(), 3U);
  const std::vector<std::vector<ComplexValue>> leading =
      LeadingFactors(factor, 0.0);
  ASSERT_EQ(leading.size(), 3U);
  for (std::size_t r = 0; r < n; ++r) {
    for (std::size_t c = 0; c < n; ++c) {
      ComplexValue from_factor;
      ComplexValue from_leading;
      for (std::size_t j = 0; j < 3; ++j) {
        from_factor = from_factor + (factor[j][r] * Conjugate(factor[j][c]));
        from_leading =
            from_leading + (leading[j][r] * Conjugate(leading[j][c]));
      }
      EXPECT_NEAR(from_factor.re, matrix.At(r, c).re, 1e-13);
      EXPECT_NEAR(from_factor.im, matrix.At(r, c).im, 1e-13);
      EXPECT_NEAR(from_leading.re, matrix.At(r, c).re, 1e-13);
      EXPECT_NEAR(from_leading.im, matrix.At(r, c).im, 1e-13);
    }
  }
  // The leading factors are the eigenvectors scaled by √λ: orthogonal.
  for (std::size_t a = 0; a < 3; ++a) {
    for (std::size_t b = a + 1; b < 3; ++b) {
      ComplexValue inner;
      for (std::size_t i = 0; i < n; ++i) {
        inner = inner + (Conjugate(leading[a][i]) * leading[b][i]);
      }
      EXPECT_NEAR(inner.re, 0.0, 1e-12);
      EXPECT_NEAR(inner.im, 0.0, 1e-12);
    }
  }
}

}  // namespace
}  // namespace ld_creator
