/*
 * File:        test_project_parser.cpp
 * Module:      project
 * Purpose:     Unit tests for project YAML parsing: blocks, defaults, errors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ld_creator/project/project_parser.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

// The required blocks of a minimal CAV project.
const std::string kRequired =
    "input:\n"
    "  video_path: \"{output}/in.cvbs\"\n"
    "disc_cutter:\n"
    "  format: cav\n"
    "  start_radius_mm: 55.0\n"
    "  track_pitch_um: 1.6667\n"
    "output:\n"
    "  rf_path: \"{output}/out.ddd.flac\"\n";

ProjectConfig ParseValid(const std::string& text) {
  const ProjectParseResult result = ParseProjectText(text);
  if (!result.config) {
    std::string errors;
    for (const std::string& error : result.diagnostics.errors) {
      errors += error + "\n";
    }
    ADD_FAILURE() << "unexpected parse failure:\n" << errors;
    return {};
  }
  return *result.config;
}

// True if any error contains `fragment`.
bool HasError(const ProjectParseResult& result, const std::string& fragment) {
  for (const std::string& error : result.diagnostics.errors) {
    if (error.find(fragment) != std::string::npos) {
      return true;
    }
  }
  return false;
}

TEST(ProjectParserTest, AppliesIdealDefaultsWhenOnlyRequiredBlocksAreGiven) {
  const ProjectConfig config = ParseValid(kRequired);

  EXPECT_EQ(config.input.video_path, "{output}/in.cvbs");
  EXPECT_EQ(config.input.first_frame, 0);
  EXPECT_FALSE(config.input.frame_count.has_value());
  EXPECT_TRUE(config.group_delay_predistorter.enabled);
  EXPECT_EQ(config.group_delay_predistorter.delay_table,
            DefaultGroupDelayTable(VideoStandard::kNtsc));
  EXPECT_EQ(config.video_pre_emphasis.t1_ns, 320.0);
  EXPECT_EQ(config.video_pre_emphasis.t2_ns, 120.0);
  EXPECT_EQ(config.fm_phase_modulator.blanking_hz, 8.1e6);
  EXPECT_EQ(config.fm_phase_modulator.deviation_hz, 1.7e6);
  EXPECT_EQ(config.fm_phase_modulator.initial_phase_rad, 0.0);
  EXPECT_EQ(config.optical_readout.numerical_aperture, 0.40);
  EXPECT_EQ(config.optical_readout.rim_intensity, 0.23);
  EXPECT_FALSE(config.optical_readout.hfmi.has_value());
  EXPECT_EQ(config.player_front_end.profile, PlayerProfile::kIecReference);
  EXPECT_EQ(config.player_front_end.mtf_equaliser, MtfEqualiser::kNone);
  EXPECT_EQ(config.rf_capture.profile, CaptureProfile::kDomesdayDuplicator);
  EXPECT_EQ(config.rf_capture.level_fraction, 0.75);
  EXPECT_EQ(config.output.mode, OutputMode::kDisc);
  EXPECT_TRUE(config.taps.empty());
  EXPECT_TRUE(config.allow_out_of_tolerance.empty());
  EXPECT_FALSE(config.resolved.has_value());
}

TEST(ProjectParserTest, ReadsEveryKeyOfEveryBlock) {
  const ProjectConfig config = ParseValid(
      "project:\n"
      "  name: Test\n"
      "  version: \"2.1\"\n"
      "  description: Every key\n"
      "input:\n"
      "  video_path: in.cvbs\n"
      "  first_frame: 3\n"
      "  frame_count: 7\n"
      "group_delay_predistorter:\n"
      "  enabled: false\n"
      "  delay_ns: [[0.5, 0], [4.2, -190]]\n"
      "video_pre_emphasis: {t1_ns: 321, t2_ns: 119.5}\n"
      "fm_phase_modulator:\n"
      "  blanking_hz: 8.12e6\n"
      "  deviation_hz: 1700001\n"
      "  initial_phase_rad: -1.5\n"
      "recording_signal_combiner: {}\n"
      "disc_cutter:\n"
      "  format: clv\n"
      "  start_radius_mm: 54\n"
      "  track_pitch_um: 1.6\n"
      "  linear_velocity_m_s: 10.5\n"
      "disc_replicator:\n"
      "playback_mechanics: {}\n"
      "optical_readout: {numerical_aperture: 0.405, rim_intensity: 0.235, "
      "hfmi: 0.25}\n"
      "player_front_end: {profile: iec_reference, mtf_equaliser: inverse}\n"
      "rf_capture: {profile: ideal, level_fraction: 0.5}\n"
      "output: {rf_path: out.ddd.flac, mode: carrier_diagnostic}\n"
      "diagnostics:\n"
      "  taps:\n"
      "    - stage: fm_phase_modulator\n"
      "      path: taps/phase\n"
      "      first_frame: 2\n"
      "      frame_count: 3\n"
      "allow_out_of_tolerance: [group_delay_predistorter.enabled]\n");

  EXPECT_EQ(config.project.name, "Test");
  EXPECT_EQ(config.project.version, "2.1");
  EXPECT_EQ(config.project.description, "Every key");
  EXPECT_EQ(config.input.first_frame, 3);
  EXPECT_EQ(config.input.frame_count, 7);
  EXPECT_FALSE(config.group_delay_predistorter.enabled);
  EXPECT_EQ(config.group_delay_predistorter.delay_table,
            (std::vector<GroupDelayPoint>{{0.5, 0.0}, {4.2, -190.0}}));
  EXPECT_EQ(config.video_pre_emphasis.t1_ns, 321.0);
  EXPECT_EQ(config.video_pre_emphasis.t2_ns, 119.5);
  EXPECT_EQ(config.fm_phase_modulator.blanking_hz, 8.12e6);
  EXPECT_EQ(config.fm_phase_modulator.deviation_hz, 1700001.0);
  EXPECT_EQ(config.fm_phase_modulator.initial_phase_rad, -1.5);
  EXPECT_EQ(config.disc_cutter.format, DiscFormat::kClv);
  EXPECT_EQ(config.disc_cutter.start_radius_mm, 54.0);
  EXPECT_EQ(config.disc_cutter.track_pitch_um, 1.6);
  EXPECT_EQ(config.disc_cutter.linear_velocity_m_s, 10.5);
  EXPECT_EQ(config.optical_readout.numerical_aperture, 0.405);
  EXPECT_EQ(config.optical_readout.rim_intensity, 0.235);
  EXPECT_EQ(config.optical_readout.hfmi, 0.25);
  EXPECT_EQ(config.player_front_end.mtf_equaliser, MtfEqualiser::kInverse);
  EXPECT_EQ(config.rf_capture.profile, CaptureProfile::kIdeal);
  EXPECT_EQ(config.rf_capture.level_fraction, 0.5);
  EXPECT_EQ(config.output.rf_path, "out.ddd.flac");
  EXPECT_EQ(config.output.mode, OutputMode::kCarrierDiagnostic);
  ASSERT_EQ(config.taps.size(), 1U);
  EXPECT_EQ(config.taps[0].stage, "fm_phase_modulator");
  EXPECT_EQ(config.taps[0].path, "taps/phase");
  EXPECT_EQ(config.taps[0].first_frame, 2);
  EXPECT_EQ(config.taps[0].frame_count, 3);
  EXPECT_EQ(config.allow_out_of_tolerance,
            std::vector<std::string>{"group_delay_predistorter.enabled"});
}

TEST(ProjectParserTest, ReportsEachMissingRequiredBlock) {
  const ProjectParseResult result = ParseProjectText("project:\n  name: x\n");

  EXPECT_FALSE(result.config.has_value());
  EXPECT_TRUE(HasError(result, "input block is required"));
  EXPECT_TRUE(HasError(result, "disc_cutter block is required"));
  EXPECT_TRUE(HasError(result, "output block is required"));
}

TEST(ProjectParserTest, ReportsMissingRequiredKeysByPath) {
  const ProjectParseResult result =
      ParseProjectText("input: {}\ndisc_cutter: {format: cav}\noutput: {}\n");

  EXPECT_TRUE(HasError(result, "input.video_path is required"));
  EXPECT_TRUE(HasError(result, "disc_cutter.start_radius_mm is required"));
  EXPECT_TRUE(HasError(result, "disc_cutter.track_pitch_um is required"));
  EXPECT_TRUE(HasError(result, "output.rf_path is required"));
}

TEST(ProjectParserTest, RejectsUnknownKeysAtEveryLevel) {
  const ProjectParseResult top = ParseProjectText(kRequired + "sections: []\n");
  EXPECT_TRUE(
      HasError(top, "project file contains unsupported key 'sections'"));

  const ProjectParseResult block =
      ParseProjectText(kRequired + "video_pre_emphasis: {tl_ns: 320}\n");
  EXPECT_TRUE(HasError(block,
                       "Project validation error: video_pre_emphasis contains "
                       "unsupported key 'tl_ns'"));

  const ProjectParseResult tap = ParseProjectText(
      kRequired +
      "diagnostics:\n  taps:\n    - {stage: cvbs_input, path: p, size: 2}\n");
  EXPECT_TRUE(
      HasError(tap, "diagnostics.taps[0] contains unsupported key 'size'"));
}

TEST(ProjectParserTest, RejectsSettingsBlocksOfStagesWithNoSettings) {
  EXPECT_TRUE(
      HasError(ParseProjectText(kRequired + "video_rate_converter: {}\n"),
               "unsupported key 'video_rate_converter'"));
  EXPECT_TRUE(HasError(ParseProjectText(kRequired + "recording_limiter: {}\n"),
                       "unsupported key 'recording_limiter'"));
}

// kRequired with analogue audio and EFM named.
const std::string kWithAudioAndEfm =
    "input:\n"
    "  video_path: \"{output}/in.cvbs\"\n"
    "  audio_pair: 2\n"
    "  efm_path: \"{output}/in.efm\"\n"
    "disc_cutter:\n"
    "  format: cav\n"
    "  start_radius_mm: 55.0\n"
    "  track_pitch_um: 1.6667\n"
    "output:\n"
    "  rf_path: \"{output}/out.ddd.flac\"\n";

TEST(ProjectParserTest, ReadsTheAudioAndEfmKeys) {
  const ProjectConfig config = ParseValid(kWithAudioAndEfm +
                                          "audio_compressor:\n"
                                          "  enabled: true\n"
                                          "  mode: bilingual\n"
                                          "audio_pre_emphasis: {t1_us: 74.5}\n"
                                          "audio_subcarrier_modulator:\n"
                                          "  deviation_khz_at_full_scale: 90\n"
                                          "  polarity: negative\n"
                                          "efm_signal_shaper:\n"
                                          "  high_pass_t1_us: 72\n"
                                          "  pre_emphasis_t2_us: 5.05\n"
                                          "  pre_emphasis_t3_ns: 320\n"
                                          "  low_pass_cutoff_mhz: 1.745\n"
                                          "recording_signal_combiner:\n"
                                          "  analogue_level_db: -29.5\n"
                                          "  efm_level_db: -27.25\n");

  EXPECT_EQ(config.input.audio_pair, 2);
  EXPECT_EQ(config.input.efm_path, "{output}/in.efm");
  EXPECT_TRUE(config.audio_compressor.enabled);
  EXPECT_EQ(config.audio_compressor.mode, AudioCompressorMode::kBilingual);
  EXPECT_EQ(config.audio_pre_emphasis.t1_us, 74.5);
  EXPECT_EQ(config.audio_subcarrier_modulator.deviation_khz_at_full_scale,
            90.0);
  EXPECT_EQ(config.audio_subcarrier_modulator.polarity,
            AudioPolarity::kNegative);
  EXPECT_EQ(config.efm_signal_shaper.high_pass_t1_us, 72.0);
  EXPECT_EQ(config.efm_signal_shaper.pre_emphasis_t2_us, 5.05);
  EXPECT_EQ(config.efm_signal_shaper.pre_emphasis_t3_ns, 320.0);
  EXPECT_EQ(config.efm_signal_shaper.low_pass_cutoff_mhz, 1.745);
  EXPECT_EQ(config.recording_signal_combiner.analogue_level_db, -29.5);
  EXPECT_EQ(config.recording_signal_combiner.efm_level_db, -27.25);
}

TEST(ProjectParserTest, AudioAndEfmKeysDefaultToTheStandard) {
  const ProjectConfig config = ParseValid(kWithAudioAndEfm);

  // IEC 60857-1986 8.4: CX is the programme maker's option.
  EXPECT_FALSE(config.audio_compressor.enabled);
  EXPECT_EQ(config.audio_compressor.mode, AudioCompressorMode::kStereo);
  EXPECT_EQ(config.audio_pre_emphasis.t1_us, 75.0);
  EXPECT_EQ(config.audio_subcarrier_modulator.deviation_khz_at_full_scale,
            100.0);
  EXPECT_EQ(config.audio_subcarrier_modulator.polarity,
            AudioPolarity::kPositive);
  EXPECT_EQ(config.efm_signal_shaper.high_pass_t1_us, 75.0);
  EXPECT_EQ(config.efm_signal_shaper.pre_emphasis_t2_us, 5.0);
  EXPECT_EQ(config.efm_signal_shaper.pre_emphasis_t3_ns, 318.0);
  EXPECT_EQ(config.efm_signal_shaper.low_pass_cutoff_mhz, 1.75);
  // Filled by validation, from whether the run has EFM.
  EXPECT_FALSE(config.recording_signal_combiner.analogue_level_db);
  EXPECT_EQ(config.recording_signal_combiner.efm_level_db, -27.0);
}

TEST(ProjectParserTest, LeavesAudioAndEfmOffWhenTheirInputsAreAbsent) {
  const ProjectConfig config = ParseValid(kRequired);

  EXPECT_FALSE(config.HasAnalogueAudio());
  EXPECT_FALSE(config.HasEfm());
}

TEST(ProjectParserTest, RejectsAudioAndEfmSettingsWithoutTheirInput) {
  const ProjectParseResult result =
      ParseProjectText(kRequired +
                       "audio_compressor: {enabled: true}\n"
                       "audio_pre_emphasis: {t1_us: 75}\n"
                       "audio_subcarrier_modulator: {}\n"
                       "efm_signal_shaper: {high_pass_t1_us: 75}\n"
                       "recording_signal_combiner: {analogue_level_db: -26, "
                       "efm_level_db: -27}\n");

  EXPECT_FALSE(result.config);
  EXPECT_TRUE(HasError(result, "audio_compressor needs input.audio_pair"));
  EXPECT_TRUE(HasError(result, "audio_pre_emphasis needs input.audio_pair"));
  EXPECT_TRUE(
      HasError(result, "audio_subcarrier_modulator needs input.audio_pair"));
  EXPECT_TRUE(HasError(result, "efm_signal_shaper needs input.efm_path"));
  EXPECT_TRUE(HasError(result,
                       "recording_signal_combiner.analogue_level_db needs "
                       "input.audio_pair"));
  EXPECT_TRUE(HasError(
      result, "recording_signal_combiner.efm_level_db needs input.efm_path"));
}

TEST(ProjectParserTest, RejectsBadAudioAndEfmValues) {
  const ProjectParseResult result = ParseProjectText(
      "input: {video_path: in.cvbs, audio_pair: one, efm_path: [a]}\n"
      "disc_cutter: {format: cav, start_radius_mm: 55, track_pitch_um: 1.6}\n"
      "output: {rf_path: out.ddd.flac}\n"
      "audio_compressor: {enabled: maybe, mode: quad}\n"
      "audio_subcarrier_modulator: {polarity: up}\n"
      "recording_signal_combiner: {gain_db: 1}\n");

  EXPECT_TRUE(HasError(result, "input.audio_pair must be an integer"));
  EXPECT_TRUE(HasError(result, "input.efm_path must be a string"));
  EXPECT_TRUE(
      HasError(result, "audio_compressor.enabled must be true or false"));
  EXPECT_TRUE(HasError(
      result,
      "audio_compressor.mode = 'quad' is not one of: stereo, bilingual"));
  EXPECT_TRUE(HasError(result,
                       "audio_subcarrier_modulator.polarity = 'up' is not one "
                       "of: positive, negative"));
  EXPECT_TRUE(HasError(result,
                       "recording_signal_combiner contains "
                       "unsupported key 'gain_db'"));
}

TEST(ProjectParserTest, RejectsUnknownAudioCompressorKeys) {
  // The Appendix B constants are fixed, not keys (A2 note, "Parameters").
  EXPECT_TRUE(HasError(
      ParseProjectText(kWithAudioAndEfm + "audio_compressor: {ratio: 2}\n"),
      "audio_compressor contains unsupported key 'ratio'"));
}

TEST(ProjectParserTest, ParsesTheImpairmentBlocks) {
  const ProjectConfig config = ParseValid(
      "input:\n"
      "  video_path: \"{output}/in.cvbs\"\n"
      "disc_cutter:\n"
      "  format: cav\n"
      "  start_radius_mm: 55.0\n"
      "  track_pitch_um: 1.6667\n"
      "  exposure_model: gaussian_spot\n"
      "  cutting_spot_fwhm_um: 0.5\n"
      "  exposure_threshold: 0.45\n"
      "disc_replicator:\n"
      "  pit_width_um: 0.7\n"
      "  pit_depth_nm: 120\n"
      "  depth_transfer: 0.9\n"
      "  wall_angle_deg: 45\n"
      "  noise_cnr_db: 58.5\n"
      "  seed: 17\n"
      "playback_mechanics:\n"
      "  eccentricity_um: 40\n"
      "  eccentricity_phase_deg: 90\n"
      "  time_base:\n"
      "    sinusoid:\n"
      "      us_pp: 2\n"
      "      hz: 60\n"
      "      phase_deg: -30\n"
      "    rotation_harmonics:\n"
      "      - order: 2\n"
      "        us_pp: 0.25\n"
      "        us_pp_per_mm: 0.009\n"
      "        phase_deg: 65\n"
      "      - order: 1\n"
      "        us_pp: 3.8\n"
      "    wander:\n"
      "      ns_rms: 85\n"
      "      low_hz: 1\n"
      "      high_hz: 40\n"
      "      slope: 1.9\n"
      "      seed: 5\n"
      "    speed_offset_ppm: -3.8\n"
      "    speed_drift_ppm_per_s: 0.2\n"
      "  focus_error_um: 1.0\n"
      "  radial_tilt_mrad: 3\n"
      "  tangential_tilt_mrad: -4\n"
      "  tracking_offset_um: -0.05\n"
      "optical_readout:\n"
      "  adjacent_tracks: recorded\n"
      "player_front_end:\n"
      "  profile: bbc_vlp830\n"
      "  noise_cnr_db: 72\n"
      "  seed: 3\n"
      "output:\n"
      "  rf_path: \"{output}/out.ddd.flac\"\n");
  EXPECT_EQ(config.disc_cutter.exposure_model, ExposureModel::kGaussianSpot);
  EXPECT_EQ(config.disc_cutter.cutting_spot_fwhm_um, 0.5);
  EXPECT_EQ(config.disc_cutter.exposure_threshold, 0.45);
  EXPECT_EQ(config.disc_replicator.pit_width_um, 0.7);
  EXPECT_EQ(config.disc_replicator.pit_depth_nm, 120.0);
  EXPECT_EQ(config.disc_replicator.depth_transfer, 0.9);
  EXPECT_EQ(config.disc_replicator.wall_angle_deg, 45.0);
  const PlaybackMechanicsConfig& mechanics = config.playback_mechanics;
  EXPECT_EQ(mechanics.eccentricity_um, 40.0);
  EXPECT_EQ(mechanics.eccentricity_phase_deg, 90.0);
  EXPECT_EQ(mechanics.time_base.sinusoid.us_pp, 2.0);
  EXPECT_EQ(mechanics.time_base.sinusoid.hz, 60.0);
  EXPECT_EQ(mechanics.time_base.sinusoid.phase_deg, -30.0);
  ASSERT_EQ(mechanics.time_base.rotation_harmonics.size(), 2U);
  EXPECT_EQ(mechanics.time_base.rotation_harmonics[0].order, 2);
  EXPECT_EQ(mechanics.time_base.rotation_harmonics[0].us_pp, 0.25);
  EXPECT_EQ(mechanics.time_base.rotation_harmonics[0].us_pp_per_mm, 0.009);
  EXPECT_EQ(mechanics.time_base.rotation_harmonics[0].phase_deg, 65.0);
  EXPECT_EQ(mechanics.time_base.rotation_harmonics[1].order, 1);
  EXPECT_EQ(mechanics.time_base.rotation_harmonics[1].us_pp_per_mm, 0.0);
  EXPECT_EQ(mechanics.time_base.wander.ns_rms, 85.0);
  EXPECT_EQ(mechanics.time_base.wander.low_hz, 1.0);
  EXPECT_EQ(mechanics.time_base.wander.high_hz, 40.0);
  EXPECT_EQ(mechanics.time_base.wander.slope, 1.9);
  EXPECT_EQ(mechanics.time_base.wander.seed, 5);
  EXPECT_EQ(mechanics.time_base.speed_offset_ppm, -3.8);
  EXPECT_EQ(mechanics.time_base.speed_drift_ppm_per_s, 0.2);
  EXPECT_EQ(mechanics.focus_error_um, 1.0);
  EXPECT_EQ(mechanics.radial_tilt_mrad, 3.0);
  EXPECT_EQ(mechanics.tangential_tilt_mrad, -4.0);
  EXPECT_EQ(mechanics.tracking_offset_um, -0.05);
  EXPECT_EQ(config.disc_replicator.noise_cnr_db, 58.5);
  EXPECT_EQ(config.disc_replicator.seed, 17);
  EXPECT_EQ(config.optical_readout.adjacent_tracks, AdjacentTracks::kRecorded);
  EXPECT_EQ(config.player_front_end.profile, PlayerProfile::kBbcVlp830);
  EXPECT_EQ(config.player_front_end.noise_cnr_db, 72.0);
  EXPECT_EQ(config.player_front_end.seed, 3);
}

TEST(ProjectParserTest, ImpairmentBlocksDefaultToTheIdealDisc) {
  const ProjectConfig config = ParseValid(kRequired);
  EXPECT_EQ(config.disc_cutter.exposure_model, ExposureModel::kPerfectStep);
  EXPECT_FALSE(config.disc_replicator.HasGeometry());
  EXPECT_FALSE(config.playback_mechanics.HasTimingError());
  EXPECT_FALSE(config.playback_mechanics.HasAberration());
  EXPECT_EQ(config.playback_mechanics.tracking_offset_um, 0.0);
  EXPECT_FALSE(config.disc_replicator.noise_cnr_db.has_value());
  EXPECT_EQ(config.disc_replicator.seed, 0);
  EXPECT_EQ(config.optical_readout.adjacent_tracks, AdjacentTracks::kBlank);
  EXPECT_EQ(config.player_front_end.profile, PlayerProfile::kIecReference);
  EXPECT_FALSE(config.player_front_end.noise_cnr_db.has_value());
  EXPECT_EQ(config.player_front_end.seed, 0);
}

TEST(ProjectParserTest, RejectsUnknownKeysInImpairmentBlocks) {
  for (const char* block : {"disc_replicator", "playback_mechanics"}) {
    const ProjectParseResult result =
        ParseProjectText(kRequired + block + ":\n  dropout_rate: 1\n");
    EXPECT_TRUE(HasError(result, std::string(block) +
                                     " contains unsupported key "
                                     "'dropout_rate'"))
        << block;
  }
  const ProjectParseResult model = ParseProjectText(
      "input:\n"
      "  video_path: \"{output}/in.cvbs\"\n"
      "disc_cutter:\n"
      "  format: cav\n"
      "  start_radius_mm: 55.0\n"
      "  track_pitch_um: 1.6667\n"
      "  exposure_model: blurry\n"
      "output:\n"
      "  rf_path: \"{output}/out.ddd.flac\"\n");
  EXPECT_TRUE(HasError(model, "is not one of: perfect_step, gaussian_spot"));
}

TEST(ProjectParserTest, RejectsDuplicateKeys) {
  const ProjectParseResult result = ParseProjectText(
      kRequired + "video_pre_emphasis:\n  t1_ns: 320\n  t1_ns: 321\n");

  EXPECT_TRUE(HasError(result, "video_pre_emphasis contains duplicate key"));
}

TEST(ProjectParserTest, RejectsValuesOfTheWrongType) {
  EXPECT_TRUE(HasError(
      ParseProjectText(kRequired + "video_pre_emphasis: {t1_ns: fast}\n"),
      "video_pre_emphasis.t1_ns must be a number"));
  EXPECT_TRUE(HasError(
      ParseProjectText(kRequired + "video_pre_emphasis: {t1_ns: \"320\"}\n"),
      "video_pre_emphasis.t1_ns must be a number"));
  EXPECT_TRUE(HasError(
      ParseProjectText(kRequired + "group_delay_predistorter: {enabled: 1}\n"),
      "group_delay_predistorter.enabled must be true or false"));
  EXPECT_TRUE(HasError(
      ParseProjectText(kRequired +
                       "diagnostics:\n  taps:\n    - {stage: cvbs_input, "
                       "path: p, frame_count: 1.5}\n"),
      "diagnostics.taps[0].frame_count must be an integer"));
  EXPECT_TRUE(HasError(
      ParseProjectText(kRequired +
                       "group_delay_predistorter: {delay_ns: [[0.5, 0, 1]]}\n"),
      "group_delay_predistorter.delay_ns[0] must be a [f_mhz, ns] pair"));
  EXPECT_TRUE(HasError(
      ParseProjectText(kRequired + "fm_phase_modulator: {blanking_hz: .inf}\n"),
      "fm_phase_modulator.blanking_hz must be a number"));
}

TEST(ProjectParserTest, RejectsUnknownEnumeratedValuesListingTheChoices) {
  const ProjectParseResult result =
      ParseProjectText(kRequired + "rf_capture: {profile: cxadc}\n");

  EXPECT_TRUE(HasError(result,
                       "rf_capture.profile = 'cxadc' is not one of: "
                       "domesday_duplicator, ideal"));
}

TEST(ProjectParserTest, ReportsYamlSyntaxErrors) {
  const ProjectParseResult result = ParseProjectText("input: [unclosed\n");

  EXPECT_FALSE(result.config.has_value());
  EXPECT_TRUE(HasError(result, "Project parse error"));
}

TEST(ProjectParserTest, ReadsResolvedBlock) {
  const std::string hash(64, 'a');
  const ProjectConfig config =
      ParseValid(kRequired + "resolved:\n  ld_creator_version: \"abc123\"\n" +
                 "  cvbs_sha256: \"" + hash + "\"\n  meta_sha256: \"" + hash +
                 "\"\n  rf_sha256: \"" + hash + "\"\n");

  if (!config.resolved.has_value()) {
    FAIL();
  }
  EXPECT_EQ(config.resolved.value().ld_creator_version, "abc123");
  EXPECT_EQ(config.resolved.value().cvbs_sha256, hash);
}

TEST(ProjectParserTest, RecordsTheStandardDependentKeysAProjectSets) {
  const ProjectConfig omitted = ParseValid(kRequired);
  EXPECT_TRUE(omitted.specified_keys.empty());
  const ProjectConfig set =
      ParseValid(kRequired +
                 "video_pre_emphasis: {t1_ns: 320}\n"
                 "playback_mechanics: {time_base: {sinusoid: {hz: 30}}}\n");
  EXPECT_EQ(
      set.specified_keys,
      (std::set<std::string>{"video_pre_emphasis.t1_ns",
                             "playback_mechanics.time_base.sinusoid.hz"}));
  // A block on the path without the key itself does not count.
  const ProjectConfig partial = ParseValid(
      kRequired + "playback_mechanics: {time_base: {sinusoid: {us_pp: 1}}}\n");
  EXPECT_TRUE(partial.specified_keys.empty());
}

TEST(ProjectParserTest, RejectsMalformedRotationHarmonics) {
  const ProjectParseResult not_list = ParseProjectText(
      kRequired + "playback_mechanics: {time_base: {rotation_harmonics: 3}}\n");
  EXPECT_TRUE(HasError(
      not_list,
      "playback_mechanics.time_base.rotation_harmonics must be a list"));
  const ProjectParseResult no_order = ParseProjectText(
      kRequired +
      "playback_mechanics: {time_base: {rotation_harmonics: [{us_pp: 1}]}}\n");
  EXPECT_TRUE(HasError(
      no_order,
      "playback_mechanics.time_base.rotation_harmonics[0].order is required"));
  const ProjectParseResult unknown = ParseProjectText(
      kRequired + "playback_mechanics: {time_base_error_us_pp: 2}\n");
  EXPECT_FALSE(unknown.config.has_value());
}

TEST(ProjectParserTest, RejectsAVideoStandardKey) {
  const ProjectParseResult result =
      ParseProjectText(kRequired + "video_standard: PAL\n");
  EXPECT_FALSE(result.config.has_value());
  EXPECT_TRUE(HasError(result, "video_standard is output only"));
}

TEST(ProjectParserTest, ReadsTheResolvedVideoStandard) {
  const std::string resolved =
      "resolved:\n"
      "  ld_creator_version: v\n"
      "  video_standard: NTSC\n"
      "  cvbs_sha256: a\n"
      "  meta_sha256: b\n"
      "  rf_sha256: c\n";
  const ProjectConfig config = ParseValid(kRequired + resolved);
  if (!config.resolved.has_value()) {
    FAIL() << "no resolved block";
  }
  EXPECT_EQ(config.resolved.value().video_standard,
            std::optional<std::string>("NTSC"));
  std::string bad = resolved;
  bad.replace(bad.find("NTSC"), 4, "SECAM");
  EXPECT_TRUE(HasError(ParseProjectText(kRequired + bad),
                       "resolved.video_standard = 'SECAM' must be NTSC or "
                       "PAL"));
}

TEST(ProjectParserTest, ReadsTheDefectBlockWithItsDefaults) {
  const ProjectConfig config =
      ParseValid(kRequired +
                 "disc_replicator:\n"
                 "  defects:\n"
                 "    spots: {density_per_cm2: 25, depth: [0.8, 0.95]}\n");
  ASSERT_TRUE(config.disc_replicator.defects.has_value());
  const DefectsConfig defects =
      config.disc_replicator.defects.value_or(DefectsConfig{});
  EXPECT_EQ(defects.seed, 0);
  EXPECT_EQ(defects.spots.density_per_cm2, 25.0);
  EXPECT_EQ(defects.spots.depth, (DefectRange{.low = 0.8, .high = 0.95}));
  EXPECT_EQ(defects.spots.size_law, DefectSizeLaw::kExponential);
  EXPECT_EQ(defects.spots.size_b_per_um, 0.25);
  EXPECT_EQ(defects.spots.modulation_share, 0.0);
  EXPECT_EQ(defects.scratches.count_per_side, 0.0);
  EXPECT_EQ(defects.defocused.density_per_cm2, 0.0);
  EXPECT_EQ(defects.defocused.diameter_um,
            (DefectRange{.low = 130.0, .high = 680.0}));
  EXPECT_FALSE(ParseValid(kRequired).disc_replicator.defects.has_value());
}

TEST(ProjectParserTest, ReportsDefectKeyErrorsWithTheirPaths) {
  const ProjectParseResult result =
      ParseProjectText(kRequired +
                       "disc_replicator:\n"
                       "  defects:\n"
                       "    spots: {density: 3, depth: 0.9, size_law: linear}\n"
                       "    stains: {}\n");
  EXPECT_TRUE(HasError(result,
                       "disc_replicator.defects.spots contains unsupported "
                       "key 'density'"));
  EXPECT_TRUE(HasError(result,
                       "disc_replicator.defects.spots.depth must be a [low, "
                       "high] pair of numbers"));
  EXPECT_TRUE(HasError(result,
                       "disc_replicator.defects.spots.size_law = 'linear' is "
                       "not one of: exponential, inverse_square, exp_sqrt"));
  EXPECT_TRUE(HasError(result,
                       "disc_replicator.defects contains unsupported key "
                       "'stains'"));
}

TEST(ProjectParserTest, ReadsThePlaybackAndItsJumps) {
  const ProjectConfig config =
      ParseValid(kRequired +
                 "playback_mechanics:\n"
                 "  playback:\n"
                 "    start_frame: 4\n"
                 "    start_field: 2\n"
                 "    start_offset_us: 120.5\n"
                 "    field_count: 30\n"
                 "    jumps:\n"
                 "      - {kind: commanded, field: 2, tracks: -1, repeat: 3,"
                 " every_fields: 2}\n"
                 "      - {kind: unintended, time_s: 0.25, tracks: 7}\n");
  if (!config.playback_mechanics.playback.has_value()) {
    FAIL();
  }
  const PlaybackConfig& playback = config.playback_mechanics.playback.value();
  EXPECT_EQ(playback.start_frame, 4);
  EXPECT_EQ(playback.start_field, 2);
  EXPECT_EQ(playback.start_offset_us, 120.5);
  EXPECT_EQ(playback.field_count, 30);
  ASSERT_EQ(playback.jumps.size(), 2U);
  EXPECT_EQ(playback.jumps[0].kind, TrackJumpKind::kCommanded);
  EXPECT_EQ(playback.jumps[0].field, 2);
  EXPECT_EQ(playback.jumps[0].tracks, -1);
  EXPECT_EQ(playback.jumps[0].repeat, 3);
  EXPECT_EQ(playback.jumps[0].every_fields, 2);
  EXPECT_EQ(playback.jumps[1].kind, TrackJumpKind::kUnintended);
  EXPECT_EQ(playback.jumps[1].time_s, 0.25);
  EXPECT_EQ(playback.jumps[1].tracks, 7);

  EXPECT_FALSE(ParseValid(kRequired).playback_mechanics.playback.has_value());
}

TEST(ProjectParserTest, RefusesPlaybackKeysOfTheOtherJumpKind) {
  const std::string head = kRequired +
                           "playback_mechanics:\n"
                           "  playback:\n";
  EXPECT_TRUE(HasError(ParseProjectText(head + "    start_frame: 1\n"),
                       "playback_mechanics.playback.field_count is required"));
  EXPECT_TRUE(HasError(
      ParseProjectText(head + "    field_count: 4\n"
                              "    jumps: [{kind: commanded, time_s: 0.1, "
                              "tracks: 1}]\n"),
      "playback_mechanics.playback.jumps[0].time_s is not a key of a "
      "commanded jump"));
  EXPECT_TRUE(HasError(
      ParseProjectText(head + "    field_count: 4\n"
                              "    jumps: [{kind: unintended, time_s: 0.01, "
                              "tracks: 1, repeat: 2}]\n"),
      "playback_mechanics.playback.jumps[0].every_s is required"));
  EXPECT_TRUE(HasError(
      ParseProjectText(head +
                       "    field_count: 4\n"
                       "    jumps: [{kind: sideways, field: 1, tracks: 1}]\n"),
      "playback_mechanics.playback.jumps[0].kind"));
}

TEST(ProjectParserTest, ReadsSpursAndRot) {
  const ProjectConfig config =
      ParseValid(kRequired +
                 "disc_replicator:\n"
                 "  pit_width_um: 0.5\n"
                 "  defects:\n"
                 "    seed: 3\n"
                 "    rot: {coverage: 0.4, cnr_db: 66, cnr_db_per_mm: -0.1, "
                 "loss_db: 0.5, loss_db_per_mm: 0.02}\n"
                 "player_front_end:\n"
                 "  spurs:\n"
                 "    - {frequency_hz: 8.468e6, level_db: -49, phase_deg: 10}\n"
                 "    - {frequency_hz: 2.256e6, level_db: -52}\n"
                 "rf_capture:\n"
                 "  spurs: [{frequency_hz: 10e6, level_db: -68}]\n");
  ASSERT_EQ(config.player_front_end.spurs.size(), 2U);
  EXPECT_EQ(config.player_front_end.spurs[0].frequency_hz, 8.468e6);
  EXPECT_EQ(config.player_front_end.spurs[0].level_db, -49.0);
  EXPECT_EQ(config.player_front_end.spurs[0].phase_deg, 10.0);
  EXPECT_EQ(config.player_front_end.spurs[1].phase_deg, 0.0);
  ASSERT_EQ(config.rf_capture.spurs.size(), 1U);
  EXPECT_EQ(config.rf_capture.spurs[0].level_db, -68.0);
  const std::optional<DefectsConfig>& defects = config.disc_replicator.defects;
  if (!defects.has_value() || !defects->rot.has_value()) {
    FAIL();
  }
  EXPECT_EQ(defects->rot->coverage, 0.4);
  EXPECT_EQ(defects->rot->cnr_db, 66.0);
  EXPECT_EQ(defects->rot->cnr_db_per_mm, -0.1);
  EXPECT_EQ(defects->rot->loss_db, 0.5);
  EXPECT_EQ(defects->rot->loss_db_per_mm, 0.02);

  // Rot's keys default to the calibration; a spur needs its frequency.
  const ProjectConfig calibrated =
      ParseValid(kRequired + "disc_replicator: {defects: {rot: {}}}\n");
  if (!calibrated.disc_replicator.defects.has_value()) {
    FAIL();
  }
  EXPECT_EQ(calibrated.disc_replicator.defects->rot, RotDefectsConfig{});
  EXPECT_TRUE(HasError(
      ParseProjectText(kRequired +
                       "player_front_end: {spurs: [{level_db: -40}]}\n"),
      "player_front_end.spurs[0].frequency_hz"));
}

TEST(ProjectParserTest, ReadsTheLossOfTrackingAndTheStartUp) {
  const ProjectConfig config = ParseValid(
      kRequired +
      "playback_mechanics:\n"
      "  playback:\n"
      "    field_count: 30\n"
      "    jumps:\n"
      "      - {kind: commanded, field: 2, tracks: -1, crossing_us: 600,"
      " residual_um: 0.15}\n"
      "    open_loop: [{time_s: 0.3, duration_ms: 12.5}]\n"
      "    start_up: {speed_fraction: 0.3, focus_start_um: 8,"
      " focus_rate_um_per_ms: 2, run_up_ms: 50}\n"
      "    tracking_servo: {damping: 0.5, natural_frequency_rad_s: 300}\n");
  if (!config.playback_mechanics.playback.has_value()) {
    FAIL();
  }
  const PlaybackConfig& playback = config.playback_mechanics.playback.value();
  ASSERT_TRUE(playback.HasLossOfTracking());
  EXPECT_EQ(playback.jumps[0].crossing_us, 600.0);
  EXPECT_EQ(playback.jumps[0].residual_um, 0.15);
  ASSERT_EQ(playback.open_loop.size(), 1U);
  EXPECT_EQ(playback.open_loop[0].time_s, 0.3);
  EXPECT_EQ(playback.open_loop[0].duration_ms, 12.5);
  if (!playback.start_up.has_value()) {
    FAIL();
  }
  EXPECT_EQ(playback.start_up->speed_fraction, 0.3);
  EXPECT_EQ(playback.start_up->focus_start_um, 8.0);
  EXPECT_EQ(playback.start_up->focus_rate_um_per_ms, 2.0);
  EXPECT_EQ(playback.start_up->run_up_ms, 50.0);
  EXPECT_EQ(playback.tracking_servo.damping, 0.5);
  EXPECT_EQ(playback.tracking_servo.natural_frequency_rad_s, 300.0);

  const ProjectConfig plain = ParseValid(kRequired +
                                         "playback_mechanics:\n"
                                         "  playback: {field_count: 4}\n");
  if (!plain.playback_mechanics.playback.has_value()) {
    FAIL();
  }
  EXPECT_FALSE(plain.playback_mechanics.playback->HasLossOfTracking());
  EXPECT_EQ(plain.playback_mechanics.playback->tracking_servo.damping,
            kTrackingServoDefaultDamping);
}

TEST(ProjectParserTest, RequiresTheStartUpsRunUpAndFocusRate) {
  const std::string head = kRequired +
                           "playback_mechanics:\n"
                           "  playback:\n"
                           "    field_count: 4\n";
  EXPECT_TRUE(
      HasError(ParseProjectText(head + "    start_up: {speed_fraction: 0.3}\n"),
               "playback_mechanics.playback.start_up.run_up_ms is required"));
  EXPECT_TRUE(
      HasError(ParseProjectText(head + "    start_up: {speed_fraction: 0.3,"
                                       " run_up_ms: 10, focus_start_um: 5}\n"),
               "playback_mechanics.playback.start_up.focus_rate_um_per_ms is "
               "required"));
  EXPECT_TRUE(HasError(
      ParseProjectText(head + "    open_loop: [{time_s: 0.01}]\n"),
      "playback_mechanics.playback.open_loop[0].duration_ms is required"));
}

TEST(ProjectParserTest, ReadsTheProgrammeArea) {
  std::string text = kRequired;
  const std::string pitch = "  track_pitch_um: 1.6667\n";
  text.insert(text.find(pitch) + pitch.size(),
              "  first_programme_frame: 10\n  last_programme_frame: 90\n");
  const ProjectConfig config = ParseValid(text);
  EXPECT_EQ(config.disc_cutter.first_programme_frame, 10);
  EXPECT_EQ(config.disc_cutter.last_programme_frame, 90);
}

}  // namespace
}  // namespace ld_creator
