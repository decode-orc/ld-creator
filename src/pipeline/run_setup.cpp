/*
 * File:        run_setup.cpp
 * Module:      pipeline
 * Purpose:     Loads a project and checks it against its input media
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/pipeline/run_setup.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ld_creator/audio_subcarrier_modulator/audio_subcarrier_modulator.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/efm_signal_shaper/efm_signal_shaper.h"
#include "ld_creator/pipeline/audio_chain.h"
#include "ld_creator/project/project_validator.h"
#include "ld_creator/project/sha256.h"

namespace ld_creator {

namespace {

// Read size for hashing; bounds memory, does not affect the digest.
constexpr std::int64_t kHashChunkBytes = 1 << 20;

constexpr const char* kInputErrorPrefix = "Input error: ";

// A1 checks (A1 note, "Checks"). Returns an error, or an empty string.
std::string PrepareAudio(const CvbsMetadata& metadata,
                         IByteSourceFactory* sources, PreparedRun* run) {
  const std::int64_t pair = run->config.input.audio_pair.value_or(0);
  const std::string key = " (input.audio_pair = " + std::to_string(pair) + ")";
  const std::vector<std::int64_t>& pairs = metadata.audio_channel_pairs;
  if (std::find(pairs.begin(), pairs.end(), pair) == pairs.end()) {
    return "metadata " + run->meta_path +
           " has no audio_channel_pair row for channel pair " +
           std::to_string(pair) + key;
  }
  run->audio_path = AudioPathFor(run->config.input.video_path, pair);
  try {
    const std::unique_ptr<IByteSource> wav = sources->Open(run->audio_path);
    const WavLayoutResult layout = ReadWavLayout(wav.get());
    if (!layout.layout) {
      return run->audio_path + " " + layout.error + key;
    }
    run->audio_layout = *layout.layout;
  } catch (const std::exception& error) {
    return error.what() + key;
  }
  const std::string count = CheckAudioSampleCount(
      TimingFor(run->standard), run->audio_layout.sample_count,
      run->config.input.first_frame, run->frame_count, run->file_frame_count);
  if (!count.empty()) {
    return run->audio_path + " " + count + key;
  }
  return {};
}

// The §8.1 scan of the run's programme (A4 note, decision 2).
AudioDeviationPeak ScanRunAudio(IByteSourceFactory* sources,
                                const PreparedRun& run) {
  constexpr double kMicrosecondsPerSecond = 1e6;
  constexpr double kHzPerKhz = 1000.0;
  const std::unique_ptr<IByteSource> wav = sources->Open(run.audio_path);
  const std::unique_ptr<AudioInput> input = MakeRunAudioInput(wav.get(), run);
  // With A2, the recorded programme is the compressed one.
  const std::unique_ptr<AudioCompressor> compressor =
      MakeAudioCompressor(run, input.get());
  return ScanAudioDeviation(
      TimingFor(run.standard),
      compressor ? static_cast<IAudioSampleSource*>(compressor.get())
                 : input.get(),
      run.config.audio_pre_emphasis.t1_us / kMicrosecondsPerSecond,
      run.config.audio_subcarrier_modulator.deviation_khz_at_full_scale *
          kHzPerKhz,
      run.config.input.first_frame, run.frame_count);
}

// E1 checks (E1 note, "Checks"). Returns an error, or an empty string.
std::string PrepareEfm(const CvbsMetadata& metadata,
                       const RunSetupServices& services, PreparedRun* run) {
  assert(services.efm_index_reader != nullptr);
  const std::string efm_path = run->config.input.efm_path.value_or("");
  const std::string key = " (input.efm_path)";
  run->efm_index_path = EfmIndexPathFor(efm_path);
  try {
    const std::unique_ptr<IByteSource> efm =
        services.byte_sources->Open(efm_path);
    EfmIndexResult index = services.efm_index_reader->Read(run->efm_index_path);
    if (!index.index) {
      return index.error + key;
    }
    run->efm_index = std::move(*index.index);
    const std::string rows =
        CheckEfmIndex(run->efm_index, metadata.cvbs_file_id,
                      run->file_frame_count, efm->Size());
    if (!rows.empty()) {
      return "EFM frame index " + run->efm_index_path + " " + rows + key;
    }
    const std::string stream =
        CheckEfmStream(TimingFor(run->standard), efm.get(), run->efm_index);
    if (!stream.empty()) {
      return efm_path + " " + stream + key;
    }
  } catch (const std::exception& error) {
    return error.what() + key;
  }
  return {};
}

// PAL analogue audio and EFM are not yet modelled (PAL parity plan,
// Phases 4 and 5): a PAL run is video only. Returns an error, or an empty
// string.
std::string UnsupportedPalInputError(VideoStandard standard,
                                     const ProjectConfig& config) {
  if (standard != VideoStandard::kPal ||
      (!config.HasAnalogueAudio() && !config.HasEfm())) {
    return {};
  }
  return "input video standard is 'PAL'; PAL audio and EFM are not yet "
         "supported, only video: remove input.audio_pair and "
         "input.efm_path";
}

// For a resolved project: an input that no longer matches its hash.
std::string CheckInputHash(IByteSourceFactory* sources, const std::string& path,
                           const std::string& expected, const char* key) {
  const std::unique_ptr<IByteSource> source = sources->Open(path);
  if (HashByteSource(source.get()) != expected) {
    return path + " does not match " + key +
           "; the input has changed since the project was resolved";
  }
  return {};
}

}  // namespace

std::unique_ptr<IByteSource> FileByteSourceFactory::Open(
    const std::string& path) {
  return std::make_unique<FileByteSource>(path);
}

std::string HashByteSource(IByteSource* source) {
  assert(source != nullptr);
  Sha256 hash;
  std::vector<std::byte> buffer;
  const std::int64_t size = source->Size();
  for (std::int64_t offset = 0; offset < size; offset += kHashChunkBytes) {
    buffer.resize(
        static_cast<std::size_t>(std::min(kHashChunkBytes, size - offset)));
    source->Read(offset, buffer);
    hash.Update(buffer);
  }
  return hash.HexDigest();
}

RunSetupResult PrepareRun(const std::string& project_path,
                          const PathRoots& roots,
                          const std::string& ld_creator_version,
                          const RunSetupServices& services) {
  assert(services.project_reader != nullptr);
  assert(services.metadata_reader != nullptr);
  assert(services.byte_sources != nullptr);

  RunSetupResult result;
  ProjectLoader loader(services.project_reader);
  ProjectLoadResult loaded = loader.Load(project_path, roots);
  result.diagnostics = std::move(loaded.diagnostics);
  if (!loaded.config) {
    return result;
  }
  PreparedRun run;
  run.config = std::move(*loaded.config);
  const std::string& video_path = run.config.input.video_path;
  run.meta_path = MetadataPathFor(video_path);

  const auto fail = [&result](const std::string& message) {
    result.diagnostics.errors.push_back(kInputErrorPrefix + message);
    return std::move(result);
  };

  const CvbsMetadataResult metadata =
      services.metadata_reader->Read(run.meta_path);
  if (!metadata.metadata) {
    return fail(metadata.error);
  }
  const InputFormatResult format = CheckCompositeInput(*metadata.metadata);
  if (!format.encoding || !format.standard) {
    return fail(format.error + " (" + run.meta_path + ")");
  }
  if (const std::string error =
          UnsupportedPalInputError(*format.standard, run.config);
      !error.empty()) {
    return fail(error + " (" + run.meta_path + ")");
  }
  run.standard = *format.standard;
  run.encoding = *format.encoding;

  // The standard is known: fill the omitted keys with its defaults, then
  // check the stage values against its tolerances (project file schema,
  // "Video standard").
  ApplyStandardDefaults(run.standard, &run.config);
  ValidateProject(&run.config, run.standard, &result.diagnostics);
  if (result.diagnostics.HasErrors()) {
    return result;
  }
  if (run.config.resolved) {
    const std::optional<std::string>& recorded =
        run.config.resolved->video_standard;
    const std::string detected = VideoStandardName(run.standard);
    if (recorded.has_value() && recorded.value() != detected) {
      return fail("resolved.video_standard = '" + recorded.value() +
                  "' but the input is " + detected + " (" + run.meta_path +
                  ")");
    }
  }

  std::unique_ptr<IByteSource> video;
  try {
    video = services.byte_sources->Open(video_path);
  } catch (const std::exception& error) {
    return fail(error.what());
  }
  const FrameCountResult frames = CountInputFrames(
      TimingFor(run.standard), *metadata.metadata, video->Size());
  if (!frames.frames) {
    return fail(frames.error + " (" + video_path + ")");
  }
  run.file_frame_count = *frames.frames;

  ValidateAgainstInput(run.config, run.standard, run.file_frame_count,
                       &result.diagnostics);
  if (result.diagnostics.HasErrors()) {
    return result;
  }
  run.frame_count = EffectiveFrameCount(run.config.input, run.file_frame_count);
  if (run.config.HasAnalogueAudio()) {
    if (const std::string error =
            PrepareAudio(*metadata.metadata, services.byte_sources, &run);
        !error.empty()) {
      return fail(error);
    }
    try {
      const AudioDeviationPeak peak = ScanRunAudio(services.byte_sources, run);
      run.audio_peak_deviation_hz = peak.peak_hz;
      ValidateAudioDeviation(run.config, run.standard, peak.peak_hz,
                             peak.peak_channel == 1 ? "I" : "II",
                             peak.first_frame_beyond_limit,
                             &result.diagnostics);
    } catch (const std::exception& error) {
      return fail(error.what() + std::string(" (input.audio_pair)"));
    }
    if (result.diagnostics.HasErrors()) {
      return result;
    }
  }
  if (run.config.HasEfm()) {
    if (const std::string error =
            PrepareEfm(*metadata.metadata, services, &run);
        !error.empty()) {
      return fail(error);
    }
    try {
      const EfmShaperResponse shaper(run.config.efm_signal_shaper);
    } catch (const std::invalid_argument& error) {
      return fail(error.what() + std::string(" (efm_signal_shaper)"));
    }
  }
  if (run.config.HasAnalogueAudio() || run.config.HasEfm()) {
    const RecordingSignalCombinerConfig& combiner =
        run.config.recording_signal_combiner;
    const std::optional<double> analogue = run.config.HasAnalogueAudio()
                                               ? combiner.analogue_level_db
                                               : std::nullopt;
    const std::optional<double> efm =
        run.config.HasEfm() ? std::optional<double>(combiner.efm_level_db)
                            : std::nullopt;
    const std::optional<RecordingAmplitudes> amplitudes =
        RecordingAmplitudesFor(analogue, efm);
    if (!amplitudes) {
      return fail(
          "recording_signal_combiner: the levels (analogue_level_db, "
          "efm_level_db) need a slice level of 0.999 or more on digital "
          "silence, beyond the level calibration (register S6.slice_limit)");
    }
    run.amplitudes = *amplitudes;
  }

  if (run.config.resolved) {
    const ResolvedRecord& record = *run.config.resolved;
    if (record.ld_creator_version != ld_creator_version) {
      result.diagnostics.warnings.push_back(
          "Project validation warning: resolved.ld_creator_version = '" +
          record.ld_creator_version + "' differs from this build ('" +
          ld_creator_version + "'); the RF may differ");
    }
    try {
      if (HashByteSource(video.get()) != record.cvbs_sha256) {
        return fail(video_path +
                    " does not match resolved.cvbs_sha256; the input has "
                    "changed since the project was resolved");
      }
      std::vector<std::pair<std::string, std::string>> inputs = {
          {run.meta_path, record.meta_sha256}};
      std::vector<const char*> keys = {"resolved.meta_sha256"};
      if (run.config.HasAnalogueAudio()) {
        inputs.emplace_back(run.audio_path, record.audio_sha256.value_or(""));
        keys.push_back("resolved.audio_sha256");
      }
      if (run.config.HasEfm()) {
        inputs.emplace_back(run.config.input.efm_path.value_or(""),
                            record.efm_sha256.value_or(""));
        keys.push_back("resolved.efm_sha256");
        inputs.emplace_back(run.efm_index_path,
                            record.efm_meta_sha256.value_or(""));
        keys.push_back("resolved.efm_meta_sha256");
      }
      for (std::size_t index = 0; index < inputs.size(); ++index) {
        const std::string error =
            CheckInputHash(services.byte_sources, inputs[index].first,
                           inputs[index].second, keys[index]);
        if (!error.empty()) {
          return fail(error);
        }
      }
    } catch (const std::exception& error) {
      return fail(error.what());
    }
  }

  result.run = std::move(run);
  return result;
}

}  // namespace ld_creator
