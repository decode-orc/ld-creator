/*
 * File:        test_round_trip.cpp
 * Module:      tests
 * Purpose:     Functional tests of the NTSC and PAL round trips through
 *              ld-decode
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "fixture_paths.h"

namespace ld_creator {
namespace {

namespace fs = std::filesystem;

// scripts/round_trip.py exit status for a tool failure or a failed
// comparator check, as against a confirmed (0) or refuted (1) prediction.
constexpr int kHarnessFailure = 2;

std::string ReadFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

int RunCommand(const std::string& command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

bool Available(const std::string& command) {
  return RunCommand(command + " >/dev/null 2>&1") == 0;
}

// The verdict on one measurement's row of results.md, or "" if absent.
std::string Verdict(const std::string& results, const std::string& key) {
  const std::size_t row = results.find("\n| " + key + " |");
  if (row == std::string::npos) {
    return "";
  }
  const std::size_t end = results.find('\n', row + 1);
  const std::string line = results.substr(row + 1, end - row - 1);
  const std::size_t last = line.rfind(" |");
  const std::size_t previous = line.rfind("| ", last);
  return line.substr(previous + 2, last - previous - 2);
}

// Plan Task 7.3: the round trip on the carrier diagnostic, skipped when a
// sister tool or the analysis Python is missing. -B keeps Python's bytecode
// cache out of the source tree; -E keeps the ld-decode package's PYTHONPATH
// out of the analysis interpreter (scripts/README.md).
//
// The levels and VBI codes must be recovered. The chroma and pulse
// measurements are refuted by discrepancies still under triage
// (docs-tech/user/ld-decode-findings.md), so they are not asserted here.
TEST(RoundTripTest, CarrierDiagnosticRoundTripRecoversLevelsAndCodes) {
  for (const char* tool : {"videosynth", "ld-decode", "python3"}) {
    if (!Available(std::string("command -v ") + tool)) {
      GTEST_SKIP() << tool << " is not on PATH (use the dev shell)";
    }
  }
  if (!Available("python3 -E -B -c 'import numpy, scipy'")) {
    GTEST_SKIP()
        << "the analysis Python has no NumPy/SciPy (use the dev shell)";
  }
  const fs::path out = fs::path(test::kBinaryDir) / "functional" / "round_trip";
  fs::remove_all(out);
  fs::create_directories(out.parent_path());
  const fs::path script =
      fs::path(test::kSourceDir) / "scripts" / "round_trip.py";
  const fs::path build = fs::path(test::kExecutablePath).parent_path();
  const int status = RunCommand(
      "python3 -E -B \"" + script.string() + "\" --build-dir \"" +
      build.string() + "\" --output-dir \"" + out.string() +
      "\" --baselines carrier >\"" + (out.string() + ".log") + "\" 2>&1");
  ASSERT_NE(status, kHarnessFailure) << ReadFile(out.string() + ".log");
  const std::string results = ReadFile(out / "results.md");
  EXPECT_NE(results.find("Truth against itself: **confirmed**"),
            std::string::npos);
  EXPECT_NE(results.find("Truth against truth + 2 IRE: **refuted**"),
            std::string::npos);
  for (const char* key :
       {"L1", "L2", "L3b", "L3l", "L4", "L5", "V1", "V2", "V3"}) {
    EXPECT_EQ(Verdict(results, key), "confirmed") << key << "\n" << results;
  }
  // The reference IEC 60857 demodulator decodes the carrier diagnostic to
  // the truth: ld-creator's FM signal is right by the standard.
  const std::size_t reference =
      results.find("Carrier diagnostic: reference demodulator");
  ASSERT_NE(reference, std::string::npos) << results;
  EXPECT_NE(results.find("Verdict: **confirmed**", reference),
            std::string::npos)
      << results.substr(reference);
  // Plan Task 7.1 acceptance: every round-trip project, and every committed
  // A/B project of plan Phases 8–10, validates against the generated video.
  for (const char* name : {"carrier",
                           "cav_inner",
                           "cav_outer",
                           "clv",
                           "cav_inner_equalised",
                           "cav_inner_eccentric",
                           "cav_inner_exposure",
                           "cav_inner_corrector",
                           "cav_inner_pit_geometry",
                           "cav_inner_focus",
                           "cav_inner_tilt",
                           "cav_inner_impaired",
                           "cav_inner_noise",
                           "cav_inner_detector_noise",
                           "cav_inner_player",
                           "cav_inner_crosstalk",
                           "cav_inner_noisy",
                           "cav_inner_phase_pit",
                           "cav_inner_production_pits",
                           "cav_inner_phase_pit_crosstalk"}) {
    const fs::path project = fs::path(test::kSourceDir) / "tests" /
                             "functional" / "projects" /
                             ("ntsc_round_trip_" + std::string(name) + ".yaml");
    EXPECT_EQ(RunCommand(std::string("\"") + test::kExecutablePath +
                         "\" --project \"" + project.string() +
                         "\" --output-root \"" + out.string() +
                         "\" --validate >/dev/null 2>&1"),
              EXIT_SUCCESS)
        << name;
  }
}

// PAL plan Task 7.4: the PAL round trip on the carrier diagnostic, skipped
// when a sister tool or the analysis Python is missing. ld-decode --PAL
// decodes it twice, with its defaults and with its VITS servos off
// (docs-tech/user/pal-round-trip-metrics.md, "Servo-referenced
// measurements").
//
// The levels and VBI codes must be recovered by both decodes. ld-decode's
// chroma, response and pulse rows on this RF are unattributed
// (docs-tech/user/ld-decode-findings.md, PAL-U1 and PAL-U2), so they are
// not asserted here. The reference demodulator's are.
TEST(RoundTripTest, PalCarrierDiagnosticRoundTripRecoversLevelsAndCodes) {
  for (const char* tool : {"videosynth", "ld-decode", "python3"}) {
    if (!Available(std::string("command -v ") + tool)) {
      GTEST_SKIP() << tool << " is not on PATH (use the dev shell)";
    }
  }
  if (!Available("python3 -E -B -c 'import numpy, scipy'")) {
    GTEST_SKIP()
        << "the analysis Python has no NumPy/SciPy (use the dev shell)";
  }
  const fs::path out =
      fs::path(test::kBinaryDir) / "functional" / "round_trip_pal";
  fs::remove_all(out);
  fs::create_directories(out.parent_path());
  const fs::path script =
      fs::path(test::kSourceDir) / "scripts" / "round_trip.py";
  const fs::path build = fs::path(test::kExecutablePath).parent_path();
  const int status = RunCommand("python3 -E -B \"" + script.string() +
                                "\" --standard pal --build-dir \"" +
                                build.string() + "\" --output-dir \"" +
                                out.string() + "\" --baselines carrier >\"" +
                                (out.string() + ".log") + "\" 2>&1");
  ASSERT_NE(status, kHarnessFailure) << ReadFile(out.string() + ".log");
  const std::string results = ReadFile(out / "results.md");
  EXPECT_NE(results.find("Truth against itself: **confirmed**"),
            std::string::npos);
  EXPECT_NE(results.find("Truth against truth + 2 % (14 mV): **refuted**"),
            std::string::npos);
  for (const char* decode : {"Carrier diagnostic, ld-decode defaults",
                             "Carrier diagnostic, ld-decode servos off"}) {
    const std::size_t start = results.find("## " + std::string(decode) + "\n");
    ASSERT_NE(start, std::string::npos) << decode << "\n" << results;
    const std::size_t end = results.find("\n## ", start + 1);
    const std::string section = results.substr(start, end - start);
    for (const char* key : {"L1", "L3", "L4", "L5", "L6", "L7", "L8", "V3"}) {
      EXPECT_EQ(Verdict(section, key), "confirmed")
          << decode << ", " << key << "\n"
          << section;
    }
  }
  // The reference IEC 60856 demodulator decodes the carrier diagnostic to
  // the truth: ld-creator's FM signal is right by the standard. C3a and C3p
  // are left out: their thresholds lie inside the comparator's floor, and
  // the RF's noise takes them past it (pal-round-trip-metrics.md, Triage).
  const std::size_t reference =
      results.find("### Carrier diagnostic: reference demodulator\n");
  ASSERT_NE(reference, std::string::npos) << results;
  const std::string reference_section = results.substr(reference);
  for (const char* key :
       {"L1",       "L3",     "L4",     "L5",     "L6",      "L7",
        "L8",       "C1",     "C2",     "C3m",    "C4 20 %", "C4 60 %",
        "C4 100 %", "F1 0.5", "F1 1.3", "F1 2.3", "F1 4.2",  "F1 4.8",
        "F2k",      "F2d",    "F3g",    "F3d",    "V3"}) {
    EXPECT_EQ(Verdict(reference_section, key), "confirmed")
        << "reference demodulator, " << key << "\n"
        << reference_section;
  }
  // PAL plan Tasks 7.1 and 8.1 acceptance: every PAL round-trip baseline and
  // A/B project validates against the generated video.
  for (const char* name : {"carrier",
                           "cav_inner",
                           "cav_outer",
                           "clv",
                           "cav_inner_equalised",
                           "cav_inner_eccentric",
                           "cav_inner_exposure",
                           "cav_inner_corrector",
                           "cav_inner_pit_geometry",
                           "cav_inner_focus",
                           "cav_inner_tilt",
                           "cav_inner_impaired",
                           "cav_inner_noise",
                           "cav_inner_detector_noise",
                           "cav_inner_player",
                           "cav_inner_crosstalk",
                           "cav_inner_noisy",
                           "cav_inner_phase_pit",
                           "cav_inner_production_pits",
                           "cav_inner_phase_pit_crosstalk"}) {
    const fs::path project = fs::path(test::kSourceDir) / "tests" /
                             "functional" / "projects" /
                             ("pal_round_trip_" + std::string(name) + ".yaml");
    EXPECT_EQ(RunCommand(std::string("\"") + test::kExecutablePath +
                         "\" --project \"" + project.string() +
                         "\" --output-root \"" + out.string() +
                         "\" --validate >/dev/null 2>&1"),
              EXIT_SUCCESS)
        << name;
  }
}

// One disc's section of results.md: from its "## Audio and EFM: <title>"
// heading to the next top-level section.
std::string AudioSection(const std::string& results, const std::string& title) {
  const std::size_t start = results.find("## Audio and EFM: " + title + "\n");
  if (start == std::string::npos) {
    return "";
  }
  const std::size_t end = results.find("\n## ", start + 1);
  return results.substr(
      start, end == std::string::npos ? std::string::npos : end - start);
}

// Audio and EFM plan Task 6.2: the audio and EFM round trip on the carrier
// diagnostic, skipped when a sister tool or the analysis Python is missing.
// decode-orc is optional: without orc-cli its PCM comparison is skipped.
//
// The analogue level, the EFM's BLER and subcode, decode-orc's PCM and the
// video's A/B against the same disc without audio and EFM must be
// confirmed. The analogue response and the EFM data's restart are refuted
// by ld-decode's own audio filters and its reacquisition after the data
// gap (docs-tech/user/ld-decode-findings.md), so they are not asserted.
TEST(RoundTripTest, CarrierDiagnosticAudioAndEfmRoundTripRecoversLevelAndEfm) {
  for (const char* tool : {"videosynth", "ld-decode", "python3"}) {
    if (!Available(std::string("command -v ") + tool)) {
      GTEST_SKIP() << tool << " is not on PATH (use the dev shell)";
    }
  }
  if (!Available("python3 -E -B -c 'import numpy, scipy'")) {
    GTEST_SKIP()
        << "the analysis Python has no NumPy/SciPy (use the dev shell)";
  }
  const bool orc = Available("command -v orc-cli");
  const fs::path out =
      fs::path(test::kBinaryDir) / "functional" / "round_trip_audio";
  fs::remove_all(out);
  fs::create_directories(out.parent_path());
  const fs::path script =
      fs::path(test::kSourceDir) / "scripts" / "round_trip.py";
  const fs::path build = fs::path(test::kExecutablePath).parent_path();
  const int status =
      RunCommand("python3 -E -B \"" + script.string() + "\" --build-dir \"" +
                 build.string() + "\" --output-dir \"" + out.string() +
                 "\" --baselines --no-reference --audio audio_efm_carrier "
                 "efm_data_carrier >\"" +
                 (out.string() + ".log") + "\" 2>&1");
  ASSERT_NE(status, kHarnessFailure) << ReadFile(out.string() + ".log");
  const std::string results = ReadFile(out / "results.md");
  EXPECT_NE(results.find("truth WAV against itself **confirmed**; at +0.5 dB "
                         "**refuted**"),
            std::string::npos);
  EXPECT_NE(results.find("(check **passed**)"), std::string::npos);

  const std::string audio = AudioSection(
      results,
      "Carrier diagnostic, analogue audio (−30 dB) and EFM audio (−27 dB)");
  ASSERT_FALSE(audio.empty()) << results;
  for (const char* key : {"AU1", "EF2", "EF5"}) {
    EXPECT_EQ(Verdict(audio, key), "confirmed") << key << "\n" << audio;
  }
  EXPECT_NE(audio.find(" 0 substituted, 0 inserted, 0 deleted"),
            std::string::npos)
      << audio;
  if (orc) {
    EXPECT_NE(audio.find("| EF3 | Digital audio (decode-orc) |"),
              std::string::npos);
    EXPECT_NE(audio.find(": 0 differ | confirmed |"), std::string::npos)
        << audio;
  }
  EXPECT_NE(audio.find("(AV1)\n\nA/B verdict: **confirmed**"),
            std::string::npos)
      << audio;

  const std::string data =
      AudioSection(results, "Carrier diagnostic, EFM data (−27 dB)");
  ASSERT_FALSE(data.empty()) << results;
  EXPECT_EQ(Verdict(data, "EF2"), "confirmed") << data;
  EXPECT_NE(data.find("(AV1)\n\nA/B verdict: **confirmed**"), std::string::npos)
      << data;
}

// Audio and EFM plan Task 7.2: the CX programme on the carrier diagnostic
// with the compressor (A2) on, against the same programme with it off,
// skipped when a sister tool or the analysis Python is missing.
//
// ld-decode does not expand CX, so its audio must follow the recorded
// (compressed) programme: AU1 against A2's output, and CX1, its level
// against the uncompressed programme being A2's own gain. A2 changes only
// the subcarriers' modulation, so the video A/B must hold.
TEST(RoundTripTest, CarrierDiagnosticCxRoundTripFollowsTheRecordedProgramme) {
  for (const char* tool : {"videosynth", "ld-decode", "python3"}) {
    if (!Available(std::string("command -v ") + tool)) {
      GTEST_SKIP() << tool << " is not on PATH (use the dev shell)";
    }
  }
  if (!Available("python3 -E -B -c 'import numpy, scipy'")) {
    GTEST_SKIP()
        << "the analysis Python has no NumPy/SciPy (use the dev shell)";
  }
  const fs::path out =
      fs::path(test::kBinaryDir) / "functional" / "round_trip_cx";
  fs::remove_all(out);
  fs::create_directories(out.parent_path());
  const fs::path script =
      fs::path(test::kSourceDir) / "scripts" / "round_trip.py";
  const fs::path build = fs::path(test::kExecutablePath).parent_path();
  const int status =
      RunCommand("python3 -E -B \"" + script.string() + "\" --build-dir \"" +
                 build.string() + "\" --output-dir \"" + out.string() +
                 "\" --baselines --no-reference --audio cx_carrier >\"" +
                 (out.string() + ".log") + "\" 2>&1");
  ASSERT_NE(status, kHarnessFailure) << ReadFile(out.string() + ".log");
  const std::string results = ReadFile(out / "results.md");

  const std::string on =
      AudioSection(results, "Carrier diagnostic, CX programme, A2 on (−26 dB)");
  ASSERT_FALSE(on.empty()) << results;
  EXPECT_EQ(Verdict(on, "AU1"), "confirmed") << on;
  EXPECT_NE(on.find("Programme status code (truth, line 16): CX on; A2 on."),
            std::string::npos)
      << on;
  EXPECT_NE(on.find("follows the recorded programme): **confirmed**"),
            std::string::npos)
      << on;
  EXPECT_NE(on.find("(AV1)\n\nA/B verdict: **confirmed**"), std::string::npos)
      << on;

  // The A2-off run is the A/B control: its status code says CX on.
  const std::string off = AudioSection(
      results, "Carrier diagnostic, CX programme, A2 off (−26 dB)");
  ASSERT_FALSE(off.empty()) << results;
  EXPECT_EQ(Verdict(off, "AU1"), "confirmed") << off;
  EXPECT_NE(off.find("they disagree (the A/B control"), std::string::npos)
      << off;
}

// The viewing projects of scripts/end_to_end.py validate against the
// programme they read. Generating the programme takes a few seconds; the
// discs themselves are not run here.
TEST(RoundTripTest, EndToEndProjectsValidate) {
  if (!Available("command -v videosynth")) {
    GTEST_SKIP() << "videosynth is not on PATH (use the dev shell)";
  }
  const fs::path projects =
      fs::path(test::kSourceDir) / "scripts" / "projects" / "end_to_end";
  const fs::path out = fs::path(test::kBinaryDir) / "functional" / "end_to_end";
  fs::remove_all(out);
  fs::create_directories(out);
  ASSERT_EQ(RunCommand("videosynth --project \"" +
                       (projects / "ntsc_programme_videosynth.yaml").string() +
                       "\" --output-root \"" + out.string() + "\" >\"" +
                       (out / "videosynth.log").string() + "\" 2>&1"),
            EXIT_SUCCESS)
      << ReadFile(out / "videosynth.log");
  for (const char* name : {"ideal_cav", "ideal_clv", "outer_cav",
                           "domestic_player", "worst_case"}) {
    EXPECT_EQ(RunCommand(std::string("\"") + test::kExecutablePath +
                         "\" --project \"" +
                         (projects / (std::string(name) + ".yaml")).string() +
                         "\" --output-root \"" + out.string() +
                         "\" --validate >/dev/null 2>&1"),
              EXIT_SUCCESS)
        << name;
  }
}

}  // namespace
}  // namespace ld_creator
