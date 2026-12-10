/*
 * File:        test_efm_disc_output.cpp
 * Module:      tests
 * Purpose:     Functional tests of runs with EFM and of its recorded levels
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "fixture_paths.h"
#include "flac_samples.h"
#include "ld_creator/cvbs_input/cvbs_metadata.h"
#include "ld_creator/diagnostics/byte_sink.h"
#include "ld_creator/dsp/complex_value.h"
#include "ld_creator/dsp/fft.h"
#include "ld_creator/efm_input/efm_index.h"
#include "ld_creator/pipeline/audio_chain.h"
#include "ld_creator/pipeline/run_setup.h"
#include "ld_creator/project/project_loader.h"
#include "ld_creator/recording_limiter/recording_limiter.h"
#include "ld_creator/standards/standard_timing.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

namespace fs = std::filesystem;
constexpr double kPi = std::numbers::pi;

// Two frames: n / 40 MHz < 2 × 1001/30000 s gives ⌈2 669 333.3⌉ samples.
constexpr std::uintmax_t kExpectedSamples = 2'669'334;
// Fm samples per frame (6 × 477 750).
constexpr std::uintmax_t kModellingSamplesPerFrameCount = 2'866'500;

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

// The 60-frame digital-silence fixture from the pinned videosynth, generated
// into the build tree for each test (each may run in its own process).
class EfmDiscOutputTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (RunCaptured("command -v videosynth").exit_code != 0) {
      GTEST_SKIP() << "videosynth is not on PATH (use the dev shell)";
    }
    // One directory per suite and test: the PAL suite reuses test names.
    const ::testing::TestInfo* info =
        ::testing::UnitTest::GetInstance()->current_test_info();
    dir_ = fs::path(test::kBinaryDir) / "functional" / "efm_disc_output" /
           info->test_suite_name() / info->name();
    fs::remove_all(dir_);
    fs::create_directories(dir_);
    const CommandResult generated =
        RunCaptured("videosynth --project \"" +
                    (ProjectsDir() / VideosynthProject()).string() +
                    "\" --output-root \"" + dir_.string() + "\"");
    ASSERT_EQ(generated.exit_code, EXIT_SUCCESS) << generated.output;
  }

  // The videosynth fixture, and the disc project that reads it.
  [[nodiscard]] virtual std::string VideosynthProject() const {
    return "ntsc_efm_digital_silence_videosynth.yaml";
  }
  [[nodiscard]] virtual std::string DiscProject() const {
    return "ntsc_efm_disc.yaml";
  }

  CommandResult Run(const fs::path& project, const std::string& options) {
    return RunCaptured(std::string("\"") + test::kExecutablePath +
                       "\" --project \"" + project.string() +
                       "\" --output-root \"" + dir_.string() + "\" " + options);
  }

  // The committed disc project with `extra` appended.
  fs::path ProjectWith(const std::string& name, const std::string& extra) {
    std::string text = ReadFile(ProjectsDir() / DiscProject());
    text += extra;
    const fs::path path = dir_ / name;
    std::ofstream(path) << text;
    return path;
  }

  fs::path dir_;
};

// Plan Task 4.4: a disc run with EFM writes the RF and its taps, the EFM
// changes it, and it is byte-identical across thread counts and from the
// resolved project.
TEST_F(EfmDiscOutputTest, WritesADiscWithEfm) {
  const fs::path project = ProjectWith(
      "efm.yaml",
      "\ndiagnostics:\n  taps:\n"
      "    - {stage: efm_input, path: \"{output}/de1\", frame_count: 1}\n"
      "    - {stage: efm_signal_shaper, path: \"{output}/de2\", "
      "frame_count: 1}\n"
      "    - {stage: recording_signal_combiner, path: \"{output}/s6\", "
      "frame_count: 1}\n");
  const CommandResult run = Run(project, "--threads 1");
  ASSERT_EQ(run.exit_code, EXIT_SUCCESS) << run.output;
  EXPECT_NE(run.output.find("Slice level: subcarrier amplitude 0.0592"),
            std::string::npos)
      << run.output;
  const std::string single = ReadFile(dir_ / "ntsc_efm_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "ntsc_efm_disc.ddd.flac").string()).size(),
      kExpectedSamples);
  const std::string resolved = ReadFile(dir_ / "ntsc_efm_disc.resolved.yaml");
  EXPECT_NE(resolved.find("efm_sha256"), std::string::npos);
  EXPECT_NE(resolved.find("analogue_level_db: -30"), std::string::npos)
      << resolved;

  // DE1: runs of 3–11 bits, alternating ±1, contiguous.
  const std::string runs = ReadFile(dir_ / "de1.runs");
  ASSERT_GT(runs.size(), 0U);
  ASSERT_EQ(runs.size() % 17, 0U);
  std::int64_t previous_end = -1;
  std::int8_t previous_level = 0;
  for (std::size_t offset = 0; offset < runs.size(); offset += 17) {
    std::int64_t start = 0;
    std::int64_t length = 0;
    std::int8_t level = 0;
    std::memcpy(&start, runs.data() + offset, 8);
    std::memcpy(&length, runs.data() + offset + 8, 8);
    std::memcpy(&level, runs.data() + offset + 16, 1);
    EXPECT_GE(length, 3);
    EXPECT_LE(length, 11);
    if (previous_end >= 0) {
      EXPECT_EQ(start, previous_end);
      EXPECT_EQ(level, -previous_level);
    }
    previous_end = start + length;
    previous_level = level;
  }
  EXPECT_NE(ReadFile(dir_ / "de1.tap.yaml").find("input_first_frame: 1\n"),
            std::string::npos);

  // DE2: one frame of e at Fm, peaking near the reference's 0.359.
  const std::vector<double> e = ReadFloat64(dir_ / "de2.f64");
  ASSERT_EQ(e.size(), kModellingSamplesPerFrameCount);
  double peak_e = 0.0;
  for (const double value : e) {
    peak_e = std::max(peak_e, std::abs(value));
  }
  EXPECT_GT(peak_e, 0.3);
  EXPECT_LT(peak_e, 0.4);
  // s within the S6 bound for digital silence, 2a_A + a_E·0.359 ≈ 0.77.
  const std::vector<double> slice = ReadFloat64(dir_ / "s6.f64");
  double peak_slice = 0.0;
  for (const double value : slice) {
    peak_slice = std::max(peak_slice, std::abs(value));
  }
  EXPECT_GT(peak_slice, 0.6);
  EXPECT_LT(peak_slice, 0.8);

  ASSERT_EQ(Run(project, "--threads 8").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "ntsc_efm_disc.ddd.flac"), single);
  fs::copy_file(dir_ / "ntsc_efm_disc.resolved.yaml", dir_ / "rerun.yaml",
                fs::copy_options::overwrite_existing);
  ASSERT_EQ(Run(dir_ / "rerun.yaml", "--threads 3").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "ntsc_efm_disc.ddd.flac"), single);

  // The same disc without EFM differs.
  std::string audio_only = ReadFile(ProjectsDir() / "ntsc_efm_disc.yaml");
  const std::string efm_line =
      "  efm_path: \"{output}/ntsc_efm_digital_silence.efm\"\n";
  audio_only.erase(audio_only.find(efm_line), efm_line.size());
  std::ofstream(dir_ / "audio_only.yaml") << audio_only;
  ASSERT_EQ(Run(dir_ / "audio_only.yaml", "--threads 8").exit_code,
            EXIT_SUCCESS);
  const std::string without_efm = ReadFile(dir_ / "ntsc_efm_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "ntsc_efm_disc.ddd.flac").string()).size(),
      kExpectedSamples);
  EXPECT_NE(without_efm, single);
}

// The carrier diagnostic runs E1 and E2, and is the same for any thread
// count.
TEST_F(EfmDiscOutputTest, CarrierDiagnosticRecordsTheEfm) {
  const fs::path project =
      ProjectWith("carrier.yaml", "  mode: carrier_diagnostic\n");
  ASSERT_EQ(Run(project, "--threads 1").exit_code, EXIT_SUCCESS);
  const std::string single = ReadFile(dir_ / "ntsc_efm_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "ntsc_efm_disc.ddd.flac").string()).size(),
      kExpectedSamples);
  ASSERT_EQ(Run(project, "--threads 6").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "ntsc_efm_disc.ddd.flac"), single);
}

// --- The levels on the cut pit pattern (plan Task 4.4). --------------------

// The pit pattern b = ±1 averaged over cells of `cell_s`, from its edges.
class EdgeBinner {
 public:
  explicit EdgeBinner(double cell_s) : cell_s_(cell_s) {}

  // b changes to `level` at `time_s`.
  void Edge(double time_s, double level) {
    FillTo(time_s);
    level_ = level;
  }
  // b holds its level until `time_s`.
  void FillTo(double time_s) {
    while (time_s > filled_s_) {
      const double cell_end =
          static_cast<double>(first_cell_ + cells_.size() + 1) * cell_s_;
      const double until = std::min(time_s, cell_end);
      partial_ += level_ * (until - filled_s_);
      filled_s_ = until;
      if (until == cell_end) {
        cells_.push_back(partial_ / cell_s_);
        partial_ = 0.0;
      }
    }
  }
  // Complete cells from `first_cell`.
  std::vector<double>& Cells() { return cells_; }
  std::int64_t FirstCell() const { return first_cell_; }
  void Drop(std::size_t count) {
    cells_.erase(cells_.begin(),
                 cells_.begin() + static_cast<std::ptrdiff_t>(count));
    first_cell_ += static_cast<std::int64_t>(count);
  }

 private:
  double cell_s_;
  double level_ = 1.0;
  double filled_s_ = 0.0;
  double partial_ = 0.0;
  std::int64_t first_cell_ = 0;
  std::vector<double> cells_;
};

// The levels on the cut pit pattern (D4) of a run's digital-silence stream,
// with silent analogue audio if the run has it, on an unmodulated carrier
// at `carrier_hz`: the EFM as IEC 60857 Amendment 2 Figure 25 (IEC 60856
// Amendment 2 Figure 26) measures it (30 kHz Gaussian RBW, rms power, peak
// over 400–500 kHz), and the coherent line at each of `line_hz`, both
// against the carrier line in the same spectrum (S6 note, decision 5). The
// run's own S6 stages (A1–A4, E1–E2) are used; only the video is replaced
// by the carrier.
struct CutPitPatternLevels {
  double efm_db = 0.0;
  double efm_peak_hz = 0.0;
  std::vector<double> line_db;
};

CutPitPatternLevels MeasureCutPitPattern(const PreparedRun& run,
                                         IByteSourceFactory* sources,
                                         double carrier_hz,
                                         const std::vector<double>& line_hz) {
  const StandardTiming& timing = TimingFor(run.standard);
  const double rate_hz = timing.modelling_rate_hz_value;
  FileByteSinkFactory sinks;
  RecordingSignalStages stages(run, sources, &sinks);
  RecordingLimiter limiter(timing);

  // Measure from 4 ms (53 t₁ after the stream starts from rest) to 1 ms
  // before the end.
  const std::int64_t samples = static_cast<std::int64_t>(run.frame_count) *
                               timing.modelling_samples_per_frame;
  const double begin_s = 4e-3;
  const double end_s = (static_cast<double>(samples) / rate_hz) - 1e-3;

  // Coherent lines: ∫ b·e^{−jωt} dt over [begin, end], from the edges.
  std::vector<double> lines = {carrier_hz};
  lines.insert(lines.end(), line_hz.begin(), line_hz.end());
  std::vector<std::complex<double>> line_sums(lines.size());
  double level = 1.0;
  double previous_s = begin_s;
  const auto integrate_to = [&](double time_s) {
    const double from = std::max(previous_s, begin_s);
    const double to = std::min(time_s, end_s);
    if (to > from) {
      for (std::size_t i = 0; i < lines.size(); ++i) {
        const double omega = 2.0 * kPi * lines[i];
        line_sums[i] +=
            level *
            (std::polar(1.0, -omega * from) - std::polar(1.0, -omega * to)) /
            std::complex<double>(0.0, omega);
      }
    }
    previous_s = std::max(previous_s, time_s);
  };

  // Welch on b binned at Fm/2: 2^20-cell Hann segments, half overlapping.
  constexpr std::size_t kSegment = 1U << 20;
  const double cell_s = 2.0 / rate_hz;
  const double cell_rate_hz = 1.0 / cell_s;
  const double bin_hz = cell_rate_hz / static_cast<double>(kSegment);
  const auto lowest_bin = static_cast<std::size_t>(300e3 / bin_hz);
  const auto highest_bin = static_cast<std::size_t>(650e3 / bin_hz);
  std::vector<double> window(kSegment);
  double window_power = 0.0;
  for (std::size_t n = 0; n < kSegment; ++n) {
    window[n] = 0.5 - (0.5 * std::cos(2.0 * kPi * static_cast<double>(n) /
                                      static_cast<double>(kSegment)));
    window_power += window[n] * window[n];
  }
  std::vector<double> power(highest_bin - lowest_bin + 1, 0.0);
  int segments = 0;
  EdgeBinner binner(cell_s);
  const auto first_cell = static_cast<std::int64_t>(begin_s / cell_s) + 1;
  std::vector<ComplexValue> transform(kSegment);
  const auto analyse = [&]() {
    std::vector<double>& cells = binner.Cells();
    if (binner.FirstCell() < first_cell) {
      const auto skip = static_cast<std::size_t>(
          std::min<std::int64_t>(first_cell - binner.FirstCell(),
                                 static_cast<std::int64_t>(cells.size())));
      binner.Drop(skip);
    }
    while (cells.size() >= kSegment &&
           static_cast<double>(binner.FirstCell() + kSegment) * cell_s <
               end_s) {
      for (std::size_t n = 0; n < kSegment; ++n) {
        transform[n] = {.re = cells[n] * window[n], .im = 0.0};
      }
      FastFourierTransform(&transform, false);
      for (std::size_t k = lowest_bin; k <= highest_bin; ++k) {
        power[k - lowest_bin] += (transform[k].re * transform[k].re) +
                                 (transform[k].im * transform[k].im);
      }
      ++segments;
      binner.Drop(kSegment / 2);
    }
  };

  // The unmodulated carrier through S6 and S7, a block at a time.
  constexpr std::int64_t kBlock = 1 << 16;
  CarrierPhaseBlock d3;
  CarrierPhaseBlock sliced;
  RecordedEdgeBlock d4;
  const double cycles_per_sample = carrier_hz / rate_hz;
  for (std::int64_t first = 0; first <= samples; first += kBlock) {
    const std::int64_t count = std::min(kBlock, samples + 1 - first);
    d3.first_sample = first;
    d3.phase_rad.resize(static_cast<std::size_t>(count));
    d3.frequency_hz.assign(static_cast<std::size_t>(count), carrier_hz);
    d3.slice_level.assign(static_cast<std::size_t>(count), 0.0);
    d3.slice_slope_per_s.assign(static_cast<std::size_t>(count), 0.0);
    for (std::int64_t n = 0; n < count; ++n) {
      d3.phase_rad[static_cast<std::size_t>(n)] =
          2.0 * kPi * cycles_per_sample * static_cast<double>(first + n);
    }
    stages.Combiner()->Process(d3, &sliced);
    limiter.Process(sliced, &d4);
    for (const RecordedEdge& edge : d4.edges) {
      integrate_to(edge.time_s);
      binner.Edge(edge.time_s,
                  edge.polarity == EdgePolarity::kPitStart ? 1.0 : -1.0);
      level = edge.polarity == EdgePolarity::kPitStart ? 1.0 : -1.0;
    }
    binner.FillTo(d4.complete_until_s);
    analyse();
  }
  integrate_to(end_s);
  stages.Combiner()->Finish(&sliced);
  stages.Finish();
  EXPECT_GT(segments, 100);

  const double duration_s = end_s - begin_s;
  std::vector<double> amplitude(lines.size());
  for (std::size_t i = 0; i < lines.size(); ++i) {
    amplitude[i] = 2.0 * std::abs(line_sums[i]) / duration_s;
  }
  // The carrier line: (4/π)·E[√(1 − s²)], slightly below 4/π.
  EXPECT_LT(amplitude[0], 4.0 / kPi);
  EXPECT_GT(amplitude[0], 0.95 * 4.0 / kPi);
  CutPitPatternLevels levels;
  for (std::size_t i = 1; i < lines.size(); ++i) {
    levels.line_db.push_back(20.0 * std::log10(amplitude[i] / amplitude[0]));
  }

  // One-sided PSD of b, corrected for the cell average's sinc response.
  const double carrier_power = 0.5 * amplitude[0] * amplitude[0];
  const double sigma_hz = 30e3 / (2.0 * std::sqrt(2.0 * std::log(2.0)));
  levels.efm_db = -1e9;
  for (double centre = 400e3; centre <= 500e3; centre += 1e3) {
    double in_band = 0.0;
    for (std::size_t k = lowest_bin; k <= highest_bin; ++k) {
      const double f = static_cast<double>(k) * bin_hz;
      const double x = kPi * f / cell_rate_hz;
      const double sinc = std::sin(x) / x;
      const double density = 2.0 * power[k - lowest_bin] /
                             (segments * cell_rate_hz * window_power) /
                             (sinc * sinc);
      const double rbw = std::exp(-0.5 * std::pow((f - centre) / sigma_hz, 2));
      in_band += density * rbw * bin_hz;
    }
    const double level_db = 10.0 * std::log10(in_band / carrier_power);
    if (level_db > levels.efm_db) {
      levels.efm_db = level_db;
      levels.efm_peak_hz = centre;
    }
  }
  return levels;
}

// The run of the whole digital-silence stream, from frame 0, for the level
// measurement: the disc project without its frame range.
std::optional<PreparedRun> PrepareWholeStream(const fs::path& disc_project,
                                              const fs::path& dir,
                                              IByteSourceFactory* sources) {
  std::string text = ReadFile(disc_project);
  const std::string range = "  first_frame: 1\n  frame_count: 2\n";
  text.erase(text.find(range), range.size());
  const fs::path project = dir / "levels.yaml";
  std::ofstream(project) << text;
  FileTextReader project_reader;
  SqliteCvbsMetadataReader metadata_reader;
  SqliteEfmIndexReader efm_index_reader;
  RunSetupResult setup = PrepareRun(
      project.string(),
      {.project_dir = ProjectsDir().string(), .output_root = dir.string()},
      "test",
      {.project_reader = &project_reader,
       .metadata_reader = &metadata_reader,
       .byte_sources = sources,
       .efm_index_reader = &efm_index_reader});
  if (!setup.run) {
    ADD_FAILURE() << (setup.diagnostics.errors.empty()
                          ? ""
                          : setup.diagnostics.errors.front());
  }
  return std::move(setup.run);
}

// Plan Task 4.4 acceptance: on the cut pit pattern of the reference
// digital-silence stream, with silent analogue audio on the carrier at
// blanking, 514.8 fH = 8.1 MHz, the EFM reads −27 dB and each subcarrier
// line −30 dB.
TEST_F(EfmDiscOutputTest, CutPitPatternHasTheStandardLevels) {
  FileByteSourceFactory sources;
  const std::optional<PreparedRun> prepared =
      PrepareWholeStream(ProjectsDir() / DiscProject(), dir_, &sources);
  if (!prepared.has_value()) {
    FAIL() << "the level run was not prepared";
  }
  const PreparedRun& run = prepared.value();
  ASSERT_EQ(run.frame_count, 60);
  const CutPitPatternLevels levels = MeasureCutPitPattern(
      run, &sources, 514.8 * ntsc::kLineFrequencyHz,
      {146.25 * ntsc::kLineFrequencyHz, 178.75 * ntsc::kLineFrequencyHz});
  RecordProperty("efm_level_db", std::to_string(levels.efm_db));
  RecordProperty("efm_peak_khz", std::to_string(levels.efm_peak_hz / 1e3));
  RecordProperty("analogue_i_db", std::to_string(levels.line_db[0]));
  RecordProperty("analogue_ii_db", std::to_string(levels.line_db[1]));
  std::printf("EFM %.4f dB at %.0f kHz; analogue I %.4f dB, II %.4f dB\n",
              levels.efm_db, levels.efm_peak_hz / 1e3, levels.line_db[0],
              levels.line_db[1]);
  EXPECT_NEAR(levels.efm_db, -27.0, 0.1);
  EXPECT_NEAR(levels.line_db[0], -30.0, 0.1);
  EXPECT_NEAR(levels.line_db[1], -30.0, 0.1);
}

// --- PAL (IEC 60856 Amendment 2; S6 note, PAL). ---------------------------

// PAL parity plan Task 5.4: the 60-frame PAL digital-silence stream, 1764
// samples and 294 EFM frames per frame, from the pinned videosynth. A PAL
// disc with EFM carries no analogue audio (Amendment 2 13.4).
class PalEfmDiscOutputTest : public EfmDiscOutputTest {
 protected:
  [[nodiscard]] std::string VideosynthProject() const override {
    return "pal_efm_digital_silence_videosynth.yaml";
  }
  [[nodiscard]] std::string DiscProject() const override {
    return "pal_efm_disc.yaml";
  }
};

// Two PAL frames: 2/25 s at 40 MHz, 3 200 000 samples.
constexpr std::uintmax_t kPalExpectedSamples = 3'200'000;
// Fm samples per PAL frame (6 × 709 379).
constexpr std::uintmax_t kPalModellingSamplesPerFrame = 4'256'274;

// A PAL disc run with EFM alone writes the RF and its taps on the PAL
// grids, the EFM changes it, and it is byte-identical across thread counts
// and from the resolved project.
TEST_F(PalEfmDiscOutputTest, WritesAPalDiscWithEfm) {
  const fs::path project = ProjectWith(
      "efm.yaml",
      "\ndiagnostics:\n  taps:\n"
      "    - {stage: efm_input, path: \"{output}/de1\", frame_count: 1}\n"
      "    - {stage: efm_signal_shaper, path: \"{output}/de2\", "
      "frame_count: 1}\n"
      "    - {stage: recording_signal_combiner, path: \"{output}/s6\", "
      "frame_count: 1}\n");
  const CommandResult run = Run(project, "--threads 1");
  ASSERT_EQ(run.exit_code, EXIT_SUCCESS) << run.output;
  // a_E alone on the PAL reference (register S6.a_E (PAL)).
  EXPECT_NE(run.output.find("Slice level: subcarrier amplitude 0.000000, EFM "
                            "gain 1.8358"),
            std::string::npos)
      << run.output;
  const std::string single = ReadFile(dir_ / "pal_efm_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "pal_efm_disc.ddd.flac").string()).size(),
      kPalExpectedSamples);
  const std::string resolved = ReadFile(dir_ / "pal_efm_disc.resolved.yaml");
  EXPECT_NE(resolved.find("video_standard: \"PAL\""), std::string::npos)
      << resolved;
  EXPECT_NE(resolved.find("efm_sha256"), std::string::npos);
  EXPECT_EQ(resolved.find("audio_sha256"), std::string::npos);
  EXPECT_EQ(resolved.find("analogue_level_db"), std::string::npos) << resolved;
  EXPECT_NE(resolved.find("efm_level_db: -27"), std::string::npos) << resolved;

  // DE1: runs of 3–11 bits, alternating ±1, contiguous, covering frame 1's
  // span, channel bits [172 872, 345 744).
  const std::string runs = ReadFile(dir_ / "de1.runs");
  ASSERT_GT(runs.size(), 0U);
  ASSERT_EQ(runs.size() % 17, 0U);
  std::int64_t previous_end = -1;
  std::int8_t previous_level = 0;
  for (std::size_t offset = 0; offset < runs.size(); offset += 17) {
    std::int64_t start = 0;
    std::int64_t length = 0;
    std::int8_t level = 0;
    std::memcpy(&start, runs.data() + offset, 8);
    std::memcpy(&length, runs.data() + offset + 8, 8);
    std::memcpy(&level, runs.data() + offset + 16, 1);
    EXPECT_GE(length, 3);
    EXPECT_LE(length, 11);
    if (previous_end >= 0) {
      EXPECT_EQ(start, previous_end);
      EXPECT_EQ(level, -previous_level);
    } else {
      EXPECT_LE(start, 172'872);
    }
    previous_end = start + length;
    previous_level = level;
  }
  EXPECT_GE(previous_end, (2 * 172'872) - 11);
  EXPECT_NE(ReadFile(dir_ / "de1.tap.yaml").find("input_first_frame: 1\n"),
            std::string::npos);

  // DE2: one frame of e at PAL Fm, peaking near the reference's 0.359.
  const std::vector<double> e = ReadFloat64(dir_ / "de2.f64");
  ASSERT_EQ(e.size(), kPalModellingSamplesPerFrame);
  double peak_e = 0.0;
  for (const double value : e) {
    peak_e = std::max(peak_e, std::abs(value));
  }
  EXPECT_GT(peak_e, 0.3);
  EXPECT_LT(peak_e, 0.4);
  // s = −a_E·e alone: within a_E·0.3593 = 0.66 (S6 note, PAL).
  const std::vector<double> slice = ReadFloat64(dir_ / "s6.f64");
  ASSERT_EQ(slice.size(), kPalModellingSamplesPerFrame);
  double peak_slice = 0.0;
  double worst = 0.0;
  for (std::size_t n = 0; n < slice.size(); ++n) {
    peak_slice = std::max(peak_slice, std::abs(slice[n]));
    worst = std::max(worst, std::abs(slice[n] + (1.835808 * e[n])));
  }
  EXPECT_GT(peak_slice, 0.55);
  EXPECT_LT(peak_slice, 0.67);
  EXPECT_LT(worst, 1e-6);

  ASSERT_EQ(Run(project, "--threads 7").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "pal_efm_disc.ddd.flac"), single);
  fs::copy_file(dir_ / "pal_efm_disc.resolved.yaml", dir_ / "rerun.yaml",
                fs::copy_options::overwrite_existing);
  ASSERT_EQ(Run(dir_ / "rerun.yaml", "--threads 3").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "pal_efm_disc.ddd.flac"), single);

  // The same disc without EFM differs.
  std::string video_only = ReadFile(ProjectsDir() / "pal_efm_disc.yaml");
  const std::string efm_line =
      "  efm_path: \"{output}/pal_efm_digital_silence.efm\"\n";
  video_only.erase(video_only.find(efm_line), efm_line.size());
  std::ofstream(dir_ / "video_only.yaml") << video_only;
  ASSERT_EQ(Run(dir_ / "video_only.yaml", "--threads 4").exit_code,
            EXIT_SUCCESS);
  const std::string without_efm = ReadFile(dir_ / "pal_efm_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "pal_efm_disc.ddd.flac").string()).size(),
      kPalExpectedSamples);
  EXPECT_NE(without_efm, single);
}

TEST_F(PalEfmDiscOutputTest, CarrierDiagnosticRecordsTheEfm) {
  const fs::path project =
      ProjectWith("carrier.yaml", "  mode: carrier_diagnostic\n");
  ASSERT_EQ(Run(project, "--threads 1").exit_code, EXIT_SUCCESS);
  const std::string single = ReadFile(dir_ / "pal_efm_disc.ddd.flac");
  EXPECT_EQ(
      test::ReadRfSamples((dir_ / "pal_efm_disc.ddd.flac").string()).size(),
      kPalExpectedSamples);
  ASSERT_EQ(Run(project, "--threads 6").exit_code, EXIT_SUCCESS);
  EXPECT_EQ(ReadFile(dir_ / "pal_efm_disc.ddd.flac"), single);
}

// PAL parity plan Task 5.4 acceptance: on the cut pit pattern of the PAL
// digital-silence stream, on the carrier at blanking, 454.4 fH = 7.1 MHz,
// the EFM reads −27 ± 0.02 dB in Figure 26's bandwidth, and no line appears
// at either subcarrier (43.75 fH, 68.25 fH): only the EFM's own spectrum.
TEST_F(PalEfmDiscOutputTest, CutPitPatternHasTheStandardLevels) {
  FileByteSourceFactory sources;
  const std::optional<PreparedRun> prepared =
      PrepareWholeStream(ProjectsDir() / DiscProject(), dir_, &sources);
  if (!prepared.has_value()) {
    FAIL() << "the level run was not prepared";
  }
  const PreparedRun& run = prepared.value();
  ASSERT_EQ(run.standard, VideoStandard::kPal);
  ASSERT_EQ(run.frame_count, 60);
  constexpr double kPalLineFrequencyHz = 15'625.0;
  const CutPitPatternLevels levels = MeasureCutPitPattern(
      run, &sources, 454.4 * kPalLineFrequencyHz,
      {43.75 * kPalLineFrequencyHz, 68.25 * kPalLineFrequencyHz});
  RecordProperty("efm_level_db", std::to_string(levels.efm_db));
  RecordProperty("efm_peak_khz", std::to_string(levels.efm_peak_hz / 1e3));
  RecordProperty("subcarrier_i_db", std::to_string(levels.line_db[0]));
  RecordProperty("subcarrier_ii_db", std::to_string(levels.line_db[1]));
  std::printf(
      "PAL EFM %.4f dB at %.0f kHz; at the subcarriers %.2f dB, "
      "%.2f dB\n",
      levels.efm_db, levels.efm_peak_hz / 1e3, levels.line_db[0],
      levels.line_db[1]);
  EXPECT_NEAR(levels.efm_db, -27.0, 0.02);
  // An analogue subcarrier would read −26 dB; the EFM's coherent residue
  // over 2.4 s is far below.
  EXPECT_LT(levels.line_db[0], -60.0);
  EXPECT_LT(levels.line_db[1], -60.0);
}

}  // namespace
}  // namespace ld_creator
