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
// E1 note, rule 4: the run cut short before a gap is at least 1 bit.
constexpr int kShortestCutRun = 1;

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

std::string EfmRunPlacer::CheckFrameEnd(bool next_has_values,
                                        bool last_row) const {
  const std::int64_t boundary =
      kEfmChannelBitsPerFrame * EfmFramesBefore(pending_frame_ + 1);
  const std::string frame = FrameName(pending_frame_);
  if (!next_has_values && !last_row) {
    if (position_ != boundary) {
      return frame + ": the stream ends at channel bit " +
             std::to_string(position_) + ", but before " +
             FrameName(pending_frame_ + 1) +
             ", which has no t-values, it must end at the frame's last bit, " +
             std::to_string(boundary) + " (588·A_" +
             std::to_string(pending_frame_ + 1) + ")";
    }
    return {};
  }
  if (last_t_ < kEfmShortestRun) {
    return frame + ": the t-value at byte " + std::to_string(last_t_offset_) +
           " is " + std::to_string(last_t_) + ", outside T3–T11";
  }
  if (position_ < boundary - kEfmLongestRun) {
    return frame + ": its t-values end at channel bit " +
           std::to_string(position_) + ", more than 11 bits before the end " +
           "of its span at " + std::to_string(boundary) + " (588·A_" +
           std::to_string(pending_frame_ + 1) + ")";
  }
  if (!last_row && position_ > boundary - 1) {
    return frame + ": its t-values end at channel bit " +
           std::to_string(position_) + ", past the end of its span at " +
           std::to_string(boundary) + " (588·A_" +
           std::to_string(pending_frame_ + 1) + ")";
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
  const bool has_values = !t_values.empty();
  if (pending_) {
    if (std::string error = CheckFrameEnd(has_values, false); !error.empty()) {
      return error;
    }
    pending_ = false;
  }
  if (!has_values) {
    if (in_stretch_) {
      in_stretch_ = false;
      in_gap_ = true;
      gap_start_bit_ = position_;
    }
    return {};
  }
  if (!in_stretch_) {
    // E1 note, rule 4: a stretch starts with a frame sync at 588·A_r, and
    // its first run is at +1 (register E1.first_run_level).
    position_ = kEfmChannelBitsPerFrame * EfmFramesBefore(frame);
    if (in_gap_) {
      runs->push_back({.start_bit = gap_start_bit_,
                       .length_bits = position_ - gap_start_bit_,
                       .level = 0});
      in_gap_ = false;
    }
    level_ = 1;
    in_stretch_ = true;
  }
  const std::size_t last = t_values.size() - 1;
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
    // The last t-value of a row may be the run cut short before a gap;
    // whether it is, is known when the next row is added.
    const int shortest = index == last ? kShortestCutRun : kEfmShortestRun;
    if (t < shortest || t > kEfmLongestRun) {
      return FrameName(frame) + ": the t-value at byte " +
             std::to_string(offset) + " is " + std::to_string(t) +
             ", outside T3–T11";
    }
    runs->push_back(
        {.start_bit = position_, .length_bits = t, .level = level_});
    position_ += t;
    level_ = static_cast<std::int8_t>(-level_);
  }
  pending_ = true;
  pending_frame_ = frame;
  last_t_ =
      static_cast<int>(static_cast<unsigned>(t_values[last]) & kTValueMask);
  last_t_offset_ = file_offset + static_cast<std::int64_t>(last);
  return {};
}

std::string EfmRunPlacer::Finish() {
  if (!pending_) {
    return {};
  }
  pending_ = false;
  return CheckFrameEnd(true, true);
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

// The first row EfmInput reads: the start of the stretch that holds frame
// F − 1's row, or frame F when F is 0 or F − 1 has no t-values.
std::int64_t StartRow(const EfmIndex& index, std::int64_t first_frame) {
  if (first_frame == 0 ||
      index.rows[static_cast<std::size_t>(first_frame - 1)].t_value_count ==
          0) {
    return first_frame;
  }
  std::int64_t row = first_frame - 1;
  while (row > 0 &&
         index.rows[static_cast<std::size_t>(row - 1)].t_value_count > 0) {
    --row;
  }
  return row;
}

}  // namespace

EfmInput::EfmInput(IByteSource* source, const EfmIndex* index,
                   std::int64_t first_frame, std::int64_t frame_count)
    : source_(source),
      index_(index),
      first_frame_(first_frame),
      end_time_s_(static_cast<double>(frame_count) / ntsc::kFrameRateHz),
      next_row_(StartRow(*index, first_frame)),
      placer_(next_row_) {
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
      if (EfmBitTimeS(run.start_bit + run.length_bits, first_frame_) > 0.0) {
        runs->push_back(run);
      }
    }
  }
  return !runs->empty();
}

}  // namespace ld_creator
