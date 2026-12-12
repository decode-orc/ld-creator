/*
 * File:        test_resolved_project.cpp
 * Module:      project
 * Purpose:     Unit tests: the resolved project is complete and reproducible
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <string>

#include "ld_creator/project/project_config.h"
#include "ld_creator/project/project_parser.h"
#include "ld_creator/project/project_validator.h"
#include "ld_creator/project/resolved_project.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

ResolvedRecord Record() {
  return {.ld_creator_version = "0123abc",
          .cvbs_sha256 = std::string(64, '1'),
          .meta_sha256 = std::string(64, '2'),
          .rf_sha256 = std::string(64, '3'),
          .rf_samples_sha256 = std::string(64, '4')};
}

// Parses and validates `text`, failing the test on any error.
ProjectConfig Load(const std::string& text) {
  ProjectParseResult parsed = ParseProjectText(text);
  if (!parsed.config) {
    ADD_FAILURE() << "parse failed: "
                  << (parsed.diagnostics.errors.empty()
                          ? ""
                          : parsed.diagnostics.errors[0]);
    return {};
  }
  ProjectDiagnostics diagnostics;
  ValidateProject(&*parsed.config, VideoStandard::kNtsc, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty())
      << (diagnostics.errors.empty() ? "" : diagnostics.errors[0]);
  return *parsed.config;
}

const std::string kMinimal =
    "input: {video_path: /media/in.cvbs}\n"
    "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: 1.6667}\n"
    "output: {rf_path: /media/out.ddd.flac}\n";

TEST(ResolvedProjectTest, ResolvingAResolvedProjectGivesIdenticalBytes) {
  const std::string first = EmitResolvedProject(Load(kMinimal), 100, Record());
  const std::string second = EmitResolvedProject(Load(first), 100, Record());

  EXPECT_EQ(first, second);
}

TEST(ResolvedProjectTest, RoundTripsEveryNonDefaultValueExactly) {
  const std::string text =
      "project: {name: \"Odd \\\"name\\\"\", version: \"1.0\", "
      "description: \"line\\nbreak\"}\n"
      "input: {video_path: /m/in.cvbs, first_frame: 4, frame_count: 9}\n"
      "group_delay_predistorter: {delay_ns: [[0.5, 0], [2.0, -15.1], [3.0, "
      "-45], [3.58, -80], [4.0, -135], [4.2, -200.000000001]]}\n"
      "video_pre_emphasis: {t1_ns: 320.1, t2_ns: 119.99999999999999}\n"
      "fm_phase_modulator: {blanking_hz: 8100000.3, initial_phase_rad: "
      "0.1}\n"
      "disc_cutter: {format: clv, start_radius_mm: 54.1, track_pitch_um: "
      "1.6, linear_velocity_m_s: 10.75}\n"
      "optical_readout: {hfmi: 0.25}\n"
      "player_front_end: {mtf_equaliser: inverse}\n"
      "rf_capture: {profile: ideal, level_fraction: 0.3}\n"
      "output: {rf_path: /m/out.ddd.flac, mode: carrier_diagnostic}\n"
      "diagnostics:\n  taps:\n"
      "    - {stage: cvbs_input, path: /m/t1, first_frame: 1, frame_count: "
      "2}\n"
      "    - {stage: fm_phase_modulator, path: /m/t2}\n";
  const ProjectConfig original = Load(text);
  const std::string emitted = EmitResolvedProject(original, 9, Record());
  const ProjectConfig reloaded = Load(emitted);

  EXPECT_EQ(reloaded.project.name, "Odd \"name\"");
  EXPECT_EQ(reloaded.project.description, "line\nbreak");
  EXPECT_EQ(reloaded.input.frame_count, 9);
  EXPECT_EQ(reloaded.group_delay_predistorter.delay_table,
            original.group_delay_predistorter.delay_table);
  EXPECT_EQ(reloaded.video_pre_emphasis.t2_ns,
            original.video_pre_emphasis.t2_ns);
  EXPECT_EQ(reloaded.fm_phase_modulator.blanking_hz, 8100000.3);
  EXPECT_EQ(reloaded.disc_cutter.linear_velocity_m_s, 10.75);
  EXPECT_EQ(reloaded.optical_readout.hfmi, 0.25);
  EXPECT_EQ(reloaded.player_front_end.mtf_equaliser, MtfEqualiser::kInverse);
  EXPECT_EQ(reloaded.output.mode, OutputMode::kCarrierDiagnostic);
  ASSERT_EQ(reloaded.taps.size(), 2U);
  EXPECT_EQ(reloaded.taps[1].frame_count, 1);
  if (!reloaded.resolved.has_value()) {
    FAIL();
  }
  EXPECT_EQ(reloaded.resolved.value().rf_sha256, std::string(64, '3'));
  EXPECT_EQ(reloaded.resolved.value().rf_samples_sha256, std::string(64, '4'));
  EXPECT_EQ(reloaded.output.format, OutputFormat::kDddFlac);
  EXPECT_EQ(EmitResolvedProject(reloaded, 9, Record()), emitted);
}

TEST(ResolvedProjectTest, RoundTripsTheNoiseAndCrosstalkKeys) {
  const std::string text =
      "input: {video_path: /m/in.cvbs}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "disc_replicator: {pit_width_um: 0.8, noise_cnr_db: 58.25, seed: 9}\n"
      "playback_mechanics: {tracking_offset_um: 0.07}\n"
      "optical_readout: {adjacent_tracks: recorded}\n"
      "player_front_end: {profile: bbc_vlp830, noise_cnr_db: 71, seed: 4}\n"
      "output: {rf_path: /m/out.ddd.flac}\n";
  const std::string emitted = EmitResolvedProject(Load(text), 9, Record());
  const ProjectConfig reloaded = Load(emitted);
  EXPECT_EQ(reloaded.disc_replicator.noise_cnr_db, 58.25);
  EXPECT_EQ(reloaded.disc_replicator.seed, 9);
  EXPECT_EQ(reloaded.playback_mechanics.tracking_offset_um, 0.07);
  EXPECT_EQ(reloaded.optical_readout.adjacent_tracks,
            AdjacentTracks::kRecorded);
  EXPECT_EQ(reloaded.player_front_end.profile, PlayerProfile::kBbcVlp830);
  EXPECT_EQ(reloaded.player_front_end.noise_cnr_db, 71.0);
  EXPECT_EQ(reloaded.player_front_end.seed, 4);
  EXPECT_EQ(EmitResolvedProject(reloaded, 9, Record()), emitted);

  // Without noise the seeds are still written, with their defaults.
  const std::string ideal = EmitResolvedProject(Load(kMinimal), 1, Record());
  EXPECT_NE(ideal.find("# No surface noise"), std::string::npos);
  EXPECT_NE(ideal.find("# No detector noise"), std::string::npos);
  EXPECT_NE(ideal.find("  seed: 0\n"), std::string::npos);
  EXPECT_NE(ideal.find("  adjacent_tracks: blank\n"), std::string::npos);
}

TEST(ResolvedProjectTest, RoundTripsTheLossOfTrackingKeys) {
  const std::string head =
      "input: {video_path: /m/in.cvbs}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "disc_replicator: {pit_width_um: 0.6}\n"
      "optical_readout: {adjacent_tracks: recorded}\n"
      "output: {rf_path: /m/out.ddd.flac}\n"
      "playback_mechanics:\n"
      "  playback:\n"
      "    field_count: 20\n";
  const std::string text =
      head +
      "    jumps: [{kind: commanded, field: 4, tracks: -1, crossing_us: 600,"
      " residual_um: 0.125}]\n"
      "    open_loop: [{time_s: 0.2, duration_ms: 12.5}]\n"
      "    start_up: {speed_fraction: 0.25, focus_start_um: 6,"
      " focus_rate_um_per_ms: 3, run_up_ms: 40}\n"
      "    tracking_servo: {damping: 0.5, natural_frequency_rad_s: 400}\n";
  const std::string emitted = EmitResolvedProject(Load(text), 9, Record());
  const ProjectConfig reloaded = Load(emitted);
  if (!reloaded.playback_mechanics.playback.has_value()) {
    FAIL();
  }
  const PlaybackConfig& playback = reloaded.playback_mechanics.playback.value();
  EXPECT_EQ(playback.jumps[0].crossing_us, 600.0);
  EXPECT_EQ(playback.jumps[0].residual_um, 0.125);
  ASSERT_EQ(playback.open_loop.size(), 1U);
  EXPECT_EQ(playback.open_loop[0].duration_ms, 12.5);
  if (!playback.start_up.has_value()) {
    FAIL();
  }
  EXPECT_EQ(playback.start_up->speed_fraction, 0.25);
  EXPECT_EQ(playback.start_up->focus_rate_um_per_ms, 3.0);
  EXPECT_EQ(playback.tracking_servo.natural_frequency_rad_s, 400.0);
  EXPECT_EQ(EmitResolvedProject(reloaded, 9, Record()), emitted);

  // Without loss of tracking none of the keys is written.
  const std::string plain = EmitResolvedProject(
      Load(head + "    jumps: [{kind: commanded, field: 4, tracks: -1}]\n"), 9,
      Record());
  for (const char* key : {"crossing_us", "residual_um", "open_loop", "start_up",
                          "tracking_servo"}) {
    EXPECT_EQ(plain.find(key), std::string::npos) << key;
  }
}

// Spurs and rot are written only when set, and resolve to themselves.
TEST(ResolvedProjectTest, WritesSpursAndRotOnlyWhenSet) {
  // A run with defects records its dropout truth.
  ResolvedRecord record = Record();
  record.dropouts_sha256 = std::string(64, '5');
  const std::string text =
      kMinimal +
      "disc_replicator: {pit_width_um: 0.5, defects: {seed: 2, rot: "
      "{coverage: 0.5, cnr_db: 64, cnr_db_per_mm: -0.15, loss_db: 1.5, "
      "loss_db_per_mm: 0.01}}}\n"
      "player_front_end: {spurs: [{frequency_hz: 8.468e6, level_db: -49, "
      "phase_deg: 12.5}]}\n"
      "rf_capture: {spurs: [{frequency_hz: 10e6, level_db: -68}]}\n";
  const std::string emitted = EmitResolvedProject(Load(text), 9, record);
  const ProjectConfig reloaded = Load(emitted);
  ASSERT_EQ(reloaded.player_front_end.spurs.size(), 1U);
  EXPECT_EQ(reloaded.player_front_end.spurs[0].phase_deg, 12.5);
  ASSERT_EQ(reloaded.rf_capture.spurs.size(), 1U);
  EXPECT_EQ(reloaded.rf_capture.spurs[0].frequency_hz, 10e6);
  if (!reloaded.disc_replicator.defects.has_value()) {
    FAIL();
  }
  EXPECT_EQ(reloaded.disc_replicator.defects->rot,
            (RotDefectsConfig{.coverage = 0.5,
                              .cnr_db = 64.0,
                              .cnr_db_per_mm = -0.15,
                              .loss_db = 1.5,
                              .loss_db_per_mm = 0.01}));
  EXPECT_EQ(EmitResolvedProject(reloaded, 9, record), emitted);

  const std::string plain = EmitResolvedProject(
      Load(kMinimal + "disc_replicator: {pit_width_um: 0.5, defects: {}}\n"), 9,
      record);
  for (const char* key : {"spurs", "rot:", "coverage"}) {
    EXPECT_EQ(plain.find(key), std::string::npos) << key;
  }
}

TEST(ResolvedProjectTest, WritesComputedHfmiAndEffectiveFrameCount) {
  const std::string emitted = EmitResolvedProject(Load(kMinimal), 42, Record());

  EXPECT_NE(emitted.find("  frame_count: 42\n"), std::string::npos);
  EXPECT_NE(emitted.find("  hfmi: 0.27"), std::string::npos);
  EXPECT_NE(emitted.find("  mode: disc\n"), std::string::npos);
  EXPECT_NE(emitted.find("taps: []"), std::string::npos);
  EXPECT_NE(emitted.find("allow_out_of_tolerance: []"), std::string::npos);
  EXPECT_EQ(emitted.find("linear_velocity_m_s"), std::string::npos);
}

TEST(ResolvedProjectTest, WritesBlocksInReferenceOrder) {
  const std::string emitted = EmitResolvedProject(Load(kMinimal), 1, Record());
  std::size_t previous = 0;
  for (const char* block :
       {"\nproject:", "\ninput:", "\ngroup_delay_predistorter:",
        "\nvideo_pre_emphasis:", "\nfm_phase_modulator:", "\ndisc_cutter:",
        "\noptical_readout:", "\nplayer_front_end:", "\nrf_capture:",
        "\noutput:", "\ndiagnostics:", "\nallow_out_of_tolerance:",
        "\nresolved:"}) {
    const std::size_t position = emitted.find(block);
    ASSERT_NE(position, std::string::npos) << block;
    EXPECT_GT(position, previous) << block;
    previous = position;
  }
}

TEST(ResolvedProjectTest, NamesResolvedProjectBesideTheRf) {
  EXPECT_EQ(ResolvedProjectPath("/out/disc.s16"), "/out/disc.resolved.yaml");
  EXPECT_EQ(ResolvedProjectPath("/out/disc.ddd.flac"),
            "/out/disc.resolved.yaml");
}

TEST(ResolvedProjectTest, VideoOnlyProjectHasNoAudioOrEfmKeys) {
  const std::string emitted = EmitResolvedProject(Load(kMinimal), 1, Record());

  for (const char* text :
       {"audio", "efm", "recording_signal_combiner", "analogue_level_db"}) {
    EXPECT_EQ(emitted.find(text), std::string::npos) << text;
  }
}

TEST(ResolvedProjectTest, WritesTheAudioAndEfmKeysWithTheEffectiveLevel) {
  const std::string text =
      "input: {video_path: /media/in.cvbs, audio_pair: 3, "
      "efm_path: /media/in.efm}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "output: {rf_path: /media/out.ddd.flac}\n"
      "audio_compressor: {enabled: true}\n"
      "audio_subcarrier_modulator: {deviation_khz_at_full_scale: 97.5}\n"
      "efm_signal_shaper: {pre_emphasis_t3_ns: 320.5}\n";
  ResolvedRecord record = Record();
  record.audio_sha256 = std::string(64, '4');
  record.efm_sha256 = std::string(64, '5');
  record.efm_meta_sha256 = std::string(64, '6');

  const std::string first = EmitResolvedProject(Load(text), 2, record);
  const std::string second = EmitResolvedProject(Load(first), 2, record);

  EXPECT_EQ(first, second);
  for (const std::string& line :
       {std::string("  audio_pair: 3\n"),
        std::string("  efm_path: \"/media/in.efm\"\n"),
        std::string("audio_compressor:\n  enabled: true\n  mode: stereo\n"),
        std::string("audio_pre_emphasis:\n  t1_us: 75\n"),
        std::string("  deviation_khz_at_full_scale: 97.5\n  polarity: "
                    "positive\n"),
        std::string("  pre_emphasis_t3_ns: 320.5\n  low_pass_cutoff_mhz: "
                    "1.75\n"),
        std::string("recording_signal_combiner:\n  analogue_level_db: -30\n"
                    "  efm_level_db: -27\n"),
        "  audio_sha256: \"" + std::string(64, '4') + "\"\n",
        "  efm_sha256: \"" + std::string(64, '5') + "\"\n",
        "  efm_meta_sha256: \"" + std::string(64, '6') + "\"\n"}) {
    EXPECT_NE(first.find(line), std::string::npos) << line;
  }
  EXPECT_LT(first.find("\nfm_phase_modulator:"),
            first.find("\naudio_compressor:"));
  EXPECT_LT(first.find("\naudio_compressor:"),
            first.find("\naudio_pre_emphasis:"));
  EXPECT_LT(first.find("\nrecording_signal_combiner:"),
            first.find("\ndisc_cutter:"));
}

TEST(ResolvedProjectTest, WritesOnlyTheLevelOfTheInputPresent) {
  const std::string text =
      "input: {video_path: /media/in.cvbs, efm_path: /media/in.efm}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "output: {rf_path: /media/out.ddd.flac}\n";
  ResolvedRecord record = Record();
  record.efm_sha256 = std::string(64, '5');
  record.efm_meta_sha256 = std::string(64, '6');

  const std::string emitted = EmitResolvedProject(Load(text), 2, record);

  EXPECT_EQ(emitted.find("analogue_level_db"), std::string::npos);
  EXPECT_EQ(emitted.find("audio_"), std::string::npos);
  EXPECT_NE(emitted.find("  efm_level_db: -27\n"), std::string::npos);
  EXPECT_EQ(EmitResolvedProject(Load(emitted), 2, record), emitted);
}

TEST(ResolvedProjectTest, RecordsTheVideoStandardInTheResolvedBlock) {
  ResolvedRecord record = Record();
  record.video_standard = "NTSC";
  const std::string text = EmitResolvedProject(Load(kMinimal), 100, record);
  const std::size_t block = text.find("\nresolved:\n");
  ASSERT_NE(block, std::string::npos);
  EXPECT_NE(text.find("  video_standard: \"NTSC\"\n", block),
            std::string::npos);
  // It parses back, and a rerun writes it again.
  const std::string again = EmitResolvedProject(Load(text), 100, record);
  EXPECT_EQ(text, again);
}

TEST(ResolvedProjectTest, RoundTripsTheDefectKeysAndTheTruthHash) {
  const std::string text =
      "input: {video_path: /m/in.cvbs}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: "
      "1.6667}\n"
      "disc_replicator:\n"
      "  defects:\n"
      "    seed: 12\n"
      "    spots: {density_per_cm2: 30, size_law: exp_sqrt, size_b_per_um: "
      "1.3, size_max_um: 40, aspect_ratio: [0.5, 0.9], modulation_share: "
      "0.25}\n"
      "    scratches: {count_per_side: 3, angle_deg: [20, 35]}\n"
      "    defocused: {density_per_cm2: 0.5, distance_mm: [0.3, 0.9]}\n"
      "output: {rf_path: /m/out.ddd.flac}\n";
  ResolvedRecord record = Record();
  record.dropouts_sha256 = std::string(64, '4');
  const std::string emitted = EmitResolvedProject(Load(text), 9, record);
  EXPECT_NE(emitted.find("  defects:\n    seed: 12\n    spots:\n"),
            std::string::npos);
  EXPECT_NE(emitted.find("      size_law: exp_sqrt\n"), std::string::npos);
  EXPECT_NE(emitted.find("      aspect_ratio: [0.5, 0.9]\n"),
            std::string::npos);
  EXPECT_NE(emitted.find("  dropouts_sha256: \"4444"), std::string::npos);
  const ProjectConfig reloaded = Load(emitted);
  ASSERT_TRUE(reloaded.disc_replicator.defects.has_value());
  const DefectsConfig defects =
      reloaded.disc_replicator.defects.value_or(DefectsConfig{});
  EXPECT_EQ(defects.seed, 12);
  EXPECT_EQ(defects.spots.density_per_cm2, 30.0);
  EXPECT_EQ(defects.spots.size_law, DefectSizeLaw::kExpSqrt);
  EXPECT_EQ(defects.spots.size_b_per_um, 1.3);
  EXPECT_EQ(defects.spots.size_max_um, 40.0);
  EXPECT_EQ(defects.spots.aspect_ratio, (DefectRange{.low = 0.5, .high = 0.9}));
  EXPECT_EQ(defects.spots.modulation_share, 0.25);
  EXPECT_EQ(defects.scratches.count_per_side, 3.0);
  EXPECT_EQ(defects.scratches.angle_deg, (DefectRange{.low = 20, .high = 35}));
  EXPECT_EQ(defects.defocused.density_per_cm2, 0.5);
  EXPECT_EQ(defects.defocused.distance_mm,
            (DefectRange{.low = 0.3, .high = 0.9}));
  EXPECT_EQ(EmitResolvedProject(reloaded, 9, record), emitted);
}

// Off is the ideal disc: without the block the resolved project names no
// defect key.
TEST(ResolvedProjectTest, IdealDiscHasNoDefectKeys) {
  const std::string ideal = EmitResolvedProject(Load(kMinimal), 1, Record());
  EXPECT_EQ(ideal.find("defects"), std::string::npos);
  EXPECT_EQ(ideal.find("dropouts_sha256"), std::string::npos);
}

}  // namespace
}  // namespace ld_creator
