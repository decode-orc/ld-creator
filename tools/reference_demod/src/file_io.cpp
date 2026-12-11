/*
 * File:        file_io.cpp
 * Module:      reference_demod
 * Purpose:     Reads RF, CVBS metadata and projects; writes CVBS and WAV
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "file_io.h"

#include <FLAC/stream_decoder.h>
#include <sqlite3.h>

#include <array>
#include <bit>
#include <cstring>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace reference_demod {
namespace {

static_assert(std::endian::native == std::endian::little,
              "the RF, CVBS and WAV files are little-endian");

// The DomesdayDuplicator word: (code − 512)·64 (docs/reference/rf-output.md).
constexpr double kDddWordScale = 64.0;
constexpr double kDddMidCode = 512.0;
// An ideal capture's full range: the int16 range.
constexpr double kIdealFullScale = 32768.0;
constexpr unsigned kRfBitsPerSample = 16;
// The low byte of a word, written little-endian.
constexpr std::uint32_t kByteMask = 0xFFU;

struct FlacState {
  std::vector<std::int16_t> words;
  std::string error;
};

FLAC__StreamDecoderWriteStatus OnWrite(const FLAC__StreamDecoder* /*decoder*/,
                                       const FLAC__Frame* frame,
                                       const FLAC__int32* const buffer[],
                                       void* client) {
  auto* state = static_cast<FlacState*>(client);
  if (frame->header.channels != 1 ||
      frame->header.bits_per_sample != kRfBitsPerSample) {
    state->error = "not a mono 16-bit RF capture";
    return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
  }
  const FLAC__int32* samples = buffer[0];
  for (unsigned i = 0; i < frame->header.blocksize; ++i) {
    state->words.push_back(static_cast<std::int16_t>(samples[i]));
  }
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

void OnMetadata(const FLAC__StreamDecoder* /*decoder*/,
                const FLAC__StreamMetadata* metadata, void* client) {
  auto* state = static_cast<FlacState*>(client);
  if (metadata->type == FLAC__METADATA_TYPE_STREAMINFO) {
    const auto& info = metadata->data.stream_info;
    if (info.channels != 1 || info.bits_per_sample != kRfBitsPerSample) {
      state->error = "not a mono 16-bit RF capture";
    }
    state->words.reserve(static_cast<std::size_t>(info.total_samples));
  }
}

void OnError(const FLAC__StreamDecoder* /*decoder*/,
             FLAC__StreamDecoderErrorStatus status, void* client) {
  static_cast<FlacState*>(client)->error =
      std::string("FLAC decode error: ") +
      FLAC__StreamDecoderErrorStatusString[status];
}

std::vector<std::int16_t> ReadFlacWords(const std::filesystem::path& path) {
  const std::unique_ptr<FLAC__StreamDecoder,
                        decltype(&FLAC__stream_decoder_delete)>
      decoder(FLAC__stream_decoder_new(), &FLAC__stream_decoder_delete);
  if (!decoder) {
    throw std::runtime_error("cannot create a FLAC decoder");
  }
  FlacState state;
  if (FLAC__stream_decoder_init_file(decoder.get(), path.c_str(), OnWrite,
                                     OnMetadata, OnError, &state) !=
      FLAC__STREAM_DECODER_INIT_STATUS_OK) {
    throw std::runtime_error(path.string() + ": cannot open as FLAC");
  }
  const bool ok =
      FLAC__stream_decoder_process_until_end_of_stream(decoder.get()) != 0;
  FLAC__stream_decoder_finish(decoder.get());
  if (!ok || !state.error.empty()) {
    throw std::runtime_error(
        path.string() + ": " +
        (state.error.empty() ? "FLAC decode failed" : state.error));
  }
  return std::move(state.words);
}

std::vector<char> ReadBytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error(path.string() + ": cannot open");
  }
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  in.seekg(0, std::ios::beg);
  std::vector<char> bytes(static_cast<std::size_t>(size));
  if (size > 0 && !in.read(bytes.data(), size)) {
    throw std::runtime_error(path.string() + ": cannot read");
  }
  return bytes;
}

template <typename T>
std::vector<T> ReadArray(const std::filesystem::path& path) {
  const std::vector<char> bytes = ReadBytes(path);
  if (bytes.size() % sizeof(T) != 0) {
    throw std::runtime_error(path.string() +
                             ": size is not a whole number of samples");
  }
  std::vector<T> out(bytes.size() / sizeof(T));
  std::memcpy(out.data(), bytes.data(), bytes.size());
  return out;
}

void Put(std::string& out, std::uint32_t value, int bytes) {
  for (int i = 0; i < bytes; ++i) {
    out.push_back(static_cast<char>((value >> (8 * i)) & kByteMask));
  }
}

}  // namespace

std::vector<std::int16_t> ReadRfWords(const std::filesystem::path& path) {
  if (path.extension() == ".flac") {
    return ReadFlacWords(path);
  }
  return ReadArray<std::int16_t>(path);
}

