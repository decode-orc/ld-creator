/*
 * File:        hermitian_eigen.h
 * Module:      dsp
 * Purpose:     Low-rank factors and eigen-decomposition of Hermitian matrices
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <vector>

#include "ld_creator/dsp/complex_value.h"

namespace ld_creator {

// A dense complex matrix that is Hermitian, A = Aᴴ, stored in full, row
// major. Only the caller keeps it Hermitian.
struct HermitianMatrix {
  std::size_t size = 0;
  std::vector<ComplexValue> values;  // size × size

  explicit HermitianMatrix(std::size_t n) : size(n), values(n * n) {}
  ComplexValue& At(std::size_t row, std::size_t column) {
    return values[(row * size) + column];
  }
  [[nodiscard]] ComplexValue At(std::size_t row, std::size_t column) const {
    return values[(row * size) + column];
  }
};

// Eigenvalues in descending order with their unit eigenvectors:
// A·vectors[j] = values[j]·vectors[j].
struct HermitianEigenSystem {
  std::vector<double> values;
  std::vector<std::vector<ComplexValue>> vectors;
};

// The eigen-decomposition of a Hermitian matrix by the cyclic Jacobi
// method: each rotation first turns a_pq real with a phase on column q, then
// zeroes it with the real rotation tan φ = sgn θ/(|θ| + √(θ² + 1)),
// θ = (a_qq − a_pp)/(2|a_pq|) (Rutishauser's form, as in Golub & Van Loan
// §8.5). Sweeps stop when the off-diagonal Frobenius norm is below 1e-15 of
// the matrix's. Only + − × ÷ and std::sqrt (correctly rounded) in a fixed
// order, so the result is the same on every host. Ties in the eigenvalues
// keep their diagonal order. O(n³) per sweep; about ten sweeps.
HermitianEigenSystem HermitianEigen(HermitianMatrix matrix);

// A low-rank factor of a Hermitian positive semi-definite matrix by
// Cholesky factorisation with diagonal pivoting: columns c_k with
// A ≈ Σ_k c_k·c_kᴴ. Each step takes the largest remaining diagonal (the
// first, on a tie) and stops once it is at most `relative_tolerance` times
// A's largest diagonal; the residual is then positive semi-definite with
// its diagonal below that bound. Deterministic, as HermitianEigen. O(n·r²)
// for rank r.
std::vector<std::vector<ComplexValue>> PivotedCholesky(
    const HermitianMatrix& matrix, double relative_tolerance);

// The leading eigenpairs of A ≈ C·Cᴴ from its factor C (columns c_k of
// length n): the eigenvectors u_j of the small matrix CᴴC give A's
// eigenvectors C·u_j/√λ_j with the same eigenvalues λ_j. Returns
// L_j = C·u_j, so that A ≈ Σ_j L_j·L_jᴴ and |L_j|² = λ_j, for every j
// with λ_j ≥ relative_floor·λ₁, largest first. O(n·r² + r³).
std::vector<std::vector<ComplexValue>> LeadingFactors(
    const std::vector<std::vector<ComplexValue>>& factor,
    double relative_floor);

}  // namespace ld_creator
