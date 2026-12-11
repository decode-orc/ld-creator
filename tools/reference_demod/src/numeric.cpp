/*
 * File:        numeric.cpp
 * Module:      reference_demod
 * Purpose:     Grids, interpolation and medians as NumPy defines them
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "numeric.h"

#include <algorithm>
#include <stdexcept>

namespace reference_demod {

std::vector<double> Linspace(double start, double stop, std::size_t count) {
  std::vector<double> out(count);
  if (count == 0) {
    return out;
  }
  if (count == 1) {
    out[0] = start;
    return out;
  }
  const double step = (stop - start) / static_cast<double>(count - 1);
  for (std::size_t i = 0; i < count; ++i) {
    out[i] = static_cast<double>(i) * step + start;
  }
  out[count - 1] = stop;
  return out;
}

double Interp(double x, std::span<const double> xp, std::span<const double> fp,
              double left, double right) {
  if (xp.empty() || xp.size() != fp.size()) {
    throw std::invalid_argument("Interp: tables differ in size or are empty");
  }
  const std::size_t last = xp.size() - 1;
  if (x < xp[0]) {
    return left;
  }
  if (x > xp[last]) {
    return right;
  }
  if (x == xp[last]) {
    return fp[last];
  }
  // xp[j] <= x < xp[j + 1].
  const auto it = std::upper_bound(xp.begin(), xp.end(), x);
  const std::size_t j = static_cast<std::size_t>(it - xp.begin()) - 1;
  const double slope = (fp[j + 1] - fp[j]) / (xp[j + 1] - xp[j]);
  return slope * (x - xp[j]) + fp[j];
}

double Interp(double x, std::span<const double> xp,
              std::span<const double> fp) {
  if (fp.empty()) {
    throw std::invalid_argument("Interp: empty table");
  }
  return Interp(x, xp, fp, fp.front(), fp.back());
}

std::vector<double> RfftFrequencies(std::size_t n, double rate_hz) {
  const double val = 1.0 / (static_cast<double>(n) * (1.0 / rate_hz));
  std::vector<double> f(n / 2 + 1);
  for (std::size_t k = 0; k < f.size(); ++k) {
    f[k] = static_cast<double>(k) * val;
  }
  return f;
}

std::vector<double> FftFrequencies(std::size_t n, double rate_hz) {
  const double val = 1.0 / (static_cast<double>(n) * (1.0 / rate_hz));
  std::vector<double> f(n);
  const std::size_t positive = (n - 1) / 2 + 1;
  for (std::size_t k = 0; k < positive; ++k) {
    f[k] = static_cast<double>(k) * val;
  }
  for (std::size_t k = positive; k < n; ++k) {
    f[k] = (static_cast<double>(k) - static_cast<double>(n)) * val;
  }
  return f;
}

double Median(std::vector<double>& values) {
  if (values.empty()) {
    throw std::invalid_argument("Median: no values");
  }
  const std::size_t mid = values.size() / 2;
  std::nth_element(values.begin(),
                   values.begin() + static_cast<std::ptrdiff_t>(mid),
                   values.end());
  const double upper = values[mid];
  if (values.size() % 2 == 1) {
    return upper;
  }
  const double lower = *std::max_element(
      values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid));
  return 0.5 * (lower + upper);
}

}  // namespace reference_demod
