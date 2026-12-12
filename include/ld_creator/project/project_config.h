/*
 * File:        project_config.h
 * Module:      project
 * Purpose:     Typed configuration of a run, one struct per project block
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ld_creator/standards/iec_60857.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// Defaults are the ideal settings from the parameter register
// (docs-tech/user/disc-model/parameter-register.md); the register row is
// named on each.

// `project` block. None of these affects the output.
struct ProjectIdentity {
  std::string name;
  std::string version;
  std::string description;
};

// `input` block (S1).
struct InputConfig {
  // Register S1.video_path. Resolved to an absolute path by the loader.
  std::string video_path;
  // Register S1.first_frame.
  std::int64_t first_frame = 0;
  // Register S1.frame_count: unset means every frame from first_frame.
  std::optional<std::int64_t> frame_count;
  // Register A1.audio_pair: the channel pair recorded on the analogue
  // subcarriers. Unset means no analogue audio.
  std::optional<std::int64_t> audio_pair;
  // Register E1.efm_path: the .efm t-value file. Unset means no EFM.
  // Resolved to an absolute path by the loader.
  std::optional<std::string> efm_path;
};

// Which channels share a CX control path (IEC 60857-1986 Appendix B,
// Figures B2 and B3; register A2.mode).
enum class AudioCompressorMode {
  // Figure B2: one control path fed by both channels drives both VCAs.
  kStereo,
  // Figure B3: each channel has its own control path.
  kBilingual,
};

// `audio_compressor` block (A2): the optional CX compression of
// IEC 60857-1986 8.4 and Appendix B.
struct AudioCompressorConfig {
  // Register A2.enabled. IEC 60857-1986 8.4: compression is the programme
  // maker's option, so off is the default.
  bool enabled = false;
  // Register A2.mode.
  AudioCompressorMode mode = AudioCompressorMode::kStereo;
};

// `audio_pre_emphasis` block (A3).
struct AudioPreEmphasisConfig {
  // Register A3.t1.
  double t1_us = iec60857::kAudioPreEmphasisT1Us;
};

// Which way a sample moves the subcarrier frequency (register A4.polarity).
enum class AudioPolarity {
  // IEC 60857-1986 8.2: a higher sample gives a higher frequency.
  kPositive,
  kNegative,
};

// `audio_subcarrier_modulator` block (A4).
struct AudioSubcarrierModulatorConfig {
  // Register A4.deviation.
  double deviation_khz_at_full_scale = iec60857::kAudioDeviationAtFullScaleKhz;
  // Register A4.polarity.
  AudioPolarity polarity = AudioPolarity::kPositive;
};

// `efm_signal_shaper` block (E2).
struct EfmSignalShaperConfig {
  // Register E2.hp_t1.
  double high_pass_t1_us = iec60857::kEfmHighPassT1Us;
  // Register E2.pe_t2.
  double pre_emphasis_t2_us = iec60857::kEfmPreEmphasisT2Us;
  // Register E2.pe_t3.
  double pre_emphasis_t3_ns = iec60857::kEfmPreEmphasisT3Ns;
  // Register E2.lp_cutoff: the Figure 23 network scaled in frequency so that
  // the point the nominal network puts at −3 dB (1.75 MHz) falls here.
  double low_pass_cutoff_mhz = iec60857::kEfmLowPassCutoffMhz;
};

// `recording_signal_combiner` block (S6).
struct RecordingSignalCombinerConfig {
  // Register S6.analogue_level. Unset in a parsed project means the
  // default, which validation fills in when the run has analogue audio:
  // −30 dB with EFM, −26 dB without (decision 4).
  std::optional<double> analogue_level_db;
  // Register S6.efm_level.
  double efm_level_db = iec60857::kEfmLevelDb;
};

// One point of the §9.1.7 delay table: frequency in MHz, delay in ns
// relative to 0.5 MHz.
struct GroupDelayPoint {
  double frequency_mhz = 0.0;
  double delay_ns = 0.0;

  bool operator==(const GroupDelayPoint&) const = default;
};

// IEC 60857-1986 9.1.7, Figure 8 (Amendment 2): group-delay pre-distortion
// table, relative to 0.5 MHz (register S3.delay_points).
inline constexpr std::array<GroupDelayPoint, 6> kIecGroupDelayTable = {{
    {.frequency_mhz = 0.5, .delay_ns = 0.0},
    {.frequency_mhz = 2.0, .delay_ns = -15.0},
    {.frequency_mhz = 3.0, .delay_ns = -45.0},
    {.frequency_mhz = 3.58, .delay_ns = -80.0},
    {.frequency_mhz = 4.0, .delay_ns = -135.0},
    {.frequency_mhz = 4.2, .delay_ns = -200.0},
}};

// IEC 60856-1986 9.1.6, Figure 11: the PAL table, relative to 0.5 MHz
// (register S3.delay_points (PAL)).
inline constexpr std::array<GroupDelayPoint, 6> kIec60856GroupDelayTable = {{
    {.frequency_mhz = 0.5, .delay_ns = 0.0},
    {.frequency_mhz = 2.0, .delay_ns = -10.0},
    {.frequency_mhz = 3.0, .delay_ns = -35.0},
    {.frequency_mhz = 4.0, .delay_ns = -85.0},
    {.frequency_mhz = 4.43, .delay_ns = -135.0},
    {.frequency_mhz = 4.8, .delay_ns = -200.0},
}};

// The standard's table: Figure 8 of IEC 60857 or Figure 11 of IEC 60856.
inline std::vector<GroupDelayPoint> DefaultGroupDelayTable(
    VideoStandard standard) {
  if (standard == VideoStandard::kPal) {
    return {kIec60856GroupDelayTable.begin(), kIec60856GroupDelayTable.end()};
  }
  return {kIecGroupDelayTable.begin(), kIecGroupDelayTable.end()};
}

// `group_delay_predistorter` block (S3).
struct GroupDelayPredistorterConfig {
  // Register S3.enabled: IEC 60857-1986 9.1.7 and IEC 60856-1986 9.1.6
  // "shall".
  bool enabled = true;
  // Register S3.delay_points. NTSC's until the standard is known
  // (ApplyStandardDefaults).
  std::vector<GroupDelayPoint> delay_table =
      DefaultGroupDelayTable(VideoStandard::kNtsc);
};

// `video_pre_emphasis` block (S4).
struct VideoPreEmphasisConfig {
  // IEC 60857-1986 9.2.4, Figure 9: zero time constant (register S4.t1).
  double t1_ns = iec60857::kPreEmphasisT1Ns;
  // IEC 60857-1986 9.2.4, Figure 9: pole time constant (register S4.t2).
  double t2_ns = iec60857::kPreEmphasisT2Ns;
};

// `fm_phase_modulator` block (S5).
struct FmPhaseModulatorConfig {
  // IEC 60857-1986 9.2.2: carrier at blanking (register
  // S5.blanking_frequency).
  double blanking_hz = iec60857::kBlankingCarrierHz;
  // IEC 60857-1986 9.2.3: sync tip to white deviation (register
  // S5.deviation).
  double deviation_hz = iec60857::kSyncToWhiteDeviationHz;
  // Register S5.initial_phase (declared).
  double initial_phase_rad = 0.0;
};

enum class DiscFormat { kCav, kClv };

// BBC RD 1986/01 3.6: effective cutting spot about 0.6 µm, read as the
// Gaussian's full width at half maximum (register S8.cutting_spot).
inline constexpr double kBbcCuttingSpotFwhmUm = 0.6;
// US 4,456,914: half the peak exposure equals the resist threshold
// (register S8.exposure_threshold).
inline constexpr double kHalfPeakExposureThreshold = 0.5;

// How the cut edge follows from the laser's on/off signal (S8 note, "Edge
// profile"; register S8.edge_profile).
enum class ExposureModel {
  // Ideal: each recorded edge is a perfect step at its position.
  kPerfectStep,
  // The pit is where the exposure of a Gaussian cutting spot exceeds the
  // resist threshold (plan Task 8.2).
  kGaussianSpot,
};

// US 4,616,356: "a delay line having a period of approximately 33 ns" for
// an NTSC video carrier of about 8 MHz (register S8.corrector_delay).
inline constexpr double kOdcCorrectorDelayNs = 33.0;
// The PAL corrector delay, 33 ns × 8.1/7.1 = 37.65 ns: the same phase at
// the 7.1 MHz blanking carrier (register S8.corrector_delay (PAL); PAL
// parity plan Task 1.5, decision 4, declared).
inline constexpr double kPalCorrectorDelayNs = 37.65;

// The recorder's aperture corrector (S8 note, "Aperture corrector";
// register S8.aperture_corrector).
enum class ApertureCorrector {
  // Ideal: the laser drive is the recorded on/off signal.
  kNone,
  // US 4,616,356: a linear-phase cosine equaliser on the laser drive whose
  // gain is the inverse of the cutting spot's MTF at the track speed.
  kCosine,
};

// `disc_cutter` block (S8). Required: the standard gives ranges, not
// nominal values (register S8.format, S8.start_radius, S8.track_pitch).
struct DiscCutterConfig {
  DiscFormat format = DiscFormat::kCav;
  double start_radius_mm = 0.0;
  double track_pitch_um = 0.0;
  // Register S8.linear_velocity: set for CLV only.
  std::optional<double> linear_velocity_m_s;
  // Register S8.edge_profile.
  ExposureModel exposure_model = ExposureModel::kPerfectStep;
  // Register S8.cutting_spot. Used with kGaussianSpot only.
  double cutting_spot_fwhm_um = kBbcCuttingSpotFwhmUm;
  // Register S8.exposure_threshold. Used with kGaussianSpot only.
  double exposure_threshold = kHalfPeakExposureThreshold;
  // Register S8.aperture_corrector. Used with kGaussianSpot only.
  ApertureCorrector aperture_corrector = ApertureCorrector::kNone;
  // Register S8.corrector_delay: τ of the cosine equaliser.
  double aperture_corrector_delay_ns = kOdcCorrectorDelayNs;
  // Register S8.programme_area: the input's first and last programme
  // frames (counted from input.first_frame). The frames before the first
  // are lead-in and those after the last are lead-out (IEC 60857-1986 and
  // IEC 60856-1986 4.9–4.14). Absent, every frame is programme.
  std::optional<std::int64_t> first_programme_frame;
  std::optional<std::int64_t> last_programme_frame;
};

// Defaults of the defect keys (S9 note, "Disc defects"; HLD open-points
// plan Task 1.2). From the survey of the captures (HLD open-points plan
// Task 1.1): the median disc's spot density; b of the exponential law on
// the Dragon's Lair and Thayer's Quest copies; one pit length and the
// largest spots measured (99th percentile 26 µm); the across/along ratio
// that leaves 70 % of spots on one track; the depths measured, censored
// below 0.75; the defocused defects' 10th–90th percentile diameters and
// distances from the information layer.
inline constexpr double kDefaultSpotDensityPerCm2 = 10.0;
inline constexpr double kDefaultSpotSizeBPerUm = 0.25;
inline constexpr double kDefaultSpotSizeMinUm = 1.0;
inline constexpr double kDefaultSpotSizeMaxUm = 50.0;
inline constexpr double kDefaultSpotAspectLow = 0.3;
inline constexpr double kDefaultDefectDepthLow = 0.75;
inline constexpr double kDefaultDefocusedDiameterLowUm = 130.0;
inline constexpr double kDefaultDefocusedDiameterHighUm = 680.0;
inline constexpr double kDefaultDefocusedDistanceLowMm = 0.2;
inline constexpr double kDefaultDefocusedDistanceHighMm = 1.2;
// Scratches: none in the captures, so the ranges are declared: strips
// 0.5–5 mm long and 2–20 µm wide, 10–60° to the track.
inline constexpr double kDefaultScratchLengthLowMm = 0.5;
inline constexpr double kDefaultScratchLengthHighMm = 5.0;
inline constexpr double kDefaultScratchWidthLowUm = 2.0;
inline constexpr double kDefaultScratchWidthHighUm = 20.0;
inline constexpr double kDefaultScratchAngleLowDeg = 10.0;
inline constexpr double kDefaultScratchAngleHighDeg = 60.0;

// A closed range [low, high] of a defect key, drawn uniformly per defect.
struct DefectRange {
  double low = 0.0;
  double high = 0.0;

  bool operator==(const DefectRange&) const = default;
};

// The size law of the spots' length along the track (S9 note, "Disc
// defects"; Isailović's three laws, register S9.defect_spot_size_law).
enum class DefectSizeLaw {
  // a·e^(−b·x).
  kExponential,
  // a/x².
  kInverseSquare,
  // a·e^(−b·√x).
  kExpSqrt,
};

// `disc_replicator.defects.spots` (register S9.defect_spot_*): in-focus
// defects at the information layer, ellipses with the long axis along the
// track. Defaults from the survey of the captures (S9 note).
struct SpotDefectsConfig {
  double density_per_cm2 = kDefaultSpotDensityPerCm2;
  DefectSizeLaw size_law = DefectSizeLaw::kExponential;
  // b of the law, per µm (exponential) or per √µm (exp_sqrt); unused by
  // inverse_square.
  double size_b_per_um = kDefaultSpotSizeBPerUm;
  double size_min_um = kDefaultSpotSizeMinUm;
  double size_max_um = kDefaultSpotSizeMaxUm;
  // Width across the track over length along it.
  DefectRange aspect_ratio{.low = kDefaultSpotAspectLow, .high = 1.0};
  DefectRange depth{.low = kDefaultDefectDepthLow, .high = 1.0};
  // The probability that a defect is a modulation loss (its pits not
  // replicated) rather than a reflectivity loss (register
  // S9.defect_modulation_share).
  double modulation_share = 0.0;
};

// `disc_replicator.defects.scratches` (register S9.defect_scratches):
// strips at an angle to the track.
struct ScratchDefectsConfig {
  // The mean count over the side's programme area, 55–145 mm.
  double count_per_side = 0.0;
  DefectRange length_mm{.low = kDefaultScratchLengthLowMm,
                        .high = kDefaultScratchLengthHighMm};
  DefectRange width_um{.low = kDefaultScratchWidthLowUm,
                       .high = kDefaultScratchWidthHighUm};
  DefectRange angle_deg{.low = kDefaultScratchAngleLowDeg,
                        .high = kDefaultScratchAngleHighDeg};
  DefectRange depth{.low = kDefaultDefectDepthLow, .high = 1.0};
  double modulation_share = 0.0;
};

// `disc_replicator.defects.defocused` (register S9.defect_defocused):
// discs at a distance from the information layer, read out of focus.
struct DefocusedDefectsConfig {
  double density_per_cm2 = 0.0;
  DefectRange diameter_um{.low = kDefaultDefocusedDiameterLowUm,
                          .high = kDefaultDefocusedDiameterHighUm};
  DefectRange distance_mm{.low = kDefaultDefocusedDistanceLowMm,
                          .high = kDefaultDefocusedDistanceHighMm};
  DefectRange depth{.low = kDefaultDefectDepthLow, .high = 1.0};
};

// Laser rot's defaults (S9 note, "Laser rot"; register S9.defect_rot),
// calibrated on the Dragon's Lair 1983 disc B capture against discs A and C
// of the same title (signal-loss plan Task 2.4): every cell rotted; the
// rot's surface noise at the S9 noise key 68.5 dB at 55 mm, falling
// 0.204 dB per mm outward (66 dB at 67 mm, 55.6 dB at 118 mm); and a
// carrier loss growing 0.032 dB per mm from none at 55 mm (declared: the
// captures give its growth, not its level).
inline constexpr double kDefaultRotCoverage = 1.0;
inline constexpr double kDefaultRotCnrDb = 68.5;
inline constexpr double kDefaultRotCnrDbPerMm = -0.204;
inline constexpr double kDefaultRotLossDb = 0.0;
inline constexpr double kDefaultRotLossDbPerMm = 0.032;
// The radius the rot's cnr_db is given at: the programme area's start.
inline constexpr double kRotReferenceRadiusMm = 55.0;

// `disc_replicator.defects.rot` (register S9.defect_rot): corrosion of the
// reflective layer in the defect map's 1 mm cells. A rotted cell adds
// surface noise at a local key, cnr_db + cnr_db_per_mm·(r − 55 mm), and
// keeps 10^(−L/20) of the reflectivity, L = loss_db + loss_db_per_mm·(r −
// 55 mm) (at least 0): the plan's 1 − δ.
struct RotDefectsConfig {
  // The probability that a cell is rotted.
  double coverage = kDefaultRotCoverage;
  double cnr_db = kDefaultRotCnrDb;
  double cnr_db_per_mm = kDefaultRotCnrDbPerMm;
  double loss_db = kDefaultRotLossDb;
  double loss_db_per_mm = kDefaultRotLossDbPerMm;

  bool operator==(const RotDefectsConfig&) const = default;
};

// `disc_replicator.defects` (S9 note, "Disc defects"). Absent: no defects,
// the ideal disc.
struct DefectsConfig {
  // Register S9.defect_seed.
  std::int64_t seed = 0;
  SpotDefectsConfig spots;
  ScratchDefectsConfig scratches;
  DefocusedDefectsConfig defocused;
  // Laser rot (S9 note, "Laser rot"). Absent: none.
  std::optional<RotDefectsConfig> rot;
};

// `disc_replicator` block (S9). Without `pit_width_um` the pressed disc is
// an exact copy and the pits are read as stripes across the track (the
// ideal setting); with it, the pressed pit's cross-section is modelled
// (plan Task 8.3).
struct DiscReplicatorConfig {
  // Register S9.pit_width: width at half depth. No default: the sources
  // disagree (S9 note).
  std::optional<double> pit_width_um;
  // Register S9.pit_depth: master (stamper) depth. Unset means the
  // readout optimum λ/(4n) (register S9.pit_depth_optimum).
  std::optional<double> pit_depth_nm;
  // Register S9.depth_transfer: pressed depth / master depth.
  double depth_transfer = 1.0;
  // Register S9.wall_angle: wall angle from the disc normal; 0 is vertical.
  double wall_angle_deg = 0.0;
  // Register S9.noise_cnr: the disc's surface noise, as the carrier-to-noise
  // ratio in 30 kHz of the reference carrier (S9 note, "Surface noise").
  // Unset means a noiseless disc (the ideal setting).
  std::optional<double> noise_cnr_db;
  // Register S9.seed: the seed of the surface noise.
  std::int64_t seed = 0;
  // Disc defects (S9 note, "Disc defects"). Unset means none.
  std::optional<DefectsConfig> defects;

  [[nodiscard]] bool HasGeometry() const { return pit_width_um.has_value(); }
};

// Whether the disc has laser rot (disc_replicator.defects.rot).
inline bool HasRot(const DiscReplicatorConfig& config) {
  return config.defects.has_value() && config.defects->rot.has_value();
}

// `playback_mechanics` block (S10). Every default is the ideal player:
// locked to the disc, tracking and focusing perfectly.
// Register S10.time_base_error: a sinusoidal time-base error at any
// frequency (IEC 60857-1986 4.19.1).
struct TimeBaseSinusoidConfig {
  // Peak-to-peak.
  double us_pp = 0.0;
  // The default is the 4.19.1 roll-off corner at 55 mm of the standard.
  double hz = iec60857::kTimeBaseErrorCornerHz;
  double phase_deg = 0.0;
};

// Register S10.rotation_harmonics: a time-base error at `order` times the
// rotation rate, fixed to the disc angle, its peak-to-peak linear in radius
// (S10 note, "Time-base spectrum").
struct RotationHarmonicConfig {
  std::int64_t order = 1;
  // Peak-to-peak at 55 mm.
  double us_pp = 0.0;
  // Change of the peak-to-peak per mm of radius.
  double us_pp_per_mm = 0.0;
  // Phase in disc angle at the run's first frame.
  double phase_deg = 0.0;
};

// Register S10.wander: the spindle servo's wander, a seeded sum of
// sinusoids with a power-law density between two frequencies (S10 note,
// "Time-base spectrum").
// The wander's default band and slope: the 0.5–30 Hz band of the captures'
// spindle wander and the median α of 2 over 1–32 Hz (register S10.wander).
inline constexpr double kWanderDefaultLowHz = 0.5;
inline constexpr double kWanderDefaultHighHz = 30.0;
inline constexpr double kWanderDefaultSlope = 2.0;

struct TimeBaseWanderConfig {
  double ns_rms = 0.0;
  double low_hz = kWanderDefaultLowHz;
  double high_hz = kWanderDefaultHighHz;
  // α of S(f) ∝ f^−α.
  double slope = kWanderDefaultSlope;
  std::int64_t seed = 0;
};

// Register S10.time_base_error and the spectrum's rows: every time-base
// component besides the eccentricity.
struct TimeBaseConfig {
  TimeBaseSinusoidConfig sinusoid;
  std::vector<RotationHarmonicConfig> rotation_harmonics;
  TimeBaseWanderConfig wander;
  // Register S10.speed_offset: relative spindle speed error.
  double speed_offset_ppm = 0.0;
  // Register S10.speed_offset: its rate of change.
  double speed_drift_ppm_per_s = 0.0;

  [[nodiscard]] bool HasHarmonics() const {
    for (const RotationHarmonicConfig& harmonic : rotation_harmonics) {
      if (harmonic.us_pp != 0.0 || harmonic.us_pp_per_mm != 0.0) {
        return true;
      }
    }
    return false;
  }
  [[nodiscard]] bool HasError() const {
    return sinusoid.us_pp != 0.0 || HasHarmonics() || wander.ns_rms != 0.0 ||
           speed_offset_ppm != 0.0 || speed_drift_ppm_per_s != 0.0;
  }
};

// A track jump of playback_mechanics.playback (S10 note, "Playback
// events"; register S10.playback).
enum class TrackJumpKind {
  // Commanded by the player for a mode of play: CAV only, at the start of
  // a playback field, which lies in the field blanking (BBC RD 1986/01
  // §1.1).
  kCommanded,
  // Not commanded: at any playback time, on CAV or CLV (BBC RD 1986/01
  // §5.1.1).
  kUnintended,
};

struct TrackJumpConfig {
  TrackJumpKind kind = TrackJumpKind::kCommanded;
  // Commanded: the playback field at whose start the spot jumps, counted
  // from 0.
  std::int64_t field = 0;
  // Unintended: the playback time of the jump, in seconds.
  double time_s = 0.0;
  // Revolutions outward (+) or inward (−).
  std::int64_t tracks = 0;
  // Further jumps after the first, each `every_fields` fields (commanded)
  // or `every_s` seconds (unintended) after the one before.
  std::int64_t repeat = 0;
  std::int64_t every_fields = 0;
  double every_s = 0.0;
  // Register S10.crossing: the time the spot takes to cross to the new
  // track (0: instantaneous), and the cross-track offset it lands with,
  // which the tracking servo then settles (S10 note, "Loss of tracking").
  double crossing_us = 0.0;
  double residual_um = 0.0;
};

// Register S10.open_loop: a span with the tracking loop open, from
// playback time `time_s` for `duration_ms`. The spot keeps its radius while
// the spiral and the eccentricity move the tracks under it; at the end the
// loop closes on the nearest track (S10 note, "Loss of tracking").
struct OpenLoopConfig {
  double time_s = 0.0;
  double duration_ms = 0.0;
};

// Register S10.tracking_servo: the tracking loop's settling, a
// second-order response (Isailović 1985 §3.7.3: ξ ≈ 0.35, ω_n ≈ 250 rad/s).
inline constexpr double kTrackingServoDefaultDamping = 0.35;
inline constexpr double kTrackingServoDefaultNaturalRadS = 250.0;

struct TrackingServoConfig {
  double damping = kTrackingServoDefaultDamping;
  double natural_frequency_rad_s = kTrackingServoDefaultNaturalRadS;
};

// Register S10.start_up: the player's start at the playback's start (S10
// note, "Start-up"; VP415 service guide, "Start-up sequence"): the focus
// path with the disc turning at `speed_fraction` of nominal, then the
// spindle's run-up to nominal with the tracking loop open, then the loop
// closes on the nearest track.
struct StartUpConfig {
  // The spindle's speed during the focus path and at the run-up's start,
  // as a fraction of nominal.
  double speed_fraction = 0.0;
  // The focus error at the start, relative to focus_error_um (0: in focus,
  // no focus path), and the rate at which the focus servo removes it.
  double focus_start_um = 0.0;
  double focus_rate_um_per_ms = 0.0;
  // The run-up's duration.
  double run_up_ms = 0.0;
};

// Register S10.playback: where the spot starts, how long it plays and the
// track jumps on the way. Absent, the spot reads the run's frames once,
// forward, from the start of the first.
struct PlaybackConfig {
  // The disc field the spot starts on: input frame (counted from
  // input.first_frame) and field 1 or 2, plus a further time along the
  // track for a start at any disc angle.
  std::int64_t start_frame = 0;
  std::int64_t start_field = 1;
  double start_offset_us = 0.0;
  // The playback's length in fields: the RF's length.
  std::int64_t field_count = 0;
  std::vector<TrackJumpConfig> jumps;
  // Loss of tracking and start-up (S10 note, "Loss of tracking",
  // "Start-up"). Absent or empty: the spot is on track and in focus
  // throughout, and jumps are instantaneous.
  std::vector<OpenLoopConfig> open_loop;
  std::optional<StartUpConfig> start_up;
  TrackingServoConfig tracking_servo;

  // Whether the spot ever leaves the track or the focus: a crossing, a
  // residual, an open loop or a start-up.
  [[nodiscard]] bool HasLossOfTracking() const {
    if (!open_loop.empty() || start_up.has_value()) {
      return true;
    }
    for (const TrackJumpConfig& jump : jumps) {
      if (jump.crossing_us != 0.0 || jump.residual_um != 0.0) {
        return true;
      }
    }
    return false;
  }
};

struct PlaybackMechanicsConfig {
  // Register S10.eccentricity: offset of the track centre from the spindle
  // axis (half the IEC 60857-1986 4.18.1 radial deviation per revolution).
  double eccentricity_um = 0.0;
  // Register S10.eccentricity_phase: disc angle of the offset at t = 0.
  double eccentricity_phase_deg = 0.0;
  // The time-base error besides the eccentricity (S10 note, "Time-base
  // error" and "Time-base spectrum").
  TimeBaseConfig time_base;
  // Register S10.focus_error: information plane behind (+) or in front of
  // (−) the spot's focus, in the substrate (IEC 60857-1986 11.3.2).
  double focus_error_um = 0.0;
  // Register S10.tilt: disc normal against the optical axis (IEC
  // 60857-1986 11.3.1), across the track (radial) and along it
  // (tangential).
  double radial_tilt_mrad = 0.0;
  double tangential_tilt_mrad = 0.0;
  // Register S10.tracking_offset: the spot's static offset from the track
  // centre, positive outward (S10 note, "Tracking offset").
  double tracking_offset_um = 0.0;
  // Register S10.playback: absent for one forward read of the run.
  std::optional<PlaybackConfig> playback;

  [[nodiscard]] bool HasTimingError() const {
    return eccentricity_um != 0.0 || time_base.HasError();
  }
  [[nodiscard]] bool HasAberration() const {
    return focus_error_um != 0.0 || radial_tilt_mrad != 0.0 ||
           tangential_tilt_mrad != 0.0;
  }
};

// What the readout spot sees beside the track it follows (S11 note,
// "Adjacent tracks"; register S11.adjacent_tracks).
enum class AdjacentTracks {
  // Ideal: nothing is read from the neighbouring tracks.
  kBlank,
  // The neighbouring revolutions of the run are read through the spot's
  // tails: crosstalk.
  kRecorded,
};

// How the readout turns the pits into the photocurrent (S11 note; register
// S11.readout_model).
enum class ReadoutModel {
  // The term linear in the pit pattern, with contrast m: the ideal disc's
  // model, and the only one for pits read as stripes.
  kLinear,
  // Scalar diffraction from phase pits: the interference of pit and land
  // light, with the term bilinear in the pattern. Needs the S9 pit width.
  kPhasePit,
};

// `optical_readout` block (S11).
struct OpticalReadoutConfig {
  // IEC 60857-1986 11.1.2 (Amendment 2): register S11.numerical_aperture.
  double numerical_aperture = iec60857::kReadoutNumericalAperture;
  // IEC 60857-1986 11.1.3: register S11.rim_intensity.
  double rim_intensity = iec60857::kReadoutRimIntensity;
  // Register S11.hfmi. Unset in a parsed project means "the largest value
  // with pit contrast m ≤ 1"; validation computes it from the optics keys.
  // With disc_replicator geometry it must be unset: validation then
  // predicts it from the geometry (S9 note).
  std::optional<double> hfmi;
  // Register S11.adjacent_tracks.
  AdjacentTracks adjacent_tracks = AdjacentTracks::kBlank;
  // Register S11.readout_model. Unset in a parsed project means the
  // default, which validation fills in: phase_pit with disc_replicator pit
  // geometry, linear without.
  std::optional<ReadoutModel> model;
};

// The player's photodiode and preamplifier response (S12 note).
enum class PlayerProfile {
  // IEC 60857-1986 11.2: flat, unity gain.
  kIecReference,
  // BBC RD 1986/01 Fig. 8: a domestic player's measured response.
  kBbcVlp830,
};
enum class MtfEqualiser { kNone, kInverse };

// A discrete line added to the RF (signal-loss plan D6; S12 note, "Spurs";
// S13 note, "Spurs"): a·cos(2π·f·t + φ) at real time t, with
// a = A_ref·10^(level_db/20), A_ref the noise keys' reference carrier
// amplitude (ReferenceCarrierAmplitude, 0.13571), so `level_db` is the
// line's power over the reference carrier's (dBc). A sideband is a line of
// its own.
struct SpurConfig {
  double frequency_hz = 0.0;
  double level_db = 0.0;
  double phase_deg = 0.0;

  bool operator==(const SpurConfig&) const = default;
};

// `player_front_end` block (S12).
struct PlayerFrontEndConfig {
  // Register S12.profile.
  PlayerProfile profile = PlayerProfile::kIecReference;
  // Register S12.mtf_equaliser: test-point RF, unequalised.
  MtfEqualiser mtf_equaliser = MtfEqualiser::kNone;
  // Register S12.noise_cnr: the photodiode and preamplifier noise, as the
  // carrier-to-noise ratio in 30 kHz of the reference carrier (S12 note,
  // "Detector noise"). Unset means noiseless (the ideal setting).
  std::optional<double> noise_cnr_db;
  // Register S12.seed: the seed of the detector noise.
  std::int64_t seed = 0;
  // Register S12.spurs: the player's clock lines at its RF test point,
  // calibrated by player on the captures (S12 note, "Spurs"). Empty: none
  // (the ideal setting).
  std::vector<SpurConfig> spurs;
};

enum class CaptureProfile { kDomesdayDuplicator, kIdeal };

// DomesdayDuplicator hardware guide, gain table: "Aim for (75%)" of the
// ADC's full scale (register S13.level_fraction).
inline constexpr double kDddReferenceLevelFraction = 0.75;

// `rf_capture` block (S13).
struct RfCaptureConfig {
  // Register S13.profile.
  CaptureProfile profile = CaptureProfile::kDomesdayDuplicator;
  // Register S13.level_fraction.
  double level_fraction = kDddReferenceLevelFraction;
  // Register S13.spurs: the capture device's own lines at its input
  // (S13 note, "Spurs"). Empty: none (the ideal setting).
  std::vector<SpurConfig> spurs;
};

enum class OutputMode { kDisc, kCarrierDiagnostic };

// The RF file's format (register S14.format): the DomesdayDuplicator's
// native FLAC capture, or headerless signed 16-bit little-endian. Both hold
// the same 16-bit words.
enum class OutputFormat { kDddFlac, kSigned16 };

// The suffix output.rf_path must end with for each format. ".ddd.flac" is
// the DomesdayDuplicator's capture suffix; ld-decode chooses its reader by
// the name's ending.
inline constexpr const char* kDddFlacSuffix = ".ddd.flac";
inline constexpr const char* kSigned16Suffix = ".s16";

const char* RfFileSuffix(OutputFormat format);

// `rf_path` without its format suffix, the stem the run's other outputs
// (<stem>.resolved.yaml, <stem>.dropouts.meta) are named from. A path with
// neither suffix is returned whole.
std::string RfPathStem(const std::string& rf_path);

// `output` block (S14).
struct OutputConfig {
  // Register P.rf_path. Resolved to an absolute path by the loader.
  std::string rf_path;
  // Register P.mode.
  OutputMode mode = OutputMode::kDisc;
  // Register S14.format.
  OutputFormat format = OutputFormat::kDddFlac;
};

// One `diagnostics.taps` entry.
struct TapConfig {
  std::string stage;
  // Base path; resolved to an absolute path by the loader.
  std::string path;
  // First frame, relative to input.first_frame.
  std::int64_t first_frame = 0;
  std::int64_t frame_count = 1;
};

// `resolved` block: written by ld-creator into a resolved project, checked
// when one is loaded.
struct ResolvedRecord {
  std::string ld_creator_version;
  // The run's video standard, "NTSC" or "PAL", from the input .meta
  // (register S14.video_standard). Output only; absent from a resolved
  // project written before it was recorded.
  std::optional<std::string> video_standard;
  std::string cvbs_sha256;
  std::string meta_sha256;
  // Set exactly when the run has the input: the WAV pair, the .efm and the
  // .efm.meta.
  std::optional<std::string> audio_sha256;
  std::optional<std::string> efm_sha256;
  std::optional<std::string> efm_meta_sha256;
  // SHA-256 of the RF file as written.
  std::string rf_sha256;
  // SHA-256 of the RF's samples as little-endian signed 16-bit words: the
  // .s16 file's bytes, and what a .ddd.flac decodes to. A different FLAC
  // encoder may write different bytes for the same samples, so this is the
  // run's reproducible result (register S14.format). Absent from a resolved
  // project written before it was recorded.
  std::optional<std::string> rf_samples_sha256;
  // The dropout truth, <name>.dropouts.meta: set exactly when the run has
  // disc_replicator.defects.
  std::optional<std::string> dropouts_sha256;
  // The capture level a disc run measured and applied (S13 note, "Level"):
  // the filtered RF's peak-to-peak in D9 units and the resulting scale.
  // Recorded for information; a rerun measures them again. 0 when absent
  // (a carrier-diagnostic run).
  double capture_peak_to_peak = 0.0;
  double capture_scale = 0.0;
};

// A whole project.
struct ProjectConfig {
  ProjectIdentity project;
  InputConfig input;
  GroupDelayPredistorterConfig group_delay_predistorter;
  VideoPreEmphasisConfig video_pre_emphasis;
  FmPhaseModulatorConfig fm_phase_modulator;
  AudioCompressorConfig audio_compressor;
  AudioPreEmphasisConfig audio_pre_emphasis;
  AudioSubcarrierModulatorConfig audio_subcarrier_modulator;
  EfmSignalShaperConfig efm_signal_shaper;
  RecordingSignalCombinerConfig recording_signal_combiner;
  DiscCutterConfig disc_cutter;
  DiscReplicatorConfig disc_replicator;
  PlaybackMechanicsConfig playback_mechanics;
  OpticalReadoutConfig optical_readout;
  PlayerFrontEndConfig player_front_end;
  RfCaptureConfig rf_capture;
  OutputConfig output;
  std::vector<TapConfig> taps;
  // Key paths allowed outside their IEC tolerance.
  std::vector<std::string> allow_out_of_tolerance;
  std::optional<ResolvedRecord> resolved;
  // The standard-dependent keys the project file sets
  // (StandardDependentKeyPaths()); the others take the standard's default
  // once it is known (ApplyStandardDefaults).
  std::set<std::string> specified_keys;

  // True when the run records analogue audio (input.audio_pair) or EFM
  // (input.efm_path).
  [[nodiscard]] bool HasAnalogueAudio() const {
    return input.audio_pair.has_value();
  }
  [[nodiscard]] bool HasEfm() const { return input.efm_path.has_value(); }
};

// The readout model a project uses: the configured one, or the default,
// phase_pit with disc_replicator pit geometry and linear without (register
// S11.readout_model).
inline ReadoutModel EffectiveReadoutModel(const ProjectConfig& config) {
  return config.optical_readout.model.value_or(
      config.disc_replicator.HasGeometry() ? ReadoutModel::kPhasePit
                                           : ReadoutModel::kLinear);
}

// Text forms used in the project file.
const char* ToString(AudioCompressorMode value);
const char* ToString(AudioPolarity value);
const char* ToString(DiscFormat value);
const char* ToString(ExposureModel value);
const char* ToString(DefectSizeLaw value);
const char* ToString(ApertureCorrector value);
const char* ToString(AdjacentTracks value);
const char* ToString(ReadoutModel value);
const char* ToString(PlayerProfile value);
const char* ToString(MtfEqualiser value);
const char* ToString(CaptureProfile value);
const char* ToString(OutputMode value);
const char* ToString(OutputFormat value);

// Stage module names that have a diagnostic tap (each stage note, "Diagnostic
// tap"), in pipeline order.
const std::vector<std::string>& TapStageNames();

// The key paths whose default depends on the video standard (project file
// schema, "Video standard"): ApplyStandardDefaults fills each one a project
// omits. recording_signal_combiner.analogue_level_db is not listed: it is
// optional, and its default is filled by validation.
const std::vector<std::string>& StandardDependentKeyPaths();

// True for the stages a carrier-diagnostic run (output.mode
// carrier_diagnostic) runs, cvbs_input … fm_phase_modulator, audio_input,
// audio_subcarrier_modulator, efm_input, efm_signal_shaper and
// recording_signal_combiner: the only stages whose taps it can write.
bool IsCarrierDiagnosticTapStage(const std::string& stage);

// True for the taps of the analogue audio stages (A1, A4), which need
// input.audio_pair.
bool IsAudioTapStage(const std::string& stage);

// True for the taps of the EFM stages (E1, E2), which need input.efm_path.
bool IsEfmTapStage(const std::string& stage);

}  // namespace ld_creator
