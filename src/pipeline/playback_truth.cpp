/*
 * File:        playback_truth.cpp
 * Module:      pipeline
 * Purpose:     The played sequence of a run with playback events
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/pipeline/playback_truth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <stdexcept>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/project/number_format.h"
#include "ld_creator/rf_capture/capture_quantiser.h"

namespace ld_creator {

namespace {

// Recording times within this of a field boundary are on it: far below a
// sample period, and far above the rounding in the offsets.
constexpr double kBoundarySlackS = 1e-9;

// The first sample at `rate_hz`, counted from 0 at time 0, at or after
// `time_s`.
std::int64_t FirstSampleAtOrAfter(double time_s, double rate_hz) {
  return static_cast<std::int64_t>(
      std::ceil((time_s * rate_hz) - (kBoundarySlackS * rate_hz)));
}

// The field index (2·frame + field − 1, from the run's first frame) whose
// span holds recording time `time_s`, treating a time within the slack of
// a boundary as the boundary.
std::int64_t DiscFieldAt(double time_s, double field_s) {
  return static_cast<std::int64_t>(
      std::floor((time_s + kBoundarySlackS) / field_s));
}

SplicePosition PositionAt(double disc_time_s, const StandardTiming& timing,
                          std::int64_t first_frame) {
  const double frame_s = 1.0 / timing.frame_rate_hz_value;
  const double line_s = frame_s / static_cast<double>(timing.lines_per_frame);
  const std::int64_t field = DiscFieldAt(disc_time_s, FieldPeriod(timing));
  const std::int64_t frame = field / 2;
  const double into_frame_s =
      std::max(0.0, disc_time_s - PlaybackFieldStart(timing, 2 * frame, 0.0));
  const auto line = std::min<std::int64_t>(
      static_cast<std::int64_t>(std::floor(into_frame_s / line_s)),
      timing.lines_per_frame - 1);
  return {.frame = first_frame + frame,
          .field = static_cast<int>(field % 2) + 1,
          .line = line + 1,
          .line_time_s = into_frame_s - (static_cast<double>(line) * line_s)};
}

std::string PositionJson(const SplicePosition& position) {
  return "{\"frame\": " + std::to_string(position.frame) +
         ", \"field\": " + std::to_string(position.field) +
         ", \"line\": " + std::to_string(position.line) +
         ", \"line_time_s\": " + FormatDouble(position.line_time_s) + "}";
}

// Writes `value` as `bytes` little-endian bytes.
void PutLittleEndian(std::uint64_t value, int bytes,
                     std::vector<std::byte>* out) {
  constexpr int kBitsPerByte = 8;
  constexpr std::uint64_t kByteMask = 0xFF;
  for (int k = 0; k < bytes; ++k) {
    out->push_back(
        static_cast<std::byte>((value >> (kBitsPerByte * k)) & kByteMask));
  }
}

void PutTag(const char* tag, std::vector<std::byte>* out) {
  for (int k = 0; k < 4; ++k) {
    out->push_back(static_cast<std::byte>(tag[k]));
  }
}

// The input WAV sample nearest recording time `disc_time_s` of a run from
// frame `first_frame`: A1's sample times inverted.
std::int64_t AudioSampleNearest(const StandardTiming& timing,
                                double disc_time_s, std::int64_t first_frame) {
  const double origin_s = AudioSampleTimeS(timing, 0, first_frame);
  return std::llround((disc_time_s - origin_s) *
                      static_cast<double>(kAudioSampleRateHz));
}

}  // namespace

std::string PlaybackTruthPath(const std::string& rf_path) {
  return RfPathStem(rf_path) + ".playback.json";
}

std::string PlayedAudioPath(const std::string& rf_path) {
  return RfPathStem(rf_path) + ".played.wav";
}

std::string PlayedEfmPath(const std::string& rf_path) {
  return RfPathStem(rf_path) + ".played.efm";
}

bool HasPlaybackDisturbances(const PlaybackSchedule& schedule) {
  if (schedule.HasTrackingSpans()) {
    return true;
  }
  return std::any_of(
      schedule.Segments().begin(), schedule.Segments().end(),
      [](const PlaybackSegment& segment) { return segment.IsWarped(); });
}

std::vector<PlaybackDisturbance> PlaybackDisturbances(
    const PlaybackSchedule& schedule, double focus_limit_m,
    double static_focus_m) {
  const auto rate = static_cast<double>(kCaptureRateHz);
  std::vector<PlaybackDisturbance> spans;
  const auto add = [&](const char* kind, double start_s, double end_s) {
    if (end_s > start_s) {
      spans.push_back({.kind = kind,
                       .start_s = start_s,
                       .end_s = end_s,
                       .first_rf_sample = FirstSampleAtOrAfter(start_s, rate),
                       .end_rf_sample = FirstSampleAtOrAfter(end_s, rate)});
    }
  };
  for (const PlaybackSegment& segment : schedule.Segments()) {
    if (segment.IsWarped()) {
      const double from_s = segment.start_s + segment.hold_s;
      add("run_up", from_s, std::min(from_s + segment.ramp_s, segment.end_s));
    }
  }
  for (const TrackingSpan& span : schedule.TrackingSpans()) {
    switch (span.kind) {
      case TrackingSpanKind::kFocus:
        add("focus", span.start_s, span.end_s);
        break;
      case TrackingSpanKind::kOpenLoop:
        add("open_loop", span.start_s, span.end_s);
        break;
      case TrackingSpanKind::kCrossing:
        add("crossing", span.start_s, span.end_s);
        break;
      case TrackingSpanKind::kSettling:
        add("settling", span.start_s, span.end_s);
        break;
    }
  }
  for (const RunDropout& dropout :
       NoSignalDropouts(schedule, focus_limit_m, static_focus_m)) {
    add("no_signal", dropout.start_s, dropout.end_s);
  }
  std::stable_sort(
      spans.begin(), spans.end(),
      [](const PlaybackDisturbance& a, const PlaybackDisturbance& b) {
        return a.start_s < b.start_s;
      });
  return spans;
}

std::vector<RunDropout> NoSignalDropouts(const PlaybackSchedule& schedule,
                                         double focus_limit_m,
                                         double static_focus_m) {
  std::vector<RunDropout> dropouts;
  for (const TrackingSpan& span : schedule.TrackingSpans()) {
    if (span.kind != TrackingSpanKind::kFocus) {
      continue;
    }
    // The focus error moves linearly from f + z₀ towards f, which the
    // validator keeps within the limit, so the span with no signal is at
    // the path's start (S11 note, "Loss of tracking").
    const double beyond =
        std::abs(static_focus_m + span.focus_from_m) - focus_limit_m;
    if (beyond > 0.0 && span.focus_rate_m_per_s > 0.0) {
      dropouts.push_back(
          {.start_s = span.start_s,
           .end_s = std::min(span.end_s,
                             span.start_s + (beyond / span.focus_rate_m_per_s)),
           .depth = 1.0,
           .defect = kNoSignalDefect});
    }
  }
  return dropouts;
}

std::vector<PlayedField> PlayedFields(const PlaybackSchedule& schedule,
                                      const StandardTiming& timing,
                                      std::int64_t first_frame) {
  const double field_s = FieldPeriod(timing);
  const auto rate = static_cast<double>(kCaptureRateHz);
  // The disturbed spans in RF samples (the no-signal span lies within a
  // focus span, so the limit does not matter here).
  std::vector<std::pair<std::int64_t, std::int64_t>> disturbed;
  for (const PlaybackDisturbance& span :
       PlaybackDisturbances(schedule, 0.0, 0.0)) {
    disturbed.emplace_back(span.first_rf_sample, span.end_rf_sample);
  }
  std::vector<PlayedField> fields;
  for (const PlaybackSegment& segment : schedule.Segments()) {
    const double begin = segment.DiscTimeAt(segment.start_s);
    const double end = segment.DiscTimeAt(segment.end_s);
    for (std::int64_t field = DiscFieldAt(begin, field_s);
         static_cast<double>(field) * field_s < end - kBoundarySlackS;
         ++field) {
      const double field_begin = static_cast<double>(field) * field_s;
      const double field_end = field_begin + field_s;
      const double from = std::max(begin, field_begin);
      const double to = std::min(end, field_end);
      const std::int64_t first_sample =
          FirstSampleAtOrAfter(segment.PlaybackTimeAt(from), rate);
      const std::int64_t end_sample =
          FirstSampleAtOrAfter(segment.PlaybackTimeAt(to), rate);
      if (end_sample <= first_sample) {
        continue;
      }
      const bool on_track = std::none_of(
          disturbed.begin(), disturbed.end(), [&](const auto& span) {
            return span.first < end_sample && first_sample < span.second;
          });
      fields.push_back({.first_rf_sample = first_sample,
                        .end_rf_sample = end_sample,
                        .frame = first_frame + (field / 2),
                        .field = static_cast<int>(field % 2) + 1,
                        .whole = from - field_begin < kBoundarySlackS &&
                                 field_end - to < kBoundarySlackS,
                        .on_track = on_track});
    }
  }
  return fields;
}

std::vector<PlaybackSplice> PlaybackSplices(const PlaybackSchedule& schedule,
                                            const StandardTiming& timing,
                                            std::int64_t first_frame) {
  const std::vector<PlaybackSegment>& segments = schedule.Segments();
  std::vector<PlaybackSplice> splices;
  for (std::size_t k = 1; k < segments.size(); ++k) {
    const PlaybackSegment& before = segments[k - 1];
    const PlaybackSegment& after = segments[k];
    const double time_s = after.start_s;
    splices.push_back(
        {.rf_sample =
             FirstSampleAtOrAfter(time_s, static_cast<double>(kCaptureRateHz)),
         .playback_time_s = time_s,
         .commanded = after.commanded,
         .loop_closed = after.loop_closed,
         .tracks = after.tracks,
         .from = PositionAt(before.DiscTimeAt(time_s), timing, first_frame),
         .to = PositionAt(after.DiscTimeAt(time_s), timing, first_frame)});
  }
  return splices;
}

std::vector<RunDropout> PlayedDropouts(const std::vector<RunDropout>& disc,
                                       const PlaybackSchedule& schedule) {
  std::vector<RunDropout> played;
  for (const PlaybackSegment& segment : schedule.Segments()) {
    const double begin = segment.DiscTimeAt(segment.start_s);
    const double end = segment.DiscTimeAt(segment.end_s);
    for (const RunDropout& dropout : disc) {
      const double from = std::max(begin, dropout.start_s);
      const double to = std::min(end, dropout.end_s);
      if (!(to > from)) {
        continue;
      }
      RunDropout row = dropout;
      row.start_s = segment.PlaybackTimeAt(from);
      row.end_s = segment.PlaybackTimeAt(to);
      played.push_back(row);
    }
  }
  return played;
}

std::vector<EfmBitSpan> PlayedEfmBits(const PlaybackSchedule& schedule,
                                      const StandardTiming& timing,
                                      std::int64_t first_frame) {
  const double origin_s = EfmBitTimeS(timing, 0, first_frame);
  const auto bit_rate = static_cast<double>(kEfmChannelBitRateHz);
  std::vector<EfmBitSpan> spans;
  for (const PlaybackSegment& segment : schedule.Segments()) {
    spans.push_back(
        {.first_bit = FirstSampleAtOrAfter(
             segment.DiscTimeAt(segment.start_s) - origin_s, bit_rate),
         .end_bit = FirstSampleAtOrAfter(
             segment.DiscTimeAt(segment.end_s) - origin_s, bit_rate)});
  }
  return spans;
}

std::vector<PlayedEfmSegment> WritePlayedEfm(
    const std::vector<EfmBitSpan>& spans, IEfmRunSource* runs,
    IByteSink* sink) {
  // The union of the spans, so a run read more than once is held once.
  std::vector<EfmBitSpan> merged = spans;
  std::sort(merged.begin(), merged.end(),
            [](const EfmBitSpan& a, const EfmBitSpan& b) {
              return a.first_bit < b.first_bit;
            });
  std::vector<EfmBitSpan> held;
  for (const EfmBitSpan& span : merged) {
    if (span.end_bit <= span.first_bit) {
      continue;
    }
    if (!held.empty() && span.first_bit <= held.back().end_bit) {
      held.back().end_bit = std::max(held.back().end_bit, span.end_bit);
    } else {
      held.push_back(span);
    }
  }

  // The EFM runs wholly within the union, in bit order.
  struct HeldRun {
    std::int64_t start_bit = 0;
    std::uint8_t t_value = 0;
  };
  std::vector<HeldRun> kept;
  std::vector<EfmRun> batch;
  std::size_t interval = 0;
  bool more = !held.empty();
  while (more && runs->ReadRuns(&batch)) {
    for (const EfmRun& run : batch) {
      const std::int64_t end = run.start_bit + run.length_bits;
      while (interval < held.size() && held[interval].end_bit < end) {
        ++interval;
      }
      if (interval == held.size()) {
        more = false;
        break;
      }
      if (run.level != 0 && run.start_bit >= held[interval].first_bit) {
        kept.push_back({.start_bit = run.start_bit,
                        .t_value = static_cast<std::uint8_t>(run.length_bits)});
      }
    }
  }

  std::vector<PlayedEfmSegment> played;
  std::vector<std::byte> bytes;
  std::int64_t written = 0;
  for (const EfmBitSpan& span : spans) {
    auto first = std::lower_bound(kept.begin(), kept.end(), span.first_bit,
                                  [](const HeldRun& run, std::int64_t bit) {
                                    return run.start_bit < bit;
                                  });
    bytes.clear();
    EfmBitSpan whole = span;
    for (auto it = first;
         it != kept.end() && it->start_bit + it->t_value <= span.end_bit;
         ++it) {
      if (bytes.empty()) {
        whole.first_bit = it->start_bit;
      }
      bytes.push_back(static_cast<std::byte>(it->t_value));
      whole.end_bit = it->start_bit + it->t_value;
    }
    const auto count = static_cast<std::int64_t>(bytes.size());
    played.push_back({.first_t_value = written,
                      .end_t_value = written + count,
                      .runs = whole});
    written += count;
    if (!bytes.empty()) {
      sink->Write(bytes);
    }
  }
  sink->Close();
  return played;
}

std::string SerializePlaybackTruth(const PreparedRun& run,
                                   const PlaybackSchedule& schedule,
                                   std::int64_t rf_sample_count, bool audio,
                                   const std::vector<PlayedEfmSegment>* efm) {
  const StandardTiming& timing = TimingFor(run.standard);
  const std::int64_t first_frame = run.config.input.first_frame;
  const auto rate = static_cast<double>(kCaptureRateHz);
  // The loss-of-tracking keys are written only for a playback that has
  // them, so a playback without them is written as before.
  const bool disturbed = HasPlaybackDisturbances(schedule);
  std::string json = "{\n";
  json += "  \"format\": \"ld-creator-playback\",\n";
  json += "  \"format_version\": 1,\n";
  json += std::string("  \"video_standard\": \"") +
          (run.standard == VideoStandard::kPal ? "pal" : "ntsc") + "\",\n";
  json += std::string("  \"disc_format\": \"") +
          ToString(run.config.disc_cutter.format) + "\",\n";
  json += "  \"input_first_frame\": " + std::to_string(first_frame) + ",\n";
  json += "  \"field_period_s\": " + FormatDouble(FieldPeriod(timing)) + ",\n";
  json += "  \"rf_sample_rate_hz\": " + std::to_string(kCaptureRateHz) + ",\n";
  json += "  \"rf_sample_count\": " + std::to_string(rf_sample_count) + ",\n";
  json += "  \"duration_s\": " + FormatDouble(schedule.Duration()) + ",\n";

  json += "  \"segments\": [";
  const std::vector<PlaybackSegment>& segments = schedule.Segments();
  const std::vector<EfmBitSpan> bits =
      PlayedEfmBits(schedule, timing, first_frame);
  if (efm != nullptr && efm->size() != segments.size()) {
    throw std::logic_error("the played EFM must have one entry per segment");
  }
  for (std::size_t k = 0; k < segments.size(); ++k) {
    const PlaybackSegment& segment = segments[k];
    json += std::string(k == 0 ? "\n" : ",\n") +
            "    {\"start_s\": " + FormatDouble(segment.start_s) +
            ", \"end_s\": " + FormatDouble(segment.end_s) +
            ", \"disc_offset_s\": " + FormatDouble(segment.disc_offset_s) +
            ", \"first_rf_sample\": " +
            std::to_string(FirstSampleAtOrAfter(segment.start_s, rate)) +
            ", \"end_rf_sample\": " +
            std::to_string(FirstSampleAtOrAfter(segment.end_s, rate));
    if (segment.IsWarped()) {
      json += ", \"speed_start\": " + FormatDouble(segment.speed_start) +
              ", \"hold_s\": " + FormatDouble(segment.hold_s) +
              ", \"ramp_s\": " + FormatDouble(segment.ramp_s);
    }
    if (audio) {
      const auto audio_rate = static_cast<double>(kAudioSampleRateHz);
      const double origin_s = AudioSampleTimeS(timing, 0, 0);
      const std::int64_t first_played =
          FirstSampleAtOrAfter(segment.start_s - origin_s, audio_rate);
      json +=
          ", \"first_played_audio_sample\": " + std::to_string(first_played) +
          ", \"end_played_audio_sample\": " +
          std::to_string(
              FirstSampleAtOrAfter(segment.end_s - origin_s, audio_rate)) +
          ", \"first_input_audio_sample\": " +
          std::to_string(AudioSampleNearest(
              timing,
              segment.DiscTimeAt(AudioSampleTimeS(timing, first_played, 0)),
              first_frame));
    }
    if (efm != nullptr) {
      const PlayedEfmSegment& played = (*efm)[k];
      json +=
          ", \"first_efm_bit\": " + std::to_string(bits[k].first_bit) +
          ", \"end_efm_bit\": " + std::to_string(bits[k].end_bit) +
          ", \"first_played_t_value\": " +
          std::to_string(played.first_t_value) +
          ", \"end_played_t_value\": " + std::to_string(played.end_t_value) +
          ", \"first_whole_run_bit\": " +
          std::to_string(played.runs.first_bit) +
          ", \"end_whole_run_bit\": " + std::to_string(played.runs.end_bit);
    }
    json += "}";
  }
  json += "\n  ],\n";

  json += "  \"fields\": [";
  const std::vector<PlayedField> fields =
      PlayedFields(schedule, timing, first_frame);
  for (std::size_t k = 0; k < fields.size(); ++k) {
    const PlayedField& field = fields[k];
    json += std::string(k == 0 ? "\n" : ",\n") + "    {\"first_rf_sample\": " +
            std::to_string(field.first_rf_sample) +
            ", \"end_rf_sample\": " + std::to_string(field.end_rf_sample) +
            ", \"frame\": " + std::to_string(field.frame) +
            ", \"field\": " + std::to_string(field.field) +
            ", \"whole\": " + (field.whole ? "true" : "false") +
            (disturbed ? std::string(", \"on_track\": ") +
                             (field.on_track ? "true" : "false")
                       : std::string()) +
            "}";
  }
  json += "\n  ],\n";

  json += "  \"splices\": [";
  const std::vector<PlaybackSplice> splices =
      PlaybackSplices(schedule, timing, first_frame);
  for (std::size_t k = 0; k < splices.size(); ++k) {
    const PlaybackSplice& splice = splices[k];
    json += std::string(k == 0 ? "\n" : ",\n") +
            "    {\"rf_sample\": " + std::to_string(splice.rf_sample) +
            ", \"playback_time_s\": " + FormatDouble(splice.playback_time_s) +
            ", \"kind\": \"" +
            (splice.loop_closed ? "loop_closed"
             : splice.commanded ? "commanded"
                                : "unintended") +
            "\", \"tracks\": " + std::to_string(splice.tracks) +
            ", \"from\": " + PositionJson(splice.from) +
            ", \"to\": " + PositionJson(splice.to) + "}";
  }
  if (!disturbed) {
    json += splices.empty() ? "]\n" : "\n  ]\n";
    json += "}\n";
    return json;
  }
  json += splices.empty() ? "],\n" : "\n  ],\n";
  constexpr double kMetresPerUm = 1e-6;
  const ProjectConfig& config = run.config;
  const std::vector<PlaybackDisturbance> spans = PlaybackDisturbances(
      schedule,
      FocusSignalLimit(config.disc_cutter.track_pitch_um * kMetresPerUm,
                       config.optical_readout.numerical_aperture),
      config.playback_mechanics.focus_error_um * kMetresPerUm);
  json += "  \"disturbances\": [";
  for (std::size_t k = 0; k < spans.size(); ++k) {
    const PlaybackDisturbance& span = spans[k];
    json += std::string(k == 0 ? "\n" : ",\n") + "    {\"kind\": \"" +
            span.kind + "\", \"start_s\": " + FormatDouble(span.start_s) +
            ", \"end_s\": " + FormatDouble(span.end_s) +
            ", \"first_rf_sample\": " + std::to_string(span.first_rf_sample) +
            ", \"end_rf_sample\": " + std::to_string(span.end_rf_sample) + "}";
  }
  json += spans.empty() ? "]\n" : "\n  ]\n";
  json += "}\n";
  return json;
}

void WritePlayedAudio(const PreparedRun& run, const PlaybackSchedule& schedule,
                      IByteSource* wav, IByteSink* sink) {
  const StandardTiming& timing = TimingFor(run.standard);
  const std::int64_t first_frame = run.config.input.first_frame;
  const WavLayout& layout = run.audio_layout;
  const auto audio_rate = static_cast<double>(kAudioSampleRateHz);
  const double origin_s = AudioSampleTimeS(timing, 0, 0);
  const std::int64_t count = std::max<std::int64_t>(
      0, FirstSampleAtOrAfter(schedule.Duration() - origin_s, audio_rate));
  // RIFF header (CVBS spec, "WAV File Format"): PCM, 2 channels, 48 kHz,
  // 24 bits.
  constexpr std::uint64_t kRiffHeaderTail = 36;
  constexpr std::uint64_t kFmtChunkBytes = 16;
  constexpr std::uint64_t kPcm = 1;
  const auto data_bytes =
      static_cast<std::uint64_t>(count * kAudioBytesPerSampleFrame);
  std::vector<std::byte> header;
  PutTag("RIFF", &header);
  PutLittleEndian(kRiffHeaderTail + data_bytes, 4, &header);
  PutTag("WAVE", &header);
  PutTag("fmt ", &header);
  PutLittleEndian(kFmtChunkBytes, 4, &header);
  PutLittleEndian(kPcm, 2, &header);
  PutLittleEndian(kAudioChannels, 2, &header);
  PutLittleEndian(kAudioSampleRateHz, 4, &header);
  PutLittleEndian(kAudioSampleRateHz * kAudioBytesPerSampleFrame, 4, &header);
  PutLittleEndian(kAudioBytesPerSampleFrame, 2, &header);
  PutLittleEndian(kAudioBitsPerSample, 2, &header);
  PutTag("data", &header);
  PutLittleEndian(data_bytes, 4, &header);
  sink->Write(header);

  // In batches: a forward read maps consecutive samples to consecutive
  // input samples, read at once.
  constexpr std::int64_t kBatch = 4096;
  constexpr std::int64_t kBatchReadLimit = 4 * kBatch;
  std::vector<std::int64_t> indices;
  std::vector<std::byte> input;
  std::vector<std::byte> output;
  for (std::int64_t first = 0; first < count; first += kBatch) {
    const std::int64_t n = std::min(kBatch, count - first);
    indices.resize(static_cast<std::size_t>(n));
    for (std::int64_t m = 0; m < n; ++m) {
      const double time_s = AudioSampleTimeS(timing, first + m, 0);
      indices[static_cast<std::size_t>(m)] =
          AudioSampleNearest(timing, schedule.DiscTimeAt(time_s), first_frame);
    }
    const auto [low, high] =
        std::minmax_element(indices.begin(), indices.end());
    const std::int64_t begin =
        std::clamp<std::int64_t>(*low, 0, layout.sample_count);
    const std::int64_t end =
        std::clamp<std::int64_t>(*high + 1, begin, layout.sample_count);
    // A batch across a long jump reads its samples one at a time.
    const bool at_once = end - begin <= kBatchReadLimit;
    if (at_once) {
      input.resize(
          static_cast<std::size_t>((end - begin) * kAudioBytesPerSampleFrame));
      if (!input.empty()) {
        wav->Read(layout.data_offset + (begin * kAudioBytesPerSampleFrame),
                  input);
      }
    }
    output.assign(static_cast<std::size_t>(n * kAudioBytesPerSampleFrame),
                  std::byte{0});
    std::array<std::byte, kAudioBytesPerSampleFrame> frame{};
    for (std::int64_t m = 0; m < n; ++m) {
      const std::int64_t index = indices[static_cast<std::size_t>(m)];
      if (index < 0 || index >= layout.sample_count) {
        continue;  // Beyond the WAV: silence.
      }
      const auto to = output.begin() + (m * kAudioBytesPerSampleFrame);
      if (at_once) {
        std::copy_n(
            input.begin() + ((index - begin) * kAudioBytesPerSampleFrame),
            kAudioBytesPerSampleFrame, to);
      } else {
        wav->Read(layout.data_offset + (index * kAudioBytesPerSampleFrame),
                  frame);
        std::copy(frame.begin(), frame.end(), to);
      }
    }
    sink->Write(output);
  }
  sink->Close();
}

}  // namespace ld_creator
