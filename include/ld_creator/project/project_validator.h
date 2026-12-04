/*
 * File:        project_validator.h
 * Module:      project
 * Purpose:     Range, IEC tolerance and cross-key project checks
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ld_creator/project/project_config.h"
#include "ld_creator/project/project_parser.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// Key paths that have an IEC tolerance, and so may be listed in
// allow_out_of_tolerance.
const std::vector<std::string>& ToleranceKeyPaths();

// Fills each standard-dependent key the project omits
// (StandardDependentKeyPaths(), config->specified_keys) with the standard's
// ideal value (project file schema, "Video standard"): the group-delay
// table, the video pre-emphasis, the carrier and deviation, the aperture
// corrector's delay and the time-base error's frequency. Pure function.
void ApplyStandardDefaults(VideoStandard standard, ProjectConfig* config);

// Checks everything that does not depend on the input media's contents:
// ranges, the standard's IEC tolerances (honouring allow_out_of_tolerance),
// cross-key rules and the allow list itself. Each tolerance message cites
// the standard: "IEC 60857" for NTSC, "IEC 60856" for PAL. Fills computed
// defaults: optical_readout.hfmi and the analogue audio level. Call after
// ApplyStandardDefaults.
//
// Pure function: safe from any thread.
void ValidateProject(ProjectConfig* config, VideoStandard standard,
                     ProjectDiagnostics* diagnostics);

// Number of frames a run reads: input.frame_count, or every frame of the file
// from input.first_frame.
std::int64_t EffectiveFrameCount(const InputConfig& input,
                                 std::int64_t file_frame_count);

// Radius in mm at the end of `frame_count` frames (S8 note):
//   CAV: r = r0 + p·N (one revolution per frame, §4.7.1 of either standard);
//   CLV: r = √(r0² + p·v·t/π), t = N / frame rate (§4.7.2).
double EndRadiusMm(const DiscCutterConfig& cutter, const StandardTiming& timing,
                   std::int64_t frame_count);

// Checks that depend on the input file's frame count: the input frame range,
// the tap frame ranges, and the §4.12 tolerance on the radius at the end of
// the run.
void ValidateAgainstInput(const ProjectConfig& config, VideoStandard standard,
                          std::int64_t file_frame_count,
                          ProjectDiagnostics* diagnostics);

// The §8.1 tolerance on the run's programme (A4 note, decision 2): an error
// under audio_subcarrier_modulator.deviation_khz_at_full_scale, unless it is
// allowed, when the scan found a point at or beyond ±150 kHz. `peak_hz` and
// `peak_channel` ("I" or "II") describe the scan's largest deviation, and
// `first_frame_beyond` the first frame that reaches the limit.
void ValidateAudioDeviation(const ProjectConfig& config, VideoStandard standard,
                            double peak_hz, const std::string& peak_channel,
                            std::optional<std::int64_t> first_frame_beyond,
                            ProjectDiagnostics* diagnostics);

}  // namespace ld_creator
