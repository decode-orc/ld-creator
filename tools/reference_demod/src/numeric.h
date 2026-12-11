/*
 * File:        numeric.h
 * Module:      reference_demod
 * Purpose:     Grids, interpolation and medians as NumPy defines them
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace reference_demod {

// `count` points from `start` to `stop`, the last exactly `stop`
// (numpy.linspace).
std::vector<double> Linspace(double start, double stop, std::size_t count);

// Piecewise-linear interpolation of (xp, fp) at x, xp increasing
// (numpy.interp): `left` below xp[0], `right` above xp[last].
double Interp(double x, std::span<const double> xp, std::span<const double> fp,
              double left, double right);
// As above, holding fp's end values beyond the table.
double Interp(double x, std::span<const double> xp, std::span<const double> fp);

// The frequencies of rfft bins 0 … n/2 of n samples at `rate_hz`
// (numpy.fft.rfftfreq).
std::vector<double> RfftFrequencies(std::size_t n, double rate_hz);
// The frequencies of fft bins 0 … n − 1 (numpy.fft.fftfreq).
std::vector<double> FftFrequencies(std::size_t n, double rate_hz);

// The median of `values` (the mean of the two middle values for an even
// count). Reorders `values`. Throws std::invalid_argument when empty.
double Median(std::vector<double>& values);

}  // namespace reference_demod
