/*
 * File:        ddd_flac_word_sink.cpp
 * Module:      rf_sample_writer
 * Purpose:     S14: encodes the RF words as a DomesdayDuplicator .ddd.flac
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <FLAC/metadata.h>
#include <FLAC/stream_encoder.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>

#include "ld_creator/rf_capture/capture_quantiser.h"
#include "ld_creator/rf_sample_writer/rf_sample_writer.h"

namespace ld_creator {

namespace {

// DomesdayDuplicator ddd-gui capture_format.h: mono, 16 bits per sample.
constexpr std::uint32_t kFlacChannels = 1;
constexpr std::uint32_t kFlacBitsPerSample = 16;

// DomesdayDuplicator ddd-gui capture_format.h kFlacSampleRateLabel, and
// ld-decode lddecode/compress.py SAMPLE_RATE: FLAC's rate field stops at
// 655 350 Hz, so a 40 MHz capture is labelled 40 000 Hz (register
// S14.format).
constexpr std::uint32_t kFlacSampleRateLabel = 40'000;

// flac -8, as the DomesdayDuplicator and ld-compress write (register
// S14.format): the encoding is paid once, the storage for good.
constexpr std::uint32_t kFlacCompressionLevel = 8;

// The DomesdayDuplicator's and ld-compress's thread cap: past it the encode
// stops gaining.
constexpr unsigned int kMaximumFlacThreads = 8;

// DomesdayDuplicator ddd-gui capture_provenance.h: the real rate, which the
// FLAC header cannot hold, and the decimation (1: every sample).
constexpr const char* kTagEncoder = "ENCODER";
constexpr const char* kTagSampleRate = "DDD_SAMPLE_RATE_HZ";
constexpr const char* kTagDecimation = "DDD_DECIMATION";
constexpr const char* kUndecimated = "1";

}  // namespace

struct DddFlacWordSink::Encoder {
  FLAC__StreamEncoder* encoder = nullptr;
  FLAC__StreamMetadata* comments = nullptr;
  IByteSink* sink = nullptr;
  std::int64_t total_samples = 0;
  std::int64_t written = 0;
  bool finished = false;
  // A sink failure inside libFLAC's callback, rethrown on the caller's
  // thread: an exception cannot cross libFLAC's C frames.
  std::exception_ptr failure;
  std::vector<FLAC__int32> scratch;

  static FLAC__StreamEncoderWriteStatus WriteBytes(
      const FLAC__StreamEncoder* /*encoder*/, const FLAC__byte buffer[],
      std::size_t bytes, std::uint32_t /*samples*/,
      std::uint32_t /*current_frame*/, void* client_data) {
    auto* const self = static_cast<Encoder*>(client_data);
    try {
      self->sink->Write(std::span<const std::byte>(
          reinterpret_cast<const std::byte*>(buffer), bytes));
    } catch (...) {
      self->failure = std::current_exception();
      return FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
    }
    return FLAC__STREAM_ENCODER_WRITE_STATUS_OK;
  }

  [[noreturn]] void Fail(const char* context) const {
    if (failure) {
      std::rethrow_exception(failure);
    }
    throw std::runtime_error(
        std::string(".ddd.flac: ") + context + ": " +
        FLAC__StreamEncoderStateString[FLAC__stream_encoder_get_state(
            encoder)]);
  }

  ~Encoder() {
    if (encoder != nullptr) {
      FLAC__stream_encoder_delete(encoder);
    }
    if (comments != nullptr) {
      FLAC__metadata_object_delete(comments);
    }
  }
};

namespace {

void AppendComment(FLAC__StreamMetadata* comments, const char* name,
                   const std::string& value) {
  FLAC__StreamMetadata_VorbisComment_Entry entry{};
  if (!FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(
          &entry, name, value.c_str()) ||
      !FLAC__metadata_object_vorbiscomment_append_comment(comments, entry,
                                                          /*copy=*/false)) {
    throw std::runtime_error(std::string(".ddd.flac: cannot add the ") + name +
                             " comment");
  }
}

}  // namespace

