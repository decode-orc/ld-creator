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
#include "ld_creator/standards/standard_timing.h"
#include "ntsc_constants.h"

namespace ld_creator::test {

// A synthetic stream: its bytes and its index.
struct Stream {
  std::vector<std::byte> bytes;
  EfmIndex index{.user_version = 1, .rows = {}};
};

// 588·A_k, the first channel bit of video frame k's span.
inline std::int64_t Boundary(std::int64_t frame,
                             const StandardTiming& timing = NtscTiming()) {
  return kEfmChannelBitsPerFrame * EfmFramesBefore(timing, frame);
}

// Builds a stream that meets the E1 timing contract (videosynth HLD, ".efm
// timing contract"): frames in `empty` carry no EFM. Every carrying row's
// t-values end 3–5 bits before its span's end; the first frame of a gap
// holds the one t-value (3–5 bits) that closes the stretch at its own span
// start, and the gap's other rows are empty; the last row ends exactly at
// its span's end. The spans are those of `timing`'s standard.
inline Stream MakeStream(std::int64_t frames,
                         const std::set<std::int64_t>& empty = {},
                         const StandardTiming& timing = NtscTiming()) {
  Stream stream;
  std::int64_t position = 0;
  bool in_stretch = false;
  int pattern = 0;
  const auto next_t = [&pattern] {
    pattern = (pattern + 1) % 9;
    return kEfmShortestRun + pattern;
  };
  const auto boundary = [&timing](std::int64_t frame) {
    return Boundary(frame, timing);
  };
  const auto push = [&stream, &position](std::int64_t t) {
    stream.bytes.push_back(static_cast<std::byte>(t));
    position += t;
  };
  for (std::int64_t frame = 0; frame < frames; ++frame) {
    const auto offset = static_cast<std::int64_t>(stream.bytes.size());
    if (empty.contains(frame)) {
      if (in_stretch) {
        // The run in progress, closed at this frame's span start.
        push(boundary(frame) - position);
        in_stretch = false;
      }
    } else {
      if (!in_stretch) {
        position = boundary(frame);
        in_stretch = true;
      }
      const std::int64_t end = boundary(frame + 1) - kEfmShortestRun;
      while (true) {
        std::int64_t t = next_t();
        if (position + t > end) {
          t = end - position;
          if (t < kEfmShortestRun) {
            break;
          }
        }
        push(t);
      }
      if (frame + 1 == frames) {
        // The last run, closed at the span's end.
        push(boundary(frame + 1) - position);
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
