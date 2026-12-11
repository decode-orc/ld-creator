/*
 * File:        worker_pool.h
 * Module:      reference_demod
 * Purpose:     Runs independent work items on a fixed number of threads
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace reference_demod {

// Calls work(index) once for every index in [0, count) on up to `threads`
// threads, each taking the next unclaimed index. Runs inline when threads ≤ 1.
// The caller makes each index's work independent (each writes only its own
// outputs), so the result does not depend on the thread count. Blocks until
// every index is done; the first exception thrown by any item is rethrown
// after all threads stop.
template <typename Work>
void ForEachIndex(unsigned threads, std::size_t count, const Work& work) {
  const std::size_t workers = std::min<std::size_t>(
      std::max(threads, 1U), std::max<std::size_t>(count, 1));
  if (workers <= 1) {
    for (std::size_t i = 0; i < count; ++i) {
      work(i);
    }
    return;
  }
  std::atomic<std::size_t> next{0};
  std::exception_ptr failure;
  std::mutex failure_mutex;
  std::vector<std::thread> pool;
  pool.reserve(workers);
  for (std::size_t w = 0; w < workers; ++w) {
    pool.emplace_back([&] {
      for (std::size_t i = next++; i < count; i = next++) {
        try {
          work(i);
        } catch (...) {
          const std::lock_guard<std::mutex> lock(failure_mutex);
          if (!failure) {
            failure = std::current_exception();
          }
          next = count;  // stop handing out work
        }
      }
    });
  }
  for (std::thread& t : pool) {
    t.join();
  }
  if (failure) {
    std::rethrow_exception(failure);
  }
}

}  // namespace reference_demod
