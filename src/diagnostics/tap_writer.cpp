/*
 * File:        tap_writer.cpp
 * Module:      diagnostics
 * Purpose:     Writes diagnostic taps: sampled data or edge lists
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/diagnostics/tap_writer.h"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <filesystem>
#include <utility>

#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/playback_mechanics/spot_trajectory.h"
#include "ld_creator/project/number_format.h"

namespace ld_creator {

namespace {

// Descriptor format identifier and version (docs/reference/diagnostic-taps.md).
constexpr const char* kDescriptorFormat = "ld-creator-tap";
constexpr int kDescriptorVersion = 1;

constexpr std::size_t kFloat64Bytes = 8;

void AppendFloat64(double value, std::vector<std::byte>* bytes) {
  const auto bits = std::bit_cast<std::uint64_t>(value);
  for (std::size_t i = 0; i < kFloat64Bytes; ++i) {
    bytes->push_back(static_cast<std::byte>(bits >> (8 * i)));
  }
}

void AppendInt64(std::int64_t value, std::vector<std::byte>* bytes) {
  const auto bits = static_cast<std::uint64_t>(value);
  for (std::size_t i = 0; i < kFloat64Bytes; ++i) {
    bytes->push_back(static_cast<std::byte>(bits >> (8 * i)));
  }
}

void AppendInt8(std::int8_t value, std::vector<std::byte>* bytes) {
  bytes->push_back(static_cast<std::byte>(value));
}

std::string FileName(const std::string& path) {
  return std::filesystem::path(path).filename().string();
}

std::string DescriptorHeader(const TapIdentity& identity, const char* kind,
                             const std::string& data_path) {
  std::string text;
  text += std::string("format: ") + kDescriptorFormat + "\n";
  text += "format_version: " + std::to_string(kDescriptorVersion) + "\n";
  text += "stage: " + identity.stage + "\n";
  text += "representation: " + identity.representation + "\n";
  text += std::string("kind: ") + kind + "\n";
  text += "data_file: \"" + FileName(data_path) + "\"\n";
  text += "unit: \"" + identity.unit + "\"\n";
  text += "first_frame: " + std::to_string(identity.first_frame) + "\n";
  text += "frame_count: " + std::to_string(identity.frame_count) + "\n";
  return text;
}

void WriteDescriptor(IByteSinkFactory* factory, const std::string& base_path,
                     const std::string& text) {
  const std::unique_ptr<IByteSink> sink =
      factory->Create(TapDescriptorPath(base_path));
  WriteText(sink.get(), text);
  sink->Close();
}

}  // namespace

std::string TapSampleDataPath(const std::string& base_path) {
  return base_path + ".f64";
}

std::string TapEdgeDataPath(const std::string& base_path) {
  return base_path + ".edges";
}

std::string TapRunDataPath(const std::string& base_path) {
  return base_path + ".runs";
}

std::string TapDescriptorPath(const std::string& base_path) {
  return base_path + ".tap.yaml";
}

SampledTapWriter::SampledTapWriter(IByteSinkFactory* factory,
                                   std::string base_path, TapIdentity identity,
                                   SampleClock clock, std::int64_t begin_sample,
                                   std::int64_t end_sample,
                                   std::vector<std::string> channel_names)
    : factory_(factory),
      base_path_(std::move(base_path)),
      identity_(std::move(identity)),
      clock_(clock),
      begin_sample_(begin_sample),
      end_sample_(end_sample),
      channel_names_(std::move(channel_names)),
      channels_(std::max<std::size_t>(1, channel_names_.size())) {
  assert(factory_ != nullptr);
  assert(end_sample_ >= begin_sample_);
  data_ = factory_->Create(TapSampleDataPath(base_path_));
}

void SampledTapWriter::Write(std::int64_t first_sample,
                             std::span<const double> samples) {
  assert(samples.size() % channels_ == 0);
  const std::int64_t block_end =
      first_sample + static_cast<std::int64_t>(samples.size() / channels_);
  const std::int64_t from = std::max(first_sample, begin_sample_);
  const std::int64_t to = std::min(block_end, end_sample_);
  if (from >= to) {
    return;
  }
  const auto first = static_cast<std::size_t>(from - first_sample) * channels_;
  const auto count = static_cast<std::size_t>(to - from) * channels_;
  std::vector<std::byte> bytes;
  bytes.reserve(count * kFloat64Bytes);
  for (const double value : samples.subspan(first, count)) {
    AppendFloat64(value, &bytes);
  }
  data_->Write(bytes);
  written_ += to - from;
}

void SampledTapWriter::Finish() {
  data_->Close();
  std::string text =
      DescriptorHeader(identity_, "sampled", TapSampleDataPath(base_path_));
  text += "sample_type: float64_le\n";
  if (channels_ > 1) {
    text += "channels: " + std::to_string(channels_) + "\n";
    text += "channel_names: [";
    for (std::size_t index = 0; index < channel_names_.size(); ++index) {
      text += (index > 0 ? ", " : "") + channel_names_[index];
    }
    text += "]\n";
  }
  text += "rate_hz: " + FormatDouble(clock_.rate_hz) + "\n";
  text += "first_sample: " + std::to_string(begin_sample_) + "\n";
  text +=
      "time_of_first_sample_s: " + FormatDouble(clock_.TimeOf(begin_sample_)) +
      "\n";
  text += "sample_count: " + std::to_string(written_) + "\n";
  WriteDescriptor(factory_, base_path_, text);
}

EdgeTapWriter::EdgeTapWriter(IByteSinkFactory* factory, std::string base_path,
                             TapIdentity identity, EdgeRecordLayout layout,
                             double range_begin, double range_end)
    : factory_(factory),
      base_path_(std::move(base_path)),
      identity_(std::move(identity)),
      layout_(layout),
      range_begin_(range_begin),
      range_end_(range_end) {
  assert(factory_ != nullptr);
  data_ = factory_->Create(TapEdgeDataPath(base_path_));
}

void EdgeTapWriter::Write(std::span<const RecordedEdge> edges) {
  assert(layout_ == EdgeRecordLayout::kRecordedEdge);
  std::vector<std::byte> bytes;
  for (const RecordedEdge& edge : edges) {
    if (edge.time_s >= range_begin_ && edge.time_s < range_end_) {
      AppendFloat64(edge.time_s, &bytes);
      AppendInt8(static_cast<std::int8_t>(edge.polarity), &bytes);
      ++written_;
    }
  }
  if (!bytes.empty()) {
    data_->Write(bytes);
  }
}

void EdgeTapWriter::Write(std::span<const PitEdge> edges) {
  assert(layout_ == EdgeRecordLayout::kPitEdge);
  std::vector<std::byte> bytes;
  for (const PitEdge& edge : edges) {
    if (edge.arc_length_m >= range_begin_ && edge.arc_length_m < range_end_) {
      AppendFloat64(edge.arc_length_m, &bytes);
      AppendFloat64(edge.radius_m, &bytes);
      AppendInt8(static_cast<std::int8_t>(edge.polarity), &bytes);
      ++written_;
    }
  }
  if (!bytes.empty()) {
    data_->Write(bytes);
  }
}

void EdgeTapWriter::Write(std::span<const PitEdge> edges,
                          const ISpotTrajectory& trajectory) {
  assert(layout_ == EdgeRecordLayout::kScanEdge);
  std::vector<std::byte> bytes;
  for (const PitEdge& edge : edges) {
    const double time = trajectory.TimeAtArcLength(edge.arc_length_m);
    if (time >= range_begin_ && time < range_end_) {
      AppendFloat64(time, &bytes);
      AppendFloat64(edge.arc_length_m, &bytes);
      AppendInt8(static_cast<std::int8_t>(edge.polarity), &bytes);
      ++written_;
    }
  }
  if (!bytes.empty()) {
    data_->Write(bytes);
  }
}

void EdgeTapWriter::Finish() {
  data_->Close();
  std::string text =
      DescriptorHeader(identity_, "edges", TapEdgeDataPath(base_path_));
  if (layout_ == EdgeRecordLayout::kRecordedEdge) {
    text += "record_bytes: 9\n";
    text += "fields:\n";
    text += "  - {name: time_s, type: float64_le}\n";
    text += "  - {name: polarity, type: int8}\n";
  } else if (layout_ == EdgeRecordLayout::kPitEdge) {
    text += "record_bytes: 17\n";
    text += "fields:\n";
    text += "  - {name: arc_length_m, type: float64_le}\n";
    text += "  - {name: radius_m, type: float64_le}\n";
    text += "  - {name: polarity, type: int8}\n";
  } else {
    text += "record_bytes: 17\n";
    text += "fields:\n";
    text += "  - {name: playback_time_s, type: float64_le}\n";
    text += "  - {name: arc_length_m, type: float64_le}\n";
    text += "  - {name: polarity, type: int8}\n";
  }
  text += "range_begin: " + FormatDouble(range_begin_) + "\n";
  text += "range_end: " + FormatDouble(range_end_) + "\n";
  text += "record_count: " + std::to_string(written_) + "\n";
  WriteDescriptor(factory_, base_path_, text);
}

EfmRunTapWriter::EfmRunTapWriter(IByteSinkFactory* factory,
                                 std::string base_path, TapIdentity identity,
                                 const StandardTiming& timing,
                                 std::int64_t input_first_frame,
                                 double range_begin_s, double range_end_s)
    : factory_(factory),
      base_path_(std::move(base_path)),
      identity_(std::move(identity)),
      timing_(&timing),
      input_first_frame_(input_first_frame),
      range_begin_s_(range_begin_s),
      range_end_s_(range_end_s) {
  assert(factory_ != nullptr);
  data_ = factory_->Create(TapRunDataPath(base_path_));
}

void EfmRunTapWriter::Write(std::span<const EfmRun> runs) {
  std::vector<std::byte> bytes;
  for (const EfmRun& run : runs) {
    const double start =
        EfmBitTimeS(*timing_, run.start_bit, input_first_frame_);
    const double end = EfmBitTimeS(*timing_, run.start_bit + run.length_bits,
                                   input_first_frame_);
    if (end > range_begin_s_ && start < range_end_s_) {
      AppendInt64(run.start_bit, &bytes);
      AppendInt64(run.length_bits, &bytes);
      AppendInt8(run.level, &bytes);
      ++written_;
    }
  }
  if (!bytes.empty()) {
    data_->Write(bytes);
  }
}

void EfmRunTapWriter::Finish() {
  data_->Close();
  std::string text =
      DescriptorHeader(identity_, "runs", TapRunDataPath(base_path_));
  text += "record_bytes: 17\n";
  text += "fields:\n";
  text += "  - {name: start_bit, type: int64_le}\n";
  text += "  - {name: length_bits, type: int64_le}\n";
  text += "  - {name: level, type: int8}\n";
  text += "bit_rate_hz: " + std::to_string(kEfmChannelBitRateHz) + "\n";
  text += "input_first_frame: " + std::to_string(input_first_frame_) + "\n";
  text += "range_begin_s: " + FormatDouble(range_begin_s_) + "\n";
  text += "range_end_s: " + FormatDouble(range_end_s_) + "\n";
  text += "record_count: " + std::to_string(written_) + "\n";
  WriteDescriptor(factory_, base_path_, text);
}

}  // namespace ld_creator
