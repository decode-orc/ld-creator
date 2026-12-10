/*
 * File:        test_audio_efm_inputs.cpp
 * Module:      tests
 * Purpose:     Functional tests of the audio and EFM input checks on videosynth
 * output
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

#include "fixture_paths.h"
#include "flac_samples.h"

namespace ld_creator {
namespace {

namespace fs = std::filesystem;

fs::path ProjectsDir() {
  return fs::path(test::kSourceDir) / "tests" / "functional" / "projects";
}

struct CommandResult {
  int exit_code = -1;
  std::string output;
};

// Runs `command`, capturing stdout and stderr.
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

bool OnPath(const std::string& tool) {
  return RunCaptured("command -v " + tool).exit_code == 0;
}

// Seven frames of bars with analogue audio and EFM from the pinned
// videosynth, generated into the build tree (plan Task 2.4).
class AudioEfmInputsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!OnPath("videosynth")) {
      GTEST_SKIP() << "videosynth is not on PATH (use the dev shell)";
    }
    dir_ = fs::path(test::kBinaryDir) / "functional" / "audio_efm_inputs" /
           ::testing::UnitTest::GetInstance()->current_test_info()->name();
    fs::remove_all(dir_);
    fs::create_directories(dir_);
    const CommandResult generated = RunCaptured(
        "videosynth --project \"" +
        (ProjectsDir() / "ntsc_audio_efm_videosynth.yaml").string() +
        "\" --output-root \"" + dir_.string() + "\"");
    ASSERT_EQ(generated.exit_code, EXIT_SUCCESS) << generated.output;
  }

  CommandResult RunLdCreator(const fs::path& project,
                             const std::string& options) {
    return RunCaptured(std::string("\"") + test::kExecutablePath +
                       "\" --project \"" + project.string() +
                       "\" --output-root \"" + dir_.string() + "\" " + options);
  }

  // The committed project with `extra` lines added to its input block.
  fs::path ProjectWithInput(const std::string& extra) {
    std::ifstream in(ProjectsDir() / "ntsc_audio_efm_inputs.yaml");
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    const std::string anchor = "  efm_path: \"{output}/ntsc_audio_efm.efm\"\n";
    text.replace(text.find(anchor), anchor.size(), anchor + extra);
    const fs::path path = dir_ / "project.yaml";
    std::ofstream(path) << text;
    return path;
  }

  fs::path dir_;
};

TEST_F(AudioEfmInputsTest, ValidatesTheCommittedProjectAgainstVideosynth) {
  const CommandResult result =
      RunLdCreator(ProjectsDir() / "ntsc_audio_efm_inputs.yaml", "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
  // offset(7) = 11 211 samples: the WAV matches the video's frame count.
  EXPECT_NE(result.output.find("channel pair 0, 11211 samples"),
            std::string::npos)
      << result.output;
  EXPECT_NE(result.output.find("(7 frames indexed)"), std::string::npos);
  EXPECT_NE(result.output.find("Project is valid"), std::string::npos);
}

TEST_F(AudioEfmInputsTest, ValidatesARunThatStartsPartWayThroughTheFile) {
  const CommandResult result = RunLdCreator(
      ProjectWithInput("  first_frame: 2\n  frame_count: 4\n"), "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
}

TEST_F(AudioEfmInputsTest, ReportsAWavThatDoesNotMatchTheVideo) {
  // Drop the last sample frame, keeping the header consistent with the file.
  const fs::path wav = dir_ / "ntsc_audio_efm_audio_0.wav";
  fs::resize_file(wav, fs::file_size(wav) - 6);
  {
    std::fstream file(wav, std::ios::in | std::ios::out | std::ios::binary);
    const auto put32 = [&file](std::streamoff at, std::uintmax_t value) {
      file.seekp(at);
      for (int index = 0; index < 4; ++index) {
        file.put(static_cast<char>((value >> (8 * index)) & 0xFF));
      }
    };
    put32(4, fs::file_size(wav) - 8);
    put32(40, fs::file_size(wav) - 44);
  }

  const CommandResult result =
      RunLdCreator(ProjectsDir() / "ntsc_audio_efm_inputs.yaml", "--validate");

  EXPECT_NE(result.exit_code, EXIT_SUCCESS);
  EXPECT_NE(result.output.find("holds 11210 samples, so frame 6 is short"),
            std::string::npos)
      << result.output;
  EXPECT_NE(result.output.find("(input.audio_pair = 0)"), std::string::npos);
}

TEST_F(AudioEfmInputsTest, ReportsAMissingEfmFile) {
  fs::remove(dir_ / "ntsc_audio_efm.efm");

  const CommandResult result =
      RunLdCreator(ProjectsDir() / "ntsc_audio_efm_inputs.yaml", "--validate");

  EXPECT_NE(result.exit_code, EXIT_SUCCESS);
  EXPECT_NE(result.output.find("ntsc_audio_efm.efm (input.efm_path)"),
            std::string::npos)
      << result.output;
}

// Plan Task 4.4: the inputs that validate are recorded, the tone on both
// the analogue subcarriers and the EFM.
TEST_F(AudioEfmInputsTest, WritesADiscWithTheAudioAndEfm) {
  const CommandResult result =
      RunLdCreator(ProjectsDir() / "ntsc_audio_efm_inputs.yaml", "--threads 8");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
  // Seven frames: n / 40 MHz < 7 × 1001/30000 s gives ⌈9 342 666.7⌉ samples.
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "ntsc_audio_efm.ddd.flac").string()).size(),
      9'342'667U);
}

// EFM data with a three-frame gap (frames 6–8) from the pinned videosynth:
// the gap rules of its `.efm` timing contract, as E1 checks them.
class EfmDataGapTest : public AudioEfmInputsTest {
 protected:
  void SetUp() override {
    AudioEfmInputsTest::SetUp();
    if (IsSkipped() || HasFatalFailure()) {
      return;
    }
    const CommandResult generated = RunCaptured(
        "videosynth --project \"" +
        (ProjectsDir() / "ntsc_efm_data_gap_videosynth.yaml").string() +
        "\" --output-root \"" + dir_.string() + "\"");
    ASSERT_EQ(generated.exit_code, EXIT_SUCCESS) << generated.output;
  }

  // The committed gap project, reading `count` frames from `first`.
  fs::path GapProject(int first, int count) {
    std::ifstream in(ProjectsDir() / "ntsc_efm_data_gap_inputs.yaml");
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    const std::string anchor =
        "  efm_path: \"{output}/ntsc_efm_data_gap.efm\"\n";
    text.replace(text.find(anchor), anchor.size(),
                 anchor + "  first_frame: " + std::to_string(first) +
                     "\n  frame_count: " + std::to_string(count) + "\n");
    const fs::path path = dir_ / "gap_project.yaml";
    std::ofstream(path) << text;
    return path;
  }
};

TEST_F(EfmDataGapTest, ValidatesAStreamWithAGap) {
  const CommandResult result = RunLdCreator(
      ProjectsDir() / "ntsc_efm_data_gap_inputs.yaml", "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
  EXPECT_NE(result.output.find("(15 frames indexed)"), std::string::npos);
}

TEST_F(EfmDataGapTest, ValidatesRunsThatStartBeforeInAndAfterTheGap) {
  for (const int first : {5, 7, 9}) {
    const CommandResult result =
        RunLdCreator(GapProject(first, 4), "--validate");
    EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << first << result.output;
  }
}

// Plan Task 4.4: a disc that runs into the gap, and one that starts inside
// it, where E2's lead-in holds only the gap, and runs on past the stream's
// restart at frame 9.
TEST_F(EfmDataGapTest, WritesDiscsAcrossTheGap) {
  for (const int first : {5, 8}) {
    const CommandResult result =
        RunLdCreator(GapProject(first, 2), "--threads 8");
    EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << first << result.output;
    EXPECT_EQ(
        test::ReadRfSamples((dir_ / "ntsc_efm_data_gap.ddd.flac").string())
            .size(),
        2'669'334U)
        << first;
  }
}

// PAL parity plan Task 4.4: three PAL frames of bars with a tone on
// channel pair 0 from the pinned videosynth, 1920 samples per frame (CVBS
// spec, "Synchronous Audio"), checked against the video.
class PalAudioInputsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!OnPath("videosynth")) {
      GTEST_SKIP() << "videosynth is not on PATH (use the dev shell)";
    }
    // One directory per suite and test: the PAL suites reuse test names.
    const ::testing::TestInfo* info =
        ::testing::UnitTest::GetInstance()->current_test_info();
    dir_ = fs::path(test::kBinaryDir) / "functional" / "audio_efm_inputs" /
           "pal" / info->test_suite_name() / info->name();
    fs::remove_all(dir_);
    fs::create_directories(dir_);
    const CommandResult generated =
        RunCaptured("videosynth --project \"" +
                    (ProjectsDir() / VideosynthProject()).string() +
                    "\" --output-root \"" + dir_.string() + "\"");
    ASSERT_EQ(generated.exit_code, EXIT_SUCCESS) << generated.output;
  }

  // The videosynth fixture, and the committed project that reads it.
  [[nodiscard]] virtual std::string VideosynthProject() const {
    return "pal_audio_videosynth.yaml";
  }
  [[nodiscard]] virtual std::string InputsProject() const {
    return "pal_audio_disc.yaml";
  }

  CommandResult RunLdCreator(const fs::path& project,
                             const std::string& options) {
    return RunCaptured(std::string("\"") + test::kExecutablePath +
                       "\" --project \"" + project.string() +
                       "\" --output-root \"" + dir_.string() + "\" " + options);
  }

  // The committed project with `extra` lines added to its input block, and
  // its run, if it names one, replaced by `run`.
  fs::path ProjectWithInput(const std::string& run,
                            const std::string& extra = "") {
    std::ifstream in(ProjectsDir() / InputsProject());
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    const std::string range = "  first_frame: 1\n  frame_count: 2\n";
    if (const std::size_t at = text.find(range); at != std::string::npos) {
      text.replace(at, range.size(), run + extra);
    } else {
      const std::string anchor = "input:\n";
      text.replace(text.find(anchor), anchor.size(), anchor + run + extra);
    }
    const fs::path path = dir_ / "project.yaml";
    std::ofstream(path) << text;
    return path;
  }

  fs::path dir_;
};

TEST_F(PalAudioInputsTest, ValidatesTheWholeFileAgainstVideosynth) {
  const CommandResult result = RunLdCreator(ProjectWithInput(""), "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
  // 3 × 1920 samples: the WAV matches the video's frame count.
  EXPECT_NE(result.output.find("channel pair 0, 5760 samples"),
            std::string::npos)
      << result.output;
  EXPECT_NE(result.output.find("(PAL, 3 of 3 frames from frame 0)"),
            std::string::npos)
      << result.output;
}

TEST_F(PalAudioInputsTest, ValidatesARunThatStartsPartWayThroughTheFile) {
  const CommandResult result = RunLdCreator(
      ProjectWithInput("  first_frame: 2\n  frame_count: 1\n"), "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
}

TEST_F(PalAudioInputsTest, ReportsAWavThatDoesNotMatchTheVideo) {
  // Drop the last sample frame, keeping the header consistent with the file.
  const fs::path wav = dir_ / "pal_audio_audio_0.wav";
  fs::resize_file(wav, fs::file_size(wav) - 6);
  {
    std::fstream file(wav, std::ios::in | std::ios::out | std::ios::binary);
    const auto put32 = [&file](std::streamoff at, std::uintmax_t value) {
      file.seekp(at);
      for (int index = 0; index < 4; ++index) {
        file.put(static_cast<char>((value >> (8 * index)) & 0xFF));
      }
    };
    put32(4, fs::file_size(wav) - 8);
    put32(40, fs::file_size(wav) - 44);
  }

  const CommandResult result =
      RunLdCreator(ProjectsDir() / "pal_audio_disc.yaml", "--validate");

  EXPECT_NE(result.exit_code, EXIT_SUCCESS);
  EXPECT_NE(result.output.find("holds 5759 samples, so frame 2 is short: it "
                               "needs samples up to 5760"),
            std::string::npos)
      << result.output;
  EXPECT_NE(result.output.find("(input.audio_pair = 0)"), std::string::npos);
}

// IEC 60856 Amendment 2 13.4: a PAL disc with EFM records no analogue
// subcarriers. Naming both inputs is a validation error that
// allow_out_of_tolerance cannot waive.
TEST_F(PalAudioInputsTest, RefusesAnalogueAudioWithEfm) {
  for (const std::string allowed :
       {"",
        "\nallow_out_of_tolerance:\n"
        "  - recording_signal_combiner.analogue_level_db\n"
        "recording_signal_combiner:\n  analogue_level_db: -20\n"}) {
    std::ifstream in(
        ProjectWithInput("", "  efm_path: \"{output}/pal_audio.efm\"\n"));
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    std::ofstream(dir_ / "both.yaml") << text + allowed;
    const CommandResult result = RunLdCreator(dir_ / "both.yaml", "--validate");

    EXPECT_NE(result.exit_code, EXIT_SUCCESS);
    EXPECT_NE(result.output.find(
                  "input.audio_pair and input.efm_path are both set, but on a "
                  "PAL disc with EFM the analogue audio subcarriers shall not "
                  "be recorded (IEC 60856 Amendment 2 §13.4)"),
              std::string::npos)
        << result.output;
  }
}

// PAL parity plan Task 5.5: seven PAL frames of bars with a tone on channel
// pair 0 as EFM digital audio from the pinned videosynth, 294 EFM frames
// per frame, checked against the video and recorded.
class PalEfmInputsTest : public PalAudioInputsTest {
 protected:
  [[nodiscard]] std::string VideosynthProject() const override {
    return "pal_efm_audio_videosynth.yaml";
  }
  [[nodiscard]] std::string InputsProject() const override {
    return "pal_efm_inputs.yaml";
  }
};

TEST_F(PalEfmInputsTest, ValidatesTheCommittedProjectAgainstVideosynth) {
  const CommandResult result =
      RunLdCreator(ProjectsDir() / "pal_efm_inputs.yaml", "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
  EXPECT_NE(result.output.find("(7 frames indexed)"), std::string::npos)
      << result.output;
  EXPECT_NE(result.output.find("(PAL, 7 of 7 frames from frame 0)"),
            std::string::npos)
      << result.output;
  // EFM alone at −27 dB on the PAL reference (S6 note, PAL).
  EXPECT_NE(result.output.find("Slice level: subcarrier amplitude 0.000000, "
                               "EFM gain 1.8358"),
            std::string::npos)
      << result.output;
}

TEST_F(PalEfmInputsTest, ValidatesARunThatStartsPartWayThroughTheFile) {
  const CommandResult result = RunLdCreator(
      ProjectWithInput("  first_frame: 2\n  frame_count: 4\n"), "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
}

TEST_F(PalEfmInputsTest, ReportsAMissingEfmFile) {
  fs::remove(dir_ / "pal_efm_audio.efm");

  const CommandResult result =
      RunLdCreator(ProjectsDir() / "pal_efm_inputs.yaml", "--validate");

  EXPECT_NE(result.exit_code, EXIT_SUCCESS);
  EXPECT_NE(result.output.find("pal_efm_audio.efm (input.efm_path)"),
            std::string::npos)
      << result.output;
}

// The fixture's 48 kHz WAV is beside the video, but a PAL project cannot
// record it with the EFM.
TEST_F(PalEfmInputsTest, RefusesTheChannelPairAsAnalogueAudioToo) {
  const CommandResult result =
      RunLdCreator(ProjectWithInput("", "  audio_pair: 0\n"), "--validate");

  EXPECT_NE(result.exit_code, EXIT_SUCCESS);
  EXPECT_NE(result.output.find("IEC 60856 Amendment 2 §13.4"),
            std::string::npos)
      << result.output;
}

TEST_F(PalEfmInputsTest, WritesADiscWithTheEfm) {
  const CommandResult result =
      RunLdCreator(ProjectsDir() / "pal_efm_inputs.yaml", "--threads 8");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
  // Seven PAL frames: 7/25 s at 40 MHz, 11 200 000 samples.
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "pal_efm_inputs.ddd.flac").string()).size(),
      11'200'000U);
}

// PAL parity plan Task 5.5: PAL EFM data with a three-frame gap (frames
// 6–8) from the pinned videosynth, the gap rules on the PAL spans.
class PalEfmDataGapTest : public PalAudioInputsTest {
 protected:
  [[nodiscard]] std::string VideosynthProject() const override {
    return "pal_efm_data_gap_videosynth.yaml";
  }
  [[nodiscard]] std::string InputsProject() const override {
    return "pal_efm_data_gap_inputs.yaml";
  }

  fs::path GapProject(int first, int count) {
    return ProjectWithInput("  first_frame: " + std::to_string(first) +
                            "\n  frame_count: " + std::to_string(count) + "\n");
  }
};

TEST_F(PalEfmDataGapTest, ValidatesAStreamWithAGap) {
  const CommandResult result = RunLdCreator(
      ProjectsDir() / "pal_efm_data_gap_inputs.yaml", "--validate");

  EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << result.output;
  EXPECT_NE(result.output.find("(15 frames indexed)"), std::string::npos);
}

TEST_F(PalEfmDataGapTest, ValidatesRunsThatStartBeforeInAndAfterTheGap) {
  for (const int first : {5, 7, 9}) {
    const CommandResult result =
        RunLdCreator(GapProject(first, 4), "--validate");
    EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << first << result.output;
  }
}

// A disc that runs into the gap, and one that starts inside it, where E2's
// lead-in holds only the gap, and runs on past the stream's restart at
// frame 9.
TEST_F(PalEfmDataGapTest, WritesDiscsAcrossTheGap) {
  for (const int first : {5, 8}) {
    const CommandResult result =
        RunLdCreator(GapProject(first, 2), "--threads 8");
    EXPECT_EQ(result.exit_code, EXIT_SUCCESS) << first << result.output;
    // Two PAL frames: 3 200 000 samples.
    EXPECT_EQ(test::ReadRfSamples((dir_ / "pal_efm_data_gap.ddd.flac").string())
                  .size(),
              3'200'000U)
        << first;
  }
}

}  // namespace
}  // namespace ld_creator
