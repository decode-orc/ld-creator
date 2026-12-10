/*
 * File:        test_run_setup.cpp
 * Module:      pipeline
 * Purpose:     Unit tests for loading a project against its input media
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio_efm_fixtures.h"
#include "ld_creator/pipeline/run_setup.h"
#include "memory_io.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

class FakeTextReader final : public ITextFileReader {
 public:
  std::optional<std::string> ReadText(const std::string& path) override {
    const auto it = files.find(path);
    return it == files.end() ? std::nullopt
                             : std::optional<std::string>(it->second);
  }
  std::map<std::string, std::string> files;
};

class FakeMetadataReader final : public ICvbsMetadataReader {
 public:
  CvbsMetadataResult Read(const std::string& meta_path) override {
    if (fail || meta_path != "/m/in.meta") {
      return {.metadata = std::nullopt, .error = "no metadata " + meta_path};
    }
    return {.metadata = metadata, .error = {}};
  }
  CvbsMetadata metadata{.preset = "NTSC",
                        .sample_encoding_preset = "CVBS_S16_4FSC",
                        .signal_state_preset = "STANDARD_STABLE_LOCKED",
                        .signal_type = "composite",
                        .number_of_sequential_frames = 3};
  // Set to make every read fail, as a missing .meta would.
  bool fail = false;
};

class FakeByteSources final : public IByteSourceFactory {
 public:
  std::unique_ptr<IByteSource> Open(const std::string& path) override {
    const auto it = files.find(path);
    if (it == files.end()) {
      throw std::runtime_error("cannot open input file " + path);
    }
    return std::make_unique<test::MemoryByteSource>(it->second);
  }
  std::map<std::string, std::vector<std::byte>> files;
};

class FakeEfmIndexReader final : public IEfmIndexReader {
 public:
  EfmIndexResult Read(const std::string& index_path) override {
    if (index_path != "/m/in.efm.meta" || !index) {
      return {.index = std::nullopt,
              .error = "cannot open EFM frame index " + index_path};
    }
    return {.index = index, .error = {}};
  }
  std::optional<EfmIndex> index;
};

constexpr std::size_t kFrameBytes =
    static_cast<std::size_t>(ntsc::kSamplesPerFrame) * 2;

// SHA-256 of `count` zero bytes, for the resolved-hash tests.
std::string ZeroHash(std::size_t count) {
  test::MemoryByteSource source{std::vector<std::byte>(count)};
  return HashByteSource(&source);
}

class RunSetupTest : public ::testing::Test {
 protected:
  RunSetupTest() {
    bytes_.files["/m/in.cvbs"] = std::vector<std::byte>(3 * kFrameBytes);
    bytes_.files["/m/in.meta"] = std::vector<std::byte>(16);
  }

  RunSetupResult Prepare(const std::string& extra = "") {
    reader_.files["/p/project.yaml"] =
        "input: {video_path: /m/in.cvbs}\n"
        "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
        "1.6667}\n"
        "output: {rf_path: \"{output}/out.ddd.flac\"}\n" +
        extra;
    return PrepareRun("/p/project.yaml",
                      {.project_dir = "/p", .output_root = "/o"}, "build1",
                      {.project_reader = &reader_,
                       .metadata_reader = &metadata_,
                       .byte_sources = &bytes_,
                       .efm_index_reader = &efm_index_});
  }

  // Three frames of audio on pair 1, offset(3) = 4805 samples.
  void AddAudio() {
    metadata_.metadata.audio_channel_pairs = {0, 1};
    bytes_.files["/m/in_audio_1.wav"] = test::SilentWav(4805);
  }

  // Three frames of EFM.
  void AddEfm(const test::Stream& stream = test::MakeStream(3)) {
    bytes_.files["/m/in.efm"] = stream.bytes;
    bytes_.files["/m/in.efm.meta"] = std::vector<std::byte>(32);
    efm_index_.index = stream.index;
  }

  static bool Contains(const std::vector<std::string>& messages,
                       const std::string& fragment) {
    for (const std::string& message : messages) {
      if (message.find(fragment) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  FakeTextReader reader_;
  FakeMetadataReader metadata_;
  FakeByteSources bytes_;
  FakeEfmIndexReader efm_index_;
};

TEST_F(RunSetupTest, PreparesAValidRunWithEncodingAndFrameCounts) {
  const RunSetupResult result = Prepare();

  if (!result.run.has_value()) {
    FAIL() << (result.diagnostics.errors.empty()
                   ? ""
                   : result.diagnostics.errors[0]);
  }
  EXPECT_EQ(result.run.value().encoding, SampleEncoding::kS16);
  EXPECT_EQ(result.run.value().file_frame_count, 3);
  EXPECT_EQ(result.run.value().frame_count, 3);
  EXPECT_EQ(result.run.value().meta_path, "/m/in.meta");
  EXPECT_EQ(result.run.value().config.output.rf_path, "/o/out.ddd.flac");
}

// Three PAL frames of 709 379 samples, in place of the NTSC input.
constexpr std::size_t kPalFrameBytes = std::size_t{709'379} * 2;

TEST_F(RunSetupTest, PreparesAPalVideoRunWithThePalDefaults) {
  // PAL parity plan Task 3.1: PAL video is accepted; omitted keys take
  // IEC 60856's values.
  metadata_.metadata.preset = "PAL";
  bytes_.files["/m/in.cvbs"] = std::vector<std::byte>(3 * kPalFrameBytes);

  const RunSetupResult result = Prepare();

  if (!result.run.has_value()) {
    FAIL() << result.diagnostics.errors.front();
  }
  const PreparedRun& run = result.run.value();
  EXPECT_EQ(run.standard, VideoStandard::kPal);
  EXPECT_EQ(run.file_frame_count, 3);
  EXPECT_EQ(run.config.video_pre_emphasis.t1_ns, 400.0);
  EXPECT_EQ(run.config.fm_phase_modulator.blanking_hz, 7.1e6);
  EXPECT_EQ(run.config.fm_phase_modulator.deviation_hz, 0.8e6);
}

TEST_F(RunSetupTest, RejectsAnNtscSizedFileAsPal) {
  metadata_.metadata.preset = "PAL";
  metadata_.metadata.number_of_sequential_frames = std::nullopt;

  const RunSetupResult result = Prepare();

  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors, "is truncated"));
}

// PAL parity plan Task 4.4: PAL analogue audio is accepted, at IEC 60856
// 7.2.2's −26 dB with the subcarrier amplitude NTSC records it with (S6
// note, PAL: the closed form holds no frequency). Three PAL frames hold
// 3 × 1920 samples.
TEST_F(RunSetupTest, PreparesAPalRunWithAnalogueAudio) {
  metadata_.metadata.preset = "PAL";
  metadata_.metadata.audio_channel_pairs = {0, 1};
  bytes_.files["/m/in.cvbs"] = std::vector<std::byte>(3 * kPalFrameBytes);
  bytes_.files["/m/in_audio_1.wav"] = test::SilentWav(5760);
  reader_.files["/p/project.yaml"] =
      "input: {video_path: /m/in.cvbs, audio_pair: 1}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "output: {rf_path: \"{output}/out.ddd.flac\"}\n"
      "audio_subcarrier_modulator: {polarity: negative}\n";

  const RunSetupResult result = PrepareRun(
      "/p/project.yaml", {.project_dir = "/p", .output_root = "/o"}, "build1",
      {.project_reader = &reader_,
       .metadata_reader = &metadata_,
       .byte_sources = &bytes_,
       .efm_index_reader = &efm_index_});

  if (!result.run.has_value()) {
    FAIL() << result.diagnostics.errors.front();
  }
  const PreparedRun& run = result.run.value();
  EXPECT_EQ(run.standard, VideoStandard::kPal);
  EXPECT_EQ(run.audio_layout.sample_count, 5760);
  EXPECT_EQ(run.config.recording_signal_combiner.analogue_level_db, -26.0);
  EXPECT_NEAR(run.amplitudes.subcarrier, 0.099367, 5e-7);
  EXPECT_EQ(run.amplitudes.efm, 0.0);
  // IEC 60856 8.2: either polarity, with no allow_out_of_tolerance entry.
  EXPECT_TRUE(result.diagnostics.warnings.empty());
}

TEST_F(RunSetupTest, RejectsAPalWavOfTheNtscLength) {
  metadata_.metadata.preset = "PAL";
  metadata_.metadata.audio_channel_pairs = {1};
  bytes_.files["/m/in.cvbs"] = std::vector<std::byte>(3 * kPalFrameBytes);
  // offset(3) on NTSC: 4805 samples, not 3 × 1920 = 5760.
  bytes_.files["/m/in_audio_1.wav"] = test::SilentWav(4805);
  reader_.files["/p/project.yaml"] =
      "input: {video_path: /m/in.cvbs, audio_pair: 1}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "output: {rf_path: \"{output}/out.ddd.flac\"}\n";

  const RunSetupResult result = PrepareRun(
      "/p/project.yaml", {.project_dir = "/p", .output_root = "/o"}, "build1",
      {.project_reader = &reader_,
       .metadata_reader = &metadata_,
       .byte_sources = &bytes_,
       .efm_index_reader = &efm_index_});

  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors,
                       "/m/in_audio_1.wav holds 4805 samples, so frame 2 is "
                       "short: it needs samples up to 5760"));
}

// A PAL run with EFM alone: the stream is checked on the PAL spans (A_k =
// 294k), and S6 solves a_E on the PAL reference (S6 note, PAL).
TEST_F(RunSetupTest, PreparesAPalRunWithEfm) {
  metadata_.metadata.preset = "PAL";
  bytes_.files["/m/in.cvbs"] = std::vector<std::byte>(3 * kPalFrameBytes);
  AddEfm(test::MakeStream(3, {}, PalTiming()));
  reader_.files["/p/project.yaml"] =
      "input: {video_path: /m/in.cvbs, efm_path: /m/in.efm}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "output: {rf_path: \"{output}/out.ddd.flac\"}\n";

  const RunSetupResult result = PrepareRun(
      "/p/project.yaml", {.project_dir = "/p", .output_root = "/o"}, "build1",
      {.project_reader = &reader_,
       .metadata_reader = &metadata_,
       .byte_sources = &bytes_,
       .efm_index_reader = &efm_index_});

  if (!result.run.has_value()) {
    FAIL() << result.diagnostics.errors.front();
  }
  const PreparedRun& run = result.run.value();
  EXPECT_EQ(run.standard, VideoStandard::kPal);
  EXPECT_EQ(run.efm_index.rows.size(), 3U);
  EXPECT_FALSE(run.config.recording_signal_combiner.analogue_level_db);
  EXPECT_EQ(run.amplitudes.subcarrier, 0.0);
  EXPECT_NEAR(run.amplitudes.efm, 1.835808, 5e-7);
  EXPECT_TRUE(result.diagnostics.warnings.empty());

  // An NTSC-timed stream breaks the PAL spans at frame 0.
  AddEfm(test::MakeStream(3));
  const RunSetupResult ntsc_stream = PrepareRun(
      "/p/project.yaml", {.project_dir = "/p", .output_root = "/o"}, "build1",
      {.project_reader = &reader_,
       .metadata_reader = &metadata_,
       .byte_sources = &bytes_,
       .efm_index_reader = &efm_index_});
  EXPECT_FALSE(ntsc_stream.run.has_value());
  EXPECT_TRUE(Contains(ntsc_stream.diagnostics.errors,
                       "/m/in.efm frame 0: its t-values end at channel bit"));
}

// IEC 60856 Amendment 2 13.4: a PAL disc with EFM records no analogue
// subcarriers, so a PAL project with both inputs is refused before the
// inputs are read.
TEST_F(RunSetupTest, RejectsPalAnalogueAudioWithEfm) {
  metadata_.metadata.preset = "PAL";
  metadata_.metadata.audio_channel_pairs = {1};
  bytes_.files["/m/in.cvbs"] = std::vector<std::byte>(3 * kPalFrameBytes);
  bytes_.files["/m/in_audio_1.wav"] = test::SilentWav(5760);
  AddEfm(test::MakeStream(3, {}, PalTiming()));
  reader_.files["/p/project.yaml"] =
      "input: {video_path: /m/in.cvbs, audio_pair: 1, efm_path: "
      "/m/in.efm}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "output: {rf_path: \"{output}/out.ddd.flac\"}\n";

  const RunSetupResult result = PrepareRun(
      "/p/project.yaml", {.project_dir = "/p", .output_root = "/o"}, "build1",
      {.project_reader = &reader_,
       .metadata_reader = &metadata_,
       .byte_sources = &bytes_,
       .efm_index_reader = &efm_index_});

  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors,
                       "input.audio_pair and input.efm_path are both set, "
                       "but on a PAL disc with EFM the analogue audio "
                       "subcarriers shall not be recorded (IEC 60856 "
                       "Amendment 2 §13.4)"));
}

TEST_F(RunSetupTest, RejectsPalInAnEncodingThatClipsThePilotBurst) {
  metadata_.metadata.preset = "PAL";
  metadata_.metadata.sample_encoding_preset = "CVBS_U16_4FSC";
  bytes_.files["/m/in.cvbs"] = std::vector<std::byte>(3 * kPalFrameBytes);

  const RunSetupResult result = Prepare();

  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors, "IEC 60856 §9.1.2"));
}

TEST_F(RunSetupTest, CarriesTheDetectedStandard) {
  const RunSetupResult result = Prepare();

  if (!result.run.has_value()) {
    FAIL() << "the NTSC run was not prepared";
  }
  EXPECT_EQ(result.run.value().standard, VideoStandard::kNtsc);
}

TEST_F(RunSetupTest, ReportsMissingVideoFile) {
  bytes_.files.erase("/m/in.cvbs");

  EXPECT_TRUE(Contains(Prepare().diagnostics.errors,
                       "cannot open input file /m/in.cvbs"));
}

TEST_F(RunSetupTest, AppliesInputDependentChecks) {
  const RunSetupResult beyond = Prepare(
      "diagnostics:\n  taps:\n    - {stage: cvbs_input, path: t, "
      "first_frame: 3}\n");
  EXPECT_FALSE(beyond.run.has_value());
  EXPECT_TRUE(Contains(beyond.diagnostics.errors, "beyond the run's 3 frames"));
}

TEST_F(RunSetupTest, AcceptsMatchingResolvedHashesAndWarnsOnVersion) {
  const std::string resolved =
      "resolved:\n  ld_creator_version: \"older\"\n  cvbs_sha256: \"" +
      ZeroHash(3 * kFrameBytes) + "\"\n  meta_sha256: \"" + ZeroHash(16) +
      "\"\n  rf_sha256: \"" + std::string(64, '0') + "\"\n";

  const RunSetupResult result = Prepare(resolved);

  if (!result.run.has_value()) {
    FAIL();
  }
  EXPECT_TRUE(Contains(result.diagnostics.warnings,
                       "resolved.ld_creator_version = 'older' differs from "
                       "this build ('build1')"));
}

TEST_F(RunSetupTest, RejectsResolvedProjectWhoseInputChanged) {
  const std::string resolved =
      "resolved:\n  ld_creator_version: \"build1\"\n  cvbs_sha256: \"" +
      ZeroHash(3 * kFrameBytes) + "\"\n  meta_sha256: \"" +
      std::string(64, 'f') + "\"\n  rf_sha256: \"" + std::string(64, '0') +
      "\"\n";

  const RunSetupResult result = Prepare(resolved);

  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors,
                       "/m/in.meta does not match resolved.meta_sha256"));
  EXPECT_TRUE(result.diagnostics.warnings.empty());
}

const std::string kAudioInput =
    "input: {video_path: /m/in.cvbs, audio_pair: 1}\n";
const std::string kEfmInput =
    "input: {video_path: /m/in.cvbs, efm_path: /m/in.efm}\n";

// A project with `input` as its input block.
class AudioEfmRunSetupTest : public RunSetupTest {
 protected:
  RunSetupResult PrepareWith(const std::string& input,
                             const std::string& extra = "") {
    reader_.files["/p/av.yaml"] =
        input +
        "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
        "1.6667}\n"
        "output: {rf_path: \"{output}/out.ddd.flac\"}\n" +
        extra;
    return PrepareRun("/p/av.yaml", {.project_dir = "/p", .output_root = "/o"},
                      "build1",
                      {.project_reader = &reader_,
                       .metadata_reader = &metadata_,
                       .byte_sources = &bytes_,
                       .efm_index_reader = &efm_index_});
  }
};

TEST_F(AudioEfmRunSetupTest, PreparesARunWithAnalogueAudioAndEfm) {
  AddAudio();
  AddEfm();

  const RunSetupResult result = PrepareWith(
      "input: {video_path: /m/in.cvbs, audio_pair: 1, efm_path: /m/in.efm}\n");

  ASSERT_TRUE(result.run.has_value())
      << (result.diagnostics.errors.empty() ? ""
                                            : result.diagnostics.errors[0]);
  const PreparedRun run = result.run.value_or(PreparedRun{});
  EXPECT_EQ(run.audio_path, "/m/in_audio_1.wav");
  EXPECT_EQ(run.audio_layout.sample_count, 4805);
  EXPECT_EQ(run.efm_index_path, "/m/in.efm.meta");
  EXPECT_EQ(run.efm_index.rows.size(), 3U);
  // Decision 4: −30 dB on a run with EFM.
  EXPECT_EQ(run.config.recording_signal_combiner.analogue_level_db, -30.0);
}

TEST_F(AudioEfmRunSetupTest, ReportsAPairWithNoMetadataRow) {
  AddAudio();
  metadata_.metadata.audio_channel_pairs = {0};

  const RunSetupResult result = PrepareWith(kAudioInput);

  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors,
                       "Input error: metadata /m/in.meta has no "
                       "audio_channel_pair row for channel pair 1 "
                       "(input.audio_pair = 1)"));
}

TEST_F(AudioEfmRunSetupTest, ReportsAMissingWav) {
  AddAudio();
  bytes_.files.erase("/m/in_audio_1.wav");

  EXPECT_TRUE(Contains(PrepareWith(kAudioInput).diagnostics.errors,
                       "cannot open input file /m/in_audio_1.wav "
                       "(input.audio_pair = 1)"));
}

TEST_F(AudioEfmRunSetupTest, ReportsAWavShorterThanTheVideo) {
  AddAudio();
  bytes_.files["/m/in_audio_1.wav"] = test::SilentWav(4000);

  EXPECT_TRUE(Contains(PrepareWith(kAudioInput).diagnostics.errors,
                       "/m/in_audio_1.wav holds 4000 samples, so frame 2 is "
                       "short"));
}

TEST_F(AudioEfmRunSetupTest, ReportsAProgrammeBeyondTheSection81Limit) {
  AddAudio();
  // A full-scale 4 kHz tone on channel II from sample 2000, in frame 1
  // (samples 1602–3202): |1 + jωt₁| = 2.1, so about ±210 kHz.
  std::vector<std::byte>& wav = bytes_.files["/m/in_audio_1.wav"];
  constexpr std::size_t kDataOffset = 44;
  for (std::size_t m = 2000; m < 4805; ++m) {
    const double angle = 2.0 * std::numbers::pi * 4000.0 *
                         static_cast<double>(m - 2000) / 48000.0;
    const auto code =
        static_cast<std::int32_t>(std::lround(8388000.0 * std::sin(angle)));
    const std::size_t at = kDataOffset + (6 * m) + 3;
    for (std::size_t byte = 0; byte < 3; ++byte) {
      wav[at + byte] = static_cast<std::byte>((code >> (8 * byte)) & 0xFF);
    }
  }

  const RunSetupResult refused = PrepareWith(kAudioInput);
  EXPECT_FALSE(refused.run.has_value());
  EXPECT_TRUE(Contains(refused.diagnostics.errors,
                       "the pre-emphasised programme peaks at ±"));
  EXPECT_TRUE(Contains(refused.diagnostics.errors,
                       "kHz on channel II, and first reaches ±150 kHz at "
                       "frame 1 (/m/in.cvbs)"));

  const RunSetupResult allowed =
      PrepareWith(kAudioInput,
                  "allow_out_of_tolerance: "
                  "[audio_subcarrier_modulator.deviation_khz_at_full_scale]\n");
  ASSERT_TRUE(allowed.run.has_value())
      << (allowed.diagnostics.errors.empty() ? ""
                                             : allowed.diagnostics.errors[0]);
  EXPECT_GT(allowed.run.value_or(PreparedRun{}).audio_peak_deviation_hz, 200e3);
}

// With A2 the §8.1 scan sees the compressed programme: a −30 dBFS 10 kHz
// tone peaks near ±15 kHz as recorded without CX (±19 kHz with the abrupt
// start's ringing), but CX starts at rest with a gain of 12.5 (+21.94 dB),
// so its onset reaches about ±190 kHz.
TEST_F(AudioEfmRunSetupTest, ScansTheProgrammeAsCompressed) {
  AddAudio();
  std::vector<std::byte>& wav = bytes_.files["/m/in_audio_1.wav"];
  constexpr std::size_t kDataOffset = 44;
  for (std::size_t m = 2000; m < 4805; ++m) {
    const double angle = 2.0 * std::numbers::pi * 10000.0 *
                         static_cast<double>(m - 2000) / 48000.0;
    const auto code = static_cast<std::int32_t>(
        std::lround(8388607.0 * 0.0316 * std::sin(angle)));
    const std::size_t at = kDataOffset + (6 * m);
    for (std::size_t byte = 0; byte < 3; ++byte) {
      wav[at + byte] = static_cast<std::byte>((code >> (8 * byte)) & 0xFF);
    }
  }

  const RunSetupResult plain = PrepareWith(kAudioInput);
  ASSERT_TRUE(plain.run.has_value());
  EXPECT_LT(plain.run.value_or(PreparedRun{}).audio_peak_deviation_hz, 25e3);

  const RunSetupResult compressed =
      PrepareWith(kAudioInput, "audio_compressor: {enabled: true}\n");
  EXPECT_FALSE(compressed.run.has_value());
  EXPECT_TRUE(Contains(compressed.diagnostics.errors,
                       "kHz on channel I, and first reaches ±150 kHz at "
                       "frame 1 (/m/in.cvbs)"));
}

TEST_F(AudioEfmRunSetupTest, ReportsThePeakOfAProgrammeWithinTheLimit) {
  AddAudio();
  const RunSetupResult result = PrepareWith(kAudioInput);
  ASSERT_TRUE(result.run.has_value());
  EXPECT_EQ(result.run.value_or(PreparedRun{}).audio_peak_deviation_hz, 0.0);
}

TEST_F(AudioEfmRunSetupTest, ReportsAWavInTheWrongFormat) {
  AddAudio();
  std::vector<std::byte>& wav = bytes_.files["/m/in_audio_1.wav"];
  wav[24] = std::byte{0x44};  // 48000 → 44100 Hz (0xAC44)
  wav[25] = std::byte{0xAC};

  EXPECT_TRUE(Contains(PrepareWith(kAudioInput).diagnostics.errors,
                       "/m/in_audio_1.wav is sampled at 44100 Hz"));
}

TEST_F(AudioEfmRunSetupTest, ReportsAMissingEfmFileOrIndex) {
  AddEfm();
  bytes_.files.erase("/m/in.efm");
  EXPECT_TRUE(Contains(PrepareWith(kEfmInput).diagnostics.errors,
                       "cannot open input file /m/in.efm (input.efm_path)"));

  AddEfm();
  efm_index_.index.reset();
  EXPECT_TRUE(Contains(PrepareWith(kEfmInput).diagnostics.errors,
                       "cannot open EFM frame index /m/in.efm.meta "
                       "(input.efm_path)"));
}

TEST_F(AudioEfmRunSetupTest, ReportsAnIndexForAnotherVideo) {
  AddEfm();
  metadata_.metadata.cvbs_file_id = 2;
  EXPECT_TRUE(Contains(PrepareWith(kEfmInput).diagnostics.errors,
                       "EFM frame index /m/in.efm.meta row for frame 0 has "
                       "cvbs_file_id 1"));

  metadata_.metadata.cvbs_file_id = 1;
  AddEfm(test::MakeStream(4));
  EXPECT_TRUE(Contains(PrepareWith(kEfmInput).diagnostics.errors,
                       "has rows for 4 frames; the video has 3"));
}

TEST_F(AudioEfmRunSetupTest, ReportsDoubtWithTheFrameAndKeyPath) {
  test::Stream stream = test::MakeStream(3);
  stream.bytes[stream.index.rows[1].t_value_offset] =
      static_cast<std::byte>(0xF4);
  AddEfm(stream);

  EXPECT_TRUE(Contains(PrepareWith(kEfmInput).diagnostics.errors,
                       "/m/in.efm frame 1: the t-value at byte " +
                           std::to_string(stream.index.rows[1].t_value_offset) +
                           " has doubt 15"));
  EXPECT_TRUE(
      Contains(PrepareWith(kEfmInput).diagnostics.errors, "(input.efm_path)"));
}

TEST_F(AudioEfmRunSetupTest, ChecksTheAudioAndEfmHashesOfAResolvedProject) {
  AddAudio();
  AddEfm();
  const test::Stream stream = test::MakeStream(3);
  test::MemoryByteSource efm(stream.bytes);
  const std::string resolved =
      "resolved:\n  ld_creator_version: \"build1\"\n  cvbs_sha256: \"" +
      ZeroHash(3 * kFrameBytes) + "\"\n  meta_sha256: \"" + ZeroHash(16) +
      "\"\n  audio_sha256: \"" + std::string(64, 'a') + "\"\n  efm_sha256: \"" +
      HashByteSource(&efm) + "\"\n  efm_meta_sha256: \"" + ZeroHash(32) +
      "\"\n  rf_sha256: \"" + std::string(64, '0') + "\"\n";

  const RunSetupResult result = PrepareWith(
      "input: {video_path: /m/in.cvbs, audio_pair: 1, efm_path: /m/in.efm}\n",
      resolved);

  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors,
                       "/m/in_audio_1.wav does not match "
                       "resolved.audio_sha256"));
}

TEST_F(RunSetupTest, FillsTheStandardsDefaultsBeforeValidating) {
  // PAL parity plan Task 2.6: omitted keys take the detected standard's
  // value, and the stage values are checked only after the .meta is read.
  const RunSetupResult result = Prepare();
  if (!result.run.has_value()) {
    FAIL() << result.diagnostics.errors.front();
  }
  EXPECT_EQ(result.run.value().config.video_pre_emphasis.t1_ns, 320.0);
  EXPECT_TRUE(result.run.value().config.optical_readout.hfmi.has_value());

  // An out-of-tolerance value and a missing .meta: the input is read first.
  metadata_.fail = true;
  const RunSetupResult missing = Prepare("video_pre_emphasis: {t1_ns: 400}\n");
  EXPECT_FALSE(missing.run.has_value());
  EXPECT_TRUE(Contains(missing.diagnostics.errors, "Input error:"));
  EXPECT_FALSE(Contains(missing.diagnostics.errors, "t1_ns"));
}

TEST_F(RunSetupTest, ChecksTheResolvedVideoStandardAgainstTheInput) {
  const std::string resolved =
      "resolved:\n"
      "  ld_creator_version: build1\n"
      "  video_standard: PAL\n"
      "  cvbs_sha256: \"" +
      ZeroHash(3 * kFrameBytes) +
      "\"\n"
      "  meta_sha256: \"" +
      ZeroHash(16) +
      "\"\n"
      "  rf_sha256: \"" +
      std::string(64, '0') + "\"\n";
  const RunSetupResult result = Prepare(resolved);
  EXPECT_FALSE(result.run.has_value());
  EXPECT_TRUE(Contains(result.diagnostics.errors,
                       "resolved.video_standard = 'PAL' but the input is "
                       "NTSC"));
}

}  // namespace
}  // namespace ld_creator
