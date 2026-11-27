/*
 * File:        parallel_for.h
 * Module:      dsp
 * Purpose:     Splits independent work over a fixed number of threads
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <algorithm>
#include <cstddef>
#include <thread>
#include <vector>

namespace ld_creator {

// Calls work(worker, index) for every index in [0, count), with indices
// dealt to `threads` workers in turn (index i goes to worker i mod threads),
// which balances work that grows or shrinks with the index. Runs inline when
// threads ≤ 1 or count ≤ 1. The caller makes each index's work independent
// of the others' (each writes only its own outputs), so the result does not
// depend on the thread count (HLD §2.3). Blocks until every index is done.
template <typename Work>
void ParallelForInterleaved(unsigned int threads, std::size_t count,
                            const Work& work) {
  const std::size_t workers = std::min<std::size_t>(
      std::max(threads, 1U), std::max<std::size_t>(count, 1));
  if (workers <= 1) {
    for (std::size_t index = 0; index < count; ++index) {
      work(std::size_t{0}, index);
    }
    return;
  }
  std::vector<std::thread> pool;
  pool.reserve(workers - 1);
  for (std::size_t worker = 1; worker < workers; ++worker) {
    pool.emplace_back([&work, worker, workers, count] {
      for (std::size_t index = worker; index < count; index += workers) {
        work(worker, index);
      }
    });
  }
  for (std::size_t index = 0; index < count; index += workers) {
    work(std::size_t{0}, index);
  }
  for (std::thread& thread : pool) {
    thread.join();
  }
}

// Calls work(first, end) for `threads` contiguous ranges that cover
// [0, count), as ParallelForInterleaved otherwise.
template <typename Work>
void ParallelForRanges(unsigned int threads, std::size_t count,
                       const Work& work) {
  const std::size_t workers = std::min<std::size_t>(
      std::max(threads, 1U), std::max<std::size_t>(count, 1));
  if (workers <= 1) {
    work(std::size_t{0}, count);
    return;
  }
  std::vector<std::thread> pool;
  pool.reserve(workers - 1);
  const auto bound = [count, workers](std::size_t worker) {
    return count * worker / workers;
  };
  for (std::size_t worker = 1; worker < workers; ++worker) {
    pool.emplace_back(
        [&work, &bound, worker] { work(bound(worker), bound(worker + 1)); });
  }
  work(bound(0), bound(1));
  for (std::thread& thread : pool) {
    thread.join();
  }
}

}  // namespace ld_creator
