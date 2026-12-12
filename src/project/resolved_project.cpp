/*
 * File:        resolved_project.cpp
 * Module:      project
 * Purpose:     Writes the resolved project with every effective value
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/project/resolved_project.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>

#include "ld_creator/optical_readout/phase_pit_optics.h"
#include "ld_creator/optical_readout/readout_optics.h"
#include "ld_creator/project/number_format.h"
#include "ld_creator/standards/iec_60857.h"

namespace ld_creator {

namespace {

// A YAML double-quoted scalar (YAML 1.2 §7.3.1 escapes).
std::string Quote(const std::string& text) {
  constexpr const char* kHexDigits = "0123456789ABCDEF";
  constexpr unsigned char kFirstPrintable = 0x20;
  constexpr unsigned char kDelete = 0x7F;
  // \xHH: the byte's high and low hexadecimal digits.
  constexpr unsigned kNibbleBits = 4;
  constexpr unsigned char kLowNibbleMask = 0x0F;
  std::string quoted = "\"";
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\') {
      quoted += '\\';
      quoted += c;
    } else if (c == '\n') {
      quoted += "\\n";
    } else if (c == '\t') {
      quoted += "\\t";
    } else if (byte < kFirstPrintable || byte == kDelete) {
      quoted += "\\x";
      quoted += kHexDigits[byte >> kNibbleBits];
      quoted += kHexDigits[byte & kLowNibbleMask];
    } else {
      quoted += c;
    }
  }
  quoted += '"';
  return quoted;
}

class YamlText {
 public:
  void Block(const char* name) {
    text_ += name;
    text_ += ":\n";
  }
  void Key(const char* name, const std::string& value) {
    text_ += "  ";
    text_ += name;
    text_ += ": ";
    text_ += value;
    text_ += '\n';
  }
  void Line(const std::string& line) {
    text_ += line;
    text_ += '\n';
  }
  [[nodiscard]] const std::string& Text() const { return text_; }

 private:
  std::string text_;
};

std::string Bool(bool value) { return value ? "true" : "false"; }

std::string Range(DefectRange range) {
  return "[" + FormatDouble(range.low) + ", " + FormatDouble(range.high) + "]";
}

// playback_mechanics.playback, every key with its effective value. The
// jumps' list is written only when it has entries, and each jump writes
// the keys of its kind. The loss-of-tracking keys (crossing, residual, open
// loop, start-up, servo) are written only when the playback uses one of
// them, so a playback without them resolves as before.
void EmitPlayback(const PlaybackConfig& playback, YamlText* yaml) {
  const bool loss = playback.HasLossOfTracking();
  yaml->Line("  playback:");
  yaml->Line("    start_frame: " + std::to_string(playback.start_frame));
  yaml->Line("    start_field: " + std::to_string(playback.start_field));
  yaml->Line("    start_offset_us: " + FormatDouble(playback.start_offset_us));
  yaml->Line("    field_count: " + std::to_string(playback.field_count));
  if (!playback.jumps.empty()) {
    yaml->Line("    jumps:");
  }
  for (const TrackJumpConfig& jump : playback.jumps) {
    const bool commanded = jump.kind == TrackJumpKind::kCommanded;
    yaml->Line(std::string("      - kind: ") +
               (commanded ? "commanded" : "unintended"));
    if (commanded) {
      yaml->Line("        field: " + std::to_string(jump.field));
    } else {
      yaml->Line("        time_s: " + FormatDouble(jump.time_s));
    }
    yaml->Line("        tracks: " + std::to_string(jump.tracks));
    yaml->Line("        repeat: " + std::to_string(jump.repeat));
    if (commanded) {
      yaml->Line("        every_fields: " + std::to_string(jump.every_fields));
    } else {
      yaml->Line("        every_s: " + FormatDouble(jump.every_s));
    }
    if (loss) {
      yaml->Line("        crossing_us: " + FormatDouble(jump.crossing_us));
      yaml->Line("        residual_um: " + FormatDouble(jump.residual_um));
    }
  }
  if (!loss) {
    return;
  }
  if (!playback.open_loop.empty()) {
    yaml->Line("    open_loop:");
    for (const OpenLoopConfig& span : playback.open_loop) {
      yaml->Line("      - time_s: " + FormatDouble(span.time_s));
      yaml->Line("        duration_ms: " + FormatDouble(span.duration_ms));
    }
  }
  if (const std::optional<StartUpConfig>& start = playback.start_up) {
    yaml->Line("    start_up:");
    yaml->Line("      speed_fraction: " + FormatDouble(start->speed_fraction));
    yaml->Line("      focus_start_um: " + FormatDouble(start->focus_start_um));
    yaml->Line("      focus_rate_um_per_ms: " +
               FormatDouble(start->focus_rate_um_per_ms));
    yaml->Line("      run_up_ms: " + FormatDouble(start->run_up_ms));
  }
  yaml->Line("    tracking_servo:");
  yaml->Line("      damping: " + FormatDouble(playback.tracking_servo.damping));
  yaml->Line("      natural_frequency_rad_s: " +
             FormatDouble(playback.tracking_servo.natural_frequency_rad_s));
}

// playback_mechanics.time_base, every key with its effective value. The
// rotation harmonics' list is written only when it has entries.
void EmitTimeBase(const TimeBaseConfig& time_base, YamlText* yaml) {
  const auto key = [yaml](const char* indent, const char* name,
                          const std::string& value) {
    yaml->Line(std::string(indent) + name + ": " + value);
  };
  constexpr const char* kBlock = "    ";
  constexpr const char* kPart = "      ";
  constexpr const char* kEntry = "      - ";
  constexpr const char* kEntryKey = "        ";
  yaml->Line("  time_base:");
  yaml->Line("    sinusoid:");
  key(kPart, "us_pp", FormatDouble(time_base.sinusoid.us_pp));
  key(kPart, "hz", FormatDouble(time_base.sinusoid.hz));
  key(kPart, "phase_deg", FormatDouble(time_base.sinusoid.phase_deg));
  if (!time_base.rotation_harmonics.empty()) {
    yaml->Line("    rotation_harmonics:");
    for (const RotationHarmonicConfig& harmonic :
         time_base.rotation_harmonics) {
      key(kEntry, "order", std::to_string(harmonic.order));
      key(kEntryKey, "us_pp", FormatDouble(harmonic.us_pp));
      key(kEntryKey, "us_pp_per_mm", FormatDouble(harmonic.us_pp_per_mm));
      key(kEntryKey, "phase_deg", FormatDouble(harmonic.phase_deg));
    }
  }
  yaml->Line("    wander:");
  key(kPart, "ns_rms", FormatDouble(time_base.wander.ns_rms));
  key(kPart, "low_hz", FormatDouble(time_base.wander.low_hz));
  key(kPart, "high_hz", FormatDouble(time_base.wander.high_hz));
  key(kPart, "slope", FormatDouble(time_base.wander.slope));
  key(kPart, "seed", std::to_string(time_base.wander.seed));
  key(kBlock, "speed_offset_ppm", FormatDouble(time_base.speed_offset_ppm));
  key(kBlock, "speed_drift_ppm_per_s",
      FormatDouble(time_base.speed_drift_ppm_per_s));
}

// A block's spurs, when it has any (S12 and S13 notes, "Spurs"): absent
// otherwise, so a project without them resolves as before.
void EmitSpurs(const std::vector<SpurConfig>& spurs, YamlText* yaml) {
  if (spurs.empty()) {
    return;
  }
  yaml->Line("  spurs:");
  for (const SpurConfig& spur : spurs) {
    yaml->Line("    - frequency_hz: " + FormatDouble(spur.frequency_hz));
    yaml->Line("      level_db: " + FormatDouble(spur.level_db));
    yaml->Line("      phase_deg: " + FormatDouble(spur.phase_deg));
  }
}

// disc_replicator.defects, every key with its effective value.
void EmitDefects(const DefectsConfig& defects, YamlText* yaml) {
  const auto key = [yaml](const char* indent, const char* name,
                          const std::string& value) {
    yaml->Line(std::string(indent) + name + ": " + value);
  };
  constexpr const char* kBlock = "    ";
  constexpr const char* kClass = "      ";
  yaml->Line("  defects:");
  key(kBlock, "seed", std::to_string(defects.seed));
  yaml->Line("    spots:");
  key(kClass, "density_per_cm2", FormatDouble(defects.spots.density_per_cm2));
  key(kClass, "size_law", ToString(defects.spots.size_law));
  key(kClass, "size_b_per_um", FormatDouble(defects.spots.size_b_per_um));
  key(kClass, "size_min_um", FormatDouble(defects.spots.size_min_um));
  key(kClass, "size_max_um", FormatDouble(defects.spots.size_max_um));
  key(kClass, "aspect_ratio", Range(defects.spots.aspect_ratio));
  key(kClass, "depth", Range(defects.spots.depth));
  key(kClass, "modulation_share", FormatDouble(defects.spots.modulation_share));
  yaml->Line("    scratches:");
  key(kClass, "count_per_side", FormatDouble(defects.scratches.count_per_side));
  key(kClass, "length_mm", Range(defects.scratches.length_mm));
  key(kClass, "width_um", Range(defects.scratches.width_um));
  key(kClass, "angle_deg", Range(defects.scratches.angle_deg));
  key(kClass, "depth", Range(defects.scratches.depth));
  key(kClass, "modulation_share",
      FormatDouble(defects.scratches.modulation_share));
  yaml->Line("    defocused:");
  key(kClass, "density_per_cm2",
      FormatDouble(defects.defocused.density_per_cm2));
  key(kClass, "diameter_um", Range(defects.defocused.diameter_um));
  key(kClass, "distance_mm", Range(defects.defocused.distance_mm));
  key(kClass, "depth", Range(defects.defocused.depth));
  // Rot only when configured, so a project without it resolves as before.
  if (const std::optional<RotDefectsConfig>& rot = defects.rot) {
    yaml->Line("    rot:");
    key(kClass, "coverage", FormatDouble(rot->coverage));
    key(kClass, "cnr_db", FormatDouble(rot->cnr_db));
    key(kClass, "cnr_db_per_mm", FormatDouble(rot->cnr_db_per_mm));
    key(kClass, "loss_db", FormatDouble(rot->loss_db));
    key(kClass, "loss_db_per_mm", FormatDouble(rot->loss_db_per_mm));
  }
}

}  // namespace

std::string EmitResolvedProject(const ProjectConfig& config,
                                std::int64_t frame_count,
                                const ResolvedRecord& record) {
  YamlText yaml;
  yaml.Line(
      "# Resolved ld-creator project: every key with its effective value. "
      "Running it");
  yaml.Line("# reproduces the RF byte for byte.");
  if (config.output.mode == OutputMode::kCarrierDiagnostic) {
    yaml.Line(
        "# NOT A DISC: output.mode is carrier_diagnostic, so the RF is "
        "cos(phi)");
    yaml.Line("# rendered directly from the FM modulator, skipping S6-S12.");
  }
  yaml.Line("");

  yaml.Block("project");
  yaml.Key("name", Quote(config.project.name));
  yaml.Key("version", Quote(config.project.version));
  yaml.Key("description", Quote(config.project.description));
  yaml.Line("");

  yaml.Block("input");
  yaml.Key("video_path", Quote(config.input.video_path));
  yaml.Key("first_frame", std::to_string(config.input.first_frame));
  yaml.Key("frame_count", std::to_string(frame_count));
  if (config.input.audio_pair) {
    yaml.Key("audio_pair", std::to_string(*config.input.audio_pair));
  }
  if (config.input.efm_path) {
    yaml.Key("efm_path", Quote(*config.input.efm_path));
  }
  yaml.Line("");

  yaml.Block("group_delay_predistorter");
  yaml.Key("enabled", Bool(config.group_delay_predistorter.enabled));
  std::string table = "[";
  for (const GroupDelayPoint& point :
       config.group_delay_predistorter.delay_table) {
    if (table.size() > 1) {
      table += ", ";
    }
    table += "[" + FormatDouble(point.frequency_mhz) + ", " +
             FormatDouble(point.delay_ns) + "]";
  }
  table += "]";
  yaml.Key("delay_ns", table);
  yaml.Line("");

  yaml.Block("video_pre_emphasis");
  yaml.Key("t1_ns", FormatDouble(config.video_pre_emphasis.t1_ns));
  yaml.Key("t2_ns", FormatDouble(config.video_pre_emphasis.t2_ns));
  yaml.Line("");

  yaml.Block("fm_phase_modulator");
  yaml.Key("blanking_hz", FormatDouble(config.fm_phase_modulator.blanking_hz));
  yaml.Key("deviation_hz",
           FormatDouble(config.fm_phase_modulator.deviation_hz));
  yaml.Key("initial_phase_rad",
           FormatDouble(config.fm_phase_modulator.initial_phase_rad));
  yaml.Line("");

  // The audio and EFM blocks are written only with their input: without it
  // they are errors, and the resolved project of a video-only run is
  // unchanged.
  if (config.HasAnalogueAudio()) {
    yaml.Block("audio_compressor");
    yaml.Key("enabled", Bool(config.audio_compressor.enabled));
    yaml.Key("mode", ToString(config.audio_compressor.mode));
    yaml.Line("");
    yaml.Block("audio_pre_emphasis");
    yaml.Key("t1_us", FormatDouble(config.audio_pre_emphasis.t1_us));
    yaml.Line("");
    yaml.Block("audio_subcarrier_modulator");
    yaml.Key(
        "deviation_khz_at_full_scale",
        FormatDouble(
            config.audio_subcarrier_modulator.deviation_khz_at_full_scale));
    yaml.Key("polarity", ToString(config.audio_subcarrier_modulator.polarity));
    yaml.Line("");
  }
  if (config.HasEfm()) {
    yaml.Block("efm_signal_shaper");
    yaml.Key("high_pass_t1_us",
             FormatDouble(config.efm_signal_shaper.high_pass_t1_us));
    yaml.Key("pre_emphasis_t2_us",
             FormatDouble(config.efm_signal_shaper.pre_emphasis_t2_us));
    yaml.Key("pre_emphasis_t3_ns",
             FormatDouble(config.efm_signal_shaper.pre_emphasis_t3_ns));
    yaml.Key("low_pass_cutoff_mhz",
             FormatDouble(config.efm_signal_shaper.low_pass_cutoff_mhz));
    yaml.Line("");
  }
  if (config.HasAnalogueAudio() || config.HasEfm()) {
    yaml.Block("recording_signal_combiner");
    if (config.HasAnalogueAudio()) {
      yaml.Key("analogue_level_db",
               FormatDouble(
                   config.recording_signal_combiner.analogue_level_db.value_or(
                       0.0)));
    }
    if (config.HasEfm()) {
      yaml.Key("efm_level_db",
               FormatDouble(config.recording_signal_combiner.efm_level_db));
    }
    yaml.Line("");
  }

  yaml.Block("disc_cutter");
  yaml.Key("format", ToString(config.disc_cutter.format));
  yaml.Key("start_radius_mm", FormatDouble(config.disc_cutter.start_radius_mm));
  yaml.Key("track_pitch_um", FormatDouble(config.disc_cutter.track_pitch_um));
  if (config.disc_cutter.linear_velocity_m_s) {
    yaml.Key("linear_velocity_m_s",
             FormatDouble(*config.disc_cutter.linear_velocity_m_s));
  }
  yaml.Key("exposure_model", ToString(config.disc_cutter.exposure_model));
  yaml.Key("cutting_spot_fwhm_um",
           FormatDouble(config.disc_cutter.cutting_spot_fwhm_um));
  yaml.Key("exposure_threshold",
           FormatDouble(config.disc_cutter.exposure_threshold));
  yaml.Key("aperture_corrector",
           ToString(config.disc_cutter.aperture_corrector));
  yaml.Key("aperture_corrector_delay_ns",
           FormatDouble(config.disc_cutter.aperture_corrector_delay_ns));
  // Absent, every frame is programme; nothing is written, so a run without
  // them is unchanged.
  if (config.disc_cutter.first_programme_frame) {
    yaml.Key("first_programme_frame",
             std::to_string(*config.disc_cutter.first_programme_frame));
  }
  if (config.disc_cutter.last_programme_frame) {
    yaml.Key("last_programme_frame",
             std::to_string(*config.disc_cutter.last_programme_frame));
  }
  yaml.Line("");

  const DiscReplicatorConfig& replicator = config.disc_replicator;
  yaml.Block("disc_replicator");
  if (replicator.HasGeometry()) {
    yaml.Key("pit_width_um",
             FormatDouble(replicator.pit_width_um.value_or(0.0)));
    yaml.Key("pit_depth_nm", FormatDouble(MasterPitDepthNm(replicator)));
    yaml.Key("depth_transfer", FormatDouble(replicator.depth_transfer));
    yaml.Key("wall_angle_deg", FormatDouble(replicator.wall_angle_deg));
  } else {
    yaml.Line("  # Exact copy, pits read as stripes (no pit geometry).");
  }
  if (replicator.noise_cnr_db) {
    yaml.Key("noise_cnr_db", FormatDouble(*replicator.noise_cnr_db));
  } else {
    yaml.Line("  # No surface noise (noise_cnr_db unset).");
  }
  yaml.Key("seed", std::to_string(replicator.seed));
  // Absent defects write nothing, so an ideal disc's resolved project is
  // unchanged.
  if (replicator.defects) {
    EmitDefects(*replicator.defects, &yaml);
  }
  yaml.Line("");

  const PlaybackMechanicsConfig& mechanics = config.playback_mechanics;
  yaml.Block("playback_mechanics");
  yaml.Key("eccentricity_um", FormatDouble(mechanics.eccentricity_um));
  yaml.Key("eccentricity_phase_deg",
           FormatDouble(mechanics.eccentricity_phase_deg));
  EmitTimeBase(mechanics.time_base, &yaml);
  yaml.Key("focus_error_um", FormatDouble(mechanics.focus_error_um));
  yaml.Key("radial_tilt_mrad", FormatDouble(mechanics.radial_tilt_mrad));
  yaml.Key("tangential_tilt_mrad",
           FormatDouble(mechanics.tangential_tilt_mrad));
  yaml.Key("tracking_offset_um", FormatDouble(mechanics.tracking_offset_um));
  // Absent playback writes nothing, so a run without one is unchanged.
  if (mechanics.playback) {
    EmitPlayback(*mechanics.playback, &yaml);
  }
  yaml.Line("");

  yaml.Block("optical_readout");
  yaml.Key("numerical_aperture",
           FormatDouble(config.optical_readout.numerical_aperture));
  yaml.Key("rim_intensity", FormatDouble(config.optical_readout.rim_intensity));
  if (replicator.HasGeometry()) {
    // Not a key here: with pit geometry the HFMI follows from it.
    if (const std::optional<PitCrossSection> pit =
            PitCrossSectionFromConfig(replicator)) {
      // IEC 60857-1986 12.3: a property of the disc, predicted on the 11
      // reference system whatever the player's optics.
      const double hfmi =
          EffectiveReadoutModel(config) == ReadoutModel::kPhasePit
              ? PredictedPhasePitHfmi(iec60857::kReadoutNumericalAperture,
                                      iec60857::kReadoutRimIntensity, *pit)
              : PredictedHfmi(iec60857::kReadoutNumericalAperture,
                              iec60857::kReadoutRimIntensity, *pit);
      yaml.Line("  # hfmi (predicted from disc_replicator): " +
                FormatDouble(hfmi));
    }
  } else {
    yaml.Key("hfmi", FormatDouble(config.optical_readout.hfmi.value_or(0.0)));
  }
  yaml.Key("adjacent_tracks", ToString(config.optical_readout.adjacent_tracks));
  yaml.Key("model", ToString(EffectiveReadoutModel(config)));
  yaml.Line("");

  yaml.Block("player_front_end");
  yaml.Key("profile", ToString(config.player_front_end.profile));
  yaml.Key("mtf_equaliser", ToString(config.player_front_end.mtf_equaliser));
  if (config.player_front_end.noise_cnr_db) {
    yaml.Key("noise_cnr_db",
             FormatDouble(*config.player_front_end.noise_cnr_db));
  } else {
    yaml.Line("  # No detector noise (noise_cnr_db unset).");
  }
  yaml.Key("seed", std::to_string(config.player_front_end.seed));
  EmitSpurs(config.player_front_end.spurs, &yaml);
  yaml.Line("");

  yaml.Block("rf_capture");
  yaml.Key("profile", ToString(config.rf_capture.profile));
  yaml.Key("level_fraction", FormatDouble(config.rf_capture.level_fraction));
  EmitSpurs(config.rf_capture.spurs, &yaml);
  yaml.Line("");

  yaml.Block("output");
  yaml.Key("rf_path", Quote(config.output.rf_path));
  yaml.Key("mode", ToString(config.output.mode));
  yaml.Key("format", ToString(config.output.format));
  yaml.Line("");

  yaml.Block("diagnostics");
  if (config.taps.empty()) {
    yaml.Key("taps", "[]");
  } else {
    yaml.Line("  taps:");
    for (const TapConfig& tap : config.taps) {
      yaml.Line("    - stage: " + Quote(tap.stage));
      yaml.Line("      path: " + Quote(tap.path));
      yaml.Line("      first_frame: " + std::to_string(tap.first_frame));
      yaml.Line("      frame_count: " + std::to_string(tap.frame_count));
    }
  }
  yaml.Line("");

  if (config.allow_out_of_tolerance.empty()) {
    yaml.Line("allow_out_of_tolerance: []");
  } else {
    yaml.Block("allow_out_of_tolerance");
    for (const std::string& path : config.allow_out_of_tolerance) {
      yaml.Line("  - " + Quote(path));
    }
  }
  yaml.Line("");

  yaml.Block("resolved");
  yaml.Key("ld_creator_version", Quote(record.ld_creator_version));
  if (record.video_standard) {
    yaml.Key("video_standard", Quote(*record.video_standard));
  }
  yaml.Key("cvbs_sha256", Quote(record.cvbs_sha256));
  yaml.Key("meta_sha256", Quote(record.meta_sha256));
  if (record.audio_sha256) {
    yaml.Key("audio_sha256", Quote(*record.audio_sha256));
  }
  if (record.efm_sha256) {
    yaml.Key("efm_sha256", Quote(*record.efm_sha256));
  }
  if (record.efm_meta_sha256) {
    yaml.Key("efm_meta_sha256", Quote(*record.efm_meta_sha256));
  }
  yaml.Key("rf_sha256", Quote(record.rf_sha256));
  if (record.rf_samples_sha256) {
    yaml.Key("rf_samples_sha256", Quote(*record.rf_samples_sha256));
  }
  if (record.dropouts_sha256) {
    yaml.Key("dropouts_sha256", Quote(*record.dropouts_sha256));
  }
  if (record.capture_scale > 0.0) {
    yaml.Key("capture_peak_to_peak", FormatDouble(record.capture_peak_to_peak));
    yaml.Key("capture_scale", FormatDouble(record.capture_scale));
  }
  return yaml.Text();
}

const char* RfFileSuffix(OutputFormat format) {
  return format == OutputFormat::kDddFlac ? kDddFlacSuffix : kSigned16Suffix;
}

std::string RfPathStem(const std::string& rf_path) {
  for (const OutputFormat format :
       {OutputFormat::kDddFlac, OutputFormat::kSigned16}) {
    const std::string suffix = RfFileSuffix(format);
    if (rf_path.size() > suffix.size() &&
        rf_path.compare(rf_path.size() - suffix.size(), suffix.size(),
                        suffix) == 0) {
      return rf_path.substr(0, rf_path.size() - suffix.size());
    }
  }
  return rf_path;
}

std::string ResolvedProjectPath(const std::string& rf_path) {
  return RfPathStem(rf_path) + ".resolved.yaml";
}

}  // namespace ld_creator
