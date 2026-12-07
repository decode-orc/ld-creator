/*
 * File:        run_setup.h
 * Module:      pipeline
 * Purpose:     Loads a project and checks it against its input media
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "ld_creator/audio_input/audio_input.h"
#include "ld_creator/cvbs_input/cvbs_metadata.h"
#include "ld_creator/cvbs_input/cvbs_video_input.h"
#include "ld_creator/efm_input/efm_index.h"
#include "ld_creator/project/project_config.h"
#include "ld_creator/project/project_loader.h"
#include "ld_creator/project/project_parser.h"
#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"

namespace ld_creator {

// Opens byte sources by path. Injected for unit tests.
class IByteSourceFactory {
 public:
  virtual ~IByteSourceFactory() = default;
  // Throws std::runtime_error if the file cannot be opened.
  virtual std::unique_ptr<IByteSource> Open(const std::string& path) = 0;
};

class FileByteSourceFactory final : public IByteSourceFactory {
 public:
  std::unique_ptr<IByteSource> Open(const std::string& path) override;
};

// SHA-256 of every byte of `source`, as 64 lower-case hex digits.
std::string HashByteSource(IByteSource* source);

// A project that has passed every check, with what the run needs to start.
struct PreparedRun {
  ProjectConfig config;
  std::string meta_path;
  // The video standard, from the .meta preset (CheckCompositeInput).
  VideoStandard standard = VideoStandard::kNtsc;
  SampleEncoding encoding = SampleEncoding::kU10;
  std::int64_t file_frame_count = 0;
  // The input's cvbs_file.cvbs_file_id, which the dropout truth references.
  std::int64_t cvbs_file_id = 1;
  // Frames the run reads (EffectiveFrameCount).
  std::int64_t frame_count = 0;
  // Analogue audio (A1), with input.audio_pair: the channel pair's WAV and
  // where its samples lie.
  std::string audio_path;
  WavLayout audio_layout;
  // The largest |k_d·y| of the run's programme on the §8.1 scan grid, Hz.
  double audio_peak_deviation_hz = 0.0;
  // EFM (E1), with input.efm_path: the frame index and its rows.
  std::string efm_index_path;
  EfmIndex efm_index;
  // S6's amplitudes for the run's levels (RecordingAmplitudesFor): a_A with
  // analogue audio, a_E with EFM; both 0 for video only.
  RecordingAmplitudes amplitudes;
};

struct RunSetupResult {
  std::optional<PreparedRun> run;
  ProjectDiagnostics diagnostics;
};

// The external services PrepareRun uses. All borrowed.
struct RunSetupServices {
  ITextFileReader* project_reader = nullptr;
  ICvbsMetadataReader* metadata_reader = nullptr;
  IByteSourceFactory* byte_sources = nullptr;
  // Needed only for a project with input.efm_path.
  IEfmIndexReader* efm_index_reader = nullptr;
};

// Loads and validates the project, reads and checks the input's metadata,
// counts its frames, applies the media-dependent checks and, for a resolved
// project, checks the input hashes (a mismatch is an error naming the file)
// and the version (a mismatch is a warning).
//
// With input.audio_pair it checks the channel pair's WAV against the video
// (A1 note, "Checks"): a .meta row for the pair, the CVBS spec's format, and
// offset(N) samples for the video's N frames. It then scans the run's
// pre-emphasised programme for the IEC 60857 §8.1 ±150 kHz limit
// (ScanAudioDeviation; A4 note, decision 2). With input.efm_path it checks
// the frame index (CheckEfmIndex: the video's cvbs_file_id and frame count)
// and reads the whole stream once (CheckEfmStream). The run's end radius
// does not depend on either.
RunSetupResult PrepareRun(const std::string& project_path,
                          const PathRoots& roots,
                          const std::string& ld_creator_version,
                          const RunSetupServices& services);

}  // namespace ld_creator
