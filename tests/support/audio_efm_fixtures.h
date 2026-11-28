/*
 * File:        audio_efm_fixtures.h
 * Module:      tests
 * Purpose:     Synthetic channel-pair WAVs and EFM streams for unit tests
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "ld_creator/efm_input/efm_index.h"
#include "ld_creator/efm_input/efm_input.h"

namespace ld_creator::test {

// A synthetic stream: its bytes and its index.
struct Stream {
  std::vector<std::byte> bytes;
  EfmIndex index{.user_version = 1, .rows = {}};
};

inline std::int64_t Boundary(std::int64_t frame) {
  return kEfmChannelBitsPerFrame * EfmFramesBefore(frame);
}

// Builds a stream that meets the E1 timing contract: frames in `empty` have
// no t-values; every other frame's t-values end within its span's last 11
// bits (exactly at its end before an empty frame); the last row adds a
// flush tail of 112 EFM frames.
inline Stream MakeStream(std::int64_t frames,
                         const std::set<std::int64_t>& empty = {}) {
  Stream stream;
  std::int64_t position = 0;
  bool in_stretch = false;
  int pattern = 0;
  const auto next_t = [&pattern] {
    pattern = (pattern + 1) % 9;
    return kEfmShortestRun + pattern;
  };
  for (std::int64_t frame = 0; frame < frames; ++frame) {
    const std::int64_t offset = static_cast<std::int64_t>(stream.bytes.size());
    if (empty.contains(frame)) {
      stream.index.rows.push_back({1, frame, offset, 0});
      in_stretch = false;
      continue;
    }
    if (!in_stretch) {
      position = Boundary(frame);
      in_stretch = true;
    }
    const std::int64_t end = Boundary(frame + 1);
    const bool last = frame + 1 == frames;
    const bool before_gap = !last && empty.contains(frame + 1);
    while (true) {
      std::int64_t t = next_t();
      if (position + t > end - 1) {
        t = end - 1 - position;
        if (t < kEfmShortestRun) {
          break;
        }
      }
      stream.bytes.push_back(static_cast<std::byte>(t));
      position += t;
    }
    if (before_gap) {
      // The run in progress, cut short at the span's end (rule 4).
      stream.bytes.push_back(static_cast<std::byte>(end - position));
      position = end;
    }
    if (last) {
      // The CIRC flush tail (rule 5).
      while (position < end + (112 * kEfmChannelBitsPerFrame)) {
        const std::int64_t t = next_t();
        stream.bytes.push_back(static_cast<std::byte>(t));
        position += t;
      }
    }
    stream.index.rows.push_back(
        {1, frame, offset,
         static_cast<std::int64_t>(stream.bytes.size()) - offset});
  }
  return stream;
}

// A RIFF channel-pair WAV in the CVBS spec's format holding `samples`
// sample frames of silence.
inline std::vector<std::byte> SilentWav(std::int64_t samples) {
  std::vector<std::byte> wav;
  const auto text = [&wav](const char* id) {
    for (const char* c = id; *c != '\0'; ++c) {
      wav.push_back(static_cast<std::byte>(*c));
    }
  };
  const auto le = [&wav](std::uint64_t value, int size) {
    for (int index = 0; index < size; ++index) {
      wav.push_back(static_cast<std::byte>((value >> (8 * index)) & 0xFF));
    }
  };
  const auto data_bytes = static_cast<std::uint64_t>(samples) * 6;
  text("RIFF");
  le(36 + data_bytes, 4);
  text("WAVE");
  text("fmt ");
  le(16, 4);
  le(1, 2);
  le(2, 2);
  le(48000, 4);
  le(std::uint64_t{48000} * 6, 4);
  le(6, 2);
  le(24, 2);
  text("data");
  le(data_bytes, 4);
  wav.resize(wav.size() + data_bytes);
  return wav;
}

}  // namespace ld_creator::test
