/*
 * File:        test_project_validator.cpp
 * Module:      project
 * Purpose:     Unit tests for ranges, IEC tolerances and the allow list
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/project/project_validator.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

// A valid ideal CAV project, as the loader would produce it.
ProjectConfig IdealCav() {
  ProjectConfig config;
  config.input.video_path = "/media/in.cvbs";
  config.disc_cutter.format = DiscFormat::kCav;
  config.disc_cutter.start_radius_mm = 55.0;
  config.disc_cutter.track_pitch_um = 1.6667;
  config.output.rf_path = "/media/out.ddd.flac";
  return config;
}

ProjectDiagnostics Validate(ProjectConfig config) {
  ProjectDiagnostics diagnostics;
  ValidateProject(&config, VideoStandard::kNtsc, &diagnostics);
  return diagnostics;
}

bool Contains(const std::vector<std::string>& messages,
              const std::string& fragment) {
  for (const std::string& message : messages) {
    if (message.find(fragment) != std::string::npos) {
      return true;
    }
  }
  return false;
}

TEST(ProjectValidatorTest, AcceptsTheIdealDiscWithNoMessages) {
  const ProjectDiagnostics diagnostics = Validate(IdealCav());

  EXPECT_TRUE(diagnostics.errors.empty());
  EXPECT_TRUE(diagnostics.warnings.empty());
}

TEST(ProjectValidatorTest, ComputesDefaultHfmiAsTheLargestWithUnitContrast) {
  ProjectConfig config = IdealCav();
  ProjectDiagnostics diagnostics;
  ValidateProject(&config, VideoStandard::kNtsc, &diagnostics);

  if (!config.optical_readout.hfmi.has_value()) {
    FAIL();
  }
  EXPECT_EQ(config.optical_readout.hfmi.value(), MaximumHfmi(0.40, 0.23));
  // S11 note: 0.272 at nominal optics (H = 0.2134 ± 0.002).
  EXPECT_NEAR(config.optical_readout.hfmi.value(),
              4.0 / std::numbers::pi * 0.2134, 4.0 / std::numbers::pi * 0.002);
}

TEST(ProjectValidatorTest, ReportsToleranceErrorWithClauseAndKeyPath) {
  ProjectConfig config = IdealCav();
  config.video_pre_emphasis.t1_ns = 340.0;

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "Project validation error: video_pre_emphasis.t1_ns = "
                       "340 is outside the IEC 60857 §9.2.4 tolerance "
                       "312–328"));
}

TEST(ProjectValidatorTest, AllowsListedKeyOutsideToleranceButInsideRange) {
  ProjectConfig config = IdealCav();
  config.video_pre_emphasis.t1_ns = 340.0;
  config.allow_out_of_tolerance = {"video_pre_emphasis.t1_ns"};

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(diagnostics.errors.empty());
  EXPECT_TRUE(diagnostics.warnings.empty());
}

TEST(ProjectValidatorTest, RangeErrorIsNotExcusedByTheAllowList) {
  ProjectConfig config = IdealCav();
  config.video_pre_emphasis.t1_ns = 2000.0;
  config.allow_out_of_tolerance = {"video_pre_emphasis.t1_ns"};

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "video_pre_emphasis.t1_ns = 2000 is outside the range "
                       "50–1000"));
}

TEST(ProjectValidatorTest, WarnsWhenAllowListNamesAKeyThatIsInTolerance) {
  ProjectConfig config = IdealCav();
  config.allow_out_of_tolerance = {"fm_phase_modulator.blanking_hz"};

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(diagnostics.errors.empty());
  EXPECT_TRUE(Contains(diagnostics.warnings,
                       "allow_out_of_tolerance lists "
                       "fm_phase_modulator.blanking_hz, which is within"));
}

TEST(ProjectValidatorTest, RejectsAllowListPathsWithoutATolerance) {
  ProjectConfig config = IdealCav();
  config.allow_out_of_tolerance = {"rf_capture.level_fraction", "no.such.key"};

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "'rf_capture.level_fraction', which is not a key with "
                       "an IEC tolerance"));
  EXPECT_TRUE(Contains(diagnostics.errors, "'no.such.key'"));
}

TEST(ProjectValidatorTest, RejectsCarrierDiagnosticTapsOnStagesItDoesNotRun) {
  ProjectConfig config = IdealCav();
  config.output.mode = OutputMode::kCarrierDiagnostic;
  config.taps = {{.stage = "fm_phase_modulator", .path = "/t/a"},
                 {.stage = "recording_limiter", .path = "/t/b"}};
  const ProjectDiagnostics diagnostics = Validate(config);
  ASSERT_EQ(diagnostics.errors.size(), 1U);
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "diagnostics.taps[1].stage = 'recording_limiter' does "
                       "not run with output.mode = carrier_diagnostic"));
  config.output.mode = OutputMode::kDisc;
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(ProjectValidatorTest, TreatsDisabledPredistortionAsOutOfTolerance) {
  ProjectConfig config = IdealCav();
  config.group_delay_predistorter.enabled = false;

  EXPECT_TRUE(Contains(Validate(config).errors,
                       "group_delay_predistorter.enabled = false is outside"));

  config.allow_out_of_tolerance = {"group_delay_predistorter.enabled"};
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(ProjectValidatorTest, ChecksGroupDelayTableAgainstFigureEight) {
  ProjectConfig config = IdealCav();
  // Each delay at the edge of its tolerance is still in tolerance.
  config.group_delay_predistorter.delay_table = {{0.5, 0.0},    {2.0, -30.0},
                                                 {3.0, -30.0},  {3.58, -95.0},
                                                 {4.0, -105.0}, {4.2, -250.0}};
  EXPECT_TRUE(Validate(config).errors.empty());

  config.group_delay_predistorter.delay_table[4].delay_ns = -166.0;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "group_delay_predistorter.delay_ns is outside the IEC "
                       "60857 §9.1.7"));

  config.group_delay_predistorter.delay_table = {{0.5, 0.0}, {3.58, -80.0}};
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "group_delay_predistorter.delay_ns is outside"));
}

TEST(ProjectValidatorTest, RejectsMalformedGroupDelayTable) {
  ProjectConfig config = IdealCav();
  config.group_delay_predistorter.delay_table = {{0.5, 0.0}, {5.0, -10.0}};
  EXPECT_TRUE(Contains(Validate(config).errors, "must start at [0.5, 0]"));

  config.group_delay_predistorter.delay_table = {{1.0, 0.0}, {2.0, -10.0}};
  EXPECT_TRUE(Contains(Validate(config).errors, "must start at [0.5, 0]"));

  config.group_delay_predistorter.delay_table = {
      {0.5, 0.0}, {3.0, -10.0}, {2.0, -20.0}};
  EXPECT_TRUE(Contains(Validate(config).errors, "ascending"));
}

TEST(ProjectValidatorTest, RequiresT1GreaterThanT2) {
  ProjectConfig config = IdealCav();
  config.video_pre_emphasis.t1_ns = 100.0;
  config.video_pre_emphasis.t2_ns = 120.0;
  config.allow_out_of_tolerance = {"video_pre_emphasis.t1_ns"};

  EXPECT_TRUE(Contains(Validate(config).errors,
                       "video_pre_emphasis.t1_ns = 100 must be greater than"));
}

TEST(ProjectValidatorTest, ChecksFmCarrierTolerances) {
  ProjectConfig config = IdealCav();
  config.fm_phase_modulator.blanking_hz = 8.2e6;
  config.fm_phase_modulator.deviation_hz = 1.6e6;
  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "fm_phase_modulator.blanking_hz = 8200000 is outside "
                       "the IEC 60857 §9.2.2 tolerance 8050000–8150000"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "fm_phase_modulator.deviation_hz = 1600000 is outside "
                       "the IEC 60857 §9.2.3 tolerance"));
}

TEST(ProjectValidatorTest, BoundsInitialPhaseToPlusOrMinusPi) {
  ProjectConfig config = IdealCav();
  config.fm_phase_modulator.initial_phase_rad = std::numbers::pi;
  EXPECT_TRUE(Validate(config).errors.empty());

  config.fm_phase_modulator.initial_phase_rad = 3.2;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "fm_phase_modulator.initial_phase_rad = 3.2 is outside "
                       "the range"));
}

TEST(ProjectValidatorTest, RequiresLinearVelocityForClvOnly) {
  ProjectConfig clv = IdealCav();
  clv.disc_cutter.format = DiscFormat::kClv;
  EXPECT_TRUE(Contains(Validate(clv).errors,
                       "disc_cutter.linear_velocity_m_s is required when "
                       "disc_cutter.format is clv"));

  clv.disc_cutter.linear_velocity_m_s = 10.5;
  EXPECT_TRUE(Validate(clv).errors.empty());

  clv.disc_cutter.linear_velocity_m_s = 12.0;
  EXPECT_TRUE(Contains(Validate(clv).errors,
                       "disc_cutter.linear_velocity_m_s = 12 is outside the "
                       "IEC 60857 §4.7.2 tolerance 10.1–11.4"));

  ProjectConfig cav = IdealCav();
  cav.disc_cutter.linear_velocity_m_s = 10.5;
  EXPECT_TRUE(Contains(Validate(cav).errors, "applies to clv only"));
}

TEST(ProjectValidatorTest, ChecksTrackPitchRangeAndTolerance) {
  ProjectConfig config = IdealCav();
  config.disc_cutter.track_pitch_um = 2.2;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "disc_cutter.track_pitch_um = 2.2 is outside the IEC "
                       "60857 §4.15 tolerance 1.4–2"));

  config.disc_cutter.track_pitch_um = 6.0;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "disc_cutter.track_pitch_um = 6 is outside the range"));
}

TEST(ProjectValidatorTest, ChecksOpticsTolerances) {
  ProjectConfig config = IdealCav();
  config.optical_readout.numerical_aperture = 0.45;
  config.optical_readout.rim_intensity = 0.5;
  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "optical_readout.numerical_aperture = 0.45 is outside "
                       "the IEC 60857 §11.1.2 tolerance"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "optical_readout.rim_intensity = 0.5 is outside the IEC "
                       "60857 §11.1.3 tolerance"));
}

TEST(ProjectValidatorTest, RejectsHfmiThatNeedsContrastAboveOne) {
  ProjectConfig config = IdealCav();
  config.optical_readout.hfmi = 0.272;

  EXPECT_TRUE(Contains(Validate(config).errors,
                       "optical_readout.hfmi = 0.272 is outside the range the "
                       "linear readout can give"));
}

TEST(ProjectValidatorTest, ChecksHfmiAgainstFigureEighteenBandAtThePitch) {
  ProjectConfig config = IdealCav();
  // At 1.6667 µm the band is 0.1689–0.4089; 0.165 is below it.
  config.optical_readout.hfmi = 0.165;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "optical_readout.hfmi = 0.165 is outside the IEC 60857 "
                       "Figure 18 band"));

  // At 1.4 µm the band starts at 0.16, so 0.165 is inside it.
  config.disc_cutter.track_pitch_um = 1.4;
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(ProjectValidatorTest, ChecksOutputAndInputFileNames) {
  ProjectConfig config = IdealCav();
  config.output.rf_path = "/media/out.wav";
  config.input.video_path = "/media/in.cvbsy";
  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors, "must name a .ddd.flac file"));
  EXPECT_TRUE(Contains(diagnostics.errors, "must name a .cvbs file"));
}

TEST(ProjectValidatorTest, RequiresTheRfPathSuffixOfTheOutputFormat) {
  ProjectConfig config = IdealCav();
  config.output.rf_path = "/media/out.s16";
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "must name a .ddd.flac file, as output.format is "
                       "ddd_flac"));
  config.output.format = OutputFormat::kSigned16;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.output.rf_path = "/media/out.ddd.flac";
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "must name a .s16 file, as output.format is s16"));
}

TEST(ProjectValidatorTest, ChecksTapStagesPathsAndFrames) {
  ProjectConfig config = IdealCav();
  config.taps = {{.stage = "rf_sample_writer", .path = "/t/a"},
                 {.stage = "cvbs_input", .path = "/t/a"},
                 {.stage = "cvbs_input",
                  .path = "/t/b",
                  .first_frame = -1,
                  .frame_count = 0}};
  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(
      Contains(diagnostics.errors,
               "diagnostics.taps[0].stage = 'rf_sample_writer' is not a "
               "stage with a tap"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "diagnostics.taps[1].path = '/t/a' is used by another "
                       "tap"));
  EXPECT_TRUE(
      Contains(diagnostics.errors, "diagnostics.taps[2].first_frame = -1"));
  EXPECT_TRUE(
      Contains(diagnostics.errors, "diagnostics.taps[2].frame_count = 0"));
}

TEST(ProjectValidatorTest, RejectsMalformedResolvedHashes) {
  ProjectConfig config = IdealCav();
  config.resolved = ResolvedRecord{.ld_creator_version = "x",
                                   .cvbs_sha256 = std::string(64, 'A'),
                                   .meta_sha256 = std::string(64, '0'),
                                   .rf_sha256 = "abc"};
  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors, "resolved.cvbs_sha256 must be"));
  EXPECT_FALSE(Contains(diagnostics.errors, "resolved.meta_sha256"));
  EXPECT_TRUE(Contains(diagnostics.errors, "resolved.rf_sha256 must be"));
}

TEST(ProjectValidatorTest, ComputesCavEndRadiusAsOnePitchPerFrame) {
  DiscCutterConfig cutter{.format = DiscFormat::kCav,
                          .start_radius_mm = 55.0,
                          .track_pitch_um = 1.6667};

  EXPECT_DOUBLE_EQ(EndRadiusMm(cutter, NtscTiming(), 54000),
                   55.0 + 54000 * 1.6667e-3);
}

TEST(ProjectValidatorTest, ComputesClvEndRadiusFromSweptArea) {
  DiscCutterConfig cutter{.format = DiscFormat::kClv,
                          .start_radius_mm = 54.0,
                          .track_pitch_um = 1.6,
                          .linear_velocity_m_s = 11.0};
  const std::int64_t frames = 30000;
  const double t = frames * 1001.0 / 30000.0;
  const double expected =
      std::sqrt(0.054 * 0.054 + 1.6e-6 * 11.0 * t / std::numbers::pi) * 1e3;

  EXPECT_NEAR(EndRadiusMm(cutter, NtscTiming(), frames), expected, 1e-9);
}

TEST(ProjectValidatorTest, ChecksRunAgainstInputFrameCount) {
  ProjectConfig config = IdealCav();
  config.input.first_frame = 5;
  config.input.frame_count = 10;
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(config, VideoStandard::kNtsc, 12, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors, "runs beyond the input's 12"));

  config.input.first_frame = 12;
  diagnostics = {};
  ValidateAgainstInput(config, VideoStandard::kNtsc, 12, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "input.first_frame = 12 is beyond the input's 12"));
}

TEST(ProjectValidatorTest, ChecksTapFramesAgainstTheRun) {
  ProjectConfig config = IdealCav();
  config.taps = {{.stage = "cvbs_input",
                  .path = "/t",
                  .first_frame = 8,
                  .frame_count = 3}};
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(config, VideoStandard::kNtsc, 10, &diagnostics);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "diagnostics.taps[0] frames 8–10 are beyond the run's "
                       "10 frames"));
}

TEST(ProjectValidatorTest, ChecksEndRadiusAgainstSection412Limit) {
  ProjectConfig config = IdealCav();
  config.disc_cutter.start_radius_mm = 144.0;
  ProjectDiagnostics diagnostics;
  // 1000 frames at 1.6667 µm add 1.67 mm: the run ends at 145.67 mm.
  ValidateAgainstInput(config, VideoStandard::kNtsc, 1000, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors, "IEC 60857 §4.12 limit of 145 mm"));

  config.allow_out_of_tolerance = {"disc_cutter.start_radius_mm"};
  diagnostics = {};
  ValidateAgainstInput(config, VideoStandard::kNtsc, 1000, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty());

  diagnostics = {};
  ValidateAgainstInput(config, VideoStandard::kNtsc, 100, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.warnings,
                       "lists disc_cutter.start_radius_mm, which is within"));
}

TEST(ProjectValidatorTest, ChecksCuttingExposureRanges) {
  ProjectConfig config = IdealCav();
  config.disc_cutter.exposure_model = ExposureModel::kGaussianSpot;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.disc_cutter.cutting_spot_fwhm_um = 3.0;
  config.disc_cutter.exposure_threshold = 1.0;
  const ProjectDiagnostics diagnostics = Validate(config);
  EXPECT_TRUE(Contains(diagnostics.errors, "disc_cutter.cutting_spot_fwhm_um"));
  EXPECT_TRUE(Contains(diagnostics.errors, "disc_cutter.exposure_threshold"));
}

// S8 note, "Aperture corrector": k = 4π(s·f_c/v)² at the start of a CAV
// run is 0.44 for the 0.6 µm spot at 55 mm and τ = 33 ns, so θ must lie in
// (0.44, 0.56); the 0.8 µm spot needs k = 0.78, beyond ½.
TEST(ProjectValidatorTest,
     ApertureCorrectorNeedsAThresholdBetweenKAndOneMinusK) {
  ProjectConfig config = IdealCav();
  config.disc_cutter.aperture_corrector = ApertureCorrector::kCosine;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "needs disc_cutter.exposure_model: gaussian_spot"));
  config.disc_cutter.exposure_model = ExposureModel::kGaussianSpot;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.disc_cutter.exposure_threshold = 0.4;
  EXPECT_TRUE(Contains(Validate(config).errors, "k = 0.43"));
  config.disc_cutter.exposure_threshold = 0.5;
  config.disc_cutter.cutting_spot_fwhm_um = 0.8;
  EXPECT_TRUE(Contains(Validate(config).errors, "needs k < 0.5"));
  config.disc_cutter.cutting_spot_fwhm_um = 0.6;
  config.disc_cutter.aperture_corrector_delay_ns = 5.0;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "disc_cutter.aperture_corrector_delay_ns"));
}

TEST(ProjectValidatorTest, ApertureCorrectorIsForTheVideoOnly) {
  ProjectConfig config = IdealCav();
  config.disc_cutter.exposure_model = ExposureModel::kGaussianSpot;
  config.disc_cutter.aperture_corrector = ApertureCorrector::kCosine;
  config.input.audio_pair = 0;
  EXPECT_TRUE(
      Contains(Validate(config).errors, "is defined for the video FM only"));
}

TEST(ProjectValidatorTest, PitGeometryNeedsAWidthAndReplacesTheHfmiKey) {
  ProjectConfig config = IdealCav();
  config.disc_replicator.wall_angle_deg = 45.0;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "disc_replicator.pit_width_um is required"));

  config.disc_replicator.pit_width_um = 0.8;
  config.optical_readout.hfmi = 0.2;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "optical_readout.hfmi must not be set"));

  config.optical_readout.hfmi.reset();
  ProjectDiagnostics diagnostics;
  ValidateProject(&config, VideoStandard::kNtsc, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty());
  // The HFMI is predicted, not filled in.
  EXPECT_FALSE(config.optical_readout.hfmi.has_value());
}

// Plan Task 8.3 acceptance is the predicted HFMI against Figure 18. In the
// linear model a pit narrower than about 0.69 µm falls below the band
// (S9 note), which is an out-of-tolerance setting.
TEST(ProjectValidatorTest, ChecksPredictedHfmiAgainstFigureEighteen) {
  ProjectConfig config = IdealCav();
  // The phase-pit readout, the default with pit geometry, puts the
  // production widths inside the band (S9 note).
  config.disc_replicator.pit_width_um = 0.4;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.disc_replicator.pit_width_um = 1.5;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "the HFMI predicted from the pit geometry"));
  // The linear model does not.
  config.disc_replicator.pit_width_um = 0.4;
  config.optical_readout.model = ReadoutModel::kLinear;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "the HFMI predicted from the pit geometry"));
  config.allow_out_of_tolerance = {"disc_replicator.pit_width_um"};
  EXPECT_TRUE(Validate(config).errors.empty());
  config.disc_replicator.pit_width_um = 0.9;
  EXPECT_TRUE(Contains(Validate(config).warnings,
                       "disc_replicator.pit_width_um, which is within"));
}

// The HFMI belongs to the disc (IEC 60857 §12.3, measured on the §11
// reference system), so a player's optics do not move it against Figure 18.
TEST(ProjectValidatorTest, PredictedHfmiUsesTheReferenceOptics) {
  ProjectConfig config = IdealCav();
  config.disc_replicator.pit_width_um = 0.4;
  config.optical_readout.numerical_aperture = 0.32;
  config.optical_readout.rim_intensity = 0.9;
  config.allow_out_of_tolerance = {"optical_readout.numerical_aperture",
                                   "optical_readout.rim_intensity"};
  const ProjectDiagnostics diagnostics = Validate(config);
  EXPECT_FALSE(
      Contains(diagnostics.errors, "the HFMI predicted from the pit geometry"));
  EXPECT_FALSE(Contains(diagnostics.warnings,
                        "the HFMI predicted from the pit geometry"));
}

TEST(ProjectValidatorTest, ReadoutModelDefaultsFromThePitGeometry) {
  ProjectDiagnostics ignored;
  ProjectConfig ideal = IdealCav();
  ValidateProject(&ideal, VideoStandard::kNtsc, &ignored);
  EXPECT_EQ(ideal.optical_readout.model, ReadoutModel::kLinear);
  ProjectConfig pits = IdealCav();
  pits.disc_replicator.pit_width_um = 0.6;
  ValidateProject(&pits, VideoStandard::kNtsc, &ignored);
  EXPECT_EQ(pits.optical_readout.model, ReadoutModel::kPhasePit);
  // A phase pit read as a stripe has no fundamental at 50 % duty.
  ProjectConfig phase_stripes = IdealCav();
  phase_stripes.optical_readout.model = ReadoutModel::kPhasePit;
  EXPECT_TRUE(Contains(Validate(phase_stripes).errors,
                       "optical_readout.model = phase_pit needs"));
}

TEST(ProjectValidatorTest, RejectsWallsWiderThanThePit) {
  ProjectConfig config = IdealCav();
  config.disc_replicator.pit_width_um = 0.2;
  config.disc_replicator.wall_angle_deg = 65.0;
  config.disc_replicator.pit_depth_nm = 150.0;
  EXPECT_TRUE(Contains(Validate(config).errors, "leaves no pit floor"));
}

TEST(ProjectValidatorTest, ChecksTiltAgainstSection1131) {
  ProjectConfig config = IdealCav();
  config.playback_mechanics.radial_tilt_mrad = 6.0;
  config.playback_mechanics.tangential_tilt_mrad = 8.0;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.playback_mechanics.tangential_tilt_mrad = 9.0;
  const ProjectDiagnostics diagnostics = Validate(config);
  EXPECT_TRUE(Contains(diagnostics.errors, "§11.3.1 limit of 10 mrad"));
  EXPECT_TRUE(Contains(diagnostics.errors, "radial_tilt_mrad"));
  EXPECT_TRUE(Contains(diagnostics.errors, "tangential_tilt_mrad"));
}

TEST(ProjectValidatorTest, RejectsTheInverseEqualiserWithReadoutImpairments) {
  ProjectConfig config = IdealCav();
  config.player_front_end.mtf_equaliser = MtfEqualiser::kInverse;
  config.playback_mechanics.eccentricity_um = 10.0;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.playback_mechanics.focus_error_um = 0.5;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "mtf_equaliser = inverse cannot be combined"));
}

ProjectDiagnostics ValidateRun(const ProjectConfig& config,
                               std::int64_t frames) {
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(config, VideoStandard::kNtsc, frames, &diagnostics);
  return diagnostics;
}

// S10 note: at 55 mm (CAV) the §4.19.1 limit of 10 µs p-p allows an
// eccentricity of 51.8 µm, below the 80 µm of §4.18.1; at 145 mm the 4 µs
// limit allows 54.7 µm.
TEST(ProjectValidatorTest, ChecksEccentricityAgainstSections418And419) {
  ProjectConfig config = IdealCav();
  config.playback_mechanics.eccentricity_um = 51.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.playback_mechanics.eccentricity_um = 53.0;
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "playback_mechanics.eccentricity_um = 53"));
  config.disc_cutter.start_radius_mm = 144.0;
  config.playback_mechanics.eccentricity_um = 54.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.playback_mechanics.eccentricity_um = 81.0;
  config.allow_out_of_tolerance = {"playback_mechanics.eccentricity_um"};
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
}

TEST(ProjectValidatorTest, WeightsTimeBaseErrorByTheRollOff) {
  ProjectConfig config = IdealCav();
  config.playback_mechanics.time_base.sinusoid.us_pp = 9.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.playback_mechanics.time_base.sinusoid.us_pp = 11.0;
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "playback_mechanics.time_base.sinusoid.us_pp = 11"));
  // 12 dB per octave above 30 Hz: 11 µs at 60 Hz weighs 2.75 µs.
  config.playback_mechanics.time_base.sinusoid.hz = 60.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  // Eccentricity and time-base error add.
  config.playback_mechanics.eccentricity_um = 40.0;
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "playback_mechanics.time_base.sinusoid.us_pp"));
}

TEST(TimeBaseSpectrumValidationTest, RotationHarmonicsCountTowardsTheLimit) {
  // CAV 55 mm: 10 µs p-p, corner 30 Hz. The fundamental (29.97 Hz) weighs
  // 1, the 2nd (59.94 Hz) (30/59.94)² = 0.25.
  ProjectConfig config = IdealCav();
  config.playback_mechanics.time_base.rotation_harmonics = {
      {.order = 1, .us_pp = 9.0}};
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.playback_mechanics.time_base.rotation_harmonics[0].us_pp = 11.0;
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "playback_mechanics.time_base.rotation_harmonics"));
  config.playback_mechanics.time_base.rotation_harmonics[0].order = 2;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  // With the eccentricity (40 µm: 7.7 µs) they add: 7.7 + 2.8 > 10.
  config.playback_mechanics.eccentricity_um = 40.0;
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "playback_mechanics.time_base.rotation_harmonics"));
  config.allow_out_of_tolerance = {
      "playback_mechanics.time_base.rotation_harmonics"};
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
}

TEST(TimeBaseSpectrumValidationTest, HarmonicIsCheckedWhereItsAmplitudeIs) {
  // A_k(r) = A_k + s_k·(r − 55 mm): 1 µs at 55 mm rising 0.1 µs per mm is
  // 10 µs at 145 mm, over the 4 µs limit there.
  ProjectConfig config = IdealCav();
  config.disc_cutter.start_radius_mm = 144.0;
  config.playback_mechanics.time_base.rotation_harmonics = {
      {.order = 1, .us_pp = 1.0, .us_pp_per_mm = 0.1}};
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "playback_mechanics.time_base.rotation_harmonics"));
  config.playback_mechanics.time_base.rotation_harmonics[0].us_pp_per_mm = 0.02;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  // Past 50 µs p-p within the run is refused outright.
  config.disc_cutter.start_radius_mm = 100.0;
  config.playback_mechanics.time_base.rotation_harmonics[0] = {
      .order = 2, .us_pp = 49.0, .us_pp_per_mm = 0.5};
  config.allow_out_of_tolerance = {
      "playback_mechanics.time_base.rotation_harmonics"};
  EXPECT_TRUE(
      Contains(ValidateRun(config, 100).errors, "rotation_harmonics reach"));
}

TEST(TimeBaseSpectrumValidationTest, WanderCountsAsTwoRootTwoTimesItsRms) {
  // 0.5–30 Hz lies below the 30 Hz corner: weight 1. 3.4 µs rms counts
  // 9.62 µs, 3.6 µs rms 10.18 µs, against 10 µs.
  ProjectConfig config = IdealCav();
  config.playback_mechanics.time_base.wander.ns_rms = 3400.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.playback_mechanics.time_base.wander.ns_rms = 3600.0;
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "playback_mechanics.time_base.wander.ns_rms = 3600"));
  // Above the corner it weighs less: the same rms in 300–600 Hz passes.
  config.playback_mechanics.time_base.wander.low_hz = 300.0;
  config.playback_mechanics.time_base.wander.high_hz = 600.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
}

TEST(TimeBaseSpectrumValidationTest, RejectsKeysOutsideTheirRanges) {
  ProjectConfig config = IdealCav();
  TimeBaseConfig& time_base = config.playback_mechanics.time_base;
  time_base.rotation_harmonics = {
      {.order = 2, .us_pp = 0.1},
      {.order = 2, .us_pp = 0.2},
      {.order = 11, .us_pp = 0.1},
      {.order = 3, .us_pp = 0.1, .us_pp_per_mm = 2}};
  time_base.wander = {.ns_rms = 10.0, .low_hz = 40.0, .high_hz = 30.0};
  time_base.speed_offset_ppm = 200.0;
  const std::vector<std::string> errors = Validate(config).errors;
  EXPECT_TRUE(Contains(errors, "rotation_harmonics[1].order = 2 repeats"));
  EXPECT_TRUE(Contains(errors, "rotation_harmonics[2].order = 11 is outside"));
  EXPECT_TRUE(
      Contains(errors, "rotation_harmonics[3].us_pp_per_mm = 2 is outside"));
  EXPECT_TRUE(Contains(errors, "wander.low_hz = 40 must be below high_hz"));
  EXPECT_TRUE(Contains(errors, "speed_offset_ppm = 200 is outside"));
}

TEST(TimeBaseSpectrumValidationTest, BoundsTheSpeedErrorOverTheRun) {
  // 100 frames last 3.337 s: 90 ppm + 5 ppm/s × 3.337 s = 106.7 ppm > 100.
  ProjectConfig config = IdealCav();
  config.playback_mechanics.time_base.speed_offset_ppm = 90.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.playback_mechanics.time_base.speed_drift_ppm_per_s = 5.0;
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors, "reach 106.68"));
}

TEST(TimeBaseSpectrumValidationTest, BoundsTheSummedRateModulation) {
  // The sinusoid at 50 µs and 2 kHz modulates by 0.314; ten harmonics at
  // 50 µs on CAV add π·30 Hz·50 µs·55 = 0.259.
  ProjectConfig config = IdealCav();
  config.playback_mechanics.time_base.sinusoid = {.us_pp = 50.0, .hz = 2000.0};
  for (std::int64_t order = 1; order <= 10; ++order) {
    config.playback_mechanics.time_base.rotation_harmonics.push_back(
        {.order = order, .us_pp = 50.0});
  }
  config.allow_out_of_tolerance = {
      "playback_mechanics.time_base.sinusoid.us_pp",
      "playback_mechanics.time_base.rotation_harmonics"};
  EXPECT_TRUE(
      Contains(ValidateRun(config, 100).errors, "modulate the read rate"));
  config.playback_mechanics.time_base.rotation_harmonics.resize(5);
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
}

TEST(ProjectValidatorTest, ChecksFocusAgainstTheDepthOfFocus) {
  ProjectConfig config = IdealCav();
  config.playback_mechanics.focus_error_um = 1.3;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.playback_mechanics.focus_error_um = -1.4;
  EXPECT_TRUE(
      Contains(ValidateRun(config, 100).errors, "§11.3.2 depth of focus"));
  // CAV: ±2.5 µm at 145 mm.
  config.disc_cutter.start_radius_mm = 144.0;
  config.playback_mechanics.focus_error_um = 2.4;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
}

TEST(ProjectValidatorTest, ChecksNoiseKeysAndSeeds) {
  ProjectConfig config = IdealCav();
  config.disc_replicator.noise_cnr_db = 60.0;
  config.player_front_end.noise_cnr_db = 70.0;
  config.disc_replicator.seed = 5;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.disc_replicator.noise_cnr_db = 10.0;
  config.player_front_end.seed = -1;
  const ProjectDiagnostics diagnostics = Validate(config);
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "disc_replicator.noise_cnr_db = 10 is outside the range "
                       "20–100"));
  EXPECT_TRUE(
      Contains(diagnostics.errors, "player_front_end.seed = -1 must be 0"));
}

TEST(ProjectValidatorTest, CrosstalkAndTrackingOffsetNeedPitGeometry) {
  ProjectConfig config = IdealCav();
  config.optical_readout.adjacent_tracks = AdjacentTracks::kRecorded;
  config.playback_mechanics.tracking_offset_um = 0.1;
  ProjectDiagnostics diagnostics = Validate(config);
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "optical_readout.adjacent_tracks = recorded needs "
                       "disc_replicator.pit_width_um"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "playback_mechanics.tracking_offset_um needs "
                       "disc_replicator.pit_width_um"));
  config.disc_replicator.pit_width_um = 0.8;
  EXPECT_TRUE(Validate(config).errors.empty());
  // Up to half the pitch: 0.83335 µm.
  config.playback_mechanics.tracking_offset_um = -0.83335;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.playback_mechanics.tracking_offset_um = 0.84;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "tracking_offset_um = 0.84 is more than half the track "
                       "pitch, 0.83335"));
  config.playback_mechanics.tracking_offset_um = 2.6;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "tracking_offset_um = 2.6 is outside the range"));
}

TEST(ProjectValidatorTest, RejectsTheInverseEqualiserWithNoiseOrOffset) {
  ProjectConfig config = IdealCav();
  config.player_front_end.mtf_equaliser = MtfEqualiser::kInverse;
  config.player_front_end.profile = PlayerProfile::kBbcVlp830;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.player_front_end.noise_cnr_db = 70.0;
  EXPECT_TRUE(
      Contains(Validate(config).errors, "cannot be combined with noise"));
  config.player_front_end.noise_cnr_db.reset();
  config.disc_replicator.noise_cnr_db = 70.0;
  EXPECT_TRUE(
      Contains(Validate(config).errors, "cannot be combined with noise"));
}

// IEC 60857-1986 12.2.2: the predicted video signal-to-noise ratio at the
// run's slower end must reach 30 dB. The surface noise's density in time
// scales as 1/v, so the outer CAV radius is cleaner.
TEST(ProjectValidatorTest, ChecksSurfaceNoiseAgainstSection1222) {
  ProjectConfig config = IdealCav();
  config.disc_replicator.noise_cnr_db = 60.0;
  const double inner = PredictedVideoSnrDb(config, NtscTiming(), 10.36);
  const double outer = PredictedVideoSnrDb(config, NtscTiming(), 27.30);
  std::printf("video SNR at CNR 60: %.2f dB (55 mm), %.2f dB (145 mm)\n", inner,
              outer);
  EXPECT_GT(inner, 35.0);
  EXPECT_GT(outer, inner);
  // One dB of CNR is one dB of SNR.
  config.disc_replicator.noise_cnr_db = 50.0;
  EXPECT_NEAR(PredictedVideoSnrDb(config, NtscTiming(), 10.36), inner - 10.0,
              1e-9);
  config.disc_replicator.noise_cnr_db = 60.0;
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
  config.disc_replicator.noise_cnr_db = 60.0 - (inner - 29.0);
  EXPECT_TRUE(Contains(ValidateRun(config, 100).errors,
                       "IEC 60857 §12.2.2 minimum of 30 dB"));
  config.disc_replicator.noise_cnr_db = 60.0 - (inner - 31.0);
  EXPECT_TRUE(ValidateRun(config, 100).errors.empty());
}

// IdealCav with analogue audio from pair 0 and, optionally, EFM.
ProjectConfig WithAudio(bool efm) {
  ProjectConfig config = IdealCav();
  config.input.audio_pair = 0;
  if (efm) {
    config.input.efm_path = "/media/in.efm";
  }
  return config;
}

TEST(ProjectValidatorTest, AcceptsAudioAndEfmAtTheirDefaults) {
  const ProjectDiagnostics diagnostics = Validate(WithAudio(true));

  EXPECT_TRUE(diagnostics.errors.empty()) << diagnostics.errors[0];
  EXPECT_TRUE(diagnostics.warnings.empty());
}

TEST(ProjectValidatorTest, ChecksTheAudioPairAndTheEfmPath) {
  ProjectConfig config = WithAudio(true);
  config.input.audio_pair = 8;
  config.input.efm_path = "/media/in.efm.meta";

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "input.audio_pair = 8 must be a channel pair 0–7"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "input.efm_path = '/media/in.efm.meta' must name a "
                       ".efm file"));
}

TEST(ProjectValidatorTest, AnalogueLevelDefaultsByWhetherTheRunHasEfm) {
  // Decision 4: IEC 60857 §7.2.2 without EFM, Amendment 2 §13.4 with it.
  for (const bool efm : {false, true}) {
    ProjectConfig config = WithAudio(efm);
    ProjectDiagnostics diagnostics;
    ValidateProject(&config, VideoStandard::kNtsc, &diagnostics);
    EXPECT_EQ(config.recording_signal_combiner.analogue_level_db,
              efm ? -30.0 : -26.0);
  }
  // Without analogue audio there is no level to fill.
  ProjectConfig video = IdealCav();
  ProjectDiagnostics diagnostics;
  ValidateProject(&video, VideoStandard::kNtsc, &diagnostics);
  EXPECT_FALSE(video.recording_signal_combiner.analogue_level_db);
}

TEST(ProjectValidatorTest, ChecksTheAnalogueLevelAgainstTheApplicableDefault) {
  ProjectConfig with_efm = WithAudio(true);
  with_efm.recording_signal_combiner.analogue_level_db = -26.0;
  EXPECT_TRUE(Contains(Validate(with_efm).errors,
                       "recording_signal_combiner.analogue_level_db = -26 is "
                       "outside the IEC 60857 Amendment 2 §13.4 (a disc with "
                       "EFM) tolerance -31–-29"));

  ProjectConfig without = WithAudio(false);
  without.recording_signal_combiner.analogue_level_db = -25.0;
  EXPECT_TRUE(Validate(without).errors.empty());
  without.recording_signal_combiner.analogue_level_db = -24.5;
  EXPECT_TRUE(
      Contains(Validate(without).errors, "IEC 60857 §7.2.2 tolerance -27–-25"));
  without.allow_out_of_tolerance = {
      "recording_signal_combiner.analogue_level_db"};
  EXPECT_TRUE(Validate(without).errors.empty());

  without.recording_signal_combiner.analogue_level_db = -5.0;
  EXPECT_TRUE(Contains(Validate(without).errors,
                       "analogue_level_db = -5 is outside the range -60–-10"));
}

// The key's whole range is within the slice limit without EFM.
TEST(ProjectValidatorTest, AcceptsTheHighestAnalogueLevelOutOfTolerance) {
  ProjectConfig config = WithAudio(false);
  config.recording_signal_combiner.analogue_level_db = -10.0;
  config.allow_out_of_tolerance = {
      "recording_signal_combiner.analogue_level_db"};
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(ProjectValidatorTest, AudioTapsNeedAnalogueAudio) {
  ProjectConfig config = IdealCav();
  config.taps = {{.stage = "audio_input", .path = "/t/a"},
                 {.stage = "audio_subcarrier_modulator", .path = "/t/b"},
                 {.stage = "recording_signal_combiner", .path = "/t/c"},
                 {.stage = "audio_compressor", .path = "/t/d"}};
  const ProjectDiagnostics without = Validate(config);
  EXPECT_TRUE(Contains(without.errors,
                       "diagnostics.taps[0].stage = 'audio_input' needs "
                       "input.audio_pair"));
  EXPECT_TRUE(Contains(without.errors,
                       "diagnostics.taps[1].stage = "
                       "'audio_subcarrier_modulator' needs"));
  EXPECT_FALSE(Contains(without.errors, "diagnostics.taps[2]"));
  EXPECT_TRUE(Contains(without.errors,
                       "diagnostics.taps[3].stage = 'audio_compressor' needs "
                       "input.audio_pair"));

  config.input.audio_pair = 0;
  config.output.mode = OutputMode::kCarrierDiagnostic;
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(ProjectValidatorTest, EfmTapsNeedEfm) {
  ProjectConfig config = IdealCav();
  config.taps = {{.stage = "efm_input", .path = "/t/a"},
                 {.stage = "efm_signal_shaper", .path = "/t/b"}};
  const ProjectDiagnostics without = Validate(config);
  EXPECT_TRUE(Contains(without.errors,
                       "diagnostics.taps[0].stage = 'efm_input' needs "
                       "input.efm_path"));
  EXPECT_TRUE(Contains(without.errors,
                       "diagnostics.taps[1].stage = 'efm_signal_shaper' needs "
                       "input.efm_path"));

  // E1 and E2 run in a carrier diagnostic too.
  config.input.efm_path = "/in/disc.efm";
  config.output.mode = OutputMode::kCarrierDiagnostic;
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(ProjectValidatorTest, ReportsAProgrammeBeyondTheSection81Limit) {
  ProjectConfig config = WithAudio(false);
  ProjectDiagnostics within;
  ValidateAudioDeviation(config, VideoStandard::kNtsc, 140e3, "I", std::nullopt,
                         &within);
  EXPECT_TRUE(within.errors.empty());

  ProjectDiagnostics beyond;
  ValidateAudioDeviation(config, VideoStandard::kNtsc, 172.5e3, "II", 12,
                         &beyond);
  EXPECT_TRUE(Contains(beyond.errors,
                       "audio_subcarrier_modulator.deviation_khz_at_full_scale "
                       "= 100: the pre-emphasised programme peaks at ±172.5 "
                       "kHz on channel II, and first reaches ±150 kHz at "
                       "frame 12"));
  EXPECT_TRUE(Contains(beyond.errors, "IEC 60857 §8.1 limit of ±150 kHz"));

  config.allow_out_of_tolerance = {
      "audio_subcarrier_modulator.deviation_khz_at_full_scale"};
  ProjectDiagnostics allowed;
  ValidateAudioDeviation(config, VideoStandard::kNtsc, 172.5e3, "II", 12,
                         &allowed);
  EXPECT_TRUE(allowed.errors.empty());
}

TEST(ProjectValidatorTest, ChecksTheEfmLevelAndFigure24TimeConstants) {
  ProjectConfig config = WithAudio(true);
  config.recording_signal_combiner.efm_level_db = -25.0;
  config.efm_signal_shaper.high_pass_t1_us = 81.0;
  config.efm_signal_shaper.pre_emphasis_t2_us = 5.2;
  config.efm_signal_shaper.pre_emphasis_t3_ns = 300.0;

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "efm_level_db = -25 is outside the IEC 60857 "
                       "Amendment 2 §13.1.5 tolerance -28–-26"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "high_pass_t1_us = 81 is outside the IEC 60857 "
                       "Amendment 2 Figure 24 tolerance 70–80"));
  EXPECT_TRUE(Contains(diagnostics.errors, "pre_emphasis_t2_us = 5.2"));
  EXPECT_TRUE(Contains(diagnostics.errors, "pre_emphasis_t3_ns = 300"));
}

TEST(ProjectValidatorTest, ChecksTheLowPassCutoff) {
  ProjectConfig config = WithAudio(true);
  // The 2 MHz point sets the lower edge, the 1.75 MHz point the upper.
  config.efm_signal_shaper.low_pass_cutoff_mhz = 1.7497;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.efm_signal_shaper.low_pass_cutoff_mhz = 1.7578;
  EXPECT_TRUE(Validate(config).errors.empty());
  config.efm_signal_shaper.low_pass_cutoff_mhz = 1.7496;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "low_pass_cutoff_mhz = 1.7496 is outside the IEC 60857 "
                       "Amendment 2 §13.1.2 tolerance 1.7497–1.7578"));
  config.efm_signal_shaper.low_pass_cutoff_mhz = 1.7579;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "low_pass_cutoff_mhz = 1.7579 is outside the IEC 60857 "
                       "Amendment 2 §13.1.2 tolerance 1.7497–1.7578"));
  config.efm_signal_shaper.low_pass_cutoff_mhz = 3.5;
  EXPECT_TRUE(Contains(Validate(config).errors, "low_pass_cutoff_mhz"));
}

TEST(ProjectValidatorTest, RequiresTheFigure24PoleBelowItsZero) {
  ProjectConfig config = WithAudio(true);
  config.efm_signal_shaper.pre_emphasis_t2_us = 0.2;
  config.efm_signal_shaper.pre_emphasis_t3_ns = 318.0;

  EXPECT_TRUE(Contains(Validate(config).errors,
                       "efm_signal_shaper.pre_emphasis_t2_us = 0.2 µs must be "
                       "greater than efm_signal_shaper.pre_emphasis_t3_ns = "
                       "318 ns"));
}

TEST(ProjectValidatorTest, ChecksTheAudioPreEmphasisAndDeviation) {
  ProjectConfig config = WithAudio(false);
  config.audio_pre_emphasis.t1_us = 77.0;
  config.audio_subcarrier_modulator.deviation_khz_at_full_scale = 151.0;

  const ProjectDiagnostics diagnostics = Validate(config);

  EXPECT_TRUE(Contains(diagnostics.errors,
                       "audio_pre_emphasis.t1_us = 77 is outside the IEC "
                       "60857 §8.3 Figure 5 (IEC 60856 Figure 5) tolerance "
                       "73.5–76.5"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "deviation_khz_at_full_scale = 151 is outside the "
                       "range 1–150"));
}

TEST(ProjectValidatorTest, NegativePolarityIsOutOfToleranceOnlyWithEfm) {
  ProjectConfig audio_only = WithAudio(false);
  audio_only.audio_subcarrier_modulator.polarity = AudioPolarity::kNegative;
  EXPECT_TRUE(Validate(audio_only).errors.empty());

  ProjectConfig with_efm = WithAudio(true);
  with_efm.audio_subcarrier_modulator.polarity = AudioPolarity::kNegative;
  EXPECT_TRUE(Contains(Validate(with_efm).errors,
                       "audio_subcarrier_modulator.polarity = negative on a "
                       "disc with EFM is outside the IEC 60857 Amendment 2 "
                       "§13.5"));
  with_efm.allow_out_of_tolerance = {"audio_subcarrier_modulator.polarity"};
  EXPECT_TRUE(Validate(with_efm).errors.empty());
}

TEST(ProjectValidatorTest, RequiresAnInputHashExactlyWhenTheRunHasTheInput) {
  const std::string hash(64, 'a');
  ProjectConfig config = WithAudio(true);
  config.resolved = ResolvedRecord{.ld_creator_version = "x",
                                   .cvbs_sha256 = hash,
                                   .meta_sha256 = hash,
                                   .rf_sha256 = hash};

  const ProjectDiagnostics missing = Validate(config);
  EXPECT_TRUE(Contains(missing.errors,
                       "resolved.audio_sha256 is required when "
                       "input.audio_pair is set"));
  EXPECT_TRUE(Contains(missing.errors, "resolved.efm_sha256 is required"));
  EXPECT_TRUE(Contains(missing.errors, "resolved.efm_meta_sha256 is required"));

  config.resolved->audio_sha256 = hash;
  config.resolved->efm_sha256 = "short";
  config.resolved->efm_meta_sha256 = hash;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "resolved.efm_sha256 must be 64 lower-case"));

  ProjectConfig video = IdealCav();
  video.resolved = config.resolved;
  EXPECT_TRUE(Contains(Validate(video).errors,
                       "resolved.audio_sha256 needs input.audio_pair"));
}

// PAL parity plan Task 2.6: the standard-dependent keys a project omits take
// the standard's default, and the keys it sets keep their value.
TEST(StandardDefaultsTest, FillsEachOmittedKeyWithTheStandardsDefault) {
  ProjectConfig ntsc = IdealCav();
  ApplyStandardDefaults(VideoStandard::kNtsc, &ntsc);
  EXPECT_EQ(ntsc.group_delay_predistorter.delay_table.back().frequency_mhz,
            4.2);
  EXPECT_EQ(ntsc.video_pre_emphasis.t1_ns, 320.0);
  EXPECT_EQ(ntsc.video_pre_emphasis.t2_ns, 120.0);
  EXPECT_EQ(ntsc.fm_phase_modulator.blanking_hz, 8.1e6);
  EXPECT_EQ(ntsc.fm_phase_modulator.deviation_hz, 1.7e6);
  EXPECT_EQ(ntsc.disc_cutter.aperture_corrector_delay_ns, 33.0);
  EXPECT_EQ(ntsc.playback_mechanics.time_base.sinusoid.hz, 30.0);

  ProjectConfig pal = IdealCav();
  ApplyStandardDefaults(VideoStandard::kPal, &pal);
  const std::vector<GroupDelayPoint>& table =
      pal.group_delay_predistorter.delay_table;
  ASSERT_EQ(table.size(), 6U);
  EXPECT_EQ(table[4].frequency_mhz, 4.43);
  EXPECT_EQ(table[4].delay_ns, -135.0);
  EXPECT_EQ(table[5].frequency_mhz, 4.8);
  EXPECT_EQ(pal.video_pre_emphasis.t1_ns, 400.0);
  EXPECT_EQ(pal.video_pre_emphasis.t2_ns, 100.0);
  EXPECT_EQ(pal.fm_phase_modulator.blanking_hz, 7.1e6);
  EXPECT_EQ(pal.fm_phase_modulator.deviation_hz, 0.8e6);
  EXPECT_EQ(pal.disc_cutter.aperture_corrector_delay_ns, 37.65);
  EXPECT_EQ(pal.playback_mechanics.time_base.sinusoid.hz, 25.0);
}

TEST(StandardDefaultsTest, KeepsTheKeysAProjectSets) {
  ProjectConfig config = IdealCav();
  for (const std::string& path : StandardDependentKeyPaths()) {
    config.specified_keys.insert(path);
  }
  config.video_pre_emphasis.t1_ns = 330.0;
  config.fm_phase_modulator.blanking_hz = 8.12e6;
  config.playback_mechanics.time_base.sinusoid.hz = 12.0;
  ApplyStandardDefaults(VideoStandard::kPal, &config);
  EXPECT_EQ(config.video_pre_emphasis.t1_ns, 330.0);
  EXPECT_EQ(config.fm_phase_modulator.blanking_hz, 8.12e6);
  EXPECT_EQ(config.playback_mechanics.time_base.sinusoid.hz, 12.0);
  EXPECT_EQ(config.group_delay_predistorter.delay_table.back().frequency_mhz,
            4.2);
}

ProjectDiagnostics ValidateAs(VideoStandard standard, ProjectConfig config) {
  ApplyStandardDefaults(standard, &config);
  ProjectDiagnostics diagnostics;
  ValidateProject(&config, standard, &diagnostics);
  return diagnostics;
}

TEST(StandardDefaultsTest, EachStandardsDefaultsPassItsOwnTolerances) {
  const ProjectDiagnostics ntsc = ValidateAs(VideoStandard::kNtsc, IdealCav());
  EXPECT_TRUE(ntsc.errors.empty()) << ntsc.errors.front();
  const ProjectDiagnostics pal = ValidateAs(VideoStandard::kPal, IdealCav());
  EXPECT_TRUE(pal.errors.empty()) << pal.errors.front();
}

// PAL parity plan Task 4.4: PAL analogue audio takes IEC 60856's −26 dB
// and tolerances, and either polarity (IEC 60856 8.2; the IEC 60857
// Amendment 2 13.5 rule has no PAL counterpart).
TEST(StandardDefaultsTest, PalAnalogueAudioTakesTheIec60856Values) {
  ProjectConfig config = WithAudio(false);
  ApplyStandardDefaults(VideoStandard::kPal, &config);
  ProjectDiagnostics diagnostics;
  ValidateProject(&config, VideoStandard::kPal, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty()) << diagnostics.errors.front();
  EXPECT_EQ(config.recording_signal_combiner.analogue_level_db, -26.0);

  ProjectConfig negative = WithAudio(false);
  negative.audio_subcarrier_modulator.polarity = AudioPolarity::kNegative;
  const ProjectDiagnostics accepted = ValidateAs(VideoStandard::kPal, negative);
  EXPECT_TRUE(accepted.errors.empty()) << accepted.errors.front();
  EXPECT_TRUE(accepted.warnings.empty());

  ProjectConfig outside = WithAudio(false);
  outside.audio_pre_emphasis.t1_us = 77.0;
  outside.recording_signal_combiner.analogue_level_db = -27.5;
  const ProjectDiagnostics pal = ValidateAs(VideoStandard::kPal, outside);
  EXPECT_TRUE(Contains(pal.errors,
                       "audio_pre_emphasis.t1_us = 77 is outside the IEC "
                       "60856 §8.3 Figure 5 tolerance 73.5–76.5"));
  EXPECT_TRUE(Contains(pal.errors,
                       "recording_signal_combiner.analogue_level_db = -27.5 "
                       "is outside the IEC 60856 §7.2.2 tolerance -27–-25"));
}

// IEC 60856 Amendment 2 13.4: a PAL disc with EFM records no analogue
// subcarriers. Both inputs on PAL are an error that names both keys and
// the clause, whatever allow_out_of_tolerance lists (S6 note, PAL); NTSC
// keeps both, at −30 dB (IEC 60857 Amendment 2 13.4).
TEST(StandardDefaultsTest, PalRefusesAnalogueAudioWithEfm) {
  const std::string rule =
      "input.audio_pair and input.efm_path are both set, but on a PAL disc "
      "with EFM the analogue audio subcarriers shall not be recorded (IEC "
      "60856 Amendment 2 §13.4); remove one of them";
  for (const std::vector<std::string>& allowed :
       std::vector<std::vector<std::string>>{
           {},
           {"recording_signal_combiner.analogue_level_db"},
           {"recording_signal_combiner.efm_level_db"},
           {"recording_signal_combiner.analogue_level_db",
            "recording_signal_combiner.efm_level_db"}}) {
    ProjectConfig both = WithAudio(true);
    both.allow_out_of_tolerance = allowed;
    // Each listed key out of tolerance, so that its entry is used.
    for (const std::string& key : allowed) {
      if (key == "recording_signal_combiner.analogue_level_db") {
        both.recording_signal_combiner.analogue_level_db = -20.0;
      } else {
        both.recording_signal_combiner.efm_level_db = -20.0;
      }
    }
    const ProjectDiagnostics pal = ValidateAs(VideoStandard::kPal, both);
    EXPECT_TRUE(Contains(pal.errors, rule)) << allowed.size();
    // The rule is the only error: the analogue level has no tolerance to
    // be checked against on a PAL disc with EFM.
    EXPECT_EQ(pal.errors.size(), 1U) << pal.errors.back();
  }

  // Either input alone is accepted on PAL, at its IEC 60856 level.
  ProjectConfig efm_only = IdealCav();
  efm_only.input.efm_path = "/media/in.efm";
  ProjectDiagnostics efm_diagnostics;
  ApplyStandardDefaults(VideoStandard::kPal, &efm_only);
  ValidateProject(&efm_only, VideoStandard::kPal, &efm_diagnostics);
  EXPECT_TRUE(efm_diagnostics.errors.empty()) << efm_diagnostics.errors[0];
  EXPECT_EQ(efm_only.recording_signal_combiner.efm_level_db, -27.0);
  EXPECT_FALSE(efm_only.recording_signal_combiner.analogue_level_db);
  efm_only.recording_signal_combiner.efm_level_db = -28.5;
  const ProjectDiagnostics low = ValidateAs(VideoStandard::kPal, efm_only);
  EXPECT_TRUE(Contains(low.errors,
                       "recording_signal_combiner.efm_level_db = -28.5 is "
                       "outside the IEC 60856 Amendment 2 §13.1.5 tolerance "
                       "-28–-26"));
  EXPECT_TRUE(ValidateAs(VideoStandard::kPal, WithAudio(false)).errors.empty());

  // NTSC with both is still accepted.
  const ProjectDiagnostics ntsc =
      ValidateAs(VideoStandard::kNtsc, WithAudio(true));
  EXPECT_TRUE(ntsc.errors.empty()) << ntsc.errors.front();
}

TEST(StandardDefaultsTest, ToleranceMessagesCiteTheStandard) {
  // NTSC's default is outside the PAL tolerances, and the messages say so
  // under IEC 60856.
  ProjectConfig config = IdealCav();
  config.specified_keys = {"video_pre_emphasis.t1_ns",
                           "fm_phase_modulator.blanking_hz",
                           "group_delay_predistorter.delay_ns"};
  const ProjectDiagnostics pal = ValidateAs(VideoStandard::kPal, config);
  EXPECT_TRUE(Contains(pal.errors,
                       "video_pre_emphasis.t1_ns = 320 is outside the IEC "
                       "60856 §9.2.4 tolerance 392–408"));
  EXPECT_TRUE(Contains(pal.errors,
                       "fm_phase_modulator.blanking_hz = 8100000 is outside "
                       "the IEC 60856 §9.2.2 tolerance 7050000–7150000"));
  EXPECT_TRUE(Contains(pal.errors, "IEC 60856 §9.1.6 Figure 11 tolerance"));
  EXPECT_FALSE(Contains(pal.errors, "IEC 60857"));

  config.video_pre_emphasis.t1_ns = 400.0;
  const ProjectDiagnostics ntsc = ValidateAs(VideoStandard::kNtsc, config);
  EXPECT_TRUE(Contains(ntsc.errors,
                       "video_pre_emphasis.t1_ns = 400 is outside the IEC "
                       "60857 §9.2.4 tolerance 312–328"));
}

TEST(StandardDefaultsTest, RangesDoNotDependOnTheStandard) {
  // The values the model can compute are the same on both standards
  // (project file schema, "Video standard"); only the delay table's
  // frequencies reach further on PAL (Figure 11, 4.8 MHz).
  for (const VideoStandard standard :
       {VideoStandard::kNtsc, VideoStandard::kPal}) {
    ProjectConfig config = IdealCav();
    config.specified_keys = {"video_pre_emphasis.t1_ns",
                             "fm_phase_modulator.deviation_hz"};
    config.video_pre_emphasis.t1_ns = 1500.0;
    config.fm_phase_modulator.deviation_hz = 5e6;
    const ProjectDiagnostics diagnostics = ValidateAs(standard, config);
    EXPECT_TRUE(Contains(diagnostics.errors,
                         "video_pre_emphasis.t1_ns = 1500 is outside the "
                         "range 50–1000"));
    bool deviation_range = false;
    for (const std::string& error : diagnostics.errors) {
      deviation_range =
          deviation_range ||
          (error.find("fm_phase_modulator.deviation_hz") != std::string::npos &&
           error.find("is outside the range") != std::string::npos);
    }
    EXPECT_TRUE(deviation_range);
  }
  ProjectConfig pal_table = IdealCav();
  pal_table.specified_keys = {"group_delay_predistorter.delay_ns"};
  pal_table.group_delay_predistorter.delay_table =
      DefaultGroupDelayTable(VideoStandard::kPal);
  EXPECT_TRUE(Contains(ValidateAs(VideoStandard::kNtsc, pal_table).errors,
                       "ascending within 0.5–4.2 MHz"));
  EXPECT_TRUE(ValidateAs(VideoStandard::kPal, pal_table).errors.empty());
}

TEST(StandardDefaultsTest, TheStandardSetsTheFrameRateOfTheEndRadius) {
  DiscCutterConfig clv;
  clv.format = DiscFormat::kClv;
  clv.start_radius_mm = 55.0;
  clv.track_pitch_um = 1.6667;
  clv.linear_velocity_m_s = 10.1;
  // 25 frames are one second on PAL, 25·1001/30000 s on NTSC.
  const double pal = EndRadiusMm(clv, PalTiming(), 25);
  const double ntsc = EndRadiusMm(clv, NtscTiming(), 30);
  EXPECT_NEAR(pal, ntsc, 1e-3);
  DiscCutterConfig cav = clv;
  cav.format = DiscFormat::kCav;
  cav.linear_velocity_m_s.reset();
  EXPECT_DOUBLE_EQ(EndRadiusMm(cav, PalTiming(), 100),
                   EndRadiusMm(cav, NtscTiming(), 100));
}

// PAL parity plan Tasks 3.2–3.4: IEC 60856's tolerances, each at its edge.

// A PAL ideal CAV project with the keys in `keys` set by the project (so
// that the standard's defaults do not replace them).
ProjectConfig PalCav(std::set<std::string> keys = {}) {
  ProjectConfig config = IdealCav();
  ApplyStandardDefaults(VideoStandard::kPal, &config);
  config.specified_keys = std::move(keys);
  return config;
}

ProjectDiagnostics ValidatePal(ProjectConfig config) {
  ProjectDiagnostics diagnostics;
  ValidateProject(&config, VideoStandard::kPal, &diagnostics);
  return diagnostics;
}

// One case: a value inside the tolerance at its edge, and one just outside.
struct ToleranceEdge {
  std::string path;
  double inside;
  double outside;
  std::string clause;
};

void SetValue(ProjectConfig* config, const std::string& path, double value) {
  if (path == "video_pre_emphasis.t1_ns") {
    config->video_pre_emphasis.t1_ns = value;
  } else if (path == "video_pre_emphasis.t2_ns") {
    config->video_pre_emphasis.t2_ns = value;
  } else if (path == "fm_phase_modulator.blanking_hz") {
    config->fm_phase_modulator.blanking_hz = value;
  } else if (path == "fm_phase_modulator.deviation_hz") {
    config->fm_phase_modulator.deviation_hz = value;
  } else if (path == "disc_cutter.linear_velocity_m_s") {
    config->disc_cutter.format = DiscFormat::kClv;
    config->disc_cutter.linear_velocity_m_s = value;
  }
}

TEST(PalToleranceTest, AcceptsEachValueAtItsEdgeAndRefusesOneBeyondIt) {
  const std::vector<ToleranceEdge> edges = {
      {"video_pre_emphasis.t1_ns", 392.0, 391.9, "IEC 60856 §9.2.4"},
      {"video_pre_emphasis.t1_ns", 408.0, 408.1, "IEC 60856 §9.2.4"},
      {"video_pre_emphasis.t2_ns", 98.0, 97.9, "IEC 60856 §9.2.4"},
      {"video_pre_emphasis.t2_ns", 102.0, 102.1, "IEC 60856 §9.2.4"},
      {"fm_phase_modulator.blanking_hz", 7.05e6, 7.0499e6, "IEC 60856 §9.2.2"},
      {"fm_phase_modulator.blanking_hz", 7.15e6, 7.1501e6, "IEC 60856 §9.2.2"},
      {"fm_phase_modulator.deviation_hz", 0.78e6, 0.7799e6, "IEC 60856 §9.2.3"},
      {"fm_phase_modulator.deviation_hz", 0.82e6, 0.8201e6, "IEC 60856 §9.2.3"},
      {"disc_cutter.linear_velocity_m_s", 8.4, 8.39, "IEC 60856 §4.7.2"},
      {"disc_cutter.linear_velocity_m_s", 9.5, 9.51, "IEC 60856 §4.7.2"},
  };
  for (const ToleranceEdge& edge : edges) {
    ProjectConfig inside = PalCav({edge.path});
    SetValue(&inside, edge.path, edge.inside);
    const ProjectDiagnostics accepted = ValidatePal(inside);
    EXPECT_TRUE(accepted.errors.empty())
        << edge.path << " = " << edge.inside << ": "
        << (accepted.errors.empty() ? "" : accepted.errors.front());

    ProjectConfig outside = PalCav({edge.path});
    SetValue(&outside, edge.path, edge.outside);
    const ProjectDiagnostics refused = ValidatePal(outside);
    EXPECT_TRUE(Contains(refused.errors, edge.clause + " tolerance"))
        << edge.path << " = " << edge.outside;
    outside.allow_out_of_tolerance = {edge.path};
    EXPECT_TRUE(ValidatePal(outside).errors.empty()) << edge.path;
  }
}

TEST(PalToleranceTest, ChecksEachFigureElevenPointAtItsTolerance) {
  // §9.1.6: ±15 ns at 2 and 3 MHz, ±20 ns at 4 and 4.43 MHz, ±50 ns at
  // 4.8 MHz.
  const std::vector<GroupDelayPoint> nominal =
      DefaultGroupDelayTable(VideoStandard::kPal);
  const double tolerance[] = {0.0, 15.0, 15.0, 20.0, 20.0, 50.0};
  for (std::size_t i = 1; i < nominal.size(); ++i) {
    for (const double sign : {-1.0, 1.0}) {
      ProjectConfig config = PalCav({"group_delay_predistorter.delay_ns"});
      config.group_delay_predistorter.delay_table = nominal;
      config.group_delay_predistorter.delay_table[i].delay_ns +=
          sign * tolerance[i];
      EXPECT_TRUE(ValidatePal(config).errors.empty()) << i << " " << sign;
      config.group_delay_predistorter.delay_table[i].delay_ns += sign * 0.1;
      EXPECT_TRUE(Contains(ValidatePal(config).errors,
                           "IEC 60856 §9.1.6 Figure 11 tolerance"))
          << i << " " << sign;
    }
  }
}

ProjectDiagnostics ValidatePalRun(const ProjectConfig& config,
                                  std::int64_t frames) {
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(config, VideoStandard::kPal, frames, &diagnostics);
  return diagnostics;
}

struct EccentricityLimit {
  DiscFormat format;
  std::optional<double> velocity_m_s;
  double radius_mm;
  // The eccentricity at the §4.19.1 limit (S10 note, PAL).
  double limit_um;
};

TEST(PalToleranceTest,
     ChecksEccentricityAgainstTheSection419LimitsAtBothRadii) {
  // S10 note, PAL: each limit passes and is refused 0.1 µm above. One frame
  // at each radius, so both ends of the run are at it.
  const std::vector<EccentricityLimit> limits = {
      {DiscFormat::kCav, std::nullopt, 55.0, 51.84},
      {DiscFormat::kCav, std::nullopt, 144.99, 52.39},
      {DiscFormat::kClv, 8.4, 55.0, 50.40},
      {DiscFormat::kClv, 9.5, 55.0, 68.92},
      {DiscFormat::kClv, 8.4, 144.99, 52.89},
      {DiscFormat::kClv, 9.5, 144.99, 76.51},
  };
  for (const EccentricityLimit& limit : limits) {
    ProjectConfig config = PalCav();
    config.disc_cutter.format = limit.format;
    config.disc_cutter.linear_velocity_m_s = limit.velocity_m_s;
    config.disc_cutter.start_radius_mm = limit.radius_mm;
    config.playback_mechanics.eccentricity_um = limit.limit_um - 0.05;
    const ProjectDiagnostics accepted = ValidatePalRun(config, 1);
    EXPECT_TRUE(accepted.errors.empty())
        << limit.radius_mm << " mm, " << limit.velocity_m_s.value_or(0.0)
        << " m/s: " << (accepted.errors.empty() ? "" : accepted.errors.front());
    config.playback_mechanics.eccentricity_um = limit.limit_um + 0.1;
    EXPECT_TRUE(Contains(ValidatePalRun(config, 1).errors,
                         "IEC 60856 §4.18.1 limit of 160 µm per revolution or "
                         "the §4.19.1 time-base error limit"))
        << limit.radius_mm << " mm, " << limit.velocity_m_s.value_or(0.0)
        << " m/s";
  }
}

TEST(PalToleranceTest, WeightsTimeBaseErrorWithThePalLimitAndCorner) {
  // CAV 55 mm: 12 µs p-p, corner 25 Hz.
  ProjectConfig config = PalCav();
  config.playback_mechanics.time_base.sinusoid.us_pp = 11.9;
  EXPECT_TRUE(ValidatePalRun(config, 1).errors.empty());
  config.playback_mechanics.time_base.sinusoid.us_pp = 12.1;
  // The limit at the run's end, 1.7 µm out: 11.9999 µs.
  EXPECT_TRUE(Contains(ValidatePalRun(config, 1).errors,
                       "IEC 60856 §4.19.1 limit of 11.9998"));
  // 12 dB per octave above 25 Hz: 12.1 µs at 50 Hz weighs 3.03 µs.
  config.playback_mechanics.time_base.sinusoid.hz = 50.0;
  EXPECT_TRUE(ValidatePalRun(config, 1).errors.empty());
  // At 145 mm the limit is 4.6 µs.
  config.disc_cutter.start_radius_mm = 144.99;
  config.playback_mechanics.time_base.sinusoid.hz = 25.0;
  config.playback_mechanics.time_base.sinusoid.us_pp = 4.55;
  EXPECT_TRUE(ValidatePalRun(config, 1).errors.empty());
  config.playback_mechanics.time_base.sinusoid.us_pp = 4.65;
  EXPECT_TRUE(Contains(ValidatePalRun(config, 1).errors,
                       "playback_mechanics.time_base.sinusoid.us_pp = 4.65"));
}

TEST(PalToleranceTest, ChecksTheEndRadiusOfAPalClvSide) {
  // S8 note, PAL: 64 min (96 000 frames) from 55 mm at 1.6667 µm ends at
  // 149.6 mm at 9.5 m/s (refused) and 141.9 mm at 8.4 m/s.
  ProjectConfig config = PalCav();
  config.disc_cutter.format = DiscFormat::kClv;
  config.disc_cutter.linear_velocity_m_s = 9.5;
  EXPECT_NEAR(EndRadiusMm(config.disc_cutter, PalTiming(), 96000), 149.6, 0.05);
  EXPECT_TRUE(Contains(ValidatePalRun(config, 96000).errors,
                       "IEC 60856 §4.12 limit of 145 mm"));
  config.disc_cutter.linear_velocity_m_s = 8.4;
  EXPECT_NEAR(EndRadiusMm(config.disc_cutter, PalTiming(), 96000), 141.9, 0.05);
  EXPECT_TRUE(ValidatePalRun(config, 96000).errors.empty());
}

TEST(PalToleranceTest, RefusesTheApertureCorrectorBelow8point482MetresASecond) {
  // S8 note, PAL: with the 37.65 ns default and the 0.6 µm spot, k ≥ ½ at
  // CLV 8.4 m/s; at 8.5 m/s k = 0.498 and θ = 0.5 lies between k and 1 − k.
  ProjectConfig config = PalCav({"disc_cutter.linear_velocity_m_s"});
  config.disc_cutter.format = DiscFormat::kClv;
  config.disc_cutter.exposure_model = ExposureModel::kGaussianSpot;
  config.disc_cutter.cutting_spot_fwhm_um = 0.6;
  config.disc_cutter.exposure_threshold = 0.5;
  config.disc_cutter.aperture_corrector = ApertureCorrector::kCosine;
  config.disc_cutter.linear_velocity_m_s = 8.4;
  EXPECT_EQ(config.disc_cutter.aperture_corrector_delay_ns, 37.65);
  EXPECT_TRUE(Contains(ValidatePal(config).errors,
                       "disc_cutter.aperture_corrector = cosine: the "
                       "corrector's strength k = "));
  config.disc_cutter.linear_velocity_m_s = 8.5;
  const ProjectDiagnostics accepted = ValidatePal(config);
  EXPECT_TRUE(accepted.errors.empty())
      << (accepted.errors.empty() ? "" : accepted.errors.front());
}

// S9 note, PAL, "Video signal-to-noise ratio": the predicted ratio on the
// ideal PAL disc at noise_cnr_db = 60, with the 7.1 MHz carrier, 800 kHz
// from blanking to white, the Figure 12 de-emphasis and the 5.5 MHz band.
struct SnrCase {
  DiscFormat format;
  double speed_m_s;
  double expected_db;
};

TEST(PalToleranceTest, PredictsThePalVideoSignalToNoiseRatio) {
  ProjectConfig config = PalCav();
  config.disc_replicator.noise_cnr_db = 60.0;
  const std::vector<SnrCase> cases = {
      {DiscFormat::kCav, 2.0 * std::numbers::pi * 25.0 * 0.055, 27.4},
      {DiscFormat::kCav, 2.0 * std::numbers::pi * 25.0 * 0.145, 39.7},
      {DiscFormat::kClv, 8.4, 26.5},
      {DiscFormat::kClv, 9.5, 30.0},
  };
  for (const SnrCase& snr : cases) {
    EXPECT_NEAR(PredictedVideoSnrDb(config, PalTiming(), snr.speed_m_s),
                snr.expected_db, 0.05)
        << snr.speed_m_s << " m/s";
  }
  // One dB of the key is one dB of the ratio.
  const double inner = PredictedVideoSnrDb(config, PalTiming(), 8.6394);
  config.disc_replicator.noise_cnr_db = 50.0;
  EXPECT_NEAR(PredictedVideoSnrDb(config, PalTiming(), 8.6394), inner - 10.0,
              1e-9);
  // The same key and speed is 7.8 dB worse than NTSC's at the same radius
  // (S9 note, PAL): the PAL signal, band, de-emphasis and carrier.
  ProjectConfig ntsc = IdealCav();
  ApplyStandardDefaults(VideoStandard::kNtsc, &ntsc);
  ntsc.disc_replicator.noise_cnr_db = 60.0;
  config.disc_replicator.noise_cnr_db = 60.0;
  EXPECT_NEAR(PredictedVideoSnrDb(ntsc, NtscTiming(), 10.3569) -
                  PredictedVideoSnrDb(config, PalTiming(), 8.6394),
              7.8, 0.05);
}

TEST(PalToleranceTest, AppliesSection1222AtThePalInnerRadius) {
  // A key of 60 dB gives 27.4 dB at CAV 55 mm, below 30 dB; 62.6 dB
  // clears it (S9 note, PAL).
  ProjectConfig config = PalCav();
  config.disc_replicator.noise_cnr_db = 60.0;
  EXPECT_TRUE(Contains(ValidatePalRun(config, 1).errors,
                       "IEC 60856 §12.2.2 minimum of 30 dB"));
  config.disc_replicator.noise_cnr_db = 62.7;
  EXPECT_TRUE(ValidatePalRun(config, 1).errors.empty());
  config.disc_replicator.noise_cnr_db = 62.5;
  EXPECT_FALSE(ValidatePalRun(config, 1).errors.empty());
}

ProjectConfig WithDefects() {
  ProjectConfig config = IdealCav();
  config.disc_replicator.defects.emplace();
  return config;
}

TEST(ProjectValidatorTest, AcceptsTheDefaultDefects) {
  const ProjectDiagnostics diagnostics = Validate(WithDefects());
  EXPECT_TRUE(diagnostics.errors.empty())
      << (diagnostics.errors.empty() ? "" : diagnostics.errors[0]);
}

TEST(ProjectValidatorTest, ChecksEveryDefectKeyWithItsPath) {
  ProjectConfig config = IdealCav();
  DefectsConfig& defects = config.disc_replicator.defects.emplace();
  defects.seed = -1;
  defects.spots.density_per_cm2 = -2.0;
  defects.spots.size_min_um = 60.0;
  defects.spots.aspect_ratio = {.low = 0.9, .high = 0.3};
  defects.spots.depth = {.low = 0.5, .high = 1.5};
  defects.spots.modulation_share = 2.0;
  defects.scratches.angle_deg = {.low = 1.0, .high = 30.0};
  defects.defocused.distance_mm = {.low = 0.2, .high = 2.0};
  const ProjectDiagnostics diagnostics = Validate(config);
  for (const char* fragment :
       {"disc_replicator.defects.seed = -1 must be 0 or more",
        "disc_replicator.defects.spots.density_per_cm2 = -2 is outside the "
        "range 0–10000",
        "disc_replicator.defects.spots.size_min_um = 60 must be below "
        "disc_replicator.defects.spots.size_max_um = 50",
        "disc_replicator.defects.spots.aspect_ratio = [0.9, 0.3] must not "
        "have its low end above its high end",
        "disc_replicator.defects.spots.depth[1] = 1.5 is outside the range "
        "0–1",
        "disc_replicator.defects.spots.modulation_share = 2 is outside",
        "disc_replicator.defects.scratches.angle_deg[0] = 1 is outside the "
        "range 5–90",
        "disc_replicator.defects.defocused.distance_mm[1] = 2 is outside the "
        "range 0–1.225"}) {
    EXPECT_TRUE(Contains(diagnostics.errors, fragment)) << fragment;
  }
}

// D4: the largest defect's chord over the slowest track speed, against
// §12.2.1's 100 µs, unless the key is allowed.
TEST(ProjectValidatorTest, BoundsTheLongestDropoutBySection1221) {
  ProjectConfig config = IdealCav();
  DefectsConfig& defects = config.disc_replicator.defects.emplace();
  defects.defocused.density_per_cm2 = 1.0;
  defects.defocused.diameter_um = {.low = 130.0, .high = 2000.0};
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(config, VideoStandard::kNtsc, 10, &diagnostics);
  // (2000 µm + 2 × 326.2 µm footprint) / 10.358 m/s = 256.1 µs.
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "disc_replicator.defects.defocused.diameter_um: the "
                       "longest dropout a defocused defect can cause, 256.1 "
                       "µs at 10.36 m/s, is outside the IEC 60857 §12.2.1 "
                       "limit of 100 µs"))
      << (diagnostics.errors.empty() ? "" : diagnostics.errors[0]);

  config.allow_out_of_tolerance = {
      "disc_replicator.defects.defocused.diameter_um"};
  diagnostics = {};
  ValidateAgainstInput(config, VideoStandard::kNtsc, 10, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty());

  // The defaults stay within the bound: 50 µm spots at 10.36 m/s.
  diagnostics = {};
  ValidateAgainstInput(WithDefects(), VideoStandard::kNtsc, 10, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty());
}

TEST(ProjectValidatorTest, ResolvedDropoutHashGoesWithTheDefects) {
  ProjectConfig config = WithDefects();
  config.resolved = ResolvedRecord{.ld_creator_version = "1",
                                   .cvbs_sha256 = std::string(64, 'a'),
                                   .meta_sha256 = std::string(64, 'b'),
                                   .rf_sha256 = std::string(64, 'c')};
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "resolved.dropouts_sha256 is required when "
                       "disc_replicator.defects is set"));
  config.resolved->dropouts_sha256 = std::string(64, 'd');
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(TimeBaseSpectrumValidationTest, PalHarmonicUsesThePalLimit) {
  // PAL CAV 55 mm: 12 µs, corner 25 Hz, rotation 25 Hz.
  ProjectConfig config = PalCav();
  config.playback_mechanics.time_base.rotation_harmonics = {
      {.order = 1, .us_pp = 11.9}};
  EXPECT_TRUE(ValidatePalRun(config, 1).errors.empty());
  config.playback_mechanics.time_base.rotation_harmonics[0].us_pp = 12.1;
  EXPECT_TRUE(Contains(ValidatePalRun(config, 1).errors,
                       "IEC 60856 §4.19.1 limit of 11.9998"));
}

// The S10 playback of a CAV run: `field_count` fields from `start_frame`.
ProjectConfig WithPlayback(std::int64_t start_frame, std::int64_t field_count,
                           std::vector<TrackJumpConfig> jumps = {}) {
  ProjectConfig config = IdealCav();
  config.playback_mechanics.playback =
      PlaybackConfig{.start_frame = start_frame,
                     .field_count = field_count,
                     .jumps = std::move(jumps)};
  return config;
}

TrackJumpConfig CommandedJump(std::int64_t field, std::int64_t tracks,
                              std::int64_t repeat = 0,
                              std::int64_t every_fields = 0) {
  return {.kind = TrackJumpKind::kCommanded,
          .field = field,
          .tracks = tracks,
          .repeat = repeat,
          .every_fields = every_fields};
}

TEST(ProjectValidatorTest, AcceptsAStillFramePlayback) {
  const ProjectDiagnostics diagnostics =
      Validate(WithPlayback(2, 6, {CommandedJump(2, -1, 1, 2)}));
  EXPECT_TRUE(diagnostics.errors.empty());
}

TEST(ProjectValidatorTest, ChecksThePlaybacksStartAndLength) {
  ProjectConfig config = IdealCav();
  config.playback_mechanics.playback = PlaybackConfig{
      .start_frame = -1, .start_field = 3, .start_offset_us = 20000.0};
  const ProjectDiagnostics diagnostics = Validate(config);
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "playback.field_count = 0 must be at least 1"));
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "playback.start_frame = -1 must be 0 or more"));
  EXPECT_TRUE(
      Contains(diagnostics.errors, "playback.start_field = 3 must be 1 or 2"));
  EXPECT_TRUE(
      Contains(diagnostics.errors, "less than a field period, 16683.33"));
}

TEST(ProjectValidatorTest, ChecksEachJumpFallsInsideThePlayback) {
  EXPECT_TRUE(
      Contains(Validate(WithPlayback(0, 4, {CommandedJump(0, 1)})).errors,
               "jumps[0] (field 0, with its repeats) must fall after "
               "the playback's start"));
  EXPECT_TRUE(
      Contains(Validate(WithPlayback(0, 4, {CommandedJump(1, 1, 3, 1)})).errors,
               "jumps[0] (field 1, with its repeats) must fall after"));
  EXPECT_TRUE(
      Contains(Validate(WithPlayback(0, 4, {CommandedJump(1, 1, 2, 0)})).errors,
               "jumps[0].every_fields = 0 must be at least 1"));
  EXPECT_TRUE(
      Contains(Validate(WithPlayback(0, 4,
                                     {{.kind = TrackJumpKind::kUnintended,
                                       .time_s = 0.01,
                                       .tracks = 1,
                                       .repeat = 1}}))
                   .errors,
               "jumps[0].every_s = 0 must be more than 0"));
}

TEST(ProjectValidatorTest, RefusesCommandedJumpsOnClv) {
  ProjectConfig config = WithPlayback(0, 8, {CommandedJump(2, -1)});
  config.disc_cutter.format = DiscFormat::kClv;
  config.disc_cutter.linear_velocity_m_s = 10.1;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "jumps[0] is a commanded jump on a CLV disc"));
  config.playback_mechanics.playback = PlaybackConfig{
      .field_count = 8,
      .jumps = {
          {.kind = TrackJumpKind::kUnintended, .time_s = 0.05, .tracks = -1}}};
  EXPECT_TRUE(Validate(config).errors.empty());
}

TEST(ProjectValidatorTest, RefusesThePlaybackWithTheInverseEqualiser) {
  ProjectConfig config = WithPlayback(0, 4);
  config.player_front_end.mtf_equaliser = MtfEqualiser::kInverse;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "cannot be combined with playback_mechanics.playback"));
}

TEST(ProjectValidatorTest, ChecksThePlaybackReadsTheRunsRecord) {
  ProjectDiagnostics diagnostics;
  // Frames 8–12 of a 10-frame run.
  ValidateAgainstInput(WithPlayback(8, 10), VideoStandard::kNtsc, 10,
                       &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors, "beyond the run's 10 frames"));
  // Back past the record's start.
  diagnostics = {};
  ValidateAgainstInput(WithPlayback(0, 4, {CommandedJump(2, -2)}),
                       VideoStandard::kNtsc, 10, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors, "beyond the run's 10 frames"));
  diagnostics = {};
  ValidateAgainstInput(WithPlayback(2, 4, {CommandedJump(2, -2)}),
                       VideoStandard::kNtsc, 10, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty());
}

TEST(ProjectValidatorTest, BoundsTheEdgesHeldForReadsBack) {
  // Reverse at ×1 over 300 frames holds about 10 s of recording, some
  // 4.7 GB of pit edges; over 100 frames, a third of that.
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(WithPlayback(400, 600, {CommandedJump(2, -2, 298, 2)}),
                       VideoStandard::kNtsc, 500, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors, "more than the limit of 4000 MB"));
  diagnostics = {};
  ValidateAgainstInput(WithPlayback(200, 200, {CommandedJump(2, -2, 98, 2)}),
                       VideoStandard::kNtsc, 500, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty());
}

TEST(ProjectValidatorTest, ChecksPlayedTapsAgainstThePlayback) {
  ProjectConfig config = WithPlayback(0, 4);
  config.taps = {
      {.stage = "rf_capture", .path = "/t", .first_frame = 1, .frame_count = 2},
      {.stage = "disc_cutter",
       .path = "/u",
       .first_frame = 5,
       .frame_count = 2}};
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(config, VideoStandard::kNtsc, 10, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors,
                       "diagnostics.taps[0] frames 1–2 are beyond the "
                       "playback's 2 frames"));
  EXPECT_EQ(diagnostics.errors.size(), 1U);
}

// A playback of eight fields that moves the spot off the track, with the
// pit geometry and recorded neighbours it needs.
ProjectConfig WithLossOfTracking(PlaybackConfig playback) {
  ProjectConfig config = IdealCav();
  playback.field_count = 8;
  config.playback_mechanics.playback = std::move(playback);
  config.disc_replicator.pit_width_um = 0.6;
  config.optical_readout.adjacent_tracks = AdjacentTracks::kRecorded;
  return config;
}

ProjectConfig WithLossOfTracking(std::vector<TrackJumpConfig> jumps,
                                 std::vector<OpenLoopConfig> open_loop = {}) {
  return WithLossOfTracking(PlaybackConfig{.jumps = std::move(jumps),
                                           .open_loop = std::move(open_loop)});
}

TrackJumpConfig CrossingJump(std::int64_t field, double crossing_us,
                             double residual_um = 0.0) {
  return {.kind = TrackJumpKind::kCommanded,
          .field = field,
          .tracks = -1,
          .crossing_us = crossing_us,
          .residual_um = residual_um};
}

TEST(ArtefactValidationTest, SpursAreWithinTheCaptureBandAndLevelRange) {
  ProjectConfig config = IdealCav();
  config.player_front_end.spurs = {{.frequency_hz = 8.468e6, .level_db = -49}};
  config.rf_capture.spurs = {{.frequency_hz = 10e6, .level_db = -68}};
  const ProjectDiagnostics valid = Validate(config);
  EXPECT_TRUE(valid.errors.empty())
      << (valid.errors.empty() ? "" : valid.errors[0]);
  config.player_front_end.spurs[0].frequency_hz = 25e6;
  config.rf_capture.spurs[0].level_db = 0.0;
  const ProjectDiagnostics invalid = Validate(config);
  EXPECT_TRUE(
      Contains(invalid.errors, "player_front_end.spurs[0].frequency_hz"));
  EXPECT_TRUE(Contains(invalid.errors, "rf_capture.spurs[0].level_db"));
}

TEST(ArtefactValidationTest, RotKeysAndTheirLocalKeyAreInRange) {
  ProjectConfig config = IdealCav();
  config.disc_replicator.pit_width_um = 0.5;
  config.disc_replicator.defects = DefectsConfig{};
  config.disc_replicator.defects->rot = RotDefectsConfig{};
  const ProjectDiagnostics valid = Validate(config);
  EXPECT_TRUE(valid.errors.empty())
      << (valid.errors.empty() ? "" : valid.errors[0]);
  config.disc_replicator.defects->rot->coverage = 1.5;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "disc_replicator.defects.rot.coverage"));
  // 30 dB at 55 mm falling 0.2 dB/mm is 12 dB at 145 mm: below 20 dB.
  config.disc_replicator.defects->rot =
      RotDefectsConfig{.cnr_db = 30.0, .cnr_db_per_mm = -0.2};
  EXPECT_TRUE(Contains(Validate(config).errors, "the local key at 145 mm"));
  // A negative loss, and one falling below 0 by 145 mm.
  config.disc_replicator.defects->rot = RotDefectsConfig{.loss_db = -1.0};
  EXPECT_TRUE(
      Contains(Validate(config).errors, "disc_replicator.defects.rot.loss_db"));
  config.disc_replicator.defects->rot =
      RotDefectsConfig{.loss_db = 2.0, .loss_db_per_mm = -0.05};
  EXPECT_TRUE(Contains(Validate(config).errors, "the loss at 145 mm"));
  // Rot is noise: not with the diagnostic equaliser.
  config.disc_replicator.defects->rot = RotDefectsConfig{};
  config.disc_replicator.pit_width_um.reset();
  config.player_front_end.mtf_equaliser = MtfEqualiser::kInverse;
  EXPECT_TRUE(Contains(Validate(config).errors, "disc_replicator.defects.rot"));
}

TEST(LossOfTrackingValidationTest, AcceptsACrossingWithinTheFieldBlanking) {
  const ProjectDiagnostics diagnostics =
      Validate(WithLossOfTracking({CrossingJump(3, 1200.0, 0.2)}));
  EXPECT_TRUE(diagnostics.errors.empty())
      << (diagnostics.errors.empty() ? "" : diagnostics.errors[0]);
}

TEST(LossOfTrackingValidationTest, NeedsTheRecordedNeighbours) {
  ProjectConfig config = WithLossOfTracking({CrossingJump(3, 600.0)});
  config.optical_readout.adjacent_tracks = AdjacentTracks::kBlank;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "optical_readout.adjacent_tracks = recorded"));
  config = WithLossOfTracking({CrossingJump(3, 600.0)});
  config.disc_replicator.pit_width_um.reset();
  EXPECT_TRUE(
      Contains(Validate(config).errors, "needs disc_replicator.pit_width_um"));
}

TEST(LossOfTrackingValidationTest, CommandedCrossingFitsTheFieldBlanking) {
  // NTSC: 20H + 1.5 µs = 1272.61 µs.
  EXPECT_TRUE(
      Contains(Validate(WithLossOfTracking({CrossingJump(3, 1300.0)})).errors,
               "longer than the field-blanking interval, 1272.61"));
  // A commanded jump of many tracks may take longer: the captures' searches
  // cross 20 tracks in about 2.4 ms.
  TrackJumpConfig search = CrossingJump(3, 2400.0);
  search.tracks = -20;
  const ProjectDiagnostics long_jump = Validate(WithLossOfTracking({search}));
  EXPECT_TRUE(long_jump.errors.empty())
      << (long_jump.errors.empty() ? "" : long_jump.errors[0]);
  // An unintended jump may take longer.
  EXPECT_TRUE(Validate(WithLossOfTracking({{.kind = TrackJumpKind::kUnintended,
                                            .time_s = 0.05,
                                            .tracks = 1,
                                            .crossing_us = 1300.0}}))
                  .errors.empty());
}

TEST(LossOfTrackingValidationTest, ResidualIsWithinHalfThePitch) {
  EXPECT_TRUE(Contains(
      Validate(WithLossOfTracking({CrossingJump(3, 600.0, 0.9)})).errors,
      "more than half the track pitch, 0.83335"));
  EXPECT_TRUE(Contains(
      Validate(WithLossOfTracking({CrossingJump(3, 600.0, 1.5)})).errors,
      "jumps[0].residual_um"));
}

TEST(LossOfTrackingValidationTest, EventsMustNotOverlapOrOutlastThePlayback) {
  // Eight NTSC fields: 133.47 ms.
  EXPECT_TRUE(Contains(
      Validate(WithLossOfTracking({{.kind = TrackJumpKind::kUnintended,
                                    .time_s = 0.1,
                                    .tracks = 1}},
                                  {{.time_s = 0.05, .duration_ms = 60.0}}))
          .errors,
      "a jump at 0.1 s starts before an open loop at 0.05 s has finished"));
  EXPECT_TRUE(Contains(
      Validate(WithLossOfTracking({}, {{.time_s = 0.1, .duration_ms = 40.0}}))
          .errors,
      "beyond the playback's end"));
  EXPECT_TRUE(
      Validate(WithLossOfTracking({}, {{.time_s = 0.05, .duration_ms = 40.0}}))
          .errors.empty());
}

TEST(LossOfTrackingValidationTest, ChecksTheStartUpAndTheServo) {
  StartUpConfig start{.speed_fraction = 0.3,
                      .focus_start_um = 8.0,
                      .focus_rate_um_per_ms = 2.0,
                      .run_up_ms = 50.0};
  EXPECT_TRUE(Validate(WithLossOfTracking(PlaybackConfig{.start_up = start}))
                  .errors.empty());
  start.speed_fraction = 1.0;
  start.focus_rate_um_per_ms = 0.0;
  const ProjectDiagnostics diagnostics = Validate(WithLossOfTracking(
      PlaybackConfig{.start_up = start, .tracking_servo = {.damping = 1.0}}));
  EXPECT_TRUE(Contains(diagnostics.errors, "start_up.speed_fraction"));
  EXPECT_TRUE(Contains(diagnostics.errors, "start_up.focus_rate_um_per_ms"));
  EXPECT_TRUE(Contains(diagnostics.errors, "tracking_servo.damping"));
  // A start-up longer than the playback.
  EXPECT_TRUE(
      Contains(Validate(WithLossOfTracking(PlaybackConfig{
                            .start_up = StartUpConfig{.speed_fraction = 0.3,
                                                      .run_up_ms = 200.0}}))
                   .errors,
               "the start-up at 0 s lasts until 0.2 s"));
  // The focus path ends at the static focus error: within the limit, here
  // 2p/tan(asin(0.5/1.525)) = 9.61 µm.
  ProjectConfig config = WithLossOfTracking(
      PlaybackConfig{.start_up = StartUpConfig{.speed_fraction = 0.3,
                                               .focus_start_um = -4.0,
                                               .focus_rate_um_per_ms = 2.0,
                                               .run_up_ms = 50.0}});
  config.optical_readout.numerical_aperture = 0.5;
  config.allow_out_of_tolerance = {"optical_readout.numerical_aperture"};
  config.playback_mechanics.focus_error_um = 9.5;
  EXPECT_FALSE(
      Contains(Validate(config).errors, "within the readout's focus limit"));
  config.playback_mechanics.focus_error_um = 9.7;
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "within the readout's focus limit, 9.6"));
}

TEST(LossOfTrackingValidationTest, ResolvedDropoutHashGoesWithANoSignalSpan) {
  // 12 µm out of focus: beyond the 10 µm limit, so the run writes the
  // dropout truth.
  ProjectConfig config = WithLossOfTracking(
      PlaybackConfig{.start_up = StartUpConfig{.speed_fraction = 0.3,
                                               .focus_start_um = 12.0,
                                               .focus_rate_um_per_ms = 4.0,
                                               .run_up_ms = 20.0}});
  EXPECT_TRUE(HasNoSignalSpan(config));
  config.resolved = ResolvedRecord{.ld_creator_version = "1",
                                   .cvbs_sha256 = std::string(64, 'a'),
                                   .meta_sha256 = std::string(64, 'b'),
                                   .rf_sha256 = std::string(64, 'c')};
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "resolved.dropouts_sha256 is required when "
                       "playback_mechanics.playback.start_up"));
  config.resolved->dropouts_sha256 = std::string(64, 'd');
  EXPECT_TRUE(Validate(config).errors.empty());
  // Within the limit: no span, and no hash.
  const ResolvedRecord record = *config.resolved;
  config = WithLossOfTracking(
      PlaybackConfig{.start_up = StartUpConfig{.speed_fraction = 0.3,
                                               .focus_start_um = 8.0,
                                               .focus_rate_um_per_ms = 4.0,
                                               .run_up_ms = 20.0}});
  config.resolved = record;
  EXPECT_FALSE(HasNoSignalSpan(config));
  EXPECT_TRUE(Contains(Validate(config).errors,
                       "resolved.dropouts_sha256 needs "
                       "disc_replicator.defects"));
}

TEST(ProjectValidatorTest, ChecksTheProgrammeArea) {
  ProjectConfig config = IdealCav();
  config.disc_cutter.start_radius_mm = 50.0;
  // 3000 frames of lead-in at 1.6667 µm reach 55.0 mm; 1301 frames of
  // lead-out are 2.17 mm.
  config.disc_cutter.first_programme_frame = 3000;
  config.disc_cutter.last_programme_frame = 2999 + 100;
  ProjectDiagnostics diagnostics;
  ValidateAgainstInput(config, VideoStandard::kNtsc, 4400, &diagnostics);
  EXPECT_TRUE(diagnostics.errors.empty());

  config.disc_cutter.first_programme_frame = 100;
  config.disc_cutter.last_programme_frame = 4000;
  diagnostics = {};
  ValidateAgainstInput(config, VideoStandard::kNtsc, 4400, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors, "§4.11 limit of 55 mm"));
  EXPECT_TRUE(Contains(diagnostics.errors, "§4.14 minimum of 2 mm"));

  config.disc_cutter.first_programme_frame = 4000;
  config.disc_cutter.last_programme_frame = 3000;
  diagnostics = {};
  ValidateAgainstInput(config, VideoStandard::kNtsc, 4400, &diagnostics);
  EXPECT_TRUE(Contains(diagnostics.errors, "the first at or before the last"));
}

}  // namespace
}  // namespace ld_creator