DddFlacWordSink::DddFlacWordSink(const DddFlacSettings& settings,
                                 IByteSink* sink)
    : encoder_(std::make_unique<Encoder>()) {
  assert(sink != nullptr);
  if (settings.total_samples <= 0) {
    throw std::invalid_argument(".ddd.flac: the sample count must be positive");
  }
  Encoder& state = *encoder_;
  state.sink = sink;
  state.total_samples = settings.total_samples;
  state.encoder = FLAC__stream_encoder_new();
  state.comments =
      FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
  if (state.encoder == nullptr || state.comments == nullptr) {
    throw std::runtime_error(".ddd.flac: cannot allocate the encoder");
  }
  AppendComment(state.comments, kTagEncoder, settings.encoder);
  AppendComment(state.comments, kTagSampleRate, std::to_string(kCaptureRateHz));
  AppendComment(state.comments, kTagDecimation, kUndecimated);

  FLAC__StreamEncoder* const encoder = state.encoder;
  bool ok =
      FLAC__stream_encoder_set_channels(encoder, kFlacChannels) &&
      FLAC__stream_encoder_set_bits_per_sample(encoder, kFlacBitsPerSample) &&
      FLAC__stream_encoder_set_sample_rate(encoder, kFlacSampleRateLabel) &&
      FLAC__stream_encoder_set_compression_level(encoder,
                                                 kFlacCompressionLevel) &&
      FLAC__stream_encoder_set_verify(encoder, false) &&
      // The count STREAMINFO states, there being no seek to patch it.
      FLAC__stream_encoder_set_total_samples_estimate(
          encoder, static_cast<FLAC__uint64>(settings.total_samples)) &&
      FLAC__stream_encoder_set_metadata(encoder, &state.comments, 1);
  const unsigned int threads =
      std::clamp(settings.threads, 1U, kMaximumFlacThreads);
  ok = ok && FLAC__stream_encoder_set_num_threads(encoder, threads) ==
                 FLAC__STREAM_ENCODER_SET_NUM_THREADS_OK;
  if (!ok) {
    throw std::runtime_error(".ddd.flac: cannot configure the encoder");
  }
  // No seek or tell callback: the sink streams, so libFLAC leaves the
  // STREAMINFO it wrote first (with the count above) as it is.
  const FLAC__StreamEncoderInitStatus status = FLAC__stream_encoder_init_stream(
      encoder, &Encoder::WriteBytes, nullptr, nullptr, nullptr, &state);
  if (status != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
    if (state.failure) {
      std::rethrow_exception(state.failure);
    }
    throw std::runtime_error(
        std::string(".ddd.flac: cannot start the encoder: ") +
        FLAC__StreamEncoderInitStatusString[status]);
  }
}

DddFlacWordSink::~DddFlacWordSink() = default;

void DddFlacWordSink::Write(std::span<const std::int16_t> words) {
  Encoder& state = *encoder_;
  if (state.finished) {
    throw std::logic_error(".ddd.flac: write after Finish()");
  }
  state.scratch.assign(words.begin(), words.end());
  if (!FLAC__stream_encoder_process_interleaved(
          state.encoder, state.scratch.data(),
          static_cast<std::uint32_t>(state.scratch.size()))) {
    state.Fail("encoding failed");
  }
  state.written += static_cast<std::int64_t>(words.size());
}

void DddFlacWordSink::Finish() {
  Encoder& state = *encoder_;
  if (state.finished) {
    return;
  }
  state.finished = true;
  if (state.written != state.total_samples) {
    throw std::logic_error(".ddd.flac: " + std::to_string(state.written) +
                           " samples written, but STREAMINFO states " +
                           std::to_string(state.total_samples));
  }
  if (!FLAC__stream_encoder_finish(state.encoder)) {
    state.Fail("finishing failed");
  }
  state.sink->Close();
}

}  // namespace ld_creator
