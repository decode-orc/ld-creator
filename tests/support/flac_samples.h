/*
 * File:        flac_samples.h
 * Module:      tests
 * Purpose:     Decodes a FLAC stream's samples and header for the S14 tests
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <FLAC/stream_decoder.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace ld_creator::test {

// A decoded FLAC stream: its samples (mono 16-bit), its STREAMINFO and its
// Vorbis comments.
struct DecodedFlac {
  std::vector<std::int16_t> samples;
  std::uint32_t sample_rate = 0;
  std::uint32_t channels = 0;
  std::uint32_t bits_per_sample = 0;
  std::uint64_t total_samples = 0;
  std::map<std::string, std::string> comments;
};

namespace flac_detail {

struct Reader {
  const std::vector<std::byte>* bytes = nullptr;
  std::size_t position = 0;
  DecodedFlac decoded;
  bool error = false;
};

inline FLAC__StreamDecoderReadStatus Read(const FLAC__StreamDecoder* /*d*/,
                                          FLAC__byte buffer[],
                                          std::size_t* bytes, void* data) {
  auto* reader = static_cast<Reader*>(data);
  const std::size_t left = reader->bytes->size() - reader->position;
  if (left == 0) {
    *bytes = 0;
    return FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
  }
  const std::size_t count = std::min(*bytes, left);
  std::memcpy(buffer, reader->bytes->data() + reader->position, count);
  reader->position += count;
  *bytes = count;
  return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
}

inline FLAC__StreamDecoderWriteStatus Write(const FLAC__StreamDecoder* /*d*/,
                                            const FLAC__Frame* frame,
                                            const FLAC__int32* const buffer[],
                                            void* data) {
  auto* reader = static_cast<Reader*>(data);
  for (std::uint32_t i = 0; i < frame->header.blocksize; ++i) {
    reader->decoded.samples.push_back(static_cast<std::int16_t>(buffer[0][i]));
  }
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

inline void Metadata(const FLAC__StreamDecoder* /*d*/,
                     const FLAC__StreamMetadata* metadata, void* data) {
  auto* reader = static_cast<Reader*>(data);
  if (metadata->type == FLAC__METADATA_TYPE_STREAMINFO) {
    const auto& info = metadata->data.stream_info;
    reader->decoded.sample_rate = info.sample_rate;
    reader->decoded.channels = info.channels;
    reader->decoded.bits_per_sample = info.bits_per_sample;
    reader->decoded.total_samples = info.total_samples;
  } else if (metadata->type == FLAC__METADATA_TYPE_VORBIS_COMMENT) {
    const auto& comments = metadata->data.vorbis_comment;
    for (std::uint32_t i = 0; i < comments.num_comments; ++i) {
      const std::string entry(
          reinterpret_cast<const char*>(comments.comments[i].entry),
          comments.comments[i].length);
      const std::size_t equals = entry.find('=');
      reader->decoded.comments[entry.substr(0, equals)] =
          equals == std::string::npos ? "" : entry.substr(equals + 1);
    }
  }
}

inline void Error(const FLAC__StreamDecoder* /*d*/,
                  FLAC__StreamDecoderErrorStatus /*status*/, void* data) {
  static_cast<Reader*>(data)->error = true;
}

}  // namespace flac_detail

// Decodes a whole FLAC stream held in memory. Throws std::runtime_error if
// it is not a valid FLAC stream.
inline DecodedFlac DecodeFlac(const std::vector<std::byte>& bytes) {
  flac_detail::Reader reader{.bytes = &bytes};
  FLAC__StreamDecoder* decoder = FLAC__stream_decoder_new();
  FLAC__stream_decoder_set_metadata_respond(decoder,
                                            FLAC__METADATA_TYPE_VORBIS_COMMENT);
  const bool ok =
      FLAC__stream_decoder_init_stream(
          decoder, &flac_detail::Read, nullptr, nullptr, nullptr, nullptr,
          &flac_detail::Write, &flac_detail::Metadata, &flac_detail::Error,
          &reader) == FLAC__STREAM_DECODER_INIT_STATUS_OK &&
      FLAC__stream_decoder_process_until_end_of_stream(decoder);
  FLAC__stream_decoder_finish(decoder);
  FLAC__stream_decoder_delete(decoder);
  if (!ok || reader.error) {
    throw std::runtime_error("not a valid FLAC stream");
  }
  return reader.decoded;
}

// Reads an RF file's samples: a .s16's words as they are, a .flac's decoded.
inline std::vector<std::int16_t> ReadRfSamples(const std::string& path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    throw std::runtime_error("cannot open " + path);
  }
  std::vector<char> raw((std::istreambuf_iterator<char>(stream)),
                        std::istreambuf_iterator<char>());
  const std::string flac = ".flac";
  if (path.size() >= flac.size() &&
      path.compare(path.size() - flac.size(), flac.size(), flac) == 0) {
    std::vector<std::byte> bytes(raw.size());
    std::memcpy(bytes.data(), raw.data(), raw.size());
    return DecodeFlac(bytes).samples;
  }
  std::vector<std::int16_t> words(raw.size() / 2);
  for (std::size_t i = 0; i < words.size(); ++i) {
    const auto low = static_cast<std::uint8_t>(raw[2 * i]);
    const auto high = static_cast<std::uint8_t>(raw[(2 * i) + 1]);
    words[i] = static_cast<std::int16_t>(static_cast<std::uint16_t>(
        low | (static_cast<std::uint16_t>(high) << 8)));
  }
  return words;
}

}  // namespace ld_creator::test
