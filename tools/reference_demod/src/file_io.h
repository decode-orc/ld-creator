/*
 * File:        file_io.h
 * Module:      reference_demod
 * Purpose:     Reads RF, CVBS metadata and projects; writes CVBS and WAV
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

namespace reference_demod {

// An RF file's signed 16-bit words: `.flac` (ld-creator's `.ddd.flac` or a
// DomesdayDuplicator capture, mono 16-bit) or headerless little-endian
// `.s16` (docs/reference/rf-output.md). Throws std::runtime_error on a file
// that cannot be read or is not mono 16-bit.
std::vector<std::int16_t> ReadRfWords(const std::filesystem::path& path);

// RF words as the converter input u (±1 = full range) for a capture
// profile: `domesday_duplicator` ((code − 512)·64 words) or `ideal`.
std::vector<double> RfLevels(std::span<const std::int16_t> words,
                             const std::string& profile);

// The CVBS preset ("NTSC" or "PAL") named in a `.cvbs` file's `.meta`
// SQLite sidecar (CVBS file format specification).
std::string CvbsPreset(const std::filesystem::path& cvbs_path);

// A whole text file.
std::string ReadText(const std::filesystem::path& path);
// A raw little-endian float64 file, and complex128 (re, im pairs).
std::vector<double> ReadFloat64(const std::filesystem::path& path);
std::vector<std::complex<double>> ReadComplex128(
    const std::filesystem::path& path);

// Appends int16 words, little-endian.
void AppendWords(std::ofstream& out, std::span<const std::int16_t> words);
// Writes raw little-endian float64, interleaving `channels` (each the same
// length).
void WriteFloat64(const std::filesystem::path& path,
                  std::span<const std::vector<double>> channels);
// A 32-bit float WAV of `channels` at `rate_hz`, interleaved.
void WriteWavFloat32(const std::filesystem::path& path,
                     std::span<const std::vector<double>> channels,
                     int rate_hz);

}  // namespace reference_demod
