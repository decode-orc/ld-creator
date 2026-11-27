/*
 * File:        response_fir.cpp
 * Module:      dsp
 * Purpose:     FIR filters designed from continuous responses, and their
 *              streaming application
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/dsp/response_fir.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

#include "ld_creator/dsp/fft.h"
#include "ld_creator/dsp/portable_math.h"

namespace ld_creator {

ComplexValue FirFilter::ResponseAt(double frequency_hz, double rate_hz) const {
  ComplexValue sum;
  for (std::size_t k = 0; k < taps.size(); ++k) {
    const double turns =
        -frequency_hz *
        static_cast<double>(first_index + static_cast<std::int64_t>(k)) /
        rate_hz;
    const SinCosValue value = SinCosTurns(turns);
    sum = sum + (taps[k] * ComplexValue{.re = value.cos, .im = value.sin});
  }
  return sum;
}

FirFilter DesignResponseFir(const std::function<ComplexValue(double)>& response,
                            const ResponseFirDesign& design) {
  const std::size_t n = design.transform_length;
  const double spacing = design.rate_hz / static_cast<double>(n);
  std::vector<ComplexValue> spectrum(n);
  for (std::size_t k = 0; k <= n / 2; ++k) {
    const double f = static_cast<double>(k) * spacing;
    double taper = 1.0;
    if (f >= design.taper_end_hz) {
      taper = 0.0;
    } else if (f > design.taper_start_hz) {
      const double s = (f - design.taper_start_hz) /
                       (design.taper_end_hz - design.taper_start_hz);
      taper = SmoothStepDown(s);
    }
    spectrum[k] = taper * response(f);
    if (k > 0 && k < n / 2) {
      spectrum[n - k] = Conjugate(spectrum[k]);
    }
  }
  FastFourierTransform(&spectrum, /*inverse=*/true);
  // h[m] for m = −n/2 … n/2 − 1, stored at index (m + n) mod n.
  std::vector<double> impulse(n);
  double total = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    const std::size_t index = (i + (n / 2)) % n;
    impulse[i] = spectrum[index].re / static_cast<double>(n);
    total += std::abs(impulse[i]);
  }
  // Trim both ends while the trimmed mass stays within the budget.
  const double budget = design.truncation_fraction * total;
  std::size_t begin = 0;
  std::size_t end = n;
  double trimmed = 0.0;
  while (begin < end) {
    const double front = std::abs(impulse[begin]);
    const double back = std::abs(impulse[end - 1]);
    const double smaller = front <= back ? front : back;
    if (trimmed + smaller > budget) {
      break;
    }
    trimmed += smaller;
    if (front <= back) {
      ++begin;
    } else {
      --end;
    }
  }
  FirFilter filter;
  filter.taps.assign(impulse.begin() + static_cast<std::ptrdiff_t>(begin),
                     impulse.begin() + static_cast<std::ptrdiff_t>(end));
  filter.first_index =
      static_cast<std::int64_t>(begin) - static_cast<std::int64_t>(n / 2);
  return filter;
}

StreamingFir::StreamingFir(FirFilter filter) : filter_(std::move(filter)) {
  assert(!filter_.taps.empty());
  // The oldest input the first output reads, x[−first − (taps − 1)].
  const auto taps = static_cast<std::int64_t>(filter_.taps.size());
  history_first_ = std::min<std::int64_t>(0, -filter_.first_index - (taps - 1));
  history_.assign(static_cast<std::size_t>(-history_first_), 0.0);
}

void StreamingFir::Process(std::span<const double> input,
                           std::vector<double>* output) {
  history_.insert(history_.end(), input.begin(), input.end());
  received_ += static_cast<std::int64_t>(input.size());
  // y[n] reads x up to n − first_index.
  Emit(received_ - 1 + filter_.first_index, output);
}

void StreamingFir::Finish(std::vector<double>* output) {
  // x = 0 after the end of the stream.
  const std::int64_t lookahead =
      std::max<std::int64_t>(0, -filter_.first_index);
  history_.insert(history_.end(), static_cast<std::size_t>(lookahead), 0.0);
  Emit(received_ - 1, output);
}

void StreamingFir::Emit(std::int64_t available_until,
                        std::vector<double>* output) {
  const std::int64_t last = std::min(available_until, received_ - 1);
  const std::vector<double>& taps = filter_.taps;
  const std::size_t count = taps.size();
  const auto stored_end =
      history_first_ + static_cast<std::int64_t>(history_.size());
  for (; next_ <= last; ++next_) {
    double y = 0.0;
    for (std::size_t k = 0; k < count; ++k) {
      // x[n − first − k]; zero before sample 0 is held in the history,
      // and zero beyond the stored input (only reached after Finish()).
      const std::int64_t index =
          next_ - filter_.first_index - static_cast<std::int64_t>(k);
      if (index >= history_first_ && index < stored_end) {
        y += taps[k] *
             history_[static_cast<std::size_t>(index - history_first_)];
      }
    }
    output->push_back(y);
  }
  // Drop input the next output no longer reads.
  const std::int64_t oldest_needed =
      next_ - filter_.first_index - static_cast<std::int64_t>(count - 1);
  while (history_first_ < oldest_needed && !history_.empty()) {
    history_.pop_front();
    ++history_first_;
  }
}

}  // namespace ld_creator
