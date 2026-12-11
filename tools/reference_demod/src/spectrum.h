/*
 * File:        spectrum.h
 * Module:      reference_demod
 * Purpose:     Discrete Fourier transforms (FFTW) with NumPy's scaling
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <complex>
#include <cstddef>
#include <span>
#include <vector>

namespace reference_demod {

using Complex = std::complex<double>;

// Transforms with numpy.fft's conventions: forward unscaled, inverse
// divided by n. Plans are made once per (kind, n) with FFTW_ESTIMATE, which
// picks the same algorithm on every run, so the results do not depend on
// timing or on the thread count.
//
// Thread safety: every function may be called from several threads at once.
// Plan creation is serialised by an internal mutex; executing a plan on
// caller-owned arrays is thread-safe in FFTW.

// rfft: n real samples to bins 0 … n/2.
std::vector<Complex> Rfft(std::span<const double> x);
// irfft: bins 0 … n/2 (exactly n/2 + 1 of them) to n real samples. The
// imaginary parts of bin 0 and, for even n, bin n/2 are ignored.
std::vector<double> Irfft(std::span<const Complex> spectrum, std::size_t n);
// fft and ifft of n complex samples.
std::vector<Complex> Fft(std::span<const Complex> x);
std::vector<Complex> Ifft(std::span<const Complex> spectrum);

}  // namespace reference_demod
