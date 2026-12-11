/*
 * File:        spectrum.cpp
 * Module:      reference_demod
 * Purpose:     Discrete Fourier transforms (FFTW) with NumPy's scaling
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "spectrum.h"

#include <fftw3.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace reference_demod {
namespace {

struct AlignedReal {
  explicit AlignedReal(std::size_t n) : data(fftw_alloc_real(n)) {}
  ~AlignedReal() { fftw_free(data); }
  AlignedReal(const AlignedReal&) = delete;
  AlignedReal& operator=(const AlignedReal&) = delete;
  double* data;
};
struct AlignedComplex {
  explicit AlignedComplex(std::size_t n) : data(fftw_alloc_complex(n)) {}
  ~AlignedComplex() { fftw_free(data); }
  AlignedComplex(const AlignedComplex&) = delete;
  AlignedComplex& operator=(const AlignedComplex&) = delete;
  fftw_complex* data;
};

enum class Kind {
  kRealForward,
  kRealInverse,
  kComplexForward,
  kComplexInverse
};

// The plans, made once and kept for the process's life (FFTW plans are not
// freed: the cache lives until exit).
class PlanCache {
 public:
  fftw_plan Get(Kind kind, std::size_t n) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto key = std::make_pair(kind, n);
    const auto found = plans_.find(key);
    if (found != plans_.end()) {
      return found->second;
    }
    // The plans run on arrays from fftw_alloc_*, aligned as the planner's,
    // so FFTW's SIMD kernels apply.
    // FFTW_ESTIMATE: the same algorithm every run, without timing trials.
    const unsigned flags = FFTW_ESTIMATE;
    const int size = static_cast<int>(n);
    AlignedReal real(n);
    AlignedComplex complex_buffer(n);
    AlignedComplex half(n / 2 + 1);
    double* const r = real.data;
    auto* const c = complex_buffer.data;
    auto* const h = half.data;
    fftw_plan plan = nullptr;
    switch (kind) {
      case Kind::kRealForward:
        plan = fftw_plan_dft_r2c_1d(size, r, h, flags);
        break;
      case Kind::kRealInverse:
        plan = fftw_plan_dft_c2r_1d(size, h, r, flags);
        break;
      case Kind::kComplexForward:
        plan = fftw_plan_dft_1d(size, c, c, FFTW_FORWARD, flags);
        break;
      case Kind::kComplexInverse:
        plan = fftw_plan_dft_1d(size, c, c, FFTW_BACKWARD, flags);
        break;
    }
    if (plan == nullptr) {
      throw std::runtime_error("FFTW could not plan a transform");
    }
    plans_.emplace(key, plan);
    return plan;
  }

 private:
  std::mutex mutex_;
  std::map<std::pair<Kind, std::size_t>, fftw_plan> plans_;
};

PlanCache& Plans() {
  static PlanCache cache;
  return cache;
}

fftw_complex* AsFftw(Complex* p) { return reinterpret_cast<fftw_complex*>(p); }

}  // namespace

std::vector<Complex> Rfft(std::span<const double> x) {
  const std::size_t n = x.size();
  if (n == 0) {
    throw std::invalid_argument("Rfft: no samples");
  }
  AlignedReal in(n);
  AlignedComplex out(n / 2 + 1);
  std::copy(x.begin(), x.end(), in.data);
  fftw_execute_dft_r2c(Plans().Get(Kind::kRealForward, n), in.data, out.data);
  const auto* first = reinterpret_cast<const Complex*>(out.data);
  return {first, first + n / 2 + 1};
}

std::vector<double> Irfft(std::span<const Complex> spectrum, std::size_t n) {
  if (n == 0 || spectrum.size() != n / 2 + 1) {
    throw std::invalid_argument("Irfft: the spectrum is not n/2 + 1 bins");
  }
  AlignedComplex in(n / 2 + 1);
  AlignedReal out(n);
  std::copy(spectrum.begin(), spectrum.end(),
            reinterpret_cast<Complex*>(in.data));
  fftw_execute_dft_c2r(Plans().Get(Kind::kRealInverse, n), in.data, out.data);
  const double scale = 1.0 / static_cast<double>(n);
  std::vector<double> result(n);
  for (std::size_t i = 0; i < n; ++i) {
    result[i] = out.data[i] * scale;
  }
  return result;
}

namespace {
std::vector<Complex> ComplexTransform(std::span<const Complex> x, Kind kind,
                                      double scale) {
  if (x.empty()) {
    throw std::invalid_argument("Fft: no samples");
  }
  const std::size_t n = x.size();
  AlignedComplex buffer(n);
  auto* const c = reinterpret_cast<Complex*>(buffer.data);
  std::copy(x.begin(), x.end(), c);
  fftw_execute_dft(Plans().Get(kind, n), buffer.data, buffer.data);
  std::vector<Complex> result(c, c + n);
  if (scale != 1.0) {
    for (Complex& v : result) {
      v *= scale;
    }
  }
  return result;
}
}  // namespace

std::vector<Complex> Fft(std::span<const Complex> x) {
  return ComplexTransform(x, Kind::kComplexForward, 1.0);
}

std::vector<Complex> Ifft(std::span<const Complex> spectrum) {
  return ComplexTransform(spectrum, Kind::kComplexInverse,
                          1.0 / static_cast<double>(spectrum.size()));
}

}  // namespace reference_demod