std::vector<double> RfLevels(std::span<const std::int16_t> words,
                             const std::string& profile) {
  std::vector<double> out(words.size());
  if (profile == "domesday_duplicator") {
    for (std::size_t i = 0; i < words.size(); ++i) {
      out[i] = (words[i] / kDddWordScale) / kDddMidCode;
    }
  } else if (profile == "ideal") {
    for (std::size_t i = 0; i < words.size(); ++i) {
      out[i] = words[i] / kIdealFullScale;
    }
  } else {
    throw std::runtime_error("unknown capture profile '" + profile + "'");
  }
  return out;
}

std::string CvbsPreset(const std::filesystem::path& cvbs_path) {
  std::filesystem::path meta = cvbs_path;
  meta.replace_extension(".meta");
  sqlite3* raw = nullptr;
  const std::string uri = "file:" + meta.string() + "?mode=ro";
  if (sqlite3_open_v2(uri.c_str(), &raw, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI,
                      nullptr) != SQLITE_OK) {
    const std::string message =
        raw != nullptr ? sqlite3_errmsg(raw) : "out of memory";
    sqlite3_close(raw);
    throw std::runtime_error(meta.string() + ": " + message);
  }
  const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw,
                                                              &sqlite3_close);
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(db.get(), "SELECT preset FROM cvbs_file", -1,
                         &statement, nullptr) != SQLITE_OK) {
    throw std::runtime_error(meta.string() + ": " + sqlite3_errmsg(db.get()));
  }
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> guard(
      statement, &sqlite3_finalize);
  if (sqlite3_step(statement) != SQLITE_ROW) {
    throw std::runtime_error(meta.string() + ": no cvbs_file row");
  }
  const unsigned char* text = sqlite3_column_text(statement, 0);
  if (text == nullptr) {
    throw std::runtime_error(meta.string() + ": no preset");
  }
  return reinterpret_cast<const char*>(text);
}

std::string ReadText(const std::filesystem::path& path) {
  const std::vector<char> bytes = ReadBytes(path);
  return {bytes.begin(), bytes.end()};
}

std::vector<double> ReadFloat64(const std::filesystem::path& path) {
  return ReadArray<double>(path);
}

std::vector<std::complex<double>> ReadComplex128(
    const std::filesystem::path& path) {
  return ReadArray<std::complex<double>>(path);
}

void AppendWords(std::ofstream& out, std::span<const std::int16_t> words) {
  out.write(reinterpret_cast<const char*>(words.data()),
            static_cast<std::streamsize>(words.size_bytes()));
  if (!out) {
    throw std::runtime_error("cannot write the CVBS output");
  }
}

void WriteFloat64(const std::filesystem::path& path,
                  std::span<const std::vector<double>> channels) {
  const std::size_t length = channels.empty() ? 0 : channels[0].size();
  std::vector<double> interleaved(length * channels.size());
  for (std::size_t i = 0; i < length; ++i) {
    for (std::size_t c = 0; c < channels.size(); ++c) {
      interleaved[i * channels.size() + c] = channels[c].at(i);
    }
  }
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(interleaved.data()),
            static_cast<std::streamsize>(interleaved.size() * sizeof(double)));
  if (!out) {
    throw std::runtime_error(path.string() + ": cannot write");
  }
}

void WriteWavFloat32(const std::filesystem::path& path,
                     std::span<const std::vector<double>> channels,
                     int rate_hz) {
  const std::size_t length = channels.empty() ? 0 : channels[0].size();
  std::vector<float> interleaved(length * channels.size());
  for (std::size_t i = 0; i < length; ++i) {
    for (std::size_t c = 0; c < channels.size(); ++c) {
      interleaved[i * channels.size() + c] =
          static_cast<float>(channels[c].at(i));
    }
  }
  const auto data_bytes =
      static_cast<std::uint32_t>(interleaved.size() * sizeof(float));
  const auto count = static_cast<std::uint32_t>(channels.size());
  // RIFF/WAVE, format 3 (IEEE float), 32 bits.
  constexpr std::uint32_t kFmtChunkBytes = 16;
  constexpr std::uint32_t kFloatFormat = 3;
  constexpr std::uint32_t kBitsPerSample = 32;
  constexpr std::uint32_t kHeaderTail = 36;
  std::string header;
  header += "RIFF";
  Put(header, kHeaderTail + data_bytes, 4);
  header += "WAVEfmt ";
  Put(header, kFmtChunkBytes, 4);
  Put(header, kFloatFormat, 2);
  Put(header, count, 2);
  Put(header, static_cast<std::uint32_t>(rate_hz), 4);
  Put(header, static_cast<std::uint32_t>(rate_hz) * 4 * count, 4);
  Put(header, 4 * count, 2);
  Put(header, kBitsPerSample, 2);
  header += "data";
  Put(header, data_bytes, 4);
  std::ofstream out(path, std::ios::binary);
  out.write(header.data(), static_cast<std::streamsize>(header.size()));
  out.write(reinterpret_cast<const char*>(interleaved.data()),
            static_cast<std::streamsize>(data_bytes));
  if (!out) {
    throw std::runtime_error(path.string() + ": cannot write");
  }
}

}  // namespace reference_demod
