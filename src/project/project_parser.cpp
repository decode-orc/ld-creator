/*
 * File:        project_parser.cpp
 * Module:      project
 * Purpose:     Parses project YAML text into a typed configuration
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/project/project_parser.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <set>
#include <string>
#include <system_error>
#include <utility>

#include "ld_creator/project/number_format.h"

namespace ld_creator {

const char* ToString(AudioCompressorMode value) {
  return value == AudioCompressorMode::kStereo ? "stereo" : "bilingual";
}

const char* ToString(AudioPolarity value) {
  return value == AudioPolarity::kPositive ? "positive" : "negative";
}

const char* ToString(DiscFormat value) {
  return value == DiscFormat::kCav ? "cav" : "clv";
}

const char* ToString(ExposureModel value) {
  return value == ExposureModel::kPerfectStep ? "perfect_step"
                                              : "gaussian_spot";
}

const char* ToString(DefectSizeLaw value) {
  switch (value) {
    case DefectSizeLaw::kExponential:
      return "exponential";
    case DefectSizeLaw::kInverseSquare:
      return "inverse_square";
    case DefectSizeLaw::kExpSqrt:
      return "exp_sqrt";
  }
  return "exponential";
}

const char* ToString(ApertureCorrector value) {
  return value == ApertureCorrector::kNone ? "none" : "cosine";
}

const char* ToString(AdjacentTracks value) {
  return value == AdjacentTracks::kBlank ? "blank" : "recorded";
}

const char* ToString(ReadoutModel value) {
  return value == ReadoutModel::kLinear ? "linear" : "phase_pit";
}

const char* ToString(PlayerProfile value) {
  return value == PlayerProfile::kIecReference ? "iec_reference" : "bbc_vlp830";
}

const char* ToString(MtfEqualiser value) {
  return value == MtfEqualiser::kNone ? "none" : "inverse";
}

const char* ToString(CaptureProfile value) {
  return value == CaptureProfile::kDomesdayDuplicator ? "domesday_duplicator"
                                                      : "ideal";
}

const char* ToString(OutputMode value) {
  return value == OutputMode::kDisc ? "disc" : "carrier_diagnostic";
}

const char* ToString(OutputFormat value) {
  return value == OutputFormat::kDddFlac ? "ddd_flac" : "s16";
}

const std::vector<std::string>& TapStageNames() {
  static const std::vector<std::string> names = {"cvbs_input",
                                                 "video_rate_converter",
                                                 "group_delay_predistorter",
                                                 "video_pre_emphasis",
                                                 "fm_phase_modulator",
                                                 "audio_input",
                                                 "audio_compressor",
                                                 "audio_subcarrier_modulator",
                                                 "efm_input",
                                                 "efm_signal_shaper",
                                                 "recording_signal_combiner",
                                                 "recording_limiter",
                                                 "disc_cutter",
                                                 "disc_replicator",
                                                 "playback_mechanics",
                                                 "optical_readout",
                                                 "player_front_end",
                                                 "rf_capture"};
  return names;
}

const std::vector<std::string>& StandardDependentKeyPaths() {
  static const std::vector<std::string> paths = {
      "group_delay_predistorter.delay_ns",
      "video_pre_emphasis.t1_ns",
      "video_pre_emphasis.t2_ns",
      "fm_phase_modulator.blanking_hz",
      "fm_phase_modulator.deviation_hz",
      "disc_cutter.aperture_corrector_delay_ns",
      "playback_mechanics.time_base.sinusoid.hz"};
  return paths;
}

bool IsAudioTapStage(const std::string& stage) {
  return stage == "audio_input" || stage == "audio_compressor" ||
         stage == "audio_subcarrier_modulator";
}

bool IsEfmTapStage(const std::string& stage) {
  return stage == "efm_input" || stage == "efm_signal_shaper";
}

bool IsCarrierDiagnosticTapStage(const std::string& stage) {
  // The first eleven tap stages, S1–S5, A1, A2, A4, E1, E2 and S6, in
  // TapStageNames() order.
  constexpr std::size_t kCarrierDiagnosticStages = 11;
  const std::vector<std::string>& names = TapStageNames();
  return std::find(names.begin(), names.begin() + kCarrierDiagnosticStages,
                   stage) != names.begin() + kCarrierDiagnosticStages;
}

namespace {

constexpr const char* kErrorPrefix = "Project validation error: ";

// Reads typed values from YAML nodes, recording an error naming the key path
// for anything that does not match the schema.
class NodeReader {
 public:
  explicit NodeReader(ProjectDiagnostics* diagnostics)
      : diagnostics_(diagnostics) {}

  void Error(const std::string& message) {
    diagnostics_->errors.push_back(kErrorPrefix + message);
  }

  // A block is a mapping, or null (an empty block). Checks its keys against
  // `allowed` and rejects duplicates. Returns false if it is not a mapping.
  bool CheckMap(const YAML::Node& node, const std::string& path,
                const std::set<std::string>& allowed) {
    if (node.IsNull()) {
      return true;
    }
    if (!node.IsMap()) {
      Error(path + " must be a mapping");
      return false;
    }
    std::set<std::string> seen;
    for (const auto& entry : node) {
      const std::string key = entry.first.Scalar();
      if (!seen.insert(key).second) {
        Error(path + " contains duplicate key '" + key + "'");
      }
      if (allowed.find(key) == allowed.end()) {
        Error(path + " contains unsupported key '" + key + "'");
      }
    }
    return true;
  }

  static std::string Join(const std::string& path, const std::string& key) {
    return path.empty() ? key : path + "." + key;
  }

  // Plain (unquoted) scalars only: a quoted "320" is a string, not a number.
  static bool IsPlainScalar(const YAML::Node& node) {
    return node.IsScalar() && node.Tag() != "!";
  }

  std::optional<double> Double(const YAML::Node& node,
                               const std::string& path) {
    if (IsPlainScalar(node)) {
      if (const std::optional<double> value = ParseDouble(node.Scalar())) {
        return value;
      }
    }
    Error(path + " must be a number");
    return std::nullopt;
  }

  std::optional<std::int64_t> Integer(const YAML::Node& node,
                                      const std::string& path) {
    if (IsPlainScalar(node)) {
      const std::string& text = node.Scalar();
      std::int64_t value = 0;
      const auto result =
          std::from_chars(text.data(), text.data() + text.size(), value);
      if (result.ec == std::errc() && result.ptr == text.data() + text.size()) {
        return value;
      }
    }
    Error(path + " must be an integer");
    return std::nullopt;
  }

  std::optional<bool> Boolean(const YAML::Node& node, const std::string& path) {
    if (IsPlainScalar(node)) {
      if (node.Scalar() == "true") {
        return true;
      }
      if (node.Scalar() == "false") {
        return false;
      }
    }
    Error(path + " must be true or false");
    return std::nullopt;
  }

  std::optional<std::string> String(const YAML::Node& node,
                                    const std::string& path) {
    if (node.IsScalar()) {
      return node.Scalar();
    }
    Error(path + " must be a string");
    return std::nullopt;
  }

  // Reads `key` of `block` into `*target` when present.
  void ReadDouble(const YAML::Node& block, const std::string& path,
                  const char* key, double* target) {
    if (const YAML::Node node = block[key]) {
      if (const auto value = Double(node, Join(path, key))) {
        *target = *value;
      }
    }
  }

  void ReadString(const YAML::Node& block, const std::string& path,
                  const char* key, std::string* target) {
    if (const YAML::Node node = block[key]) {
      if (const auto value = String(node, Join(path, key))) {
        *target = *value;
      }
    }
  }

  void ReadInteger(const YAML::Node& block, const std::string& path,
                   const char* key, std::int64_t* target) {
    if (const YAML::Node node = block[key]) {
      if (const auto value = Integer(node, Join(path, key))) {
        *target = *value;
      }
    }
  }

  // Reads an enumerated string: `choices` maps each accepted text to a value.
  template <typename Enum>
  void ReadChoice(const YAML::Node& block, const std::string& path,
                  const char* key,
                  const std::vector<std::pair<std::string, Enum>>& choices,
                  Enum* target) {
    const YAML::Node node = block[key];
    if (!node) {
      return;
    }
    const std::string key_path = Join(path, key);
    const std::optional<std::string> text = String(node, key_path);
    if (!text) {
      return;
    }
    std::string accepted;
    for (const auto& [name, value] : choices) {
      if (*text == name) {
        *target = value;
        return;
      }
      accepted += (accepted.empty() ? "" : ", ") + name;
    }
    Error(key_path + " = '" + *text + "' is not one of: " + accepted);
  }

  void Require(const YAML::Node& block, const std::string& path,
               const char* key) {
    if (!block[key]) {
      Error(Join(path, key) + " is required");
    }
  }

 private:
  ProjectDiagnostics* diagnostics_;
};

void ParseProjectBlock(const YAML::Node& node, NodeReader* reader,
                       ProjectIdentity* project) {
  if (!reader->CheckMap(node, "project", {"name", "version", "description"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadString(node, "project", "name", &project->name);
  reader->ReadString(node, "project", "version", &project->version);
  reader->ReadString(node, "project", "description", &project->description);
}

void ParseInput(const YAML::Node& node, NodeReader* reader,
                InputConfig* input) {
  if (!reader->CheckMap(node, "input",
                        {"video_path", "first_frame", "frame_count",
                         "audio_pair", "efm_path"})) {
    return;
  }
  reader->Require(node, "input", "video_path");
  if (node.IsNull()) {
    return;
  }
  reader->ReadString(node, "input", "video_path", &input->video_path);
  reader->ReadInteger(node, "input", "first_frame", &input->first_frame);
  if (node["frame_count"]) {
    std::int64_t count = 0;
    reader->ReadInteger(node, "input", "frame_count", &count);
    input->frame_count = count;
  }
  if (node["audio_pair"]) {
    std::int64_t pair = 0;
    reader->ReadInteger(node, "input", "audio_pair", &pair);
    input->audio_pair = pair;
  }
  if (node["efm_path"]) {
    std::string path;
    reader->ReadString(node, "input", "efm_path", &path);
    input->efm_path = path;
  }
}

void ParseGroupDelay(const YAML::Node& node, NodeReader* reader,
                     GroupDelayPredistorterConfig* config) {
  const std::string path = "group_delay_predistorter";
  if (!reader->CheckMap(node, path, {"enabled", "delay_ns"}) || node.IsNull()) {
    return;
  }
  if (const YAML::Node enabled = node["enabled"]) {
    if (const auto value = reader->Boolean(enabled, path + ".enabled")) {
      config->enabled = *value;
    }
  }
  const YAML::Node table = node["delay_ns"];
  if (!table) {
    return;
  }
  const std::string table_path = path + ".delay_ns";
  if (!table.IsSequence()) {
    reader->Error(table_path + " must be a list of [f_mhz, ns] pairs");
    return;
  }
  std::vector<GroupDelayPoint> points;
  for (std::size_t index = 0; index < table.size(); ++index) {
    const std::string point_path =
        table_path + "[" + std::to_string(index) + "]";
    const YAML::Node point = table[index];
    if (!point.IsSequence() || point.size() != 2) {
      reader->Error(point_path + " must be a [f_mhz, ns] pair");
      return;
    }
    const auto frequency = reader->Double(point[0], point_path + "[0]");
    const auto delay = reader->Double(point[1], point_path + "[1]");
    if (!frequency || !delay) {
      return;
    }
    points.push_back({*frequency, *delay});
  }
  config->delay_table = std::move(points);
}

void ParsePreEmphasis(const YAML::Node& node, NodeReader* reader,
                      VideoPreEmphasisConfig* config) {
  const std::string path = "video_pre_emphasis";
  if (!reader->CheckMap(node, path, {"t1_ns", "t2_ns"}) || node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "t1_ns", &config->t1_ns);
  reader->ReadDouble(node, path, "t2_ns", &config->t2_ns);
}

void ParseFmModulator(const YAML::Node& node, NodeReader* reader,
                      FmPhaseModulatorConfig* config) {
  const std::string path = "fm_phase_modulator";
  if (!reader->CheckMap(node, path,
                        {"blanking_hz", "deviation_hz", "initial_phase_rad"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "blanking_hz", &config->blanking_hz);
  reader->ReadDouble(node, path, "deviation_hz", &config->deviation_hz);
  reader->ReadDouble(node, path, "initial_phase_rad",
                     &config->initial_phase_rad);
}

void ParseAudioCompressor(const YAML::Node& node, NodeReader* reader,
                          AudioCompressorConfig* config) {
  const std::string path = "audio_compressor";
  if (!reader->CheckMap(node, path, {"enabled", "mode"}) || node.IsNull()) {
    return;
  }
  if (const YAML::Node enabled = node["enabled"]) {
    if (const auto value = reader->Boolean(enabled, path + ".enabled")) {
      config->enabled = *value;
    }
  }
  reader->ReadChoice<AudioCompressorMode>(
      node, path, "mode",
      {{"stereo", AudioCompressorMode::kStereo},
       {"bilingual", AudioCompressorMode::kBilingual}},
      &config->mode);
}

void ParseAudioPreEmphasis(const YAML::Node& node, NodeReader* reader,
                           AudioPreEmphasisConfig* config) {
  const std::string path = "audio_pre_emphasis";
  if (!reader->CheckMap(node, path, {"t1_us"}) || node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "t1_us", &config->t1_us);
}

void ParseAudioSubcarrierModulator(const YAML::Node& node, NodeReader* reader,
                                   AudioSubcarrierModulatorConfig* config) {
  const std::string path = "audio_subcarrier_modulator";
  if (!reader->CheckMap(node, path,
                        {"deviation_khz_at_full_scale", "polarity"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "deviation_khz_at_full_scale",
                     &config->deviation_khz_at_full_scale);
  reader->ReadChoice<AudioPolarity>(node, path, "polarity",
                                    {{"positive", AudioPolarity::kPositive},
                                     {"negative", AudioPolarity::kNegative}},
                                    &config->polarity);
}

void ParseEfmSignalShaper(const YAML::Node& node, NodeReader* reader,
                          EfmSignalShaperConfig* config) {
  const std::string path = "efm_signal_shaper";
  if (!reader->CheckMap(node, path,
                        {"high_pass_t1_us", "pre_emphasis_t2_us",
                         "pre_emphasis_t3_ns", "low_pass_cutoff_mhz"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "high_pass_t1_us", &config->high_pass_t1_us);
  reader->ReadDouble(node, path, "pre_emphasis_t2_us",
                     &config->pre_emphasis_t2_us);
  reader->ReadDouble(node, path, "pre_emphasis_t3_ns",
                     &config->pre_emphasis_t3_ns);
  reader->ReadDouble(node, path, "low_pass_cutoff_mhz",
                     &config->low_pass_cutoff_mhz);
}

void ParseRecordingSignalCombiner(const YAML::Node& node, NodeReader* reader,
                                  RecordingSignalCombinerConfig* config) {
  const std::string path = "recording_signal_combiner";
  if (!reader->CheckMap(node, path, {"analogue_level_db", "efm_level_db"}) ||
      node.IsNull()) {
    return;
  }
  if (node["analogue_level_db"]) {
    double level = 0.0;
    reader->ReadDouble(node, path, "analogue_level_db", &level);
    config->analogue_level_db = level;
  }
  reader->ReadDouble(node, path, "efm_level_db", &config->efm_level_db);
}

// The audio and EFM settings take effect only with their input, so setting
// them without it is an error rather than a silent no-op (project file
// schema, "Absent inputs change nothing").
void CheckSettingsHaveTheirInput(const YAML::Node& root,
                                 const ProjectConfig& config,
                                 NodeReader* reader) {
  const auto has_key = [&root](const char* block, const char* key) {
    const YAML::Node node = root[block];
    return node && node.IsMap() && node[key];
  };
  if (!config.HasAnalogueAudio()) {
    for (const char* block : {"audio_compressor", "audio_pre_emphasis",
                              "audio_subcarrier_modulator"}) {
      if (root[block]) {
        reader->Error(std::string(block) +
                      " needs input.audio_pair: without analogue audio it "
                      "has no effect");
      }
    }
    if (has_key("recording_signal_combiner", "analogue_level_db")) {
      reader->Error(
          "recording_signal_combiner.analogue_level_db needs "
          "input.audio_pair: without analogue audio it has no effect");
    }
  }
  if (!config.HasEfm()) {
    if (root["efm_signal_shaper"]) {
      reader->Error(
          "efm_signal_shaper needs input.efm_path: without EFM it has no "
          "effect");
    }
    if (has_key("recording_signal_combiner", "efm_level_db")) {
      reader->Error(
          "recording_signal_combiner.efm_level_db needs input.efm_path: "
          "without EFM it has no effect");
    }
  }
}

void ParseDiscCutter(const YAML::Node& node, NodeReader* reader,
                     DiscCutterConfig* config) {
  const std::string path = "disc_cutter";
  if (!reader->CheckMap(
          node, path,
          {"format", "start_radius_mm", "track_pitch_um", "linear_velocity_m_s",
           "exposure_model", "cutting_spot_fwhm_um", "exposure_threshold",
           "aperture_corrector", "aperture_corrector_delay_ns",
           "first_programme_frame", "last_programme_frame"})) {
    return;
  }
  reader->Require(node, path, "format");
  reader->Require(node, path, "start_radius_mm");
  reader->Require(node, path, "track_pitch_um");
  if (node.IsNull()) {
    return;
  }
  reader->ReadChoice<DiscFormat>(
      node, path, "format",
      {{"cav", DiscFormat::kCav}, {"clv", DiscFormat::kClv}}, &config->format);
  reader->ReadDouble(node, path, "start_radius_mm", &config->start_radius_mm);
  reader->ReadDouble(node, path, "track_pitch_um", &config->track_pitch_um);
  if (node["linear_velocity_m_s"]) {
    double velocity = 0.0;
    reader->ReadDouble(node, path, "linear_velocity_m_s", &velocity);
    config->linear_velocity_m_s = velocity;
  }
  reader->ReadChoice<ExposureModel>(
      node, path, "exposure_model",
      {{"perfect_step", ExposureModel::kPerfectStep},
       {"gaussian_spot", ExposureModel::kGaussianSpot}},
      &config->exposure_model);
  reader->ReadDouble(node, path, "cutting_spot_fwhm_um",
                     &config->cutting_spot_fwhm_um);
  reader->ReadDouble(node, path, "exposure_threshold",
                     &config->exposure_threshold);
  reader->ReadChoice<ApertureCorrector>(
      node, path, "aperture_corrector",
      {{"none", ApertureCorrector::kNone},
       {"cosine", ApertureCorrector::kCosine}},
      &config->aperture_corrector);
  reader->ReadDouble(node, path, "aperture_corrector_delay_ns",
                     &config->aperture_corrector_delay_ns);
  for (const auto& [key, target] :
       {std::pair{"first_programme_frame", &config->first_programme_frame},
        std::pair{"last_programme_frame", &config->last_programme_frame}}) {
    if (node[key]) {
      std::int64_t frame = 0;
      reader->ReadInteger(node, path, key, &frame);
      *target = frame;
    }
  }
}

// A [low, high] pair of numbers.
void ReadDefectRange(const YAML::Node& block, const std::string& path,
                     const char* key, NodeReader* reader, DefectRange* target) {
  const YAML::Node node = block[key];
  if (!node) {
    return;
  }
  const std::string key_path = NodeReader::Join(path, key);
  if (!node.IsSequence() || node.size() != 2) {
    reader->Error(key_path + " must be a [low, high] pair of numbers");
    return;
  }
  const auto low = reader->Double(node[0], key_path + "[0]");
  const auto high = reader->Double(node[1], key_path + "[1]");
  if (low && high) {
    *target = {.low = *low, .high = *high};
  }
}

void ParseSpotDefects(const YAML::Node& node, NodeReader* reader,
                      SpotDefectsConfig* config) {
  const std::string path = "disc_replicator.defects.spots";
  if (!reader->CheckMap(
          node, path,
          {"density_per_cm2", "size_law", "size_b_per_um", "size_min_um",
           "size_max_um", "aspect_ratio", "depth", "modulation_share"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "density_per_cm2", &config->density_per_cm2);
  reader->ReadChoice<DefectSizeLaw>(
      node, path, "size_law",
      {{"exponential", DefectSizeLaw::kExponential},
       {"inverse_square", DefectSizeLaw::kInverseSquare},
       {"exp_sqrt", DefectSizeLaw::kExpSqrt}},
      &config->size_law);
  reader->ReadDouble(node, path, "size_b_per_um", &config->size_b_per_um);
  reader->ReadDouble(node, path, "size_min_um", &config->size_min_um);
  reader->ReadDouble(node, path, "size_max_um", &config->size_max_um);
  ReadDefectRange(node, path, "aspect_ratio", reader, &config->aspect_ratio);
  ReadDefectRange(node, path, "depth", reader, &config->depth);
  reader->ReadDouble(node, path, "modulation_share", &config->modulation_share);
}

void ParseScratchDefects(const YAML::Node& node, NodeReader* reader,
                         ScratchDefectsConfig* config) {
  const std::string path = "disc_replicator.defects.scratches";
  if (!reader->CheckMap(node, path,
                        {"count_per_side", "length_mm", "width_um", "angle_deg",
                         "depth", "modulation_share"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "count_per_side", &config->count_per_side);
  ReadDefectRange(node, path, "length_mm", reader, &config->length_mm);
  ReadDefectRange(node, path, "width_um", reader, &config->width_um);
  ReadDefectRange(node, path, "angle_deg", reader, &config->angle_deg);
  ReadDefectRange(node, path, "depth", reader, &config->depth);
  reader->ReadDouble(node, path, "modulation_share", &config->modulation_share);
}

void ParseDefocusedDefects(const YAML::Node& node, NodeReader* reader,
                           DefocusedDefectsConfig* config) {
  const std::string path = "disc_replicator.defects.defocused";
  if (!reader->CheckMap(
          node, path,
          {"density_per_cm2", "diameter_um", "distance_mm", "depth"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "density_per_cm2", &config->density_per_cm2);
  ReadDefectRange(node, path, "diameter_um", reader, &config->diameter_um);
  ReadDefectRange(node, path, "distance_mm", reader, &config->distance_mm);
  ReadDefectRange(node, path, "depth", reader, &config->depth);
}

void ParseRotDefects(const YAML::Node& node, NodeReader* reader,
                     RotDefectsConfig* config) {
  const std::string path = "disc_replicator.defects.rot";
  if (!reader->CheckMap(node, path,
                        {"coverage", "cnr_db", "cnr_db_per_mm", "loss_db",
                         "loss_db_per_mm"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "coverage", &config->coverage);
  reader->ReadDouble(node, path, "cnr_db", &config->cnr_db);
  reader->ReadDouble(node, path, "cnr_db_per_mm", &config->cnr_db_per_mm);
  reader->ReadDouble(node, path, "loss_db", &config->loss_db);
  reader->ReadDouble(node, path, "loss_db_per_mm", &config->loss_db_per_mm);
}

void ParseDefects(const YAML::Node& node, NodeReader* reader,
                  DefectsConfig* config) {
  const std::string path = "disc_replicator.defects";
  if (!reader->CheckMap(node, path,
                        {"seed", "spots", "scratches", "defocused", "rot"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadInteger(node, path, "seed", &config->seed);
  if (const YAML::Node spots = node["spots"]) {
    ParseSpotDefects(spots, reader, &config->spots);
  }
  if (const YAML::Node scratches = node["scratches"]) {
    ParseScratchDefects(scratches, reader, &config->scratches);
  }
  if (const YAML::Node defocused = node["defocused"]) {
    ParseDefocusedDefects(defocused, reader, &config->defocused);
  }
  if (const YAML::Node rot = node["rot"]) {
    ParseRotDefects(rot, reader, &config->rot.emplace());
  }
}

void ParseDiscReplicator(const YAML::Node& node, NodeReader* reader,
                         DiscReplicatorConfig* config) {
  const std::string path = "disc_replicator";
  if (!reader->CheckMap(
          node, path,
          {"pit_width_um", "pit_depth_nm", "depth_transfer", "wall_angle_deg",
           "noise_cnr_db", "seed", "defects"}) ||
      node.IsNull()) {
    return;
  }
  if (node["pit_width_um"]) {
    double width = 0.0;
    reader->ReadDouble(node, path, "pit_width_um", &width);
    config->pit_width_um = width;
  }
  if (node["pit_depth_nm"]) {
    double depth = 0.0;
    reader->ReadDouble(node, path, "pit_depth_nm", &depth);
    config->pit_depth_nm = depth;
  }
  reader->ReadDouble(node, path, "depth_transfer", &config->depth_transfer);
  reader->ReadDouble(node, path, "wall_angle_deg", &config->wall_angle_deg);
  if (node["noise_cnr_db"]) {
    double cnr = 0.0;
    reader->ReadDouble(node, path, "noise_cnr_db", &cnr);
    config->noise_cnr_db = cnr;
  }
  reader->ReadInteger(node, path, "seed", &config->seed);
  if (const YAML::Node defects = node["defects"]) {
    ParseDefects(defects, reader, &config->defects.emplace());
  }
}

void ParseTimeBaseSinusoid(const YAML::Node& node, NodeReader* reader,
                           TimeBaseSinusoidConfig* config) {
  const std::string path = "playback_mechanics.time_base.sinusoid";
  if (!reader->CheckMap(node, path, {"us_pp", "hz", "phase_deg"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "us_pp", &config->us_pp);
  reader->ReadDouble(node, path, "hz", &config->hz);
  reader->ReadDouble(node, path, "phase_deg", &config->phase_deg);
}

void ParseRotationHarmonics(const YAML::Node& node, NodeReader* reader,
                            std::vector<RotationHarmonicConfig>* harmonics) {
  const std::string list_path =
      "playback_mechanics.time_base.rotation_harmonics";
  if (node.IsNull()) {
    return;
  }
  if (!node.IsSequence()) {
    reader->Error(list_path + " must be a list");
    return;
  }
  for (std::size_t index = 0; index < node.size(); ++index) {
    const std::string path = list_path + "[" + std::to_string(index) + "]";
    const YAML::Node entry = node[index];
    if (entry.IsNull() ||
        !reader->CheckMap(entry, path,
                          {"order", "us_pp", "us_pp_per_mm", "phase_deg"})) {
      if (entry.IsNull()) {
        reader->Error(path + " must be a mapping");
      }
      continue;
    }
    reader->Require(entry, path, "order");
    reader->Require(entry, path, "us_pp");
    RotationHarmonicConfig harmonic;
    reader->ReadInteger(entry, path, "order", &harmonic.order);
    reader->ReadDouble(entry, path, "us_pp", &harmonic.us_pp);
    reader->ReadDouble(entry, path, "us_pp_per_mm", &harmonic.us_pp_per_mm);
    reader->ReadDouble(entry, path, "phase_deg", &harmonic.phase_deg);
    harmonics->push_back(harmonic);
  }
}

void ParseTimeBaseWander(const YAML::Node& node, NodeReader* reader,
                         TimeBaseWanderConfig* config) {
  const std::string path = "playback_mechanics.time_base.wander";
  if (!reader->CheckMap(node, path,
                        {"ns_rms", "low_hz", "high_hz", "slope", "seed"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "ns_rms", &config->ns_rms);
  reader->ReadDouble(node, path, "low_hz", &config->low_hz);
  reader->ReadDouble(node, path, "high_hz", &config->high_hz);
  reader->ReadDouble(node, path, "slope", &config->slope);
  reader->ReadInteger(node, path, "seed", &config->seed);
}

void ParseTimeBase(const YAML::Node& node, NodeReader* reader,
                   TimeBaseConfig* config) {
  const std::string path = "playback_mechanics.time_base";
  if (!reader->CheckMap(node, path,
                        {"sinusoid", "rotation_harmonics", "wander",
                         "speed_offset_ppm", "speed_drift_ppm_per_s"}) ||
      node.IsNull()) {
    return;
  }
  if (const YAML::Node sinusoid = node["sinusoid"]) {
    ParseTimeBaseSinusoid(sinusoid, reader, &config->sinusoid);
  }
  if (const YAML::Node harmonics = node["rotation_harmonics"]) {
    ParseRotationHarmonics(harmonics, reader, &config->rotation_harmonics);
  }
  if (const YAML::Node wander = node["wander"]) {
    ParseTimeBaseWander(wander, reader, &config->wander);
  }
  reader->ReadDouble(node, path, "speed_offset_ppm", &config->speed_offset_ppm);
  reader->ReadDouble(node, path, "speed_drift_ppm_per_s",
                     &config->speed_drift_ppm_per_s);
}

void ParseTrackJumps(const YAML::Node& node, NodeReader* reader,
                     std::vector<TrackJumpConfig>* jumps) {
  const std::string list_path = "playback_mechanics.playback.jumps";
  if (node.IsNull()) {
    return;
  }
  if (!node.IsSequence()) {
    reader->Error(list_path + " must be a list");
    return;
  }
  for (std::size_t index = 0; index < node.size(); ++index) {
    const std::string path = list_path + "[" + std::to_string(index) + "]";
    const YAML::Node entry = node[index];
    if (entry.IsNull() || !entry.IsMap()) {
      reader->Error(path + " must be a mapping");
      continue;
    }
    if (!reader->CheckMap(
            entry, path,
            {"kind", "field", "time_s", "tracks", "repeat", "every_fields",
             "every_s", "crossing_us", "residual_um"})) {
      continue;
    }
    reader->Require(entry, path, "kind");
    reader->Require(entry, path, "tracks");
    TrackJumpConfig jump;
    reader->ReadChoice<TrackJumpKind>(
        entry, path, "kind",
        {{"commanded", TrackJumpKind::kCommanded},
         {"unintended", TrackJumpKind::kUnintended}},
        &jump.kind);
    // A commanded jump is placed by field, an unintended one by time.
    const bool commanded = jump.kind == TrackJumpKind::kCommanded;
    reader->Require(entry, path, commanded ? "field" : "time_s");
    const char* other_place = commanded ? "time_s" : "field";
    const char* other_interval = commanded ? "every_s" : "every_fields";
    for (const char* key : {other_place, other_interval}) {
      if (entry[key]) {
        reader->Error(NodeReader::Join(path, key) + " is not a key of a " +
                      (commanded ? "commanded" : "unintended") + " jump");
      }
    }
    reader->ReadInteger(entry, path, "field", &jump.field);
    reader->ReadDouble(entry, path, "time_s", &jump.time_s);
    reader->ReadInteger(entry, path, "tracks", &jump.tracks);
    reader->ReadInteger(entry, path, "repeat", &jump.repeat);
    if (entry["repeat"] && jump.repeat > 0) {
      reader->Require(entry, path, commanded ? "every_fields" : "every_s");
    }
    reader->ReadInteger(entry, path, "every_fields", &jump.every_fields);
    reader->ReadDouble(entry, path, "every_s", &jump.every_s);
    reader->ReadDouble(entry, path, "crossing_us", &jump.crossing_us);
    reader->ReadDouble(entry, path, "residual_um", &jump.residual_um);
    jumps->push_back(jump);
  }
}

void ParseOpenLoop(const YAML::Node& node, NodeReader* reader,
                   std::vector<OpenLoopConfig>* spans) {
  const std::string list_path = "playback_mechanics.playback.open_loop";
  if (node.IsNull()) {
    return;
  }
  if (!node.IsSequence()) {
    reader->Error(list_path + " must be a list");
    return;
  }
  for (std::size_t index = 0; index < node.size(); ++index) {
    const std::string path = list_path + "[" + std::to_string(index) + "]";
    const YAML::Node entry = node[index];
    if (entry.IsNull() || !entry.IsMap()) {
      reader->Error(path + " must be a mapping");
      continue;
    }
    if (!reader->CheckMap(entry, path, {"time_s", "duration_ms"})) {
      continue;
    }
    reader->Require(entry, path, "time_s");
    reader->Require(entry, path, "duration_ms");
    OpenLoopConfig span;
    reader->ReadDouble(entry, path, "time_s", &span.time_s);
    reader->ReadDouble(entry, path, "duration_ms", &span.duration_ms);
    spans->push_back(span);
  }
}

void ParseStartUp(const YAML::Node& node, NodeReader* reader,
                  StartUpConfig* config) {
  const std::string path = "playback_mechanics.playback.start_up";
  if (!reader->CheckMap(node, path,
                        {"speed_fraction", "focus_start_um",
                         "focus_rate_um_per_ms", "run_up_ms"})) {
    return;
  }
  reader->Require(node, path, "speed_fraction");
  reader->Require(node, path, "run_up_ms");
  if (node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "speed_fraction", &config->speed_fraction);
  reader->ReadDouble(node, path, "focus_start_um", &config->focus_start_um);
  if (node["focus_start_um"] && config->focus_start_um != 0.0) {
    reader->Require(node, path, "focus_rate_um_per_ms");
  }
  reader->ReadDouble(node, path, "focus_rate_um_per_ms",
                     &config->focus_rate_um_per_ms);
  reader->ReadDouble(node, path, "run_up_ms", &config->run_up_ms);
}

void ParseTrackingServo(const YAML::Node& node, NodeReader* reader,
                        TrackingServoConfig* config) {
  const std::string path = "playback_mechanics.playback.tracking_servo";
  if (!reader->CheckMap(node, path, {"damping", "natural_frequency_rad_s"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "damping", &config->damping);
  reader->ReadDouble(node, path, "natural_frequency_rad_s",
                     &config->natural_frequency_rad_s);
}

void ParsePlayback(const YAML::Node& node, NodeReader* reader,
                   PlaybackConfig* config) {
  const std::string path = "playback_mechanics.playback";
  if (!reader->CheckMap(
          node, path,
          {"start_frame", "start_field", "start_offset_us", "field_count",
           "jumps", "open_loop", "start_up", "tracking_servo"})) {
    return;
  }
  reader->Require(node, path, "field_count");
  if (node.IsNull()) {
    return;
  }
  reader->ReadInteger(node, path, "start_frame", &config->start_frame);
  reader->ReadInteger(node, path, "start_field", &config->start_field);
  reader->ReadDouble(node, path, "start_offset_us", &config->start_offset_us);
  reader->ReadInteger(node, path, "field_count", &config->field_count);
  if (const YAML::Node jumps = node["jumps"]) {
    ParseTrackJumps(jumps, reader, &config->jumps);
  }
  if (const YAML::Node open_loop = node["open_loop"]) {
    ParseOpenLoop(open_loop, reader, &config->open_loop);
  }
  if (const YAML::Node start_up = node["start_up"]) {
    ParseStartUp(start_up, reader, &config->start_up.emplace());
  }
  if (const YAML::Node servo = node["tracking_servo"]) {
    ParseTrackingServo(servo, reader, &config->tracking_servo);
  }
}

void ParsePlaybackMechanics(const YAML::Node& node, NodeReader* reader,
                            PlaybackMechanicsConfig* config) {
  const std::string path = "playback_mechanics";
  if (!reader->CheckMap(
          node, path,
          {"eccentricity_um", "eccentricity_phase_deg", "time_base",
           "focus_error_um", "radial_tilt_mrad", "tangential_tilt_mrad",
           "tracking_offset_um", "playback"}) ||
      node.IsNull()) {
    return;
  }
  if (const YAML::Node playback = node["playback"]) {
    ParsePlayback(playback, reader, &config->playback.emplace());
  }
  reader->ReadDouble(node, path, "eccentricity_um", &config->eccentricity_um);
  reader->ReadDouble(node, path, "eccentricity_phase_deg",
                     &config->eccentricity_phase_deg);
  if (const YAML::Node time_base = node["time_base"]) {
    ParseTimeBase(time_base, reader, &config->time_base);
  }
  reader->ReadDouble(node, path, "focus_error_um", &config->focus_error_um);
  reader->ReadDouble(node, path, "radial_tilt_mrad", &config->radial_tilt_mrad);
  reader->ReadDouble(node, path, "tangential_tilt_mrad",
                     &config->tangential_tilt_mrad);
  reader->ReadDouble(node, path, "tracking_offset_um",
                     &config->tracking_offset_um);
}

void ParseOpticalReadout(const YAML::Node& node, NodeReader* reader,
                         OpticalReadoutConfig* config) {
  const std::string path = "optical_readout";
  if (!reader->CheckMap(node, path,
                        {"numerical_aperture", "rim_intensity", "hfmi",
                         "adjacent_tracks", "model"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadDouble(node, path, "numerical_aperture",
                     &config->numerical_aperture);
  reader->ReadDouble(node, path, "rim_intensity", &config->rim_intensity);
  if (node["hfmi"]) {
    double hfmi = 0.0;
    reader->ReadDouble(node, path, "hfmi", &hfmi);
    config->hfmi = hfmi;
  }
  reader->ReadChoice<AdjacentTracks>(node, path, "adjacent_tracks",
                                     {{"blank", AdjacentTracks::kBlank},
                                      {"recorded", AdjacentTracks::kRecorded}},
                                     &config->adjacent_tracks);
  if (node["model"]) {
    ReadoutModel model = ReadoutModel::kLinear;
    reader->ReadChoice<ReadoutModel>(node, path, "model",
                                     {{"linear", ReadoutModel::kLinear},
                                      {"phase_pit", ReadoutModel::kPhasePit}},
                                     &model);
    config->model = model;
  }
}

// A list of spur lines under `list_path` (S12 and S13 notes, "Spurs").
void ParseSpurs(const YAML::Node& node, const std::string& list_path,
                NodeReader* reader, std::vector<SpurConfig>* spurs) {
  if (node.IsNull()) {
    return;
  }
  if (!node.IsSequence()) {
    reader->Error(list_path + " must be a list");
    return;
  }
  for (std::size_t index = 0; index < node.size(); ++index) {
    const std::string path = list_path + "[" + std::to_string(index) + "]";
    const YAML::Node entry = node[index];
    if (entry.IsNull() || !entry.IsMap()) {
      reader->Error(path + " must be a mapping");
      continue;
    }
    if (!reader->CheckMap(entry, path,
                          {"frequency_hz", "level_db", "phase_deg"})) {
      continue;
    }
    reader->Require(entry, path, "frequency_hz");
    reader->Require(entry, path, "level_db");
    SpurConfig spur;
    reader->ReadDouble(entry, path, "frequency_hz", &spur.frequency_hz);
    reader->ReadDouble(entry, path, "level_db", &spur.level_db);
    reader->ReadDouble(entry, path, "phase_deg", &spur.phase_deg);
    spurs->push_back(spur);
  }
}

void ParsePlayerFrontEnd(const YAML::Node& node, NodeReader* reader,
                         PlayerFrontEndConfig* config) {
  const std::string path = "player_front_end";
  if (!reader->CheckMap(
          node, path,
          {"profile", "mtf_equaliser", "noise_cnr_db", "seed", "spurs"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadChoice<PlayerProfile>(
      node, path, "profile",
      {{"iec_reference", PlayerProfile::kIecReference},
       {"bbc_vlp830", PlayerProfile::kBbcVlp830}},
      &config->profile);
  reader->ReadChoice<MtfEqualiser>(
      node, path, "mtf_equaliser",
      {{"none", MtfEqualiser::kNone}, {"inverse", MtfEqualiser::kInverse}},
      &config->mtf_equaliser);
  if (node["noise_cnr_db"]) {
    double cnr = 0.0;
    reader->ReadDouble(node, path, "noise_cnr_db", &cnr);
    config->noise_cnr_db = cnr;
  }
  reader->ReadInteger(node, path, "seed", &config->seed);
  if (const YAML::Node spurs = node["spurs"]) {
    ParseSpurs(spurs, path + ".spurs", reader, &config->spurs);
  }
}

void ParseRfCapture(const YAML::Node& node, NodeReader* reader,
                    RfCaptureConfig* config) {
  const std::string path = "rf_capture";
  if (!reader->CheckMap(node, path, {"profile", "level_fraction", "spurs"}) ||
      node.IsNull()) {
    return;
  }
  reader->ReadChoice<CaptureProfile>(
      node, path, "profile",
      {{"domesday_duplicator", CaptureProfile::kDomesdayDuplicator},
       {"ideal", CaptureProfile::kIdeal}},
      &config->profile);
  reader->ReadDouble(node, path, "level_fraction", &config->level_fraction);
  if (const YAML::Node spurs = node["spurs"]) {
    ParseSpurs(spurs, path + ".spurs", reader, &config->spurs);
  }
}

void ParseOutput(const YAML::Node& node, NodeReader* reader,
                 OutputConfig* config) {
  const std::string path = "output";
  if (!reader->CheckMap(node, path, {"rf_path", "mode", "format"})) {
    return;
  }
  reader->Require(node, path, "rf_path");
  if (node.IsNull()) {
    return;
  }
  reader->ReadString(node, path, "rf_path", &config->rf_path);
  reader->ReadChoice<OutputMode>(
      node, path, "mode",
      {{"disc", OutputMode::kDisc},
       {"carrier_diagnostic", OutputMode::kCarrierDiagnostic}},
      &config->mode);
  reader->ReadChoice<OutputFormat>(
      node, path, "format",
      {{"ddd_flac", OutputFormat::kDddFlac}, {"s16", OutputFormat::kSigned16}},
      &config->format);
}

void ParseDiagnostics(const YAML::Node& node, NodeReader* reader,
                      std::vector<TapConfig>* taps) {
  if (!reader->CheckMap(node, "diagnostics", {"taps"})) {
    return;
  }
  reader->Require(node, "diagnostics", "taps");
  if (node.IsNull()) {
    return;
  }
  const YAML::Node list = node["taps"];
  if (!list) {
    return;
  }
  if (!list.IsSequence()) {
    reader->Error("diagnostics.taps must be a list");
    return;
  }
  for (std::size_t index = 0; index < list.size(); ++index) {
    const std::string path = "diagnostics.taps[" + std::to_string(index) + "]";
    const YAML::Node entry = list[index];
    if (entry.IsNull() ||
        !reader->CheckMap(entry, path,
                          {"stage", "path", "first_frame", "frame_count"})) {
      if (entry.IsNull()) {
        reader->Error(path + " must be a mapping");
      }
      continue;
    }
    reader->Require(entry, path, "stage");
    reader->Require(entry, path, "path");
    TapConfig tap;
    reader->ReadString(entry, path, "stage", &tap.stage);
    reader->ReadString(entry, path, "path", &tap.path);
    reader->ReadInteger(entry, path, "first_frame", &tap.first_frame);
    reader->ReadInteger(entry, path, "frame_count", &tap.frame_count);
    taps->push_back(std::move(tap));
  }
}

void ParseAllowList(const YAML::Node& node, NodeReader* reader,
                    std::vector<std::string>* paths) {
  if (node.IsNull()) {
    return;
  }
  if (!node.IsSequence()) {
    reader->Error("allow_out_of_tolerance must be a list of key paths");
    return;
  }
  for (std::size_t index = 0; index < node.size(); ++index) {
    const std::string path =
        "allow_out_of_tolerance[" + std::to_string(index) + "]";
    if (const auto text = reader->String(node[index], path)) {
      paths->push_back(*text);
    }
  }
}

void ParseResolved(const YAML::Node& node, NodeReader* reader,
                   std::optional<ResolvedRecord>* resolved) {
  const std::string path = "resolved";
  if (!reader->CheckMap(
          node, path,
          {"ld_creator_version", "video_standard", "cvbs_sha256", "meta_sha256",
           "audio_sha256", "efm_sha256", "efm_meta_sha256", "rf_sha256",
           "rf_samples_sha256", "dropouts_sha256", "capture_peak_to_peak",
           "capture_scale"})) {
    return;
  }
  for (const char* key :
       {"ld_creator_version", "cvbs_sha256", "meta_sha256", "rf_sha256"}) {
    reader->Require(node, path, key);
  }
  if (node.IsNull()) {
    return;
  }
  ResolvedRecord record;
  reader->ReadString(node, path, "ld_creator_version",
                     &record.ld_creator_version);
  if (node["video_standard"]) {
    std::string standard;
    reader->ReadString(node, path, "video_standard", &standard);
    if (standard != "NTSC" && standard != "PAL") {
      reader->Error(path + ".video_standard = '" + standard +
                    "' must be NTSC or PAL");
    }
    record.video_standard = standard;
  }
  reader->ReadString(node, path, "cvbs_sha256", &record.cvbs_sha256);
  reader->ReadString(node, path, "meta_sha256", &record.meta_sha256);
  for (const auto& [key, target] :
       {std::pair<const char*, std::optional<std::string>*>{
            "audio_sha256", &record.audio_sha256},
        std::pair<const char*, std::optional<std::string>*>{"efm_sha256",
                                                            &record.efm_sha256},
        std::pair<const char*, std::optional<std::string>*>{
            "efm_meta_sha256", &record.efm_meta_sha256}}) {
    if (node[key]) {
      std::string hash;
      reader->ReadString(node, path, key, &hash);
      *target = hash;
    }
  }
  reader->ReadString(node, path, "rf_sha256", &record.rf_sha256);
  if (node["rf_samples_sha256"]) {
    std::string hash;
    reader->ReadString(node, path, "rf_samples_sha256", &hash);
    record.rf_samples_sha256 = hash;
  }
  if (node["dropouts_sha256"]) {
    std::string hash;
    reader->ReadString(node, path, "dropouts_sha256", &hash);
    record.dropouts_sha256 = hash;
  }
  reader->ReadDouble(node, path, "capture_peak_to_peak",
                     &record.capture_peak_to_peak);
  reader->ReadDouble(node, path, "capture_scale", &record.capture_scale);
  *resolved = std::move(record);
}

}  // namespace

ProjectParseResult ParseProjectText(std::string_view text) {
  ProjectParseResult result;
  NodeReader reader(&result.diagnostics);

  YAML::Node root;
  try {
    root = YAML::Load(std::string(text));
  } catch (const YAML::Exception& error) {
    result.diagnostics.errors.push_back(std::string("Project parse error: ") +
                                        error.what());
    return result;
  }

  if (!root.IsMap()) {
    reader.Error("the project file must be a mapping of blocks");
    return result;
  }

  const std::set<std::string> blocks = {"project",
                                        "input",
                                        "group_delay_predistorter",
                                        "video_pre_emphasis",
                                        "fm_phase_modulator",
                                        "audio_compressor",
                                        "audio_pre_emphasis",
                                        "audio_subcarrier_modulator",
                                        "efm_signal_shaper",
                                        "recording_signal_combiner",
                                        "disc_cutter",
                                        "disc_replicator",
                                        "playback_mechanics",
                                        "optical_readout",
                                        "player_front_end",
                                        "rf_capture",
                                        "output",
                                        "diagnostics",
                                        "allow_out_of_tolerance",
                                        "resolved",
                                        "video_standard"};
  reader.CheckMap(root, "project file", blocks);
  if (root["video_standard"]) {
    reader.Error(
        "video_standard is output only: the standard comes from the input "
        ".meta preset, and the resolved project records it as "
        "resolved.video_standard");
  }

  ProjectConfig config;
  for (const char* required : {"input", "disc_cutter", "output"}) {
    if (!root[required]) {
      reader.Error(std::string(required) + " block is required");
    }
  }

  try {
    if (const YAML::Node node = root["project"]) {
      ParseProjectBlock(node, &reader, &config.project);
    }
    if (const YAML::Node node = root["input"]) {
      ParseInput(node, &reader, &config.input);
    }
    if (const YAML::Node node = root["group_delay_predistorter"]) {
      ParseGroupDelay(node, &reader, &config.group_delay_predistorter);
    }
    if (const YAML::Node node = root["video_pre_emphasis"]) {
      ParsePreEmphasis(node, &reader, &config.video_pre_emphasis);
    }
    if (const YAML::Node node = root["fm_phase_modulator"]) {
      ParseFmModulator(node, &reader, &config.fm_phase_modulator);
    }
    if (const YAML::Node node = root["audio_compressor"]) {
      ParseAudioCompressor(node, &reader, &config.audio_compressor);
    }
    if (const YAML::Node node = root["audio_pre_emphasis"]) {
      ParseAudioPreEmphasis(node, &reader, &config.audio_pre_emphasis);
    }
    if (const YAML::Node node = root["audio_subcarrier_modulator"]) {
      ParseAudioSubcarrierModulator(node, &reader,
                                    &config.audio_subcarrier_modulator);
    }
    if (const YAML::Node node = root["efm_signal_shaper"]) {
      ParseEfmSignalShaper(node, &reader, &config.efm_signal_shaper);
    }
    if (const YAML::Node node = root["recording_signal_combiner"]) {
      ParseRecordingSignalCombiner(node, &reader,
                                   &config.recording_signal_combiner);
    }
    if (const YAML::Node node = root["disc_cutter"]) {
      ParseDiscCutter(node, &reader, &config.disc_cutter);
    }
    if (const YAML::Node node = root["disc_replicator"]) {
      ParseDiscReplicator(node, &reader, &config.disc_replicator);
    }
    if (const YAML::Node node = root["playback_mechanics"]) {
      ParsePlaybackMechanics(node, &reader, &config.playback_mechanics);
    }
    if (const YAML::Node node = root["optical_readout"]) {
      ParseOpticalReadout(node, &reader, &config.optical_readout);
    }
    if (const YAML::Node node = root["player_front_end"]) {
      ParsePlayerFrontEnd(node, &reader, &config.player_front_end);
    }
    if (const YAML::Node node = root["rf_capture"]) {
      ParseRfCapture(node, &reader, &config.rf_capture);
    }
    if (const YAML::Node node = root["output"]) {
      ParseOutput(node, &reader, &config.output);
    }
    if (const YAML::Node node = root["diagnostics"]) {
      ParseDiagnostics(node, &reader, &config.taps);
    }
    if (const YAML::Node node = root["allow_out_of_tolerance"]) {
      ParseAllowList(node, &reader, &config.allow_out_of_tolerance);
    }
    if (const YAML::Node node = root["resolved"]) {
      ParseResolved(node, &reader, &config.resolved);
    }
    CheckSettingsHaveTheirInput(root, config, &reader);
    // The standard-dependent keys the file sets; the rest take the
    // standard's default once the .meta has been read.
    for (const std::string& key_path : StandardDependentKeyPaths()) {
      // Walk the path's blocks; the key is set if every level is a map and
      // the last holds it.
      // Read through a const reference: a non-const operator[] would add
      // the key it looks up.
      const auto child = [](const YAML::Node& parent, const std::string& key) {
        return parent[key];
      };
      YAML::Node node;
      node.reset(root);
      std::size_t start = 0;
      bool present = true;
      while (present) {
        const std::size_t dot = key_path.find('.', start);
        const std::string part = key_path.substr(start, dot - start);
        present = node.IsMap() && child(node, part);
        if (!present) {
          break;
        }
        node.reset(child(node, part));
        if (dot == std::string::npos) {
          break;
        }
        start = dot + 1;
      }
      if (present) {
        config.specified_keys.insert(key_path);
      }
    }
  } catch (const YAML::Exception& error) {
    result.diagnostics.errors.push_back(std::string("Project parse error: ") +
                                        error.what());
  }

  if (!result.diagnostics.HasErrors()) {
    result.config = std::move(config);
  }
  return result;
}

}  // namespace ld_creator
