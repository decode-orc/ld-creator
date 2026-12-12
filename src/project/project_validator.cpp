/*
 * File:        project_validator.cpp
 * Module:      project
 * Purpose:     Range, IEC tolerance and cross-key project checks
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/project/project_validator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_cutter/disc_cutter.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/optical_readout/readout_transfer.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ld_creator/playback_mechanics/time_base_spectrum.h"
#include "ld_creator/project/number_format.h"
#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"
#include "ld_creator/standards/iec_60856.h"
#include "ld_creator/standards/iec_60857.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

namespace {

constexpr const char* kErrorPrefix = "Project validation error: ";
constexpr const char* kWarningPrefix = "Project validation warning: ";

// A closed interval used for ranges and tolerances.
struct Interval {
  double low;
  double high;

  [[nodiscard]] bool Contains(double value) const {
    return value >= low && value <= high;
  }
  [[nodiscard]] std::string Text() const {
    return FormatDouble(low) + "–" + FormatDouble(high);
  }
};

// Ranges: values the model can compute (docs/reference/project-file.md).
constexpr Interval kPreEmphasisT1Range{50.0, 1000.0};
constexpr Interval kPreEmphasisT2Range{20.0, 500.0};
constexpr Interval kBlankingRange{6.0e6, 10.0e6};
constexpr Interval kDeviationRange{0.5e6, 3.0e6};
constexpr Interval kInitialPhaseRange{-std::numbers::pi, std::numbers::pi};
// IEC 60857-1986 4.5.2 and 4.2: clamping area outer radius to disc radius.
constexpr Interval kStartRadiusRange{41.5, 150.0};
constexpr Interval kTrackPitchRange{0.5, 5.0};
constexpr Interval kLinearVelocityRange{5.0, 20.0};
constexpr Interval kNumericalApertureRange{0.30, 0.60};
constexpr Interval kRimIntensityRange{0.05, 1.0};
constexpr Interval kLevelFractionRange{0.05, 1.0};
constexpr Interval kGroupDelayFrequencyRangeMhz{0.5, 4.2};
constexpr Interval kCuttingSpotRangeUm{0.1, 2.0};
constexpr Interval kExposureThresholdRange{0.05, 0.95};
// The corrector's crossover 1/(4τ) from 2.5 to 25 MHz.
constexpr Interval kCorrectorDelayRangeNs{10.0, 100.0};
constexpr Interval kPitWidthRangeUm{0.2, 1.5};
constexpr Interval kPitDepthRangeNm{20.0, 300.0};
constexpr Interval kDepthTransferRange{0.5, 1.0};
constexpr Interval kWallAngleRangeDeg{0.0, 70.0};
constexpr Interval kEccentricityRangeUm{0.0, 200.0};
constexpr Interval kPhaseRangeDeg{-360.0, 360.0};
constexpr Interval kTimeBaseErrorRangeUs{0.0, 50.0};
constexpr Interval kTimeBaseErrorFrequencyRangeHz{0.1, 2000.0};
// The time-base spectrum (S10 note, "Time-base spectrum" and its keys table).
constexpr Interval kHarmonicOrderRange{1.0, 10.0};
constexpr std::size_t kMaximumHarmonics = 10;
constexpr Interval kHarmonicAmplitudeRangeUs{0.0, 50.0};
constexpr Interval kHarmonicSlopeRangeUsPerMm{-1.0, 1.0};
constexpr Interval kWanderRmsRangeNs{0.0, 5000.0};
constexpr Interval kWanderLowRangeHz{0.1, 1000.0};
constexpr Interval kWanderHighRangeHz{0.2, 2000.0};
constexpr Interval kWanderSlopeRange{0.0, 4.0};
constexpr Interval kSpeedOffsetRangePpm{-100.0, 100.0};
constexpr Interval kSpeedDriftRangePpmPerS{-10.0, 10.0};
// |ε| + |d|·T over the run, and the bound on the sum of the components'
// rate modulations that keeps x_s strictly increasing (S10 note).
constexpr double kMaximumSpeedErrorPpm = 100.0;
constexpr double kMaximumRateModulation = 0.5;
constexpr Interval kFocusErrorRangeUm{-10.0, 10.0};
constexpr Interval kTiltRangeMrad{-50.0, 50.0};
// Half the widest track pitch; the offset is further held to half the
// disc's own pitch (S10 note, "Tracking offset").
constexpr Interval kTrackingOffsetRangeUm{-2.5, 2.5};
// Loss of tracking and start-up (S10 note, "Loss of tracking", "Start-up";
// registers S10.crossing, S10.open_loop, S10.start_up,
// S10.tracking_servo): ranges the model computes, declared.
constexpr Interval kCrossingRangeUs{0.0, 100000.0};
constexpr Interval kResidualRangeUm{-1.0, 1.0};
constexpr Interval kOpenLoopRangeMs{0.001, 10000.0};
constexpr Interval kStartSpeedRange{0.05, 0.99};
constexpr Interval kFocusStartRangeUm{-100.0, 100.0};
constexpr Interval kFocusRateRangeUmPerMs{0.001, 100.0};
constexpr Interval kRunUpRangeMs{1.0, 20000.0};
// Spur lines (S12 and S13 notes, "Spurs"): within the capture's band,
// below its Nyquist frequency; levels from far below the captures' floors
// to well above the strongest line measured (−36 dBc).
constexpr Interval kSpurFrequencyRangeHz{1.0e3, 19.9e6};
constexpr Interval kSpurLevelRangeDb{-140.0, -10.0};
constexpr Interval kServoDampingRange{0.05, 0.95};
constexpr Interval kServoNaturalRangeRadS{10.0, 10000.0};
constexpr Interval kNoiseCnrRangeDb{20.0, 100.0};
// Rot's local key against radius (S9 note, "Laser rot"): the calibrated
// slope is −0.204 dB/mm; the range allows ten times it either way. The key
// is checked out to the programme area's end.
constexpr Interval kRotSlopeRangeDb{-2.0, 2.0};
constexpr double kRotOuterRadiusMm = 145.0;
// Rot's carrier loss (S9 note, "Laser rot"): the measured growth is
// 0.032 dB/mm (2.9 dB at 145 mm); the loss is held within 0–40 dB over the
// programme area, and its slope within the cnr slope's range.
constexpr Interval kRotLossRangeDb{0.0, 40.0};
// Disc defects (S9 note, "Disc defects"): the ranges of its keys table.
// Scratches 0.01–20 mm long (a longer strip could cross the track twice),
// at 5–90° to it (the chord w/sin α stays finite).
constexpr Interval kDefectDensityRangePerCm2{0.0, 10000.0};
constexpr Interval kDefectSizeBRangePerUm{0.001, 100.0};
constexpr Interval kDefectSpotSizeRangeUm{0.5, 1000.0};
constexpr Interval kDefectAspectRange{0.05, 1.0};
constexpr Interval kDefectFractionRange{0.0, 1.0};
constexpr Interval kDefectScratchCountRange{0.0, 10000.0};
constexpr Interval kDefectScratchLengthRangeMm{0.01, 20.0};
constexpr Interval kDefectScratchWidthRangeUm{0.1, 1000.0};
constexpr Interval kDefectScratchAngleRangeDeg{5.0, 90.0};
constexpr Interval kDefectDiameterRangeUm{10.0, 5000.0};
// IEC 60857-1986 Figure 1a: the substrate is 1.225 mm thick.
constexpr Interval kDefectDistanceRangeMm{0.0, 1.225};
// IEC 60857-1986 12.2.1 and IEC 60856-1986 12.2.1: a dropout lasts at most
// 100 µs.
constexpr double kMaximumDropoutS = 100.0e-6;
constexpr double kUsPerSecond = 1.0e6;
// CVBS spec, audio data: channel pairs 0–7.
constexpr std::int64_t kMaximumAudioPair = 7;
constexpr Interval kAudioPreEmphasisT1RangeUs{1.0, 1000.0};
constexpr Interval kAudioDeviationRangeKhz{1.0, 150.0};
constexpr Interval kEfmHighPassT1RangeUs{1.0, 1000.0};
constexpr Interval kEfmPreEmphasisT2RangeUs{0.1, 100.0};
constexpr Interval kEfmPreEmphasisT3RangeNs{10.0, 5000.0};
constexpr Interval kEfmLowPassCutoffRangeMhz{1.0, 3.0};
constexpr Interval kSignalLevelRangeDb{-60.0, -10.0};
constexpr double kNsPerUs = 1000.0;

// IEC tolerances.
// IEC 60857-1986 9.2.4: t1 = 320 ± 8 ns, t2 = 120 ± 2 ns.
constexpr Interval kPreEmphasisT1Tolerance{312.0, 328.0};
constexpr Interval kPreEmphasisT2Tolerance{118.0, 122.0};
// IEC 60857-1986 9.2.2: 8.1 MHz ± 50 kHz at blanking.
constexpr Interval kBlankingTolerance{8.05e6, 8.15e6};
// IEC 60857-1986 9.2.3: 1.7 MHz ± 35 kHz, sync tip to white.
constexpr Interval kDeviationTolerance{1.665e6, 1.735e6};
// IEC 60857-1986 4.15: track pitch 1.4–2.0 µm.
constexpr Interval kTrackPitchTolerance{1.4, 2.0};
// IEC 60857-1986 4.7.2: CLV linear velocity 10.1–11.4 m/s.
constexpr Interval kLinearVelocityTolerance{10.1, 11.4};
// IEC 60857-1986 11.1.2 (Amendment 2): NA 0.40 ± 0.01.
constexpr Interval kNumericalApertureTolerance{0.39, 0.41};
// IEC 60857-1986 11.1.3: rim intensity 0.23 ± 0.01.
constexpr Interval kRimIntensityTolerance{0.22, 0.24};
// IEC 60856-1986 Figure 5: t1 = 75 ± 1.5 µs. The NTSC Figure 5
// transcription has no value; the PAL figure's tolerance is declared for it
// (register A3.t1).
constexpr Interval kAudioPreEmphasisT1ToleranceUs{73.5, 76.5};
// IEC 60857-1986 Amendment 2 Figure 24: t1 = 75 ± 5 µs, t2 = 5 ± 0.1 µs,
// t3 = 318 ± 6 ns.
constexpr Interval kEfmHighPassT1ToleranceUs{70.0, 80.0};
constexpr Interval kEfmPreEmphasisT2ToleranceUs{4.9, 5.1};
constexpr Interval kEfmPreEmphasisT3ToleranceNs{312.0, 324.0};
// IEC 60857-1986 Amendment 2 13.1.2: 1.75 MHz at −3 ± 0.5 dB and 2 MHz at
// −26 ± 2 dB relative to 0.5 MHz, and the five group-delay points. The whole
// netlist scaled in frequency meets every one of them for cutoffs of
// 1.74968–1.75788 MHz: the 2 MHz point sets the lower edge, 1.75 MHz the
// upper (E2 note, "Cutoff tolerance"; scripts/audio_efm_derivations.py
// lowpass-cutoff), rounded inwards to 0.1 kHz.
constexpr Interval kEfmLowPassCutoffToleranceMhz{1.7497, 1.7578};
// IEC 60857-1986 Amendment 2 13.1.5: −27 ± 1 dB.
constexpr Interval kEfmLevelToleranceDb{-28.0, -26.0};
// IEC 60857-1986 4.12: the programme area ends at or before 145 mm.
constexpr double kMaximumEndRadiusMm = 145.0;
// IEC 60857-1986 4.11: the programme area starts at or beyond 55 mm.
constexpr double kMinimumProgrammeStartRadiusMm = 55.0;
// IEC 60857-1986 4.14: the lead-out area is at least 2 mm.
constexpr double kMinimumLeadOutMm = 2.0;
// The spot's excursion beyond the arc spans a playback reads (S10 note,
// "Playback events"; disc_run.cpp kReadMarginM).
constexpr double kPlaybackReadMarginM = 2.0e-3;

// IEC 60857-1986 9.1.7, Figure 8 (Amendment 2): tolerance on each table
// delay, in ns (0 at the 0.5 MHz reference).
constexpr double kGroupDelayToleranceNs[] = {0.0, 15.0, 15.0, 15.0, 30.0, 50.0};
// Frequencies are compared to the table's to this precision (MHz).
constexpr double kFrequencyMatchMhz = 1e-9;

// Unit conversion and the precision of values quoted in messages: the
// predicted signal-to-noise ratio to 0.1 dB, the speed to 0.01 m/s.
constexpr double kUmPerMetre = 1e6;
constexpr double kSnrMessageStepsPerDb = 10.0;
constexpr double kSpeedMessageStepsPerMS = 100.0;
// A dropout's duration to 0.1 µs.
constexpr double kDurationMessageStepsPerUs = 10.0;

// IEC 60857-1986 Amendment 2 Figure 18: HFMI band, read from the figure
// (register S11.hfmi_limits): 0.16–0.40 at 1.4 µm to 0.18–0.42 at 2.0 µm,
// linear in track pitch between them. The figure defines no band outside
// 1.4–2.0 µm.
constexpr double kFigure18PitchLowUm = 1.4;
constexpr double kFigure18PitchHighUm = 2.0;
constexpr Interval kFigure18BandAtLowPitch{0.16, 0.40};
constexpr Interval kFigure18BandAtHighPitch{0.18, 0.42};

// IEC 60857-1986 4.18.1: radial deviation during one revolution ≤ 160 µm,
// so the eccentricity (half of it) ≤ 80 µm.
constexpr double kMaximumEccentricityUm = 80.0;
// IEC 60857-1986 4.19.1: time-base error limits, stated at the radii
// 55 mm and 145 mm (S10 note; linear in radius between them, declared).
constexpr double kLimitInnerRadiusMm = 55.0;
constexpr double kLimitOuterRadiusMm = 145.0;
constexpr double kCavTimeBaseLimitInnerUs = 10.0;
constexpr double kCavTimeBaseLimitOuterUs = 4.0;
constexpr double kClvTimeBaseLimitUs = 10.0;
constexpr double kTimeBaseCornerHz = 30.0;
constexpr double kClvTimeBaseCornerOuterHz = 10.0;
// IEC 60857-1986 11.3.2: depth of focus ±1.3 µm at 110 mm diameter, ±2.5 µm
// at 290 mm (CAV); ±1.3 µm (CLV).
constexpr double kDepthOfFocusInnerUm = 1.3;
constexpr double kCavDepthOfFocusOuterUm = 2.5;
// IEC 60857-1986 11.3.1: optical axis within 10 mrad of the normal.
constexpr double kMaximumTiltMrad = 10.0;
// IEC 60857-1986 12.2.2: unweighted video signal-to-noise ratio at
// blanking at least 30 dB.
constexpr double kMinimumVideoSnrDb = 30.0;

// The tolerances and clauses that depend on the video standard (project
// file schema, "Video standard"). NTSC's are IEC 60857's, given above;
// PAL's are IEC 60856's.
struct StandardLimits {
  VideoStandard standard;
  Interval pre_emphasis_t1_tolerance;
  Interval pre_emphasis_t2_tolerance;
  Interval blanking_tolerance;
  Interval deviation_tolerance;
  Interval linear_velocity_tolerance;
  // The group-delay table's clause, frequency range and tolerances.
  const char* group_delay_clause;
  const char* group_delay_tolerance_text;
  Interval group_delay_frequency_range_mhz;
  std::array<double, kIecGroupDelayTable.size()> group_delay_tolerance_ns;
  // §4.19.1's time-base error limits and corners.
  double cav_time_base_limit_inner_us;
  double cav_time_base_limit_outer_us;
  double clv_time_base_limit_us;
  double time_base_corner_hz;
  double clv_time_base_corner_outer_hz;
  // The HFMI figure of Amendment 2.
  const char* hfmi_figure;
};

// IEC 60856-1986 9.2.4, Figure 12: t1 = 400 ± 8 ns, t2 = 100 ± 2 ns.
constexpr Interval kPalPreEmphasisT1Tolerance{392.0, 408.0};
constexpr Interval kPalPreEmphasisT2Tolerance{98.0, 102.0};
// IEC 60856-1986 9.2.2: 7.1 MHz ± 50 kHz at blanking.
constexpr Interval kPalBlankingTolerance{7.05e6, 7.15e6};
// IEC 60856-1986 9.2.3: 800 ± 20 kHz, blanking to white.
constexpr Interval kPalDeviationTolerance{0.78e6, 0.82e6};
// IEC 60856-1986 4.7.2: CLV linear velocity 8.4–9.5 m/s.
constexpr Interval kPalLinearVelocityTolerance{8.4, 9.5};
// IEC 60856-1986 9.1.6, Figure 11: 0.5–4.8 MHz, each delay within ±15 ns at
// 2 and 3 MHz, ±20 ns at 4 and 4.43 MHz, ±50 ns at 4.8 MHz.
constexpr Interval kPalGroupDelayFrequencyRangeMhz{0.5, 4.8};
constexpr std::array<double, kIec60856GroupDelayTable.size()>
    kPalGroupDelayToleranceNs = {0.0, 15.0, 15.0, 20.0, 20.0, 50.0};
// IEC 60856-1986 4.19.1: CAV 12 µs p-p at 55 mm and 4.6 µs at 145 mm, with
// the 25 Hz corner; CLV 12 µs p-p, corner 25 Hz at 55 mm and 9 Hz at
// 145 mm.
constexpr double kPalCavTimeBaseLimitInnerUs = 12.0;
constexpr double kPalCavTimeBaseLimitOuterUs = 4.6;
constexpr double kPalClvTimeBaseLimitUs = 12.0;
constexpr double kPalTimeBaseCornerHz = 25.0;
constexpr double kPalClvTimeBaseCornerOuterHz = 9.0;

const StandardLimits& LimitsFor(VideoStandard standard) {
  static const StandardLimits ntsc{
      .standard = VideoStandard::kNtsc,
      .pre_emphasis_t1_tolerance = kPreEmphasisT1Tolerance,
      .pre_emphasis_t2_tolerance = kPreEmphasisT2Tolerance,
      .blanking_tolerance = kBlankingTolerance,
      .deviation_tolerance = kDeviationTolerance,
      .linear_velocity_tolerance = kLinearVelocityTolerance,
      .group_delay_clause = "§9.1.7",
      .group_delay_tolerance_text =
          "§9.1.7 Figure 8 tolerance (the six table frequencies, each delay "
          "within ±15 ns at 2, 3 and 3.58 MHz, ±30 ns at 4 MHz and ±50 ns "
          "at 4.2 MHz)",
      .group_delay_frequency_range_mhz = kGroupDelayFrequencyRangeMhz,
      .group_delay_tolerance_ns = {kGroupDelayToleranceNs[0],
                                   kGroupDelayToleranceNs[1],
                                   kGroupDelayToleranceNs[2],
                                   kGroupDelayToleranceNs[3],
                                   kGroupDelayToleranceNs[4],
                                   kGroupDelayToleranceNs[5]},
      .cav_time_base_limit_inner_us = kCavTimeBaseLimitInnerUs,
      .cav_time_base_limit_outer_us = kCavTimeBaseLimitOuterUs,
      .clv_time_base_limit_us = kClvTimeBaseLimitUs,
      .time_base_corner_hz = kTimeBaseCornerHz,
      .clv_time_base_corner_outer_hz = kClvTimeBaseCornerOuterHz,
      .hfmi_figure = "Figure 18"};
  static const StandardLimits pal{
      .standard = VideoStandard::kPal,
      .pre_emphasis_t1_tolerance = kPalPreEmphasisT1Tolerance,
      .pre_emphasis_t2_tolerance = kPalPreEmphasisT2Tolerance,
      .blanking_tolerance = kPalBlankingTolerance,
      .deviation_tolerance = kPalDeviationTolerance,
      .linear_velocity_tolerance = kPalLinearVelocityTolerance,
      .group_delay_clause = "§9.1.6",
      .group_delay_tolerance_text =
          "§9.1.6 Figure 11 tolerance (the six table frequencies, each delay "
          "within ±15 ns at 2 and 3 MHz, ±20 ns at 4 and 4.43 MHz and "
          "±50 ns at 4.8 MHz)",
      .group_delay_frequency_range_mhz = kPalGroupDelayFrequencyRangeMhz,
      .group_delay_tolerance_ns = kPalGroupDelayToleranceNs,
      .cav_time_base_limit_inner_us = kPalCavTimeBaseLimitInnerUs,
      .cav_time_base_limit_outer_us = kPalCavTimeBaseLimitOuterUs,
      .clv_time_base_limit_us = kPalClvTimeBaseLimitUs,
      .time_base_corner_hz = kPalTimeBaseCornerHz,
      .clv_time_base_corner_outer_hz = kPalClvTimeBaseCornerOuterHz,
      .hfmi_figure = "Figure 19"};
  return standard == VideoStandard::kPal ? pal : ntsc;
}

// Gathers range and tolerance outcomes for one validation pass.
class Checker {
 public:
  Checker(const std::vector<std::string>& allowed, VideoStandard standard,
          ProjectDiagnostics* diagnostics)
      : allowed_(allowed.begin(), allowed.end()),
        limits_(&LimitsFor(standard)),
        iec_(LaserVisionStandardName(standard)),
        diagnostics_(diagnostics) {}

  // The standard's tolerances, and "IEC 60857" or "IEC 60856" to cite.
  [[nodiscard]] const StandardLimits& Limits() const { return *limits_; }
  [[nodiscard]] const std::string& Iec() const { return iec_; }
  [[nodiscard]] const StandardTiming& Timing() const {
    return TimingFor(limits_->standard);
  }

  // Errors reported so far.
  [[nodiscard]] std::size_t ErrorCount() const {
    return diagnostics_->errors.size();
  }
  void Error(const std::string& message) {
    diagnostics_->errors.push_back(kErrorPrefix + message);
  }
  void Warning(const std::string& message) {
    diagnostics_->warnings.push_back(kWarningPrefix + message);
  }

  // Returns true when the value is inside its range.
  bool Range(const std::string& path, double value, Interval range) {
    if (range.Contains(value)) {
      return true;
    }
    Error(path + " = " + FormatDouble(value) + " is outside the range " +
          range.Text());
    return false;
  }

  // Records a tolerance outcome for `path`. `description` names the clause
  // and tolerance, for example "IEC 60857 §9.2.4 tolerance 312–328".
  void Tolerance(const std::string& path, bool in_tolerance,
                 const std::string& what, const std::string& description) {
    const bool allowed = allowed_.find(path) != allowed_.end();
    if (in_tolerance) {
      if (allowed) {
        Warning("allow_out_of_tolerance lists " + path +
                ", which is within its IEC tolerance");
      }
      return;
    }
    if (!allowed) {
      Error(what + " is outside the " + description + " (list " + path +
            " in allow_out_of_tolerance to allow it)");
    }
  }

  void NumericTolerance(const std::string& path, double value,
                        Interval tolerance, const std::string& clause) {
    Tolerance(path, tolerance.Contains(value),
              path + " = " + FormatDouble(value),
              clause + " tolerance " + tolerance.Text());
  }

 private:
  std::set<std::string> allowed_;
  const StandardLimits* limits_;
  std::string iec_;
  ProjectDiagnostics* diagnostics_;
};

bool EndsWith(const std::string& text, const std::string& suffix) {
  return text.size() > suffix.size() &&
         text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool IsSha256Hex(const std::string& text) {
  constexpr std::size_t kSha256HexLength = 64;
  return text.size() == kSha256HexLength &&
         std::all_of(text.begin(), text.end(), [](char c) {
           return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
         });
}

void ValidateInput(const InputConfig& input, Checker* checker) {
  if (input.video_path.empty() || !EndsWith(input.video_path, ".cvbs")) {
    checker->Error("input.video_path = '" + input.video_path +
                   "' must name a .cvbs file");
  }
  if (input.first_frame < 0) {
    checker->Error("input.first_frame = " + std::to_string(input.first_frame) +
                   " must be 0 or more");
  }
  if (input.frame_count && *input.frame_count < 1) {
    checker->Error("input.frame_count = " + std::to_string(*input.frame_count) +
                   " must be 1 or more");
  }
}

void ValidateAudioAndEfmInputs(const InputConfig& input, Checker* checker) {
  if (input.audio_pair &&
      (*input.audio_pair < 0 || *input.audio_pair > kMaximumAudioPair)) {
    checker->Error("input.audio_pair = " + std::to_string(*input.audio_pair) +
                   " must be a channel pair 0–7");
  }
  if (input.efm_path && !EndsWith(*input.efm_path, ".efm")) {
    checker->Error("input.efm_path = '" + *input.efm_path +
                   "' must name a .efm file");
  }
  // IEC 60856 Amendment 2 13.4: on a PAL disc with EFM "the analogue audio
  // subcarriers shall not be recorded". A rule, not a tolerance:
  // allow_out_of_tolerance cannot waive it (S6 note, PAL). IEC 60857
  // Amendment 2 13.4 instead records them at −30 dB.
  if (input.audio_pair && input.efm_path &&
      !LaserVisionValuesFor(checker->Limits().standard)
           .analogue_audio_with_efm) {
    checker->Error(
        "input.audio_pair and input.efm_path are both set, but on a " +
        VideoStandardName(checker->Limits().standard) +
        " disc with EFM the analogue audio subcarriers shall not be "
        "recorded (" +
        checker->Iec() +
        " Amendment 2 §13.4); remove one of them. allow_out_of_tolerance "
        "cannot waive this rule");
  }
}

// A1–A4 settings. Parsing has already rejected them without
// input.audio_pair, so the defaults are checked on a run without audio.
void ValidateAudioSettings(const ProjectConfig& config, Checker* checker) {
  const std::string t1 = "audio_pre_emphasis.t1_us";
  if (checker->Range(t1, config.audio_pre_emphasis.t1_us,
                     kAudioPreEmphasisT1RangeUs)) {
    checker->NumericTolerance(
        t1, config.audio_pre_emphasis.t1_us, kAudioPreEmphasisT1ToleranceUs,
        checker->Iec() + " §8.3 Figure 5" +
            (checker->Limits().standard == VideoStandard::kNtsc
                 ? " (IEC 60856 Figure 5)"
                 : ""));
  }
  const AudioSubcarrierModulatorConfig& modulator =
      config.audio_subcarrier_modulator;
  // The §8.1 ±150 kHz peak depends on the programme, so it is checked on
  // the WAV, not here (A4 note, decision 2).
  checker->Range("audio_subcarrier_modulator.deviation_khz_at_full_scale",
                 modulator.deviation_khz_at_full_scale,
                 kAudioDeviationRangeKhz);
  // IEC 60857 Amendment 2 13.5 ties the subcarriers' polarity to the EFM.
  // IEC 60856 has no counterpart: its 8.2 allows either polarity, and
  // Amendment 2 13.4 records no subcarriers with EFM (A4 note, PAL).
  if (checker->Limits().standard != VideoStandard::kNtsc) {
    return;
  }
  const std::string polarity = "audio_subcarrier_modulator.polarity";
  checker->Tolerance(
      polarity,
      modulator.polarity == AudioPolarity::kPositive || !config.HasEfm(),
      polarity + " = negative on a disc with EFM",
      checker->Iec() +
          " Amendment 2 §13.5 requirement that MSB = 0 of the EFM data "
          "words corresponds with a positive deviation of the subcarriers");
}

void ValidateEfmSettings(const EfmSignalShaperConfig& config,
                         Checker* checker) {
  const std::string t1 = "efm_signal_shaper.high_pass_t1_us";
  const std::string t2 = "efm_signal_shaper.pre_emphasis_t2_us";
  const std::string t3 = "efm_signal_shaper.pre_emphasis_t3_ns";
  // IEC 60857 Amendment 2 Figure 24 is IEC 60856 Amendment 2 Figure 25.
  const std::string clause =
      checker->Iec() + (checker->Limits().standard == VideoStandard::kPal
                            ? " Amendment 2 Figure 25"
                            : " Amendment 2 Figure 24");
  if (checker->Range(t1, config.high_pass_t1_us, kEfmHighPassT1RangeUs)) {
    checker->NumericTolerance(t1, config.high_pass_t1_us,
                              kEfmHighPassT1ToleranceUs, clause);
  }
  const bool t2_ok =
      checker->Range(t2, config.pre_emphasis_t2_us, kEfmPreEmphasisT2RangeUs);
  const bool t3_ok =
      checker->Range(t3, config.pre_emphasis_t3_ns, kEfmPreEmphasisT3RangeNs);
  if (t2_ok) {
    checker->NumericTolerance(t2, config.pre_emphasis_t2_us,
                              kEfmPreEmphasisT2ToleranceUs, clause);
  }
  if (t3_ok) {
    checker->NumericTolerance(t3, config.pre_emphasis_t3_ns,
                              kEfmPreEmphasisT3ToleranceNs, clause);
  }
  const std::string cutoff = "efm_signal_shaper.low_pass_cutoff_mhz";
  if (checker->Range(cutoff, config.low_pass_cutoff_mhz,
                     kEfmLowPassCutoffRangeMhz)) {
    checker->NumericTolerance(cutoff, config.low_pass_cutoff_mhz,
                              kEfmLowPassCutoffToleranceMhz,
                              checker->Iec() + " Amendment 2 §13.1.2");
  }
  // Figure 24 boosts between 1/t2 and 1/t3, so the pole is the lower
  // frequency.
  if (t2_ok && t3_ok &&
      config.pre_emphasis_t2_us * kNsPerUs <= config.pre_emphasis_t3_ns) {
    checker->Error(t2 + " = " + FormatDouble(config.pre_emphasis_t2_us) +
                   " µs must be greater than " + t3 + " = " +
                   FormatDouble(config.pre_emphasis_t3_ns) + " ns");
  }
}

// S6 levels. Fills the analogue level's default (decision 4).
void ValidateCombiner(ProjectConfig* config, Checker* checker) {
  RecordingSignalCombinerConfig& combiner = config->recording_signal_combiner;
  const LaserVisionValues& values =
      LaserVisionValuesFor(checker->Limits().standard);
  // On PAL, analogue audio with EFM is already an error (IEC 60856
  // Amendment 2 13.4), and there is no level to check it against.
  if (config->HasAnalogueAudio() &&
      (!config->HasEfm() || values.analogue_audio_with_efm)) {
    const double nominal = config->HasEfm()
                               ? values.analogue_audio_level_with_efm_db
                               : values.analogue_audio_level_db;
    if (!combiner.analogue_level_db) {
      combiner.analogue_level_db = nominal;
    }
    const std::string path = "recording_signal_combiner.analogue_level_db";
    if (checker->Range(path, *combiner.analogue_level_db,
                       kSignalLevelRangeDb)) {
      // The key's range ends below −9.25 dB, the most S6 can record
      // without EFM; with EFM, run setup's solve checks the pair of levels.
      checker->NumericTolerance(
          path, *combiner.analogue_level_db,
          Interval{nominal - values.analogue_audio_level_tolerance_db,
                   nominal + values.analogue_audio_level_tolerance_db},
          checker->Iec() + (config->HasEfm()
                                ? " Amendment 2 §13.4 (a disc with EFM)"
                                : " §7.2.2"));
    }
  }
  const std::string efm = "recording_signal_combiner.efm_level_db";
  if (checker->Range(efm, combiner.efm_level_db, kSignalLevelRangeDb)) {
    checker->NumericTolerance(efm, combiner.efm_level_db, kEfmLevelToleranceDb,
                              checker->Iec() + " Amendment 2 §13.1.5");
  }
}

void ValidateGroupDelay(const GroupDelayPredistorterConfig& config,
                        Checker* checker) {
  const std::string path = "group_delay_predistorter.delay_ns";
  const StandardLimits& limits = checker->Limits();
  checker->Tolerance("group_delay_predistorter.enabled", config.enabled,
                     "group_delay_predistorter.enabled = false",
                     checker->Iec() + " " + limits.group_delay_clause +
                         " requirement that pre-distortion \"shall\" be "
                         "applied");

  const std::vector<GroupDelayPoint>& table = config.delay_table;
  bool in_range = table.size() >= 2 && table.front().frequency_mhz == 0.5 &&
                  table.front().delay_ns == 0.0;
  for (std::size_t index = 0; in_range && index < table.size(); ++index) {
    in_range = limits.group_delay_frequency_range_mhz.Contains(
                   table[index].frequency_mhz) &&
               (index == 0 ||
                table[index].frequency_mhz > table[index - 1].frequency_mhz);
  }
  if (!in_range) {
    checker->Error(path +
                   " must start at [0.5, 0] and have at least two points, "
                   "with frequencies ascending within " +
                   limits.group_delay_frequency_range_mhz.Text() + " MHz");
    return;
  }

  const std::vector<GroupDelayPoint> reference =
      DefaultGroupDelayTable(limits.standard);
  bool in_tolerance = table.size() == reference.size();
  for (std::size_t index = 0; in_tolerance && index < table.size(); ++index) {
    in_tolerance =
        std::abs(table[index].frequency_mhz - reference[index].frequency_mhz) <=
            kFrequencyMatchMhz &&
        std::abs(table[index].delay_ns - reference[index].delay_ns) <=
            limits.group_delay_tolerance_ns[index];
  }
  checker->Tolerance(path, in_tolerance, path,
                     checker->Iec() + " " + limits.group_delay_tolerance_text);
}

void ValidatePreEmphasis(const VideoPreEmphasisConfig& config,
                         Checker* checker) {
  const std::string t1 = "video_pre_emphasis.t1_ns";
  const std::string t2 = "video_pre_emphasis.t2_ns";
  const bool t1_ok = checker->Range(t1, config.t1_ns, kPreEmphasisT1Range);
  const bool t2_ok = checker->Range(t2, config.t2_ns, kPreEmphasisT2Range);
  if (t1_ok && t2_ok && config.t1_ns <= config.t2_ns) {
    checker->Error(t1 + " = " + FormatDouble(config.t1_ns) +
                   " must be greater than " + t2 + " = " +
                   FormatDouble(config.t2_ns));
  }
  if (t1_ok) {
    checker->NumericTolerance(t1, config.t1_ns,
                              checker->Limits().pre_emphasis_t1_tolerance,
                              checker->Iec() + " §9.2.4");
  }
  if (t2_ok) {
    checker->NumericTolerance(t2, config.t2_ns,
                              checker->Limits().pre_emphasis_t2_tolerance,
                              checker->Iec() + " §9.2.4");
  }
}

void ValidateFmModulator(const FmPhaseModulatorConfig& config,
                         Checker* checker) {
  const std::string blanking = "fm_phase_modulator.blanking_hz";
  const std::string deviation = "fm_phase_modulator.deviation_hz";
  if (checker->Range(blanking, config.blanking_hz, kBlankingRange)) {
    checker->NumericTolerance(blanking, config.blanking_hz,
                              checker->Limits().blanking_tolerance,
                              checker->Iec() + " §9.2.2");
  }
  if (checker->Range(deviation, config.deviation_hz, kDeviationRange)) {
    checker->NumericTolerance(deviation, config.deviation_hz,
                              checker->Limits().deviation_tolerance,
                              checker->Iec() + " §9.2.3");
  }
  checker->Range("fm_phase_modulator.initial_phase_rad",
                 config.initial_phase_rad, kInitialPhaseRange);
}

// The aperture corrector (S8 note, "Aperture corrector"). Its strength k is
// largest at the slowest track speed, the start of a CAV run. A long run of
// the drive is exposed to k (laser off) or 1 − k (on), so the threshold
// must lie between them, and k ≥ ½ would invert the drive's low
// frequencies.
void ValidateApertureCorrector(const DiscCutterConfig& config,
                               Checker* checker) {
  if (config.aperture_corrector == ApertureCorrector::kNone) {
    return;
  }
  const std::string path = "disc_cutter.aperture_corrector";
  if (config.exposure_model != ExposureModel::kGaussianSpot) {
    checker->Error(path +
                   " = cosine needs disc_cutter.exposure_model: "
                   "gaussian_spot; it equalises the drive of a spot of "
                   "finite size");
    return;
  }
  if (!checker->Range("disc_cutter.aperture_corrector_delay_ns",
                      config.aperture_corrector_delay_ns,
                      kCorrectorDelayRangeNs)) {
    return;
  }
  constexpr double kMetresPerMm = 1e-3;
  const double speed = config.format == DiscFormat::kCav
                           ? kTwoPi * checker->Timing().frame_rate_hz_value *
                                 config.start_radius_mm * kMetresPerMm
                           : config.linear_velocity_m_s.value_or(0.0);
  if (!(speed > 0.0)) {
    return;
  }
  const double strength = ApertureCorrectorStrength(
      config.cutting_spot_fwhm_um, config.aperture_corrector_delay_ns, speed);
  const double threshold = config.exposure_threshold;
  if (strength >= 0.5 || threshold <= strength || threshold >= 1.0 - strength) {
    checker->Error(path + " = cosine: the corrector's strength k = " +
                   FormatDouble(strength) + " at " + FormatDouble(speed) +
                   " m/s needs k < 0.5 and k < exposure_threshold < 1 − k "
                   "(exposure_threshold = " +
                   FormatDouble(threshold) +
                   "); reduce disc_cutter.cutting_spot_fwhm_um or "
                   "disc_cutter.aperture_corrector_delay_ns");
  }
}

void ValidateDiscCutter(const DiscCutterConfig& config, Checker* checker) {
  checker->Range("disc_cutter.start_radius_mm", config.start_radius_mm,
                 kStartRadiusRange);
  const std::string pitch = "disc_cutter.track_pitch_um";
  if (checker->Range(pitch, config.track_pitch_um, kTrackPitchRange)) {
    checker->NumericTolerance(pitch, config.track_pitch_um,
                              kTrackPitchTolerance, checker->Iec() + " §4.15");
  }
  checker->Range("disc_cutter.cutting_spot_fwhm_um",
                 config.cutting_spot_fwhm_um, kCuttingSpotRangeUm);
  checker->Range("disc_cutter.exposure_threshold", config.exposure_threshold,
                 kExposureThresholdRange);
  ValidateApertureCorrector(config, checker);
  const std::string velocity = "disc_cutter.linear_velocity_m_s";
  if (config.format == DiscFormat::kCav) {
    if (config.linear_velocity_m_s) {
      checker->Error(velocity +
                     " applies to clv only; a CAV disc turns once per frame "
                     "(" +
                     checker->Iec() + " §4.7.1)");
    }
    return;
  }
  if (!config.linear_velocity_m_s) {
    checker->Error(velocity + " is required when disc_cutter.format is clv");
    return;
  }
  if (checker->Range(velocity, *config.linear_velocity_m_s,
                     kLinearVelocityRange)) {
    checker->NumericTolerance(velocity, *config.linear_velocity_m_s,
                              checker->Limits().linear_velocity_tolerance,
                              checker->Iec() + " §4.7.2");
  }
}

// The Figure 18 band at `track_pitch_um`, or nothing outside 1.4–2.0 µm.
std::optional<Interval> Figure18Band(double track_pitch_um) {
  if (track_pitch_um < kFigure18PitchLowUm ||
      track_pitch_um > kFigure18PitchHighUm) {
    return std::nullopt;
  }
  const double fraction = (track_pitch_um - kFigure18PitchLowUm) /
                          (kFigure18PitchHighUm - kFigure18PitchLowUm);
  return Interval{
      kFigure18BandAtLowPitch.low + fraction * (kFigure18BandAtHighPitch.low -
                                                kFigure18BandAtLowPitch.low),
      kFigure18BandAtLowPitch.high + fraction * (kFigure18BandAtHighPitch.high -
                                                 kFigure18BandAtLowPitch.high)};
}

// Checks an HFMI against Figure 18, reported under `path`.
void Figure18Tolerance(const std::string& path, const std::string& what,
                       double hfmi, double track_pitch_um, Checker* checker) {
  const std::optional<Interval> band = Figure18Band(track_pitch_um);
  if (!band) {
    checker->Tolerance(path, false, what,
                       checker->Iec() + " " + checker->Limits().hfmi_figure +
                           " band, which is defined only for track pitches "
                           "1.4–2.0 µm (disc_cutter.track_pitch_um = " +
                           FormatDouble(track_pitch_um) + ")");
    return;
  }
  checker->Tolerance(path, band->Contains(hfmi), what,
                     checker->Iec() + " " + checker->Limits().hfmi_figure +
                         " band " + band->Text() + " at track pitch " +
                         FormatDouble(track_pitch_um) + " µm");
}

void ValidateDiscReplicator(const DiscReplicatorConfig& config,
                            const OpticalReadoutConfig& readout,
                            double track_pitch_um, Checker* checker) {
  const std::string width = "disc_replicator.pit_width_um";
  if (!config.HasGeometry()) {
    if (config.pit_depth_nm || config.depth_transfer != 1.0 ||
        config.wall_angle_deg != 0.0) {
      checker->Error(width +
                     " is required when disc_replicator sets pit geometry "
                     "(the sources disagree on the width, so it has no "
                     "default)");
    }
    return;
  }
  bool ok = checker->Range(width, config.pit_width_um.value_or(0.0),
                           kPitWidthRangeUm);
  if (config.pit_depth_nm) {
    ok = checker->Range("disc_replicator.pit_depth_nm", *config.pit_depth_nm,
                        kPitDepthRangeNm) &&
         ok;
  }
  ok = checker->Range("disc_replicator.depth_transfer", config.depth_transfer,
                      kDepthTransferRange) &&
       ok;
  ok = checker->Range("disc_replicator.wall_angle_deg", config.wall_angle_deg,
                      kWallAngleRangeDeg) &&
       ok;
  if (readout.hfmi) {
    checker->Error(
        "optical_readout.hfmi must not be set with disc_replicator pit "
        "geometry: the HFMI then follows from the geometry");
    ok = false;
  }
  const std::optional<PitCrossSection> section =
      PitCrossSectionFromConfig(config);
  if (!ok || !section) {
    return;
  }
  const PitCrossSection& pit = *section;
  if (pit.wall_run_m >= pit.width_m) {
    checker->Error("disc_replicator.wall_angle_deg = " +
                   FormatDouble(config.wall_angle_deg) +
                   " leaves no pit floor: the walls' horizontal run, " +
                   FormatDouble(pit.wall_run_m * kUmPerMetre) +
                   " µm, must be less than disc_replicator.pit_width_um");
    return;
  }
  // IEC 60857-1986 12.3: the HFMI is a property of the disc, measured on the
  // 11 reference system, so it is predicted with the reference optics, not
  // the player's (S9 note, "Predicted HFMI").
  const LaserVisionValues& reference =
      LaserVisionValuesFor(checker->Limits().standard);
  const double hfmi =
      readout.model == ReadoutModel::kLinear
          ? PredictedHfmi(reference.readout_numerical_aperture,
                          reference.readout_rim_intensity, pit)
          : PredictedPhasePitHfmi(reference.readout_numerical_aperture,
                                  reference.readout_rim_intensity, pit);
  Figure18Tolerance(
      width,
      "the HFMI predicted from the pit geometry, " + FormatDouble(hfmi) + ",",
      hfmi, track_pitch_um, checker);
}

// A noise key and its seed (S9 note, "Surface noise"; S12 note, "Detector
// noise").
void ValidateNoiseKeys(const std::string& block,
                       const std::optional<double>& cnr_db, std::int64_t seed,
                       Checker* checker) {
  if (cnr_db) {
    checker->Range(block + ".noise_cnr_db", *cnr_db, kNoiseCnrRangeDb);
  }
  if (seed < 0) {
    checker->Error(block + ".seed = " + std::to_string(seed) +
                   " must be 0 or more");
  }
}

// A block's spur lines (S12 and S13 notes, "Spurs"): each frequency
// below the capture's Nyquist frequency, 20 MHz, and each level in range.
void ValidateSpurs(const std::string& block,
                   const std::vector<SpurConfig>& spurs, Checker* checker) {
  for (std::size_t index = 0; index < spurs.size(); ++index) {
    const std::string at = block + ".spurs[" + std::to_string(index) + "]";
    checker->Range(at + ".frequency_hz", spurs[index].frequency_hz,
                   kSpurFrequencyRangeHz);
    checker->Range(at + ".level_db", spurs[index].level_db, kSpurLevelRangeDb);
    checker->Range(at + ".phase_deg", spurs[index].phase_deg, kPhaseRangeDeg);
  }
}

// A [low, high] defect range: both ends in `range`, low ≤ high.
void ValidateDefectRange(const std::string& path, DefectRange value,
                         Interval range, Checker* checker) {
  const bool low = checker->Range(path + "[0]", value.low, range);
  const bool high = checker->Range(path + "[1]", value.high, range);
  if (low && high && value.low > value.high) {
    checker->Error(path + " = [" + FormatDouble(value.low) + ", " +
                   FormatDouble(value.high) +
                   "] must not have its low end above its high end");
  }
}

// disc_replicator.defects: every key in its range (S9 note, "Disc
// defects"). The §12.2.1 bound depends on the run's speed and is checked
// by ValidateAgainstInput().
void ValidateDefects(const DefectsConfig& config, Checker* checker) {
  const std::string path = "disc_replicator.defects";
  if (config.seed < 0) {
    checker->Error(path + ".seed = " + std::to_string(config.seed) +
                   " must be 0 or more");
  }
  const std::string spots = path + ".spots";
  checker->Range(spots + ".density_per_cm2", config.spots.density_per_cm2,
                 kDefectDensityRangePerCm2);
  if (config.spots.size_law != DefectSizeLaw::kInverseSquare) {
    checker->Range(spots + ".size_b_per_um", config.spots.size_b_per_um,
                   kDefectSizeBRangePerUm);
  }
  const bool min_ok = checker->Range(
      spots + ".size_min_um", config.spots.size_min_um, kDefectSpotSizeRangeUm);
  const bool max_ok = checker->Range(
      spots + ".size_max_um", config.spots.size_max_um, kDefectSpotSizeRangeUm);
  if (min_ok && max_ok &&
      config.spots.size_min_um >= config.spots.size_max_um) {
    checker->Error(spots +
                   ".size_min_um = " + FormatDouble(config.spots.size_min_um) +
                   " must be below " + spots +
                   ".size_max_um = " + FormatDouble(config.spots.size_max_um));
  }
  ValidateDefectRange(spots + ".aspect_ratio", config.spots.aspect_ratio,
                      kDefectAspectRange, checker);
  ValidateDefectRange(spots + ".depth", config.spots.depth,
                      kDefectFractionRange, checker);
  checker->Range(spots + ".modulation_share", config.spots.modulation_share,
                 kDefectFractionRange);

  const std::string scratches = path + ".scratches";
  checker->Range(scratches + ".count_per_side", config.scratches.count_per_side,
                 kDefectScratchCountRange);
  ValidateDefectRange(scratches + ".length_mm", config.scratches.length_mm,
                      kDefectScratchLengthRangeMm, checker);
  ValidateDefectRange(scratches + ".width_um", config.scratches.width_um,
                      kDefectScratchWidthRangeUm, checker);
  ValidateDefectRange(scratches + ".angle_deg", config.scratches.angle_deg,
                      kDefectScratchAngleRangeDeg, checker);
  ValidateDefectRange(scratches + ".depth", config.scratches.depth,
                      kDefectFractionRange, checker);
  checker->Range(scratches + ".modulation_share",
                 config.scratches.modulation_share, kDefectFractionRange);

  const std::string defocused = path + ".defocused";
  checker->Range(defocused + ".density_per_cm2",
                 config.defocused.density_per_cm2, kDefectDensityRangePerCm2);
  ValidateDefectRange(defocused + ".diameter_um", config.defocused.diameter_um,
                      kDefectDiameterRangeUm, checker);
  ValidateDefectRange(defocused + ".distance_mm", config.defocused.distance_mm,
                      kDefectDistanceRangeMm, checker);
  ValidateDefectRange(defocused + ".depth", config.defocused.depth,
                      kDefectFractionRange, checker);

  if (const std::optional<RotDefectsConfig>& rot = config.rot) {
    const std::string at = path + ".rot";
    checker->Range(at + ".coverage", rot->coverage, kDefectFractionRange);
    const bool key_ok =
        checker->Range(at + ".cnr_db", rot->cnr_db, kNoiseCnrRangeDb);
    const bool slope_ok = checker->Range(at + ".cnr_db_per_mm",
                                         rot->cnr_db_per_mm, kRotSlopeRangeDb);
    // The local key stays within the noise keys' range over the
    // programme area, 55–145 mm.
    const double outer =
        rot->cnr_db +
        (rot->cnr_db_per_mm * (kRotOuterRadiusMm - kRotReferenceRadiusMm));
    if (key_ok && slope_ok && !kNoiseCnrRangeDb.Contains(outer)) {
      checker->Error(at + ": the local key at " +
                     FormatDouble(kRotOuterRadiusMm) + " mm, " +
                     FormatDouble(outer) + " dB, is outside [" +
                     FormatDouble(kNoiseCnrRangeDb.low) + ", " +
                     FormatDouble(kNoiseCnrRangeDb.high) + "]");
    }
    const bool loss_ok =
        checker->Range(at + ".loss_db", rot->loss_db, kRotLossRangeDb);
    const bool loss_slope_ok = checker->Range(
        at + ".loss_db_per_mm", rot->loss_db_per_mm, kRotSlopeRangeDb);
    const double outer_loss =
        rot->loss_db +
        (rot->loss_db_per_mm * (kRotOuterRadiusMm - kRotReferenceRadiusMm));
    if (loss_ok && loss_slope_ok && !kRotLossRangeDb.Contains(outer_loss)) {
      checker->Error(at + ": the loss at " + FormatDouble(kRotOuterRadiusMm) +
                     " mm, " + FormatDouble(outer_loss) + " dB, is outside [" +
                     FormatDouble(kRotLossRangeDb.low) + ", " +
                     FormatDouble(kRotLossRangeDb.high) + "]");
    }
  }
}

// D4: each class's longest chord along the track, over the run's slowest
// track speed, within §12.2.1's 100 µs (S9 note, "The bound").
void ValidateDefectsAgainstRun(const ProjectConfig& config,
                               std::int64_t frame_count, Checker* checker) {
  if (!config.disc_replicator.defects) {
    return;
  }
  const CuttingTrajectory cutting(config.disc_cutter, checker->Timing());
  const double duration_s =
      static_cast<double>(frame_count) / checker->Timing().frame_rate_hz_value;
  const double speed =
      std::min(cutting.SpeedAt(0.0), cutting.SpeedAt(duration_s));
  const LongestDefectChords chords =
      LongestDefectChordsFor(*config.disc_replicator.defects,
                             config.optical_readout.numerical_aperture);
  const auto check = [&](const std::string& path, double chord_m,
                         const std::string& what) {
    if (chord_m <= 0.0) {
      return;
    }
    const double duration = chord_m / speed;
    checker->Tolerance(
        path, duration <= kMaximumDropoutS,
        path + ": the longest dropout " + what + " can cause, " +
            FormatDouble(std::round(duration * kUsPerSecond *
                                    kDurationMessageStepsPerUs) /
                         kDurationMessageStepsPerUs) +
            " µs at " +
            FormatDouble(std::round(speed * kSpeedMessageStepsPerMS) /
                         kSpeedMessageStepsPerMS) +
            " m/s,",
        checker->Iec() + " §12.2.1 limit of 100 µs");
  };
  check("disc_replicator.defects.spots.size_max_um", chords.spot_m, "a spot");
  check("disc_replicator.defects.scratches.width_um", chords.scratch_m,
        "a scratch");
  check("disc_replicator.defects.defocused.diameter_um", chords.defocused_m,
        "a defocused defect");
}

// The ranges of playback_mechanics.time_base (S10 note, keys table).
// Returns true when every key is inside its range.
bool ValidateTimeBase(const TimeBaseConfig& time_base, Checker* checker) {
  const std::string path = "playback_mechanics.time_base";
  bool ok = true;
  ok &= checker->Range(path + ".sinusoid.us_pp", time_base.sinusoid.us_pp,
                       kTimeBaseErrorRangeUs);
  ok &= checker->Range(path + ".sinusoid.hz", time_base.sinusoid.hz,
                       kTimeBaseErrorFrequencyRangeHz);
  ok &= checker->Range(path + ".sinusoid.phase_deg",
                       time_base.sinusoid.phase_deg, kPhaseRangeDeg);
  if (time_base.rotation_harmonics.size() > kMaximumHarmonics) {
    checker->Error(path + ".rotation_harmonics has " +
                   std::to_string(time_base.rotation_harmonics.size()) +
                   " entries; at most " + std::to_string(kMaximumHarmonics));
    ok = false;
  }
  std::set<std::int64_t> orders;
  for (std::size_t index = 0; index < time_base.rotation_harmonics.size();
       ++index) {
    const RotationHarmonicConfig& harmonic =
        time_base.rotation_harmonics[index];
    const std::string entry =
        path + ".rotation_harmonics[" + std::to_string(index) + "]";
    ok &= checker->Range(entry + ".order", static_cast<double>(harmonic.order),
                         kHarmonicOrderRange);
    if (!orders.insert(harmonic.order).second) {
      checker->Error(entry + ".order = " + std::to_string(harmonic.order) +
                     " repeats an earlier entry's order");
      ok = false;
    }
    ok &= checker->Range(entry + ".us_pp", harmonic.us_pp,
                         kHarmonicAmplitudeRangeUs);
    ok &= checker->Range(entry + ".us_pp_per_mm", harmonic.us_pp_per_mm,
                         kHarmonicSlopeRangeUsPerMm);
    ok &= checker->Range(entry + ".phase_deg", harmonic.phase_deg,
                         kPhaseRangeDeg);
  }
  const TimeBaseWanderConfig& wander = time_base.wander;
  ok &=
      checker->Range(path + ".wander.ns_rms", wander.ns_rms, kWanderRmsRangeNs);
  const bool low_ok =
      checker->Range(path + ".wander.low_hz", wander.low_hz, kWanderLowRangeHz);
  const bool high_ok = checker->Range(path + ".wander.high_hz", wander.high_hz,
                                      kWanderHighRangeHz);
  ok &= low_ok && high_ok;
  if (low_ok && high_ok && !(wander.low_hz < wander.high_hz)) {
    checker->Error(path + ".wander.low_hz = " + FormatDouble(wander.low_hz) +
                   " must be below high_hz = " + FormatDouble(wander.high_hz));
    ok = false;
  }
  ok &= checker->Range(path + ".wander.slope", wander.slope, kWanderSlopeRange);
  ok &= checker->Range(path + ".speed_offset_ppm", time_base.speed_offset_ppm,
                       kSpeedOffsetRangePpm);
  ok &=
      checker->Range(path + ".speed_drift_ppm_per_s",
                     time_base.speed_drift_ppm_per_s, kSpeedDriftRangePpmPerS);
  return ok;
}

// The loss-of-tracking keys of playback_mechanics.playback (S10 note,
// "Loss of tracking", "Start-up").
void ValidateLossOfTracking(const ProjectConfig& project,
                            const PlaybackConfig& playback, double duration_s,
                            Checker* checker) {
  const std::string path = "playback_mechanics.playback";
  constexpr double kUsPerSecond = 1e6;
  constexpr double kHalf = 0.5;
  const std::size_t errors = checker->ErrorCount();
  if (!project.disc_replicator.HasGeometry() ||
      project.optical_readout.adjacent_tracks != AdjacentTracks::kRecorded) {
    checker->Error(path +
                   " moves the spot off the track (crossing_us, residual_um, "
                   "open_loop or start_up): that needs "
                   "disc_replicator.pit_width_um and "
                   "optical_readout.adjacent_tracks = recorded, so that the "
                   "readout reads the tracks the spot crosses");
  }
  const double half_pitch_um = kHalf * project.disc_cutter.track_pitch_um;
  const double blanking_us = checker->Timing().field_blanking_s * kUsPerSecond;
  for (std::size_t index = 0; index < playback.jumps.size(); ++index) {
    const TrackJumpConfig& jump = playback.jumps[index];
    const std::string at = path + ".jumps[" + std::to_string(index) + "]";
    // A commanded jump of one track (still frame, step) crosses within the
    // field blanking (BBC RD 1986/01 §1.1). The captures' searches cross
    // many tracks in 1.2–4.3 ms, past it (S10 note, "Loss of tracking";
    // signal-loss plan Task 2.1), so a longer jump is not bounded by it.
    if (checker->Range(at + ".crossing_us", jump.crossing_us,
                       kCrossingRangeUs) &&
        jump.kind == TrackJumpKind::kCommanded && std::abs(jump.tracks) <= 1 &&
        jump.crossing_us > blanking_us) {
      checker->Error(at + ".crossing_us = " + FormatDouble(jump.crossing_us) +
                     " is longer than the field-blanking interval, " +
                     FormatDouble(blanking_us) +
                     " µs (ITU-R BT.1700 Table 2 item j): a commanded jump "
                     "of one track crosses within the field blanking");
    }
    if (checker->Range(at + ".residual_um", jump.residual_um,
                       kResidualRangeUm) &&
        std::abs(jump.residual_um) > half_pitch_um) {
      checker->Error(at + ".residual_um = " + FormatDouble(jump.residual_um) +
                     " is more than half the track pitch, " +
                     FormatDouble(half_pitch_um) +
                     " µm: the servo would capture the neighbouring track");
    }
  }
  for (std::size_t index = 0; index < playback.open_loop.size(); ++index) {
    const OpenLoopConfig& span = playback.open_loop[index];
    const std::string at = path + ".open_loop[" + std::to_string(index) + "]";
    checker->Range(at + ".duration_ms", span.duration_ms, kOpenLoopRangeMs);
  }
  if (const std::optional<StartUpConfig>& start = playback.start_up) {
    const std::string at = path + ".start_up";
    checker->Range(at + ".speed_fraction", start->speed_fraction,
                   kStartSpeedRange);
    checker->Range(at + ".run_up_ms", start->run_up_ms, kRunUpRangeMs);
    if (checker->Range(at + ".focus_start_um", start->focus_start_um,
                       kFocusStartRangeUm) &&
        start->focus_start_um != 0.0) {
      checker->Range(at + ".focus_rate_um_per_ms", start->focus_rate_um_per_ms,
                     kFocusRateRangeUmPerMs);
      // The focus path ends at the static focus error, which must lie
      // within what the readout renders (S11 note, "Loss of tracking").
      constexpr double kMetresPerUm = 1e-6;
      const double limit_um =
          FocusSignalLimit(project.disc_cutter.track_pitch_um * kMetresPerUm,
                           project.optical_readout.numerical_aperture) /
          kMetresPerUm;
      if (!(std::abs(project.playback_mechanics.focus_error_um) <= limit_um)) {
        checker->Error(
            at +
            ".focus_start_um needs |playback_mechanics.focus_error_um| "
            "within the readout's focus limit, " +
            FormatDouble(limit_um) +
            " µm at this pitch and aperture, where the focus path ends");
      }
    }
  }
  const bool servo_ok =
      checker->Range(path + ".tracking_servo.damping",
                     playback.tracking_servo.damping, kServoDampingRange) &&
      checker->Range(path + ".tracking_servo.natural_frequency_rad_s",
                     playback.tracking_servo.natural_frequency_rad_s,
                     kServoNaturalRangeRadS);
  if (!servo_ok || checker->ErrorCount() != errors) {
    return;
  }
  // Each event in turn, each within the playback, and none starting before
  // the one before has finished moving the spot.
  const std::vector<PlaybackEventSpan> spans =
      PlaybackEventSpans(playback, checker->Timing());
  for (std::size_t k = 0; k < spans.size(); ++k) {
    const PlaybackEventSpan& span = spans[k];
    if (!(span.end_s < duration_s)) {
      checker->Error(
          path + ": " + span.what + " at " + FormatDouble(span.start_s) +
          " s lasts until " + FormatDouble(span.end_s) +
          " s, beyond the playback's end, " + FormatDouble(duration_s) + " s");
    }
    if (k + 1 < spans.size() && spans[k + 1].start_s < span.end_s) {
      checker->Error(path + ": " + spans[k + 1].what + " at " +
                     FormatDouble(spans[k + 1].start_s) + " s starts before " +
                     span.what + " at " + FormatDouble(span.start_s) +
                     " s has finished, at " + FormatDouble(span.end_s) + " s");
    }
  }
}

// playback_mechanics.playback on its own (S10 note, "Playback events");
// its fit to the run is checked by ValidatePlaybackAgainstRun().
void ValidatePlayback(const ProjectConfig& project,
                      const PlaybackConfig& playback, Checker* checker) {
  const std::string path = "playback_mechanics.playback";
  constexpr double kUsPerSecond = 1e6;
  if (playback.field_count < 1) {
    checker->Error(path +
                   ".field_count = " + std::to_string(playback.field_count) +
                   " must be at least 1");
  }
  if (playback.start_frame < 0) {
    checker->Error(path + ".start_frame = " +
                   std::to_string(playback.start_frame) + " must be 0 or more");
  }
  if (playback.start_field != 1 && playback.start_field != 2) {
    checker->Error(path + ".start_field = " +
                   std::to_string(playback.start_field) + " must be 1 or 2");
  }
  const double field_us = FieldPeriod(checker->Timing()) * kUsPerSecond;
  if (!(playback.start_offset_us >= 0.0 &&
        playback.start_offset_us < field_us)) {
    checker->Error(
        path + ".start_offset_us = " + FormatDouble(playback.start_offset_us) +
        " must be at least 0 and less than a field period, " +
        FormatDouble(field_us) + " µs");
  }
  const double duration_s =
      PlaybackFieldStart(checker->Timing(), playback.field_count, 0.0);
  const double offset_s = playback.start_offset_us / kUsPerSecond;
  for (std::size_t index = 0; index < playback.jumps.size(); ++index) {
    const TrackJumpConfig& jump = playback.jumps[index];
    const std::string at = path + ".jumps[" + std::to_string(index) + "]";
    const bool commanded = jump.kind == TrackJumpKind::kCommanded;
    if (commanded && project.disc_cutter.format != DiscFormat::kCav) {
      checker->Error(at +
                     " is a commanded jump on a CLV disc: commanded jumps "
                     "are the field-aligned modes of play, and CLV does not "
                     "allow still pictures (" +
                     checker->Iec() + ", introduction)");
      continue;
    }
    if (jump.repeat < 0) {
      checker->Error(at + ".repeat = " + std::to_string(jump.repeat) +
                     " must be 0 or more");
      continue;
    }
    if (jump.repeat > 0 && commanded && jump.every_fields < 1) {
      checker->Error(at +
                     ".every_fields = " + std::to_string(jump.every_fields) +
                     " must be at least 1 when repeat is more than 0");
      continue;
    }
    if (jump.repeat > 0 && !commanded && !(jump.every_s > 0.0)) {
      checker->Error(at + ".every_s = " + FormatDouble(jump.every_s) +
                     " must be more than 0 when repeat is more than 0");
      continue;
    }
    // The first and the last of the jump and its repeats.
    const double first_s =
        commanded ? PlaybackFieldStart(checker->Timing(), jump.field, offset_s)
                  : jump.time_s;
    const double last_s =
        commanded
            ? PlaybackFieldStart(checker->Timing(),
                                 jump.field + (jump.repeat * jump.every_fields),
                                 offset_s)
            : jump.time_s + (static_cast<double>(jump.repeat) * jump.every_s);
    if (!(first_s > 0.0) || !(last_s < duration_s)) {
      checker->Error(at + (commanded ? " (field " : " (time ") +
                     (commanded ? std::to_string(jump.field)
                                : FormatDouble(jump.time_s) + " s") +
                     ", with its repeats) must fall after the playback's "
                     "start and before its end, " +
                     FormatDouble(duration_s) + " s");
    }
  }
  if (project.player_front_end.mtf_equaliser == MtfEqualiser::kInverse) {
    checker->Error(
        "player_front_end.mtf_equaliser = inverse cannot be combined with "
        "playback_mechanics.playback: the diagnostic equaliser rebuilds the "
        "RF from the pit edges along one forward read");
  }
  if (playback.HasLossOfTracking()) {
    ValidateLossOfTracking(project, playback, duration_s, checker);
  }
}

void ValidatePlaybackMechanics(const ProjectConfig& project, Checker* checker) {
  const PlaybackMechanicsConfig& config = project.playback_mechanics;
  if (config.playback) {
    ValidatePlayback(project, *config.playback, checker);
  }
  // The §4.18.1, §4.19.1 and §11.3.2 tolerances depend on the run's radii
  // and are checked by ValidateAgainstInput().
  checker->Range("playback_mechanics.eccentricity_um", config.eccentricity_um,
                 kEccentricityRangeUm);
  checker->Range("playback_mechanics.eccentricity_phase_deg",
                 config.eccentricity_phase_deg, kPhaseRangeDeg);
  ValidateTimeBase(config.time_base, checker);
  checker->Range("playback_mechanics.focus_error_um", config.focus_error_um,
                 kFocusErrorRangeUm);
  const bool radial_ok =
      checker->Range("playback_mechanics.radial_tilt_mrad",
                     config.radial_tilt_mrad, kTiltRangeMrad);
  const bool tangential_ok =
      checker->Range("playback_mechanics.tangential_tilt_mrad",
                     config.tangential_tilt_mrad, kTiltRangeMrad);
  if (radial_ok && tangential_ok) {
    const double tilt =
        std::sqrt((config.radial_tilt_mrad * config.radial_tilt_mrad) +
                  (config.tangential_tilt_mrad * config.tangential_tilt_mrad));
    const bool in_tolerance = tilt <= kMaximumTiltMrad;
    for (const auto& [path, value] :
         {std::pair<std::string, double>{"playback_mechanics.radial_tilt_mrad",
                                         config.radial_tilt_mrad},
          std::pair<std::string, double>{
              "playback_mechanics.tangential_tilt_mrad",
              config.tangential_tilt_mrad}}) {
      checker->Tolerance(path, value == 0.0 || in_tolerance,
                         path + " = " + FormatDouble(value) + " (total tilt " +
                             FormatDouble(tilt) + " mrad)",
                         checker->Iec() + " §11.3.1 limit of 10 mrad");
    }
  }
  const std::string offset = "playback_mechanics.tracking_offset_um";
  if (checker->Range(offset, config.tracking_offset_um,
                     kTrackingOffsetRangeUm) &&
      config.tracking_offset_um != 0.0) {
    if (!project.disc_replicator.HasGeometry()) {
      checker->Error(offset +
                     " needs disc_replicator.pit_width_um: pits read as "
                     "stripes span every track, so the spot's position "
                     "across the track has no effect");
    }
    constexpr double kHalf = 0.5;
    const double half_pitch_um = kHalf * project.disc_cutter.track_pitch_um;
    if (std::abs(config.tracking_offset_um) > half_pitch_um) {
      checker->Error(offset + " = " + FormatDouble(config.tracking_offset_um) +
                     " is more than half the track pitch, " +
                     FormatDouble(half_pitch_um) +
                     " µm: the servo would hold the neighbouring track");
    }
  }
  const bool affects_readout = project.disc_replicator.HasGeometry() ||
                               config.HasAberration() ||
                               config.tracking_offset_um != 0.0;
  const bool inverse =
      project.player_front_end.mtf_equaliser == MtfEqualiser::kInverse;
  if (affects_readout && inverse) {
    checker->Error(
        "player_front_end.mtf_equaliser = inverse cannot be combined with "
        "disc_replicator pit geometry or a playback_mechanics focus error, "
        "tilt or tracking offset: the diagnostic equaliser inverts the "
        "nominal readout only");
  }
  if (inverse && (project.disc_replicator.noise_cnr_db ||
                  project.player_front_end.noise_cnr_db ||
                  HasRot(project.disc_replicator))) {
    checker->Error(
        "player_front_end.mtf_equaliser = inverse cannot be combined with "
        "noise (disc_replicator.noise_cnr_db, disc_replicator.defects.rot or "
        "player_front_end.noise_cnr_db): the diagnostic equaliser rebuilds "
        "the RF from the pit edges and is noiseless");
  }
}

void ValidateOpticalReadout(OpticalReadoutConfig* config, double track_pitch_um,
                            bool has_geometry, Checker* checker) {
  const std::string na = "optical_readout.numerical_aperture";
  const std::string rim = "optical_readout.rim_intensity";
  const std::string hfmi_path = "optical_readout.hfmi";
  const bool na_ok =
      checker->Range(na, config->numerical_aperture, kNumericalApertureRange);
  const bool rim_ok =
      checker->Range(rim, config->rim_intensity, kRimIntensityRange);
  if (na_ok) {
    checker->NumericTolerance(na, config->numerical_aperture,
                              kNumericalApertureTolerance,
                              checker->Iec() + " §11.1.2");
  }
  if (rim_ok) {
    checker->NumericTolerance(rim, config->rim_intensity,
                              kRimIntensityTolerance,
                              checker->Iec() + " §11.1.3");
  }
  if (!config->model) {
    config->model =
        has_geometry ? ReadoutModel::kPhasePit : ReadoutModel::kLinear;
  }
  if (*config->model == ReadoutModel::kPhasePit && !has_geometry) {
    checker->Error(
        "optical_readout.model = phase_pit needs "
        "disc_replicator.pit_width_um: a phase pit read as a stripe across "
        "every track diffracts no fundamental at 50 % duty, so the model "
        "reads pits of finite width only");
  }
  if (!na_ok || !rim_ok || has_geometry) {
    return;
  }

  // S11 note: the linear readout gives HFMI = m·(4/π)·H(802 pits/mm), and
  // the pit contrast m cannot exceed 1. The default is that limit.
  const double maximum =
      MaximumHfmi(config->numerical_aperture, config->rim_intensity);
  if (!config->hfmi) {
    config->hfmi = maximum;
  }
  const double hfmi = *config->hfmi;
  if (hfmi <= 0.0 || hfmi > maximum) {
    checker->Error(hfmi_path + " = " + FormatDouble(hfmi) +
                   " is outside the range the linear readout can give: above "
                   "0 and at most " +
                   FormatDouble(maximum) +
                   " (pit contrast m ≤ 1 at these optics)");
    return;
  }

  Figure18Tolerance(hfmi_path, hfmi_path + " = " + FormatDouble(hfmi), hfmi,
                    track_pitch_um, checker);
}

void ValidateAdjacentTracks(const ProjectConfig& config, Checker* checker) {
  if (config.optical_readout.adjacent_tracks == AdjacentTracks::kRecorded &&
      !config.disc_replicator.HasGeometry()) {
    checker->Error(
        "optical_readout.adjacent_tracks = recorded needs "
        "disc_replicator.pit_width_um: pits read as stripes span every "
        "track, so there is no neighbouring track to read");
  }
}

void ValidateTaps(const std::vector<TapConfig>& taps, OutputMode mode,
                  bool has_analogue_audio, bool has_efm, Checker* checker) {
  const std::vector<std::string>& names = TapStageNames();
  std::set<std::string> paths;
  for (std::size_t index = 0; index < taps.size(); ++index) {
    const TapConfig& tap = taps[index];
    const std::string path = "diagnostics.taps[" + std::to_string(index) + "]";
    if (std::find(names.begin(), names.end(), tap.stage) == names.end()) {
      std::string accepted;
      for (const std::string& name : names) {
        accepted += (accepted.empty() ? "" : ", ") + name;
      }
      checker->Error(path + ".stage = '" + tap.stage +
                     "' is not a stage with a tap: " + accepted);
    } else if (mode == OutputMode::kCarrierDiagnostic &&
               !IsCarrierDiagnosticTapStage(tap.stage)) {
      checker->Error(path + ".stage = '" + tap.stage +
                     "' does not run with output.mode = carrier_diagnostic, "
                     "which stops after recording_signal_combiner");
    } else if (IsAudioTapStage(tap.stage) && !has_analogue_audio) {
      checker->Error(path + ".stage = '" + tap.stage +
                     "' needs input.audio_pair: the run has no analogue "
                     "audio");
    } else if (IsEfmTapStage(tap.stage) && !has_efm) {
      checker->Error(path + ".stage = '" + tap.stage +
                     "' needs input.efm_path: the run has no EFM");
    }
    if (tap.path.empty()) {
      checker->Error(path + ".path must not be empty");
    } else if (!paths.insert(tap.path).second) {
      checker->Error(path + ".path = '" + tap.path +
                     "' is used by another tap");
    }
    if (tap.first_frame < 0) {
      checker->Error(path + ".first_frame = " +
                     std::to_string(tap.first_frame) + " must be 0 or more");
    }
    if (tap.frame_count < 1) {
      checker->Error(path + ".frame_count = " +
                     std::to_string(tap.frame_count) + " must be 1 or more");
    }
  }
}

void ValidateAllowList(const std::vector<std::string>& allowed,
                       Checker* checker) {
  const std::vector<std::string>& known = ToleranceKeyPaths();
  std::set<std::string> seen;
  for (const std::string& path : allowed) {
    if (std::find(known.begin(), known.end(), path) == known.end()) {
      checker->Error("allow_out_of_tolerance lists '" + path +
                     "', which is not a key with an IEC tolerance");
    }
    if (!seen.insert(path).second) {
      checker->Error("allow_out_of_tolerance lists '" + path + "' twice");
    }
  }
}

void ValidateResolved(const ProjectConfig& config, const ResolvedRecord& record,
                      Checker* checker) {
  const std::pair<const char*, const std::string*> hashes[] = {
      {"resolved.cvbs_sha256", &record.cvbs_sha256},
      {"resolved.meta_sha256", &record.meta_sha256},
      {"resolved.rf_sha256", &record.rf_sha256}};
  for (const auto& [path, value] : hashes) {
    if (!IsSha256Hex(*value)) {
      checker->Error(std::string(path) +
                     " must be 64 lower-case hexadecimal digits");
    }
  }
  if (record.rf_samples_sha256 && !IsSha256Hex(*record.rf_samples_sha256)) {
    checker->Error(
        "resolved.rf_samples_sha256 must be 64 lower-case "
        "hexadecimal digits");
  }
  // An input hash is present exactly when the run has that input.
  struct InputHash {
    const char* path;
    const std::optional<std::string>* value;
    bool expected;
    const char* input;
  };
  // The dropout truth is written for the defects, and for the span with no
  // signal at a start-up's focus path (S11 note, "Loss of tracking").
  const bool no_signal = HasNoSignalSpan(config);
  const char* dropout_cause =
      config.disc_replicator.defects.has_value() || !no_signal
          ? "disc_replicator.defects"
          : "playback_mechanics.playback.start_up (its focus path starts "
            "beyond the readout's focus limit)";
  const InputHash input_hashes[] = {
      {"resolved.audio_sha256", &record.audio_sha256, config.HasAnalogueAudio(),
       "input.audio_pair"},
      {"resolved.efm_sha256", &record.efm_sha256, config.HasEfm(),
       "input.efm_path"},
      {"resolved.efm_meta_sha256", &record.efm_meta_sha256, config.HasEfm(),
       "input.efm_path"},
      {"resolved.dropouts_sha256", &record.dropouts_sha256,
       (config.disc_replicator.defects.has_value() || no_signal) &&
           config.output.mode == OutputMode::kDisc,
       dropout_cause}};
  for (const InputHash& hash : input_hashes) {
    if (hash.value->has_value() != hash.expected) {
      checker->Error(std::string(hash.path) +
                     (hash.expected ? " is required when " : " needs ") +
                     hash.input + (hash.expected ? " is set" : ""));
    } else if (hash.expected && !IsSha256Hex(**hash.value)) {
      checker->Error(std::string(hash.path) +
                     " must be 64 lower-case hexadecimal digits");
    }
  }
}

}  // namespace

const std::vector<std::string>& ToleranceKeyPaths() {
  static const std::vector<std::string> paths = {
      "group_delay_predistorter.enabled",
      "group_delay_predistorter.delay_ns",
      "video_pre_emphasis.t1_ns",
      "video_pre_emphasis.t2_ns",
      "fm_phase_modulator.blanking_hz",
      "fm_phase_modulator.deviation_hz",
      "audio_pre_emphasis.t1_us",
      "audio_subcarrier_modulator.deviation_khz_at_full_scale",
      "audio_subcarrier_modulator.polarity",
      "efm_signal_shaper.high_pass_t1_us",
      "efm_signal_shaper.pre_emphasis_t2_us",
      "efm_signal_shaper.pre_emphasis_t3_ns",
      "efm_signal_shaper.low_pass_cutoff_mhz",
      "recording_signal_combiner.analogue_level_db",
      "recording_signal_combiner.efm_level_db",
      "disc_cutter.start_radius_mm",
      "disc_cutter.first_programme_frame",
      "disc_cutter.last_programme_frame",
      "disc_cutter.track_pitch_um",
      "disc_cutter.linear_velocity_m_s",
      "disc_replicator.pit_width_um",
      "playback_mechanics.eccentricity_um",
      "playback_mechanics.time_base.sinusoid.us_pp",
      "playback_mechanics.time_base.rotation_harmonics",
      "playback_mechanics.time_base.wander",
      "playback_mechanics.focus_error_um",
      "playback_mechanics.radial_tilt_mrad",
      "playback_mechanics.tangential_tilt_mrad",
      "disc_replicator.noise_cnr_db",
      "optical_readout.numerical_aperture",
      "optical_readout.rim_intensity",
      "optical_readout.hfmi",
      "disc_replicator.defects.spots.size_max_um",
      "disc_replicator.defects.scratches.width_um",
      "disc_replicator.defects.defocused.diameter_um"};
  return paths;
}

// The defaults that ProjectConfig takes from IEC 60857 and does not fill per
// standard are IEC 60856's too (A3, A4 and S11 notes, PAL): these checks
// keep the two headers equal.
static_assert(iec60856::kAudioPreEmphasisT1Us ==
              iec60857::kAudioPreEmphasisT1Us);
static_assert(iec60856::kAudioDeviationAtFullScaleKhz ==
              iec60857::kAudioDeviationAtFullScaleKhz);
static_assert(iec60856::kReadoutNumericalAperture ==
              iec60857::kReadoutNumericalAperture);
static_assert(iec60856::kReadoutRimIntensity == iec60857::kReadoutRimIntensity);

void ApplyStandardDefaults(VideoStandard standard, ProjectConfig* config) {
  const LaserVisionValues& values = LaserVisionValuesFor(standard);
  const auto omitted = [config](const char* path) {
    return config->specified_keys.find(path) == config->specified_keys.end();
  };
  if (omitted("group_delay_predistorter.delay_ns")) {
    config->group_delay_predistorter.delay_table =
        DefaultGroupDelayTable(standard);
  }
  if (omitted("video_pre_emphasis.t1_ns")) {
    config->video_pre_emphasis.t1_ns = values.pre_emphasis_t1_ns;
  }
  if (omitted("video_pre_emphasis.t2_ns")) {
    config->video_pre_emphasis.t2_ns = values.pre_emphasis_t2_ns;
  }
  if (omitted("fm_phase_modulator.blanking_hz")) {
    config->fm_phase_modulator.blanking_hz = values.blanking_carrier_hz;
  }
  if (omitted("fm_phase_modulator.deviation_hz")) {
    config->fm_phase_modulator.deviation_hz = values.deviation_hz;
  }
  if (omitted("disc_cutter.aperture_corrector_delay_ns")) {
    config->disc_cutter.aperture_corrector_delay_ns =
        standard == VideoStandard::kPal ? kPalCorrectorDelayNs
                                        : kOdcCorrectorDelayNs;
  }
  if (omitted("playback_mechanics.time_base.sinusoid.hz")) {
    config->playback_mechanics.time_base.sinusoid.hz =
        values.time_base_error_corner_hz;
  }
}

void ValidateProject(ProjectConfig* config, VideoStandard standard,
                     ProjectDiagnostics* diagnostics) {
  Checker checker(config->allow_out_of_tolerance, standard, diagnostics);
  ValidateAllowList(config->allow_out_of_tolerance, &checker);
  ValidateInput(config->input, &checker);
  ValidateGroupDelay(config->group_delay_predistorter, &checker);
  ValidatePreEmphasis(config->video_pre_emphasis, &checker);
  ValidateFmModulator(config->fm_phase_modulator, &checker);
  ValidateAudioAndEfmInputs(config->input, &checker);
  ValidateAudioSettings(*config, &checker);
  ValidateEfmSettings(config->efm_signal_shaper, &checker);
  ValidateCombiner(config, &checker);
  ValidateDiscCutter(config->disc_cutter, &checker);
  if (config->disc_cutter.aperture_corrector != ApertureCorrector::kNone &&
      (config->input.audio_pair || config->input.efm_path)) {
    checker.Error(
        "disc_cutter.aperture_corrector = cosine is defined for the video FM "
        "only: US 4,616,356 adds the audio after it, and after the limiter "
        "the audio and EFM are in the duty cycle, which it would attenuate "
        "by 1 − 2k (S8 note); remove input.audio_pair and input.efm_path");
  }
  const bool has_geometry = config->disc_replicator.HasGeometry();
  ValidateOpticalReadout(&config->optical_readout,
                         config->disc_cutter.track_pitch_um, has_geometry,
                         &checker);
  const OpticalReadoutConfig& readout = config->optical_readout;
  ValidateDiscReplicator(config->disc_replicator, readout,
                         config->disc_cutter.track_pitch_um, &checker);
  ValidateNoiseKeys("disc_replicator", config->disc_replicator.noise_cnr_db,
                    config->disc_replicator.seed, &checker);
  if (config->disc_replicator.defects) {
    ValidateDefects(*config->disc_replicator.defects, &checker);
  }
  ValidatePlaybackMechanics(*config, &checker);
  ValidateAdjacentTracks(*config, &checker);
  ValidateNoiseKeys("player_front_end", config->player_front_end.noise_cnr_db,
                    config->player_front_end.seed, &checker);
  ValidateSpurs("player_front_end", config->player_front_end.spurs, &checker);
  checker.Range("rf_capture.level_fraction", config->rf_capture.level_fraction,
                kLevelFractionRange);
  ValidateSpurs("rf_capture", config->rf_capture.spurs, &checker);
  if (const std::string suffix = RfFileSuffix(config->output.format);
      !EndsWith(config->output.rf_path, suffix)) {
    checker.Error("output.rf_path = '" + config->output.rf_path +
                  "' must name a " + suffix + " file, as output.format is " +
                  ToString(config->output.format) +
                  " (output.format: s16 writes .s16; ddd_flac, the default, "
                  "writes .ddd.flac)");
  }
  ValidateTaps(config->taps, config->output.mode, config->HasAnalogueAudio(),
               config->HasEfm(), &checker);
  if (config->resolved) {
    ValidateResolved(*config, *config->resolved, &checker);
  }
}

std::int64_t EffectiveFrameCount(const InputConfig& input,
                                 std::int64_t file_frame_count) {
  if (input.frame_count) {
    return *input.frame_count;
  }
  return std::max<std::int64_t>(file_frame_count - input.first_frame, 0);
}

namespace {

// Linear interpolation of a limit stated at 55 mm and 145 mm, held beyond
// them (S10 note, declared).
double RadialLimit(double radius_mm, double inner, double outer) {
  const double fraction =
      std::clamp((radius_mm - kLimitInnerRadiusMm) /
                     (kLimitOuterRadiusMm - kLimitInnerRadiusMm),
                 0.0, 1.0);
  return inner + (fraction * (outer - inner));
}

// IEC 60857-1986 4.19.1 at one radius: the time-base error limit and the
// weight of a component at `frequency_hz` under the roll-off with 12 dB per
// octave above the corner (S10 note).
struct TimeBaseLimit {
  double limit_us;
  double corner_hz;

  [[nodiscard]] double Weight(double frequency_hz) const {
    if (frequency_hz <= corner_hz) {
      return 1.0;
    }
    const double ratio = corner_hz / frequency_hz;
    return ratio * ratio;
  }
};

TimeBaseLimit TimeBaseLimitAt(const StandardLimits& limits, DiscFormat format,
                              double radius_mm) {
  if (format == DiscFormat::kCav) {
    return {
        .limit_us = RadialLimit(radius_mm, limits.cav_time_base_limit_inner_us,
                                limits.cav_time_base_limit_outer_us),
        .corner_hz = limits.time_base_corner_hz};
  }
  return {.limit_us = limits.clv_time_base_limit_us,
          .corner_hz = RadialLimit(radius_mm, limits.time_base_corner_hz,
                                   limits.clv_time_base_corner_outer_hz)};
}

// The peak-to-peak time-base error of eccentricity e at radius r: the arc
// offset r·asin((e/r)·sin ψ) swings by 2r·asin(e/r) and is crossed at the
// track speed v (S10 note). Returns µs.
double EccentricityTimeBaseErrorUs(const DiscCutterConfig& cutter,
                                   double frame_rate_hz, double eccentricity_um,
                                   double radius_mm, double* rotation_hz) {
  constexpr double kMetresPerMm = 1e-3;
  constexpr double kMetresPerUm = 1e-6;
  constexpr double kUsPerSecond = 1e6;
  const double radius = radius_mm * kMetresPerMm;
  const double speed = cutter.format == DiscFormat::kCav
                           ? kTwoPi * frame_rate_hz * radius
                           : cutter.linear_velocity_m_s.value_or(0.0);
  *rotation_hz = speed / (kTwoPi * radius);
  const double ratio = eccentricity_um * kMetresPerUm / radius;
  const double asin = PortableAtan(ratio / std::sqrt(1.0 - (ratio * ratio)));
  return 2.0 * radius * asin / speed * kUsPerSecond;
}

// The weighted §4.19.1 total of every time-base component at one radius
// (S10 note, "§4.19.1 as implemented", decision D6b), in µs p-p, and the
// sum of the components' rate modulations there.
struct TimeBaseAtRadius {
  double limit_us;
  double eccentric_us;
  double total_us;
  double rate_modulation;
  double largest_harmonic_us;
};

TimeBaseAtRadius TimeBaseAt(const ProjectConfig& config,
                            const std::vector<WanderLine>& wander,
                            double radius_mm, Checker* checker) {
  constexpr double kUsPerSecond = 1e6;
  constexpr double kMetresPerMm = 1e-3;
  constexpr double kMetresPerUm = 1e-6;
  constexpr double kSecondsPerUs = 1e-6;
  // The p-p of a sinusoid with the wander's weighted rms: 2√2 × rms.
  constexpr double kRmsToPeakToPeak = 2.0 * std::numbers::sqrt2;
  const PlaybackMechanicsConfig& mechanics = config.playback_mechanics;
  const TimeBaseConfig& time_base = mechanics.time_base;
  const TimeBaseLimit limit =
      TimeBaseLimitAt(checker->Limits(), config.disc_cutter.format, radius_mm);
  double rotation_hz = 0.0;
  const double eccentric_us =
      EccentricityTimeBaseErrorUs(
          config.disc_cutter, checker->Timing().frame_rate_hz_value,
          mechanics.eccentricity_um, radius_mm, &rotation_hz) *
      limit.Weight(rotation_hz);
  double total_us = eccentric_us + (time_base.sinusoid.us_pp *
                                    limit.Weight(time_base.sinusoid.hz));
  double rate =
      (std::numbers::pi * time_base.sinusoid.hz * time_base.sinusoid.us_pp *
       kSecondsPerUs) +
      (mechanics.eccentricity_um * kMetresPerUm / (radius_mm * kMetresPerMm));
  double largest_harmonic_us = 0.0;
  for (const RotationHarmonicConfig& harmonic : time_base.rotation_harmonics) {
    const double amplitude_us =
        std::abs(harmonic.us_pp +
                 (harmonic.us_pp_per_mm * (radius_mm - kLimitInnerRadiusMm)));
    const double frequency_hz =
        static_cast<double>(harmonic.order) * rotation_hz;
    total_us += amplitude_us * limit.Weight(frequency_hz);
    rate += std::numbers::pi * frequency_hz * amplitude_us * kSecondsPerUs;
    largest_harmonic_us = std::max(largest_harmonic_us, amplitude_us);
  }
  double weighted_power = 0.0;
  for (const WanderLine& line : wander) {
    const double weighted = line.amplitude_s * limit.Weight(line.hz);
    weighted_power += 0.5 * weighted * weighted;
    rate += kTwoPi * line.hz * line.amplitude_s;
  }
  total_us += kRmsToPeakToPeak * std::sqrt(weighted_power) * kUsPerSecond;
  return {.limit_us = limit.limit_us,
          .eccentric_us = eccentric_us,
          .total_us = total_us,
          .rate_modulation = rate,
          .largest_harmonic_us = largest_harmonic_us};
}

void ValidateMechanicsAgainstRun(const ProjectConfig& config,
                                 double start_radius_mm, double end_radius_mm,
                                 double duration_s, Checker* checker) {
  constexpr double kPerPpm = 1e-6;
  const PlaybackMechanicsConfig& mechanics = config.playback_mechanics;
  const TimeBaseConfig& time_base = mechanics.time_base;
  if (!kEccentricityRangeUm.Contains(mechanics.eccentricity_um) ||
      !kFocusErrorRangeUm.Contains(mechanics.focus_error_um)) {
    return;  // Range errors are already reported.
  }
  {
    // Range errors are already reported; this pass only tests them.
    ProjectDiagnostics quiet;
    Checker silent({}, checker->Limits().standard, &quiet);
    if (!ValidateTimeBase(time_base, &silent)) {
      return;
    }
  }
  const std::vector<WanderLine> wander = WanderLines(time_base.wander);
  // The run's two ends and every whole millimetre between them: a
  // harmonic's |A_k(r)| changes direction where A_k(r) crosses zero.
  std::vector<double> radii = {start_radius_mm, end_radius_mm};
  const double low = std::min(start_radius_mm, end_radius_mm);
  const double high = std::max(start_radius_mm, end_radius_mm);
  if (time_base.HasHarmonics()) {
    for (double radius = std::ceil(low); radius < high; radius += 1.0) {
      radii.push_back(radius);
    }
  }
  const double speed_error =
      std::abs(time_base.speed_offset_ppm * kPerPpm) +
      std::abs(time_base.speed_drift_ppm_per_s * kPerPpm * duration_s);
  // The worst over the radii.
  double eccentric_ratio = 0.0;
  double total_ratio = 0.0;
  double worst_eccentric_us = 0.0;
  double worst_total_us = 0.0;
  double worst_limit_us = 0.0;
  double worst_rate = 0.0;
  double largest_harmonic_us = 0.0;
  for (const double radius_mm : radii) {
    const TimeBaseAtRadius at = TimeBaseAt(config, wander, radius_mm, checker);
    if (at.eccentric_us / at.limit_us >= eccentric_ratio) {
      eccentric_ratio = at.eccentric_us / at.limit_us;
      worst_eccentric_us = at.eccentric_us;
    }
    if (at.total_us / at.limit_us >= total_ratio) {
      total_ratio = at.total_us / at.limit_us;
      worst_total_us = at.total_us;
      worst_limit_us = at.limit_us;
    }
    worst_rate = std::max(worst_rate, at.rate_modulation + speed_error);
    largest_harmonic_us = std::max(largest_harmonic_us, at.largest_harmonic_us);
  }
  double focus_limit_um = std::numeric_limits<double>::infinity();
  for (const double radius_mm : {start_radius_mm, end_radius_mm}) {
    const double depth_of_focus =
        config.disc_cutter.format == DiscFormat::kCav
            ? RadialLimit(radius_mm, kDepthOfFocusInnerUm,
                          kCavDepthOfFocusOuterUm)
            : kDepthOfFocusInnerUm;
    focus_limit_um = std::min(focus_limit_um, depth_of_focus);
  }

  const std::string spectrum = "playback_mechanics.time_base";
  if (largest_harmonic_us > kHarmonicAmplitudeRangeUs.high) {
    checker->Error(spectrum + ".rotation_harmonics reach " +
                   FormatDouble(largest_harmonic_us) +
                   " µs p-p over the run's radii; at most " +
                   FormatDouble(kHarmonicAmplitudeRangeUs.high));
  }
  if (speed_error > kMaximumSpeedErrorPpm * kPerPpm) {
    checker->Error(spectrum +
                   ".speed_offset_ppm and speed_drift_ppm_per_s "
                   "reach " +
                   FormatDouble(speed_error / kPerPpm) +
                   " ppm over the run; at most " +
                   FormatDouble(kMaximumSpeedErrorPpm));
  }
  if (worst_rate >= kMaximumRateModulation) {
    checker->Error(
        "playback_mechanics: the time-base components modulate "
        "the read rate by " +
        FormatDouble(worst_rate) + " in sum; it must stay below " +
        FormatDouble(kMaximumRateModulation) +
        " for the spot to move forward (S10 note)");
  }

  const std::string eccentricity = "playback_mechanics.eccentricity_um";
  const bool deviation_ok = mechanics.eccentricity_um <= kMaximumEccentricityUm;
  const bool eccentric_tbe_ok = eccentric_ratio <= 1.0;
  checker->Tolerance(
      eccentricity, deviation_ok && eccentric_tbe_ok,
      eccentricity + " = " + FormatDouble(mechanics.eccentricity_um) +
          " (radial deviation " +
          FormatDouble(2.0 * mechanics.eccentricity_um) +
          " µm per revolution; weighted time-base error " +
          FormatDouble(worst_eccentric_us) + " µs p-p)",
      checker->Iec() +
          " §4.18.1 limit of 160 µm per revolution or the §4.19.1 "
          "time-base error limit over the run's radii");
  // Each component that is set is outside its tolerance when the total is.
  const auto component = [&](const std::string& path, bool set,
                             const std::string& value) {
    checker->Tolerance(
        path, !set || total_ratio <= 1.0,
        path + value + " (weighted time-base error with the eccentricity " +
            FormatDouble(worst_total_us) + " µs p-p)",
        checker->Iec() + " §4.19.1 limit of " + FormatDouble(worst_limit_us) +
            " µs p-p over the run's radii");
  };
  component(spectrum + ".sinusoid.us_pp", time_base.sinusoid.us_pp != 0.0,
            " = " + FormatDouble(time_base.sinusoid.us_pp));
  component(spectrum + ".rotation_harmonics", time_base.HasHarmonics(), "");
  component(spectrum + ".wander", time_base.wander.ns_rms != 0.0,
            ".ns_rms = " + FormatDouble(time_base.wander.ns_rms));
  const std::string focus = "playback_mechanics.focus_error_um";
  checker->Tolerance(
      focus, std::abs(mechanics.focus_error_um) <= focus_limit_um,
      focus + " = " + FormatDouble(mechanics.focus_error_um),
      checker->Iec() + " §11.3.2 depth of focus ±" +
          FormatDouble(focus_limit_um) + " µm over the run's radii");
}

// IEC 60857-1986 12.2.2 and IEC 60856-1986 12.2.2 for the surface noise:
// the predicted video signal-to-noise ratio at the run's slower end, with
// the run's standard's carrier, deviation, de-emphasis and band (S9 note,
// "Video signal-to-noise ratio" and its PAL section).
void ValidateNoiseAgainstRun(const ProjectConfig& config,
                             std::int64_t frame_count, Checker* checker) {
  if (!config.disc_replicator.noise_cnr_db) {
    return;
  }
  const CuttingTrajectory cutting(config.disc_cutter, checker->Timing());
  const double duration_s =
      static_cast<double>(frame_count) / checker->Timing().frame_rate_hz_value;
  const double speed =
      std::min(cutting.SpeedAt(0.0), cutting.SpeedAt(duration_s));
  const double snr = PredictedVideoSnrDb(config, checker->Timing(), speed);
  const std::string path = "disc_replicator.noise_cnr_db";
  checker->Tolerance(
      path, snr >= kMinimumVideoSnrDb,
      path + " = " + FormatDouble(*config.disc_replicator.noise_cnr_db) +
          " (predicted video signal-to-noise ratio " +
          FormatDouble(std::round(snr * kSnrMessageStepsPerDb) /
                       kSnrMessageStepsPerDb) +
          " dB at " +
          FormatDouble(std::round(speed * kSpeedMessageStepsPerMS) /
                       kSpeedMessageStepsPerMS) +
          " m/s)",
      checker->Iec() + " §12.2.2 minimum of 30 dB");
}

}  // namespace

namespace {

// The run's programme frames, [first, end).
struct ProgrammeArea {
  std::int64_t first_frame = 0;
  std::int64_t end_frame = 0;
};

// disc_cutter.first_programme_frame and last_programme_frame against the
// run, and IEC 60857-1986 and IEC 60856-1986 4.11 and 4.14 per area
// (4.12 is checked by the caller). Returns the programme's frames.
ProgrammeArea ValidateProgrammeArea(const ProjectConfig& config,
                                    std::int64_t frames, Checker* checker) {
  const DiscCutterConfig& cutter = config.disc_cutter;
  ProgrammeArea area{
      .first_frame = cutter.first_programme_frame.value_or(0),
      .end_frame = cutter.last_programme_frame.value_or(frames - 1) + 1};
  if (!cutter.first_programme_frame && !cutter.last_programme_frame) {
    return area;
  }
  if (area.first_frame < 0 || area.end_frame > frames ||
      area.first_frame >= area.end_frame) {
    checker->Error(
        "disc_cutter.first_programme_frame = " +
        std::to_string(area.first_frame) + " and last_programme_frame = " +
        std::to_string(area.end_frame - 1) + " must name frames of the run's " +
        std::to_string(frames) + ", the first at or before the last");
    return {.first_frame = 0, .end_frame = frames};
  }
  const StandardTiming& timing = checker->Timing();
  if (area.first_frame > 0) {
    const double start_radius = EndRadiusMm(cutter, timing, area.first_frame);
    checker->Tolerance("disc_cutter.first_programme_frame",
                       start_radius >= kMinimumProgrammeStartRadiusMm,
                       "disc_cutter.first_programme_frame = " +
                           std::to_string(area.first_frame) +
                           ": the programme starts at " + "radius " +
                           FormatDouble(start_radius) + " mm, which",
                       checker->Iec() + " §4.11 limit of 55 mm");
  } else {
    checker->Tolerance(
        "disc_cutter.first_programme_frame",
        cutter.start_radius_mm >= kMinimumProgrammeStartRadiusMm,
        "disc_cutter.first_programme_frame = 0: the programme starts at "
        "radius " +
            FormatDouble(cutter.start_radius_mm) + " mm, which",
        checker->Iec() + " §4.11 limit of 55 mm");
  }
  if (area.end_frame < frames) {
    const double lead_out_mm = EndRadiusMm(cutter, timing, frames) -
                               EndRadiusMm(cutter, timing, area.end_frame);
    checker->Tolerance(
        "disc_cutter.last_programme_frame", lead_out_mm >= kMinimumLeadOutMm,
        "disc_cutter.last_programme_frame = " +
            std::to_string(area.end_frame - 1) + ": the run's lead-out is " +
            FormatDouble(lead_out_mm) + " mm, which",
        checker->Iec() + " §4.14 minimum of 2 mm");
  }
  return area;
}

// playback_mechanics.playback against the run's frames: every read on the
// record, and the retained edges within their bound (S11 note, "Playback
// events").
void ValidatePlaybackAgainstRun(const ProjectConfig& config,
                                const PlaybackConfig& playback,
                                std::int64_t frames, Checker* checker) {
  constexpr double kBytesPerMegabyte = 1e6;
  const std::string path = "playback_mechanics.playback";
  if (playback.field_count < 1 || playback.start_frame < 0 ||
      (playback.start_field != 1 && playback.start_field != 2)) {
    return;  // Reported already.
  }
  const StandardTiming& timing = checker->Timing();
  const CuttingTrajectory cutting(config.disc_cutter, timing);
  const PlaybackSchedule schedule(playback, cutting, timing,
                                  TrackRunoutFor(config.playback_mechanics));
  const double record_s =
      static_cast<double>(frames) / timing.frame_rate_hz_value;
  const double earliest = schedule.EarliestDiscTime();
  const double latest = schedule.LatestDiscTime();
  // Rounding in the offsets: far below a sample.
  constexpr double kRecordSlackS = 1e-9;
  if (earliest < -kRecordSlackS || latest > record_s + kRecordSlackS) {
    checker->Error(path + " reads recording time " + FormatDouble(earliest) +
                   "–" + FormatDouble(latest) + " s, beyond the run's " +
                   std::to_string(frames) + " frames (0–" +
                   FormatDouble(record_s) + " s)");
    return;
  }
  const double rate = EdgeRateBound(config.fm_phase_modulator.blanking_hz,
                                    config.fm_phase_modulator.deviation_hz);
  const double retained_s =
      schedule.PeakRetainedRecordingTime(cutting, kPlaybackReadMarginM);
  const double bytes = retained_s * rate * kRetainedBytesPerEdge;
  if (bytes > kRetainedEdgeBytesLimit) {
    checker->Error(path + " reads back over " + FormatDouble(retained_s) +
                   " s of recording, whose pit edges would take up to " +
                   FormatDouble(std::round(bytes / kBytesPerMegabyte)) +
                   " MB, more than the limit of " +
                   FormatDouble(kRetainedEdgeBytesLimit / kBytesPerMegabyte) +
                   " MB; read back over fewer frames");
  }
  const std::int64_t playback_frames = (playback.field_count + 1) / 2;
  for (std::size_t index = 0; index < config.taps.size(); ++index) {
    const TapConfig& tap = config.taps[index];
    const bool played =
        tap.stage == "playback_mechanics" || tap.stage == "optical_readout" ||
        tap.stage == "player_front_end" || tap.stage == "rf_capture";
    if (played && tap.first_frame + tap.frame_count > playback_frames) {
      checker->Error("diagnostics.taps[" + std::to_string(index) + "] frames " +
                     std::to_string(tap.first_frame) + "–" +
                     std::to_string(tap.first_frame + tap.frame_count - 1) +
                     " are beyond the playback's " +
                     std::to_string(playback_frames) + " frames");
    }
  }
}

}  // namespace

// The radius at the end of the run, from the S8 cutting trajectory.
double EndRadiusMm(const DiscCutterConfig& cutter, const StandardTiming& timing,
                   std::int64_t frame_count) {
  constexpr double kMmPerMetre = 1e3;
  const double duration_s =
      static_cast<double>(frame_count) / timing.frame_rate_hz_value;
  return CuttingTrajectory(cutter, timing).RadiusAt(duration_s) * kMmPerMetre;
}

constexpr double kHzPerKhz = 1000.0;

void ValidateAudioDeviation(const ProjectConfig& config, VideoStandard standard,
                            double peak_hz, const std::string& peak_channel,
                            std::optional<std::int64_t> first_frame_beyond,
                            ProjectDiagnostics* diagnostics) {
  Checker checker(config.allow_out_of_tolerance, standard, diagnostics);
  const std::string path =
      "audio_subcarrier_modulator.deviation_khz_at_full_scale";
  checker.Tolerance(
      path, !first_frame_beyond.has_value(),
      path + " = " +
          FormatDouble(
              config.audio_subcarrier_modulator.deviation_khz_at_full_scale) +
          ": the pre-emphasised programme peaks at ±" +
          FormatDouble(peak_hz / kHzPerKhz) + " kHz on channel " +
          peak_channel + ", and first reaches ±150 kHz at frame " +
          std::to_string(first_frame_beyond.value_or(0)) + " (" +
          config.input.video_path + ")",
      checker.Iec() + " §8.1 limit of ±150 kHz");
}

void ValidateAgainstInput(const ProjectConfig& config, VideoStandard standard,
                          std::int64_t file_frame_count,
                          ProjectDiagnostics* diagnostics) {
  Checker checker(config.allow_out_of_tolerance, standard, diagnostics);
  const InputConfig& input = config.input;
  if (input.first_frame >= file_frame_count) {
    checker.Error("input.first_frame = " + std::to_string(input.first_frame) +
                  " is beyond the input's " + std::to_string(file_frame_count) +
                  " frames");
    return;
  }
  const std::int64_t frames = EffectiveFrameCount(input, file_frame_count);
  if (input.first_frame + frames > file_frame_count) {
    checker.Error(
        "input.frame_count = " + std::to_string(frames) +
        " from input.first_frame = " + std::to_string(input.first_frame) +
        " runs beyond the input's " + std::to_string(file_frame_count) +
        " frames");
    return;
  }

  for (std::size_t index = 0; index < config.taps.size(); ++index) {
    const TapConfig& tap = config.taps[index];
    if (tap.first_frame + tap.frame_count > frames) {
      checker.Error("diagnostics.taps[" + std::to_string(index) + "] frames " +
                    std::to_string(tap.first_frame) + "–" +
                    std::to_string(tap.first_frame + tap.frame_count - 1) +
                    " are beyond the run's " + std::to_string(frames) +
                    " frames");
    }
  }

  const double end_radius =
      EndRadiusMm(config.disc_cutter, checker.Timing(), frames);
  const ProgrammeArea area = ValidateProgrammeArea(config, frames, &checker);
  const double programme_end_radius =
      EndRadiusMm(config.disc_cutter, checker.Timing(), area.end_frame);
  checker.Tolerance(
      "disc_cutter.start_radius_mm",
      programme_end_radius <= kMaximumEndRadiusMm,
      "disc_cutter.start_radius_mm = " +
          FormatDouble(config.disc_cutter.start_radius_mm) +
          (area.end_frame == frames
               ? ": the run of " + std::to_string(frames) + " frames ends"
               : ": the programme's last frame, " +
                     std::to_string(area.end_frame - 1) + ", ends") +
          " at radius " + FormatDouble(programme_end_radius) + " mm, which",
      checker.Iec() + " §4.12 limit of 145 mm");
  if (config.playback_mechanics.playback) {
    ValidatePlaybackAgainstRun(config, *config.playback_mechanics.playback,
                               frames, &checker);
  }
  ValidateMechanicsAgainstRun(
      config, config.disc_cutter.start_radius_mm, end_radius,
      static_cast<double>(frames) / checker.Timing().frame_rate_hz_value,
      &checker);
  ValidateNoiseAgainstRun(config, frames, &checker);
  ValidateDefectsAgainstRun(config, frames, &checker);
}

}  // namespace ld_creator
