/*
 * File:        test_audio_disc_output.cpp
 * Module:      tests
 * Purpose:     Functional tests of disc and carrier runs with analogue audio
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "fixture_paths.h"
#include "flac_samples.h"

namespace ld_creator {
namespace {

namespace fs = std::filesystem;

// Two frames: n / 40 MHz < 2 × 1001/30000 s gives ⌈2 669 333.3⌉ samples.
constexpr std::uintmax_t kExpectedSamples = 2'669'334;
// Fm samples per frame (6 × 477 750).
constexpr std::uintmax_t kModellingSamplesPerFrame = 2'866'500;

fs::path ProjectsDir() {
  return fs::path(test::kSourceDir) / "tests" / "functional" / "projects";
}

std::string ReadFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<double> ReadFloat64(const fs::path& path) {
  const std::string bytes = ReadFile(path);
  std::vector<double> values(bytes.size() / sizeof(double));
  std::memcpy(values.data(), bytes.data(), values.size() * sizeof(double));
  return values;
}

struct CommandResult {
  int exit_code = -1;
  std::string output;
};

CommandResult RunCaptured(const std::string& command) {
  CommandResult result;
  struct PipeCloser {
    void operator()(FILE* pipe) const { pclose(pipe); }
  };
  FILE* raw = popen((command + " 2>&1").c_str(), "r");
  if (raw == nullptr) {
    return result;
  }
  std::array<char, 4096> buffer{};
  std::unique_ptr<FILE, PipeCloser> pipe(raw);
  while (fgets(buffer.data(), static_cast<int>(buffer.size()), raw) !=
         nullptr) {
    result.output += buffer.data();
  }
  const int status = pclose(pipe.release());
  result.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return result;
}

// Two frames of bars with a 0.5 full-scale 1 kHz tone on channel pair 0,
// from the pinned videosynth, generated into the build tree.
class AudioDiscOutputTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (RunCaptured("command -v videosynth").exit_code != 0) {
      GTEST_SKIP() << "videosynth is not on PATH (use the dev shell)";
    }
    // One directory per suite and test: the PAL suite reuses test names.
    const ::testing::TestInfo* info =
        ::testing::UnitTest::GetInstance()->current_test_info();
    dir_ = fs::path(test::kBinaryDir) / "functional" / "audio_disc_output" /
           info->test_suite_name() / info->name();
    fs::remove_all(dir_);
    fs::create_directories(dir_);
    const CommandResult generated =
        RunCaptured("videosynth --project \"" +
                    (ProjectsDir() / VideosynthProject()).string() +
                    "\" --output-root \"" + dir_.string() + "\"");
    ASSERT_EQ(generated.exit_code, EXIT_SUCCESS) << generated.output;
  }

  // The videosynth fixture this suite's projects read.
  [[nodiscard]] virtual std::string VideosynthProject() const {
    return "ntsc_audio_efm_videosynth.yaml";
  }

  CommandResult Run(const fs::path& project, const std::string& options) {
    return RunCaptured(std::string("\"") + test::kExecutablePath +
                       "\" --project \"" + project.string() +
                       "\" --output-root \"" + dir_.string() + "\" " + options);
  }

  // The committed project `project` with `extra` appended.
  fs::path ProjectWith(const std::string& name, const std::string& extra,
                       const std::string& project = "ntsc_audio_disc.yaml") {
    std::string text = ReadFile(ProjectsDir() / project);
    text += extra;
    const fs::path path = dir_ / name;
    std::ofstream(path) << text;
    return path;
  }

  fs::path dir_;
};

// Plan Task 3.6: a disc run with analogue audio writes the RF, and the
// audio changes it.
TEST_F(AudioDiscOutputTest, WritesADiscWithAnalogueAudio) {
  const CommandResult validated =
      Run(ProjectsDir() / "ntsc_audio_disc.yaml", "--validate");
  ASSERT_EQ(validated.exit_code, EXIT_SUCCESS) << validated.output;
  // 50 kHz × |1 + jωt₁| at 1 kHz = 55.27 kHz.
  EXPECT_NE(validated.output.find("Peak deviation of the pre-emphasised "
                                  "programme: 55.2"),
            std::string::npos)
      << validated.output;

  const CommandResult run =
      Run(ProjectsDir() / "ntsc_audio_disc.yaml", "--threads 4");
  ASSERT_EQ(run.exit_code, EXIT_SUCCESS) << run.output;
  const std::string with_audio = ReadFile(dir_ / "ntsc_audio_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "ntsc_audio_disc.ddd.flac").string()).size(),
      kExpectedSamples);
  const std::string resolved = ReadFile(dir_ / "ntsc_audio_disc.resolved.yaml");
  EXPECT_NE(resolved.find("audio_sha256"), std::string::npos);
  EXPECT_NE(resolved.find("analogue_level_db: -26"), std::string::npos)
      << resolved;

  std::string video_only = ReadFile(ProjectsDir() / "ntsc_audio_disc.yaml");
  video_only.erase(video_only.find("  audio_pair: 0\n"), 16);
  std::ofstream(dir_ / "video_only.yaml") << video_only;
  ASSERT_EQ(Run(dir_ / "video_only.yaml", "--threads 4").exit_code,
            EXIT_SUCCESS);
  const std::string without_audio = ReadFile(dir_ / "ntsc_audio_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "ntsc_audio_disc.ddd.flac").string()).size(),
      kExpectedSamples);
  EXPECT_NE(without_audio, with_audio);
}

// Plan Task 3.6: byte-identical across thread counts, and from the resolved
// project.
TEST_F(AudioDiscOutputTest,
       RfIsTheSameForAnyThreadCountAndFromTheResolvedProject) {
  ASSERT_EQ(
      Run(ProjectsDir() / "ntsc_audio_disc.yaml", "--threads 1").exit_code,
      EXIT_SUCCESS);
  const std::string single = ReadFile(dir_ / "ntsc_audio_disc.ddd.flac");
  const std::string resolved_text =
      ReadFile(dir_ / "ntsc_audio_disc.resolved.yaml");

  ASSERT_EQ(
      Run(ProjectsDir() / "ntsc_audio_disc.yaml", "--threads 7").exit_code,
      EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "ntsc_audio_disc.ddd.flac"), single);

  fs::copy_file(dir_ / "ntsc_audio_disc.resolved.yaml", dir_ / "rerun.yaml");
  ASSERT_EQ(Run(dir_ / "rerun.yaml", "--threads 3").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "ntsc_audio_disc.ddd.flac"), single);
  EXPECT_EQ(ReadFile(dir_ / "ntsc_audio_disc.resolved.yaml"), resolved_text);
}

// Plan Task 3.5: the carrier diagnostic renders the pre-limiter sum and
// writes the A1, A4 and S6 taps.
TEST_F(AudioDiscOutputTest, CarrierDiagnosticWritesTheAudioTaps) {
  const fs::path project = ProjectWith(
      "carrier.yaml",
      "  mode: carrier_diagnostic\n"
      "\ndiagnostics:\n  taps:\n"
      "    - {stage: audio_input, path: \"{output}/da1\", frame_count: 1}\n"
      "    - {stage: audio_subcarrier_modulator, path: \"{output}/da2\", "
      "frame_count: 1}\n"
      "    - {stage: recording_signal_combiner, path: \"{output}/s6\", "
      "frame_count: 1}\n");
  const CommandResult run = Run(project, "--threads 3");
  ASSERT_EQ(run.exit_code, EXIT_SUCCESS) << run.output;
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "ntsc_audio_disc.ddd.flac").string()).size(),
      kExpectedSamples);

  // Frame 1 of the file: WAV samples [⌈8008/5⌉, ⌈2·8008/5⌉) = [1602, 3204),
  // two channels.
  const std::vector<double> da1 = ReadFloat64(dir_ / "da1.f64");
  ASSERT_EQ(da1.size(), 2U * (3204U - 1602U));
  EXPECT_NE(ReadFile(dir_ / "da1.tap.yaml").find("first_sample: 1602\n"),
            std::string::npos);
  double peak_input = 0.0;
  for (const double value : da1) {
    peak_input = std::max(peak_input, std::abs(value));
  }
  EXPECT_NEAR(peak_input, 0.5, 1e-3);

  const std::vector<double> da2 = ReadFloat64(dir_ / "da2.f64");
  ASSERT_EQ(da2.size(), 2U * kModellingSamplesPerFrame);
  double peak_deviation = 0.0;
  for (const double value : da2) {
    peak_deviation = std::max(peak_deviation, std::abs(value));
  }
  EXPECT_NEAR(peak_deviation, 55.27e3, 100.0);

  // |s| ≤ 2·a_A = 0.19873 at −26 dB (a_A = 0.099367 to the register's six
  // places).
  const std::vector<double> slice = ReadFloat64(dir_ / "s6.f64");
  ASSERT_EQ(slice.size(), kModellingSamplesPerFrame);
  double peak_slice = 0.0;
  for (const double value : slice) {
    peak_slice = std::max(peak_slice, std::abs(value));
  }
  EXPECT_GT(peak_slice, 0.19);
  EXPECT_LE(peak_slice, 2.0 * 0.0993675);
}

// PAL parity plan Task 4.4: three frames of PAL bars with a 0.5
// full-scale 1 kHz tone on channel pair 0, 1920 samples per frame, from
// the pinned videosynth; the disc records frames 1–2.
class PalAudioDiscOutputTest : public AudioDiscOutputTest {
 protected:
  [[nodiscard]] std::string VideosynthProject() const override {
    return "pal_audio_videosynth.yaml";
  }
};

// Two PAL frames: 2/25 s at 40 MHz, 3 200 000 samples.
constexpr std::uintmax_t kPalExpectedSamples = 3'200'000;
// Fm samples per PAL frame (6 × 709 379).
constexpr std::uintmax_t kPalModellingSamplesPerFrame = 4'256'274;

TEST_F(PalAudioDiscOutputTest, WritesAPalDiscWithAnalogueAudio) {
  const CommandResult validated =
      Run(ProjectsDir() / "pal_audio_disc.yaml", "--validate");
  ASSERT_EQ(validated.exit_code, EXIT_SUCCESS) << validated.output;
  // 50 kHz × |1 + jωt₁| at 1 kHz = 55.27 kHz (IEC 60856 Figure 5).
  EXPECT_NE(validated.output.find("Peak deviation of the pre-emphasised "
                                  "programme: 55.2"),
            std::string::npos)
      << validated.output;
  // 1920 samples in each of the file's 3 frames.
  EXPECT_NE(validated.output.find("channel pair 0, 5760 samples"),
            std::string::npos)
      << validated.output;
  // IEC 60856 7.2.2, −26 dB: NTSC's a_A (S6 note, PAL).
  EXPECT_NE(validated.output.find("subcarrier amplitude 0.099367"),
            std::string::npos)
      << validated.output;

  const CommandResult run =
      Run(ProjectsDir() / "pal_audio_disc.yaml", "--threads 4");
  ASSERT_EQ(run.exit_code, EXIT_SUCCESS) << run.output;
  const std::string with_audio = ReadFile(dir_ / "pal_audio_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "pal_audio_disc.ddd.flac").string()).size(),
      kPalExpectedSamples);
  const std::string resolved = ReadFile(dir_ / "pal_audio_disc.resolved.yaml");
  EXPECT_NE(resolved.find("video_standard: \"PAL\""), std::string::npos)
      << resolved;
  EXPECT_NE(resolved.find("audio_sha256"), std::string::npos);
  EXPECT_NE(resolved.find("analogue_level_db: -26"), std::string::npos)
      << resolved;

  std::string video_only = ReadFile(ProjectsDir() / "pal_audio_disc.yaml");
  video_only.erase(video_only.find("  audio_pair: 0\n"), 16);
  std::ofstream(dir_ / "video_only.yaml") << video_only;
  ASSERT_EQ(Run(dir_ / "video_only.yaml", "--threads 4").exit_code,
            EXIT_SUCCESS);
  const std::string without_audio = ReadFile(dir_ / "pal_audio_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "pal_audio_disc.ddd.flac").string()).size(),
      kPalExpectedSamples);
  EXPECT_NE(without_audio, with_audio);
}

// PAL parity plan Task 4.4: the PAL audio RF is deterministic across
// thread counts and from the resolved project.
TEST_F(PalAudioDiscOutputTest,
       RfIsTheSameForAnyThreadCountAndFromTheResolvedProject) {
  ASSERT_EQ(Run(ProjectsDir() / "pal_audio_disc.yaml", "--threads 1").exit_code,
            EXIT_SUCCESS);
  const std::string single = ReadFile(dir_ / "pal_audio_disc.ddd.flac");
  const std::string resolved_text =
      ReadFile(dir_ / "pal_audio_disc.resolved.yaml");

  ASSERT_EQ(Run(ProjectsDir() / "pal_audio_disc.yaml", "--threads 7").exit_code,
            EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "pal_audio_disc.ddd.flac"), single);

  fs::copy_file(dir_ / "pal_audio_disc.resolved.yaml", dir_ / "rerun.yaml");
  ASSERT_EQ(Run(dir_ / "rerun.yaml", "--threads 3").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "pal_audio_disc.ddd.flac"), single);
  EXPECT_EQ(ReadFile(dir_ / "pal_audio_disc.resolved.yaml"), resolved_text);
}

// The PAL carrier diagnostic writes the A1, A4 and S6 taps on the PAL
// grids: 1920 WAV samples and 4 256 274 Fm samples per frame.
TEST_F(PalAudioDiscOutputTest, CarrierDiagnosticWritesTheAudioTaps) {
  const fs::path project = ProjectWith(
      "carrier.yaml",
      "  mode: carrier_diagnostic\n"
      "\ndiagnostics:\n  taps:\n"
      "    - {stage: audio_input, path: \"{output}/da1\", frame_count: 1}\n"
      "    - {stage: audio_subcarrier_modulator, path: \"{output}/da2\", "
      "frame_count: 1}\n"
      "    - {stage: recording_signal_combiner, path: \"{output}/s6\", "
      "frame_count: 1}\n",
      "pal_audio_disc.yaml");
  const CommandResult run = Run(project, "--threads 3");
  ASSERT_EQ(run.exit_code, EXIT_SUCCESS) << run.output;
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "pal_audio_disc.ddd.flac").string()).size(),
      kPalExpectedSamples);

  // Frame 1 of the file: WAV samples [1920, 3840), two channels.
  const std::vector<double> da1 = ReadFloat64(dir_ / "da1.f64");
  ASSERT_EQ(da1.size(), 2U * 1920U);
  EXPECT_NE(ReadFile(dir_ / "da1.tap.yaml").find("first_sample: 1920\n"),
            std::string::npos);
  double peak_input = 0.0;
  for (const double value : da1) {
    peak_input = std::max(peak_input, std::abs(value));
  }
  EXPECT_NEAR(peak_input, 0.5, 1e-3);

  const std::vector<double> da2 = ReadFloat64(dir_ / "da2.f64");
  ASSERT_EQ(da2.size(), 2U * kPalModellingSamplesPerFrame);
  double peak_deviation = 0.0;
  for (const double value : da2) {
    peak_deviation = std::max(peak_deviation, std::abs(value));
  }
  EXPECT_NEAR(peak_deviation, 55.27e3, 100.0);

  // |s| ≤ 2·a_A at −26 dB, as NTSC.
  const std::vector<double> slice = ReadFloat64(dir_ / "s6.f64");
  ASSERT_EQ(slice.size(), kPalModellingSamplesPerFrame);
  double peak_slice = 0.0;
  for (const double value : slice) {
    peak_slice = std::max(peak_slice, std::abs(value));
  }
  EXPECT_GT(peak_slice, 0.19);
  EXPECT_LE(peak_slice, 2.0 * 0.0993675);
}

}  // namespace
}  // namespace ld_creator
