/*
 * File:        efm_input.cpp
 * Module:      efm_input
 * Purpose:     E1: places an EFM t-value stream on the channel-bit clock (DE1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/efm_input/efm_input.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <stdexcept>

#include "ld_creator/standards/ntsc_timing.h"

namespace ld_creator {

namespace {

// E1 note, rule 2: the 44.1 kHz per-frame sequence repeats every 100 video
// frames with 147 147 samples; n(j) is 1472 for odd j except 23, 47 and 71.
constexpr std::int64_t kSequenceFrames = 100;
constexpr std::int64_t kSequenceSamples = 147'147;
constexpr std::int64_t kLongFrameSamples = 1472;
constexpr std::int64_t kShortFrameSamples = 1471;

// The odd frame numbers that carry 1471 samples.
constexpr std::array<std::int64_t, 3> kShortOddFrameNumbers = {23, 47, 71};

constexpr bool IsShortFrame(std::int64_t frame_number) {
  return frame_number % 2 == 0 ||
         std::find(kShortOddFrameNumbers.begin(), kShortOddFrameNumbers.end(),
                   frame_number) != kShortOddFrameNumbers.end();
}

// NTSC frame period 1001/30 000 s.
constexpr std::int64_t kFramePeriodNumerator = 1001;
constexpr std::int64_t kFramePeriodDenominator = 30'000;
// E1 note, "Run times": bits per video frame f_bit·1001/30 000 =
// 144 204.06 = 7 210 203/50, so times are formed over the denominator 50.
constexpr std::int64_t kBitTimeScale = 50;
constexpr std::int64_t kScaledBitsPerVideoFrame =
    kEfmChannelBitRateHz * kFramePeriodNumerator * kBitTimeScale /
    kFramePeriodDenominator;
static_assert(kEfmChannelBitRateHz * kFramePeriodNumerator * kBitTimeScale %
                      kFramePeriodDenominator ==
                  0,
              "f_bit · 1001/30000 must be a whole number of 1/50 bits");

// The EFM extension byte: t-value in bits 3–0, doubt in bits 7–4.
constexpr unsigned kTValueMask = 0x0F;
constexpr unsigned kDoubtShift = 4;
std::string FrameName(std::int64_t frame) {
  return "frame " + std::to_string(frame);
}

}  // namespace

std::int64_t EfmSamplesBefore(std::int64_t frame) {
  assert(frame >= 0);
  std::int64_t samples = kSequenceSamples * (frame / kSequenceFrames);
  for (std::int64_t number = 1; number <= frame % kSequenceFrames; ++number) {
    samples += IsShortFrame(number) ? kShortFrameSamples : kLongFrameSamples;
  }
  return samples;
}

std::int64_t EfmFramesBefore(std::int64_t frame) {
  return EfmSamplesBefore(frame) / kEfmSamplesPerFrame;
}

double EfmBitTimeS(std::int64_t bit, std::int64_t first_frame) {
  constexpr double kScaledBitRateHz =
      static_cast<double>(kBitTimeScale * kEfmChannelBitRateHz);
  const std::int64_t numerator =
      (kBitTimeScale * bit) - (kScaledBitsPerVideoFrame * first_frame);
  return (ntsc::kStoredOriginSamples / ntsc::kSampleRateHz) +
         (static_cast<double>(numerator) / kScaledBitRateHz);
}

EfmRunPlacer::EfmRunPlacer(std::int64_t start_frame)
    : next_frame_(start_frame) {
  assert(start_frame >= 0);
}

std::string EfmRunPlacer::CheckFrameEnd(bool last_row) const {
  const std::int64_t boundary =
      kEfmChannelBitsPerFrame * EfmFramesBefore(pending_frame_ + 1);
  const std::string where = FrameName(pending_frame_) +
                            ": its t-values end at channel bit " +
                            std::to_string(position_) + ", ";
  const std::string span = " of its span at " + std::to_string(boundary) +
                           " (588·A_" + std::to_string(pending_frame_ + 1) +
                           ")";
  // E1 note, rule 5: the stream ends exactly at the last frame's span end.
  if (last_row) {
    if (position_ != boundary) {
      return where + "but the file's last row must end exactly at the end" +
             span;
    }
    return {};
  }
  // Rule 3: within the last 11 bits of the span.
  if (position_ < boundary - kEfmLongestRun) {
    return where + "more than 11 bits before the end" + span;
  }
  if (position_ > boundary - 1) {
    return where + "past the end" + span;
  }
  return {};
}

std::string EfmRunPlacer::AddFrame(std::int64_t frame,
                                   std::span<const std::byte> t_values,
                                   std::int64_t file_offset,
                                   std::vector<EfmRun>* runs) {
  assert(frame == next_frame_);
  assert(runs != nullptr);
  ++next_frame_;
  if (pending_) {
    if (std::string error = CheckFrameEnd(false); !error.empty()) {
      return error;
    }
    pending_ = false;
  }
  const std::int64_t span_start =
      kEfmChannelBitsPerFrame * EfmFramesBefore(frame);
  if (t_values.empty()) {
    if (in_stretch_) {
      // E1 note, rule 4: the first frame of a gap holds the t-value that
      // closes the run in progress.
      return FrameName(frame) +
             " has no t-values, but the stream before it was not closed: the "
             "first frame without EFM must hold the one t-value that ends the "
             "run in progress at channel bit " +
             std::to_string(span_start) + " (588·A_" + std::to_string(frame) +
             ")";
    }
    return {};
  }
  const bool continues = in_stretch_;
  if (!continues) {
    // E1 note, rule 4: a stretch starts with a frame sync at 588·A_r, and
    // its first run is at +1 (register E1.first_run_level).
    position_ = span_start;
    if (in_gap_) {
      runs->push_back({.start_bit = gap_start_bit_,
                       .length_bits = position_ - gap_start_bit_,
                       .level = 0});
      in_gap_ = false;
    }
    level_ = 1;
    in_stretch_ = true;
  }
  for (std::size_t index = 0; index < t_values.size(); ++index) {
    const auto byte = static_cast<unsigned>(t_values[index]);
    const auto t = static_cast<int>(byte & kTValueMask);
    const unsigned doubt = byte >> kDoubtShift;
    const std::int64_t offset = file_offset + static_cast<std::int64_t>(index);
    if (doubt != 0) {
      return FrameName(frame) + ": the t-value at byte " +
             std::to_string(offset) + " has doubt " + std::to_string(doubt) +
             "; the input is the truth, so every t-value must have doubt 0";
    }
    if (t < kEfmShortestRun || t > kEfmLongestRun) {
      return FrameName(frame) + ": the t-value at byte " +
             std::to_string(offset) + " is " + std::to_string(t) +
             ", outside T3–T11";
    }
    runs->push_back(
        {.start_bit = position_, .length_bits = t, .level = level_});
    position_ += t;
    level_ = static_cast<std::int8_t>(-level_);
  }
  // Rule 4: a single t-value that ends at the start of this frame's own span
  // closes the stretch; the frame is the first of a gap.
  if (continues && t_values.size() == 1 && position_ == span_start) {
    in_stretch_ = false;
    in_gap_ = true;
    gap_start_bit_ = position_;
    return {};
  }
  pending_ = true;
  pending_frame_ = frame;
  return {};
}

std::string EfmRunPlacer::Finish() {
  if (!pending_) {
    return {};
  }
  pending_ = false;
  return CheckFrameEnd(true);
}

std::string CheckEfmStream(IByteSource* source, const EfmIndex& index) {
  assert(source != nullptr);
  EfmRunPlacer placer(0);
  std::vector<std::byte> buffer;
  std::vector<EfmRun> runs;
  for (const EfmFrameRow& row : index.rows) {
    buffer.resize(static_cast<std::size_t>(row.t_value_count));
    if (!buffer.empty()) {
      source->Read(row.t_value_offset, buffer);
    }
    runs.clear();
    if (std::string error =
            placer.AddFrame(row.frame_id, buffer, row.t_value_offset, &runs);
        !error.empty()) {
      return error;
    }
  }
  return placer.Finish();
}

namespace {

// The first row EfmInput reads: the start of the stretch that holds the row
// of frame R = F − 1 − lead_frames, or row R + 1 when R has no t-values, or
// row 0 when R < 0. The row after an empty one always starts a stretch, since
// the row that closes a stretch follows one with t-values (rule 4). A
// one-frame gap has no empty row, so the walk can pass it and start a
// stretch earlier, which is still correct.
std::int64_t StartRow(const EfmIndex& index, std::int64_t first_frame,
                      std::int64_t lead_frames) {
  const std::int64_t first_row = first_frame - 1 - lead_frames;
  if (first_row < 0) {
    return 0;
  }
  if (index.rows[static_cast<std::size_t>(first_row)].t_value_count == 0) {
    return first_row + 1;
  }
  std::int64_t row = first_row;
  while (row > 0 &&
         index.rows[static_cast<std::size_t>(row - 1)].t_value_count > 0) {
    --row;
  }
  return row;
}

}  // namespace

EfmInput::EfmInput(IByteSource* source, const EfmIndex* index,
                   std::int64_t first_frame, std::int64_t frame_count,
                   double lead_in_s)
    : source_(source),
      index_(index),
      first_frame_(first_frame),
      begin_time_s_(-lead_in_s),
      end_time_s_(static_cast<double>(frame_count) / ntsc::kFrameRateHz),
      next_row_(StartRow(*index, first_frame,
                         static_cast<std::int64_t>(
                             std::ceil(lead_in_s * ntsc::kFrameRateHz)))),
      placer_(next_row_) {
  assert(lead_in_s >= 0.0);
  assert(source_ != nullptr);
  assert(first_frame >= 0 && frame_count >= 1);
  assert(first_frame + frame_count <=
         static_cast<std::int64_t>(index->rows.size()));
}

bool EfmInput::ReadRuns(std::vector<EfmRun>* runs) {
  assert(runs != nullptr);
  runs->clear();
  const auto rows = static_cast<std::int64_t>(index_->rows.size());
  while (!done_ && runs->empty()) {
    if (next_row_ == rows) {
      if (const std::string error = placer_.Finish(); !error.empty()) {
        throw std::runtime_error("efm_input: " + error);
      }
      done_ = true;
      break;
    }
    const EfmFrameRow& row = index_->rows[static_cast<std::size_t>(next_row_)];
    ++next_row_;
    buffer_.resize(static_cast<std::size_t>(row.t_value_count));
    if (!buffer_.empty()) {
      source_->Read(row.t_value_offset, buffer_);
    }
    placed_.clear();
    if (const std::string error = placer_.AddFrame(
            row.frame_id, buffer_, row.t_value_offset, &placed_);
        !error.empty()) {
      throw std::runtime_error("efm_input: " + error);
    }
    for (const EfmRun& run : placed_) {
      if (EfmBitTimeS(run.start_bit, first_frame_) >= end_time_s_) {
        done_ = true;
        break;
      }
      if (EfmBitTimeS(run.start_bit + run.length_bits, first_frame_) >
          begin_time_s_) {
        runs->push_back(run);
      }
    }
  }
  return !runs->empty();
}

}  // namespace ld_creator
