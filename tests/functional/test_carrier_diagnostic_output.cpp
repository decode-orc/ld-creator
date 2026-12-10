/*
 * File:        test_carrier_diagnostic_output.cpp
 * Module:      tests
 * Purpose:     Functional test of a carrier-diagnostic run of the executable
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>
#include <sqlite3.h>
#include <sys/wait.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "fixture_paths.h"
#include "flac_samples.h"

namespace ld_creator {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t kFrameWords = 525LL * 910LL;
constexpr std::int64_t kFrames = 2;

void WriteMetadata(const fs::path& path, const std::string& preset = "NTSC") {
  fs::remove(path);
  sqlite3* database = nullptr;
  ASSERT_EQ(sqlite3_open(path.string().c_str(), &database), SQLITE_OK);
  const std::string sql =
      "PRAGMA user_version = 12;"
      "CREATE TABLE cvbs_file (cvbs_file_id INTEGER PRIMARY KEY, preset TEXT "
      "NOT NULL, sample_encoding_preset TEXT NOT NULL, signal_state_preset "
      "TEXT NOT NULL, sequence_continuous BOOLEAN, signal_type TEXT NOT NULL, "
      "decoder TEXT NOT NULL, git_branch TEXT, git_commit TEXT, "
      "number_of_sequential_frames INTEGER, black_level INTEGER, "
      "has_nonstandard_values BOOLEAN, capture_notes TEXT);"
      "INSERT INTO cvbs_file (preset, sample_encoding_preset, "
      "signal_state_preset, signal_type, decoder, "
      "number_of_sequential_frames) VALUES ('" +
      preset +
      "', 'CVBS_U10_4FSC', "
      "'STANDARD_STABLE_LOCKED', 'composite', 'other', " +
      std::to_string(kFrames) + ");";
  char* error = nullptr;
  const int result =
      sqlite3_exec(database, sql.c_str(), nullptr, nullptr, &error);
  const std::string message = error == nullptr ? "" : error;
  sqlite3_free(error);
  sqlite3_close(database);
  ASSERT_EQ(result, SQLITE_OK) << message;
}

// Two frames of U10 words: 67 samples of sync tip (16) at the start of each
// line, then a ramp from black (282) to white (800) across the line.
void WriteVideo(const fs::path& path) {
  std::vector<char> bytes;
  for (std::int64_t i = 0; i < kFrames * kFrameWords; ++i) {
    const std::int64_t sample = i % 910;
    const std::int64_t code =
        sample < 67 ? 16 : 282 + (((sample - 67) * (800 - 282)) / (910 - 67));
    bytes.push_back(static_cast<char>(code & 0xFF));
    bytes.push_back(static_cast<char>(code >> 8));
  }
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::string ReadFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

int RunExecutable(const std::string& arguments) {
  const std::string command = std::string("\"") + test::kExecutablePath +
                              "\" " + arguments + " >/dev/null 2>&1";
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

class CarrierDiagnosticOutputTest : public ::testing::Test {
 protected:
  void SetUp() override {
    // One directory per test, so ctest can run them in parallel.
    const ::testing::TestInfo* info =
        ::testing::UnitTest::GetInstance()->current_test_info();
    dir_ = fs::path(test::kBinaryDir) / "functional" / "carrier_diagnostic" /
           info->test_suite_name() / info->name();
    fs::remove_all(dir_);
    fs::create_directories(dir_);
    WriteVideo(dir_ / "ramp.cvbs");
    WriteMetadata(dir_ / "ramp.meta");
    std::ofstream(dir_ / "carrier.yaml")
        << "input:\n  video_path: \"{project}/ramp.cvbs\"\n"
           "disc_cutter:\n  format: cav\n  start_radius_mm: 55.0\n"
           "  track_pitch_um: 1.6667\n"
           "output:\n  rf_path: \"{project}/carrier.ddd.flac\"\n"
           "  mode: carrier_diagnostic\n"
           "diagnostics:\n  taps:\n"
           "    - {stage: fm_phase_modulator, path: \"{project}/phase\"}\n";
  }

  fs::path dir_;
};

// Plan Task 3.5 acceptance.
TEST_F(CarrierDiagnosticOutputTest,
       WritesRfOfTheExpectedLengthFlaggedNotADisc) {
  ASSERT_EQ(RunExecutable("--project \"" + (dir_ / "carrier.yaml").string() +
                          "\" --threads 4"),
            EXIT_SUCCESS);

  // 40 MHz × 2 × 1001/30000 s = 2 669 333.3 → 2 669 334 samples.
  EXPECT_EQ(test::ReadRfSamples((dir_ / "carrier.ddd.flac").string()).size(),
            2669334U);
  EXPECT_EQ(fs::file_size(dir_ / "phase.f64"), 8U * 2866500U);
  const std::string resolved = ReadFile(dir_ / "carrier.resolved.yaml");
  EXPECT_NE(resolved.find("# NOT A DISC"), std::string::npos);
  EXPECT_NE(resolved.find("mode: carrier_diagnostic"), std::string::npos);
}

TEST_F(CarrierDiagnosticOutputTest, ResolvedProjectReproducesTheRfByteForByte) {
  ASSERT_EQ(RunExecutable("--project \"" + (dir_ / "carrier.yaml").string() +
                          "\" --threads 1"),
            EXIT_SUCCESS);
  const std::string first = ReadFile(dir_ / "carrier.ddd.flac");
  const std::string resolved_text = ReadFile(dir_ / "carrier.resolved.yaml");
  fs::copy_file(dir_ / "carrier.resolved.yaml", dir_ / "rerun.yaml");

  ASSERT_EQ(RunExecutable("--project \"" + (dir_ / "rerun.yaml").string() +
                          "\" --threads 3"),
            EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "carrier.ddd.flac"), first);
  EXPECT_EQ(ReadFile(dir_ / "carrier.resolved.yaml"), resolved_text);
}

// PAL parity plan Task 3.5: a PAL carrier diagnostic. Two frames of
// 709 379 U10 words (IEC 60856 9.1: 4fsc = 17 734 475 Hz, 25 frames/s),
// lines of about 1135 samples: 83 samples of sync tip (code 4) and a ramp
// from blanking (256) to white (844).
constexpr std::int64_t kPalFrameWords = 709'379;

void WritePalVideo(const fs::path& path) {
  std::vector<char> bytes;
  for (std::int64_t i = 0; i < kFrames * kPalFrameWords; ++i) {
    const std::int64_t sample = i % 1135;
    const std::int64_t code =
        sample < 83 ? 4 : 256 + (((sample - 83) * (844 - 256)) / (1135 - 83));
    bytes.push_back(static_cast<char>(code & 0xFF));
    bytes.push_back(static_cast<char>(code >> 8));
  }
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

class PalCarrierDiagnosticOutputTest : public CarrierDiagnosticOutputTest {
 protected:
  void SetUp() override {
    CarrierDiagnosticOutputTest::SetUp();
    WritePalVideo(dir_ / "ramp.cvbs");
    WriteMetadata(dir_ / "ramp.meta", "PAL");
  }
};

TEST_F(PalCarrierDiagnosticOutputTest, WritesRfOfThePalLengthFlaggedNotADisc) {
  ASSERT_EQ(RunExecutable("--project \"" + (dir_ / "carrier.yaml").string() +
                          "\" --threads 4"),
            EXIT_SUCCESS);
  // 40 MHz × 2/25 s = 3 200 000 samples; the tap's one frame of phase at
  // Fm = 6 × 4fsc, 4 256 274 samples.
  EXPECT_EQ(test::ReadRfSamples((dir_ / "carrier.ddd.flac").string()).size(),
            3200000U);
  EXPECT_EQ(fs::file_size(dir_ / "phase.f64"), 8U * 4256274U);
  const std::string resolved = ReadFile(dir_ / "carrier.resolved.yaml");
  EXPECT_NE(resolved.find("# NOT A DISC"), std::string::npos);
  EXPECT_NE(resolved.find("video_standard: \"PAL\""), std::string::npos);
  EXPECT_NE(resolved.find("blanking_hz: 7100000"), std::string::npos);
}

TEST_F(PalCarrierDiagnosticOutputTest, RfIsTheSameForAnyThreadCount) {
  ASSERT_EQ(RunExecutable("--project \"" + (dir_ / "carrier.yaml").string() +
                          "\" --threads 1"),
            EXIT_SUCCESS);
  const std::string first = ReadFile(dir_ / "carrier.ddd.flac");
  for (const int threads : {2, 8}) {
    ASSERT_EQ(RunExecutable("--project \"" + (dir_ / "carrier.yaml").string() +
                            "\" --threads " + std::to_string(threads)),
              EXIT_SUCCESS);
    EXPECT_EQ(ReadFile(dir_ / "carrier.ddd.flac"), first) << threads;
  }
}

}  // namespace
}  // namespace ld_creator
