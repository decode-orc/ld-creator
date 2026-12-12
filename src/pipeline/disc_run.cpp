/*
 * File:        disc_run.cpp
 * Module:      pipeline
 * Purpose:     Runs S1–S14: the RF of a modelled disc, with taps
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/pipeline/disc_run.h"

#include <cassert>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "ld_creator/cvbs_input/cvbs_video_input.h"
#include "ld_creator/disc_cutter/disc_cutter.h"
#include "ld_creator/disc_replicator/defect_map.h"
#include "ld_creator/disc_replicator/disc_replicator.h"
#include "ld_creator/disc_replicator/rot_map.h"
#include "ld_creator/fm_phase_modulator/fm_phase_modulator.h"
#include "ld_creator/group_delay_predistorter/group_delay_predistorter.h"
#include "ld_creator/optical_readout/optical_readout.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/tracking_nodes.h"
#include "ld_creator/pipeline/audio_chain.h"
#include "ld_creator/pipeline/dropout_truth.h"
#include "ld_creator/pipeline/playback_truth.h"
#include "ld_creator/playback_mechanics/playback_mechanics.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ld_creator/player_front_end/player_front_end.h"
#include "ld_creator/recording_limiter/recording_limiter.h"
#include "ld_creator/recording_signal_combiner/recording_signal_combiner.h"
#include "ld_creator/rf_capture/capture_quantiser.h"
#include "ld_creator/rf_capture/rf_capture.h"
#include "ld_creator/rf_sample_writer/rf_sample_writer.h"
#include "ld_creator/standards/standard_timing.h"
#include "ld_creator/video_pre_emphasis/video_pre_emphasis.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

// The chain's stage boundaries, numbered from the source in HLD §3.1
// pipeline order: boundary k joins stage S(k + 1) to S(k + 2), and
// kDiscBoundaryCount follows the last, S13 → S14.
enum DiscBoundary : std::size_t {
  kAfterCvbsInput,
  kAfterVideoRateConverter,
  kAfterGroupDelayPredistorter,
  kAfterVideoPreEmphasis,
  kAfterFmPhaseModulator,
  kAfterRecordingSignalCombiner,
  kAfterRecordingLimiter,
  kAfterDiscCutter,
  kAfterDiscReplicator,
  kAfterPlaybackMechanics,
  kAfterOpticalReadout,
  kAfterPlayerFrontEnd,
  kAfterRfCapture,
  kDiscBoundaryCount,
};

// Samples per S1 block, as in the carrier diagnostic. Affects memory and
// speed only.
constexpr std::int64_t kSamplesPerBlock = 31'850;

// Frame `frame`'s start, frame / frame rate (NTSC 1001/30000 s per frame).
double FrameTime(const StandardTiming& timing, std::int64_t frame) {
  return static_cast<double>(frame) / timing.frame_rate_hz_value;
}

// ⌈Fm samples × rate/Fm⌉: the samples at `rate_hz` that cover them. Fr/Fm
// and 40 MHz/Fm are exact (NTSC 176/189 and 88/189; PAL 1 600 000/2 128 137
// and 800 000/2 128 137).
std::int64_t CeilRatio(const StandardTiming& timing, std::int64_t samples,
                       std::int64_t rate_hz) {
  const Rational ratio = timing.ModellingRatioOf(rate_hz);
  return (CheckedMultiply(samples, ratio.numerator) + ratio.denominator - 1) /
         ratio.denominator;
}

// ⌈field_count·Fm/2 samples × rate/Fm⌉: the samples at `rate_hz` that
// cover `field_count` field periods.
std::int64_t CeilFieldRatio(const StandardTiming& timing,
                            std::int64_t field_count, std::int64_t rate_hz) {
  const Rational ratio = timing.ModellingRatioOf(rate_hz);
  const std::int64_t numerator = CheckedMultiply(
      CheckedMultiply(field_count, timing.modelling_samples_per_frame),
      ratio.numerator);
  const std::int64_t denominator = 2 * ratio.denominator;
  return (numerator + denominator - 1) / denominator;
}

// The readout clock's samples per frame, as numerator/denominator frames:
// 80 MHz / frame rate (NTSC 8 008 000/3, PAL 3 200 000/1).
Rational ReadoutSamplesPerFrame(const StandardTiming& timing) {
  return Divide(MakeRational(static_cast<std::int64_t>(kReadoutRateHz), 1),
                timing.frame_rate_hz);
}

// The map is drawn this far beyond the arc lengths the run's tracks read
// (one revolution in and out for the neighbours): it covers the spot's
// excursion under the largest eccentricity (200 µm) and time-base error
// (50 µs at 11.4 m/s) the validator allows, and the reflectivity's reach.
constexpr double kDefectMapMarginM = 2.0e-3;

// The spot's excursion from the locked track under the time-base error and
// the eccentricity, as kDefectMapMarginM: S10 passes the edges this far
// beyond the arc spans a playback reads (S10 note, "Playback events").
constexpr double kReadMarginM = kDefectMapMarginM;

// The readout samples of `run`: its frames, or its playback's fields.
std::int64_t RunReadoutSampleCount(const PreparedRun& run) {
  const StandardTiming& timing = TimingFor(run.standard);
  if (const std::optional<PlaybackConfig>& playback =
          run.config.playback_mechanics.playback) {
    return PlaybackReadoutSampleCount(timing, playback->field_count);
  }
  return ReadoutSampleCount(timing, run.frame_count);
}

// The capture samples of `run`: its frames, or its playback's fields.
std::int64_t RunCaptureSampleCount(const PreparedRun& run) {
  const StandardTiming& timing = TimingFor(run.standard);
  if (const std::optional<PlaybackConfig>& playback =
          run.config.playback_mechanics.playback) {
    return PlaybackCaptureSampleCount(timing, playback->field_count);
  }
  return CaptureSampleCount(timing, run.frame_count);
}

// The run's disc defects, built once and shared by both passes.
struct RunDefects {
  DefectMap map;
  std::vector<ArcInterval> modulation;
  std::optional<DefectReflectivity> reflectivity;
  std::vector<RunDropout> dropouts;
  // Laser rot (S9 note, "Laser rot"): its map over the same arc lengths as
  // the defects', and the followed track's spans in it, in cutting time.
  std::optional<RotMap> rot;
  std::vector<RunDropout> rot_spans;
};

std::unique_ptr<RunDefects> MakeRunDefects(const PreparedRun& run) {
  const ProjectConfig& config = run.config;
  if (!config.disc_replicator.defects) {
    return nullptr;
  }
  const StandardTiming& timing = TimingFor(run.standard);
  const CuttingTrajectory cutting(config.disc_cutter, timing);
  const double duration_s = FrameTime(timing, run.frame_count);
  const double end_m = cutting.ArcLengthAt(duration_s);
  const double from_m =
      std::min(0.0, cutting.NeighbourArcLength(0.0, -1)) - kDefectMapMarginM;
  const double to_m = cutting.NeighbourArcLength(end_m, 1) + kDefectMapMarginM;
  const OpticalReadoutConfig& optics = config.optical_readout;
  auto defects = std::make_unique<RunDefects>(RunDefects{
      .map = DefectMap(*config.disc_replicator.defects,
                       optics.numerical_aperture, cutting, from_m, to_m)});
  // The modulation loss on the record only: S9 sees no edges outside it.
  for (const ArcInterval& interval : ModulationLossIntervals(defects->map)) {
    if (interval.end_m <= 0.0 || interval.start_m >= end_m) {
      continue;
    }
    defects->modulation.push_back({.start_m = std::max(0.0, interval.start_m),
                                   .end_m = std::min(end_m, interval.end_m)});
  }
  defects->dropouts = RunDropouts(defects->map, cutting, duration_s);
  if (config.disc_replicator.defects->rot) {
    defects->rot.emplace(*config.disc_replicator.defects, cutting, from_m,
                         to_m);
    defects->rot_spans = RotRunSpans(*defects->rot, cutting, duration_s);
  }
  // The rot's carrier loss rides the defects' reflectivity (S11 note,
  // "Disc defects"); RunDefects is held by pointer, so the map stays put.
  defects->reflectivity.emplace(defects->map, optics.numerical_aperture,
                                optics.rim_intensity);
  if (defects->rot) {
    defects->reflectivity->AddRot(*defects->rot, cutting);
  }
  if (defects->reflectivity->Empty()) {
    defects->reflectivity.reset();
  }
  return defects;
}

// What one pass of the chain leaves behind.
struct ChainResult {
  std::int64_t clipped = 0;
  double lowest = 0.0;
  double highest = 0.0;
  std::int64_t vanished_pits = 0;
  std::int64_t vanished_lands = 0;
};

// The measuring pass's S14: discards the codes.
class DiscardingRfSink final : public IRfSampleSink {
 public:
  void Write(const RfCodeBlock& /*block*/) override {}
  void Finish() override {}
};

// Runs S1 → … → S13 into `sink` once, writing `run`'s taps. The capture
// level comes from `level_for_mean`, given the photocurrent's declared mean
// (register S13.capture_mean).
ChainResult RunDiscChain(
    const PreparedRun& run, const RunDefects* defects, unsigned int threads,
    const RunOutputServices& services,
    const std::function<CaptureLevel(double)>& level_for_mean,
    IRfSampleSink* sink) {
  const ProjectConfig& config = run.config;
  const std::unique_ptr<IByteSource> video =
      services.byte_sources->Open(config.input.video_path);

  // S1–S6.
  const StandardTiming& timing = TimingFor(run.standard);
  const auto frame_time = [&timing](std::int64_t frame) {
    return FrameTime(timing, frame);
  };
  CvbsVideoInput input(video.get(), timing, run.encoding,
                       config.input.first_frame, run.frame_count,
                       kSamplesPerBlock);
  VideoRateConverter rate_converter(timing);
  GroupDelayPredistorter predistorter(config.group_delay_predistorter, timing);
  VideoPreEmphasis pre_emphasis(config.video_pre_emphasis, timing);
  FmPhaseModulator modulator(config.fm_phase_modulator, timing);
  // S6, with A1–A4 behind it when the run has analogue audio.
  RecordingSignalStages signal_stages(run, services.byte_sources,
                                      services.byte_sinks);
  // S7–S10.
  RecordingLimiter limiter(timing);
  DiscCutter cutter(config.disc_cutter, timing, threads);
  const CuttingTrajectory& cutting = cutter.Trajectory();
  std::unique_ptr<IDiscReplicator> replicator;
  const DefectReflectivity* reflectivity = nullptr;
  const RotMap* rot = nullptr;
  if (defects != nullptr && defects->rot) {
    rot = &*defects->rot;
  }
  if (defects != nullptr) {
    replicator =
        std::make_unique<DefectReplicator>(defects->modulation, &cutting);
    if (defects->reflectivity) {
      reflectivity = &*defects->reflectivity;
    }
  } else {
    replicator = std::make_unique<ExactCopyReplicator>();
  }
  // S10: one forward read, or the playback's schedule of track jumps.
  std::optional<PlaybackSchedule> schedule;
  std::optional<PlaybackMechanics> mechanics_storage;
  if (const std::optional<PlaybackConfig>& playback =
          config.playback_mechanics.playback) {
    schedule.emplace(*playback, cutting, timing,
                     TrackRunoutFor(config.playback_mechanics));
    mechanics_storage.emplace(cutting, config.playback_mechanics, *schedule,
                              schedule->ReadIntervals(cutting, kReadMarginM));
  } else {
    mechanics_storage.emplace(cutting, config.playback_mechanics);
  }
  PlaybackMechanics& mechanics = *mechanics_storage;
  const ISpotTrajectory& spot = mechanics.Trajectory();
  // S11–S13: as long as the playback; the record ends with the run's
  // frames.
  const ReadoutExtent extent{
      .sample_count = RunReadoutSampleCount(run),
      .end_arc_length_m = cutting.ArcLengthAt(frame_time(run.frame_count))};
  std::unique_ptr<IOpticalReadout> readout;
  double contrast = 0.0;
  double capture_mean = 0.0;
  if (EffectiveReadoutModel(config) == ReadoutModel::kPhasePit) {
    auto phase_pit = std::make_unique<PhasePitOpticalReadout>(
        config, &cutting, &spot, extent, threads, reflectivity,
        schedule ? &*schedule : nullptr, rot);
    capture_mean = phase_pit->MeanLevel();
    readout = std::move(phase_pit);
  } else if (NeedsMultiTrackReadout(config)) {
    auto multi_track = std::make_unique<MultiTrackOpticalReadout>(
        config, &cutting, &spot, extent, reflectivity, threads,
        schedule ? &*schedule : nullptr, rot);
    contrast = multi_track->Contrast();
    capture_mean = CaptureMean(contrast * multi_track->DcGain());
    readout = std::move(multi_track);
  } else {
    auto linear = std::make_unique<LinearOpticalReadout>(
        ReadoutModelFor(config), ReadoutContrastFor(config), &spot, extent,
        reflectivity, threads);
    contrast = linear->Contrast();
    capture_mean = CaptureMean(contrast * linear->DcGain());
    readout = std::move(linear);
  }
  std::unique_ptr<IPlayerFrontEnd> front_end;
  if (config.player_front_end.mtf_equaliser == MtfEqualiser::kInverse) {
    front_end = std::make_unique<InverseMtfEqualiser>(
        config.optical_readout.numerical_aperture, contrast, &spot, extent);
  } else {
    front_end = std::make_unique<ReferenceFrontEnd>();
  }
  if (NeedsProfiledFrontEnd(config.player_front_end)) {
    front_end = std::make_unique<ProfiledFrontEnd>(
        config.player_front_end, capture_mean, std::move(front_end), threads);
  }

  ChainBuilder chain(run, services.byte_sinks, threads, kDiscBoundaryCount);
  const SampleClock d1_clock{
      .rate_hz = timing.sample_rate_hz_value,
      .origin_samples = timing.stored_origin_samples_value};
  const SampleClock fm_clock{.rate_hz = timing.modelling_rate_hz_value,
                             .origin_samples = 0.0};
  const SampleClock readout_clock{.rate_hz = kReadoutRateHz,
                                  .origin_samples = 0.0};
  const std::int64_t fm_frame = timing.modelling_samples_per_frame;
  const char* level_unit = timing.level_unit.c_str();
  const Rational readout_frame = ReadoutSamplesPerFrame(timing);
  const StreamTap capture_tap{
      "rf_capture",  "D9 filtered",           "ADC half-scale",
      readout_clock, readout_frame.numerator, readout_frame.denominator};
  std::vector<std::unique_ptr<SampledTapWriter>> analogue_taps;
  for (const TapConfig& tap : config.taps) {
    if (tap.stage == capture_tap.stage) {
      analogue_taps.push_back(chain.MakeSampledWriter(tap, capture_tap));
    }
  }
  const CaptureChain capture_chain =
      MakeCaptureChain(config.rf_capture.profile);
  RfCapture capture(config.rf_capture.profile, capture_chain,
                    level_for_mean(capture_mean), std::move(analogue_taps),
                    threads, ReferenceSpurLines(config.rf_capture.spurs));

  const auto time_range = [&frame_time](std::int64_t first, std::int64_t end) {
    return std::pair<double, double>(frame_time(first), frame_time(end));
  };
  const auto arc_range = [&cutting, &frame_time](std::int64_t first,
                                                 std::int64_t end) {
    return std::pair<double, double>(cutting.ArcLengthAt(frame_time(first)),
                                     cutting.ArcLengthAt(frame_time(end)));
  };

  // Source → S2 → … → S13 → S14: thirteen boundaries, numbered from the
  // source.
  ChainNodes& nodes = chain.Nodes();
  {
    IBlockConsumer<RfCodeBlock>* to_sink =
        chain.Handoff(static_cast<IBlockConsumer<RfCodeBlock>*>(
                          nodes.Add<RfSinkConsumer>(sink)),
                      kAfterRfCapture);
    auto* s13 =
        nodes.Add<StageNode<PhotocurrentBlock, RfCodeBlock>>(&capture, to_sink);
    auto* to_s13 =
        chain.Upstream(static_cast<IBlockConsumer<PhotocurrentBlock>*>(s13),
                       {"player_front_end", "D9", "land = 1", readout_clock,
                        readout_frame.numerator, readout_frame.denominator},
                       kAfterPlayerFrontEnd);
    auto* s12 = nodes.Add<StageNode<ReadoutBlock, PhotocurrentBlock>>(
        front_end.get(), to_s13);
    auto* to_s12 =
        chain.Upstream(static_cast<IBlockConsumer<ReadoutBlock>*>(s12),
                       {"optical_readout", "D8", "land = 1", readout_clock,
                        readout_frame.numerator, readout_frame.denominator},
                       kAfterOpticalReadout);
    auto* s11 =
        nodes.Add<StageNode<ScanBlock, ReadoutBlock>>(readout.get(), to_s12);
    auto* to_s11 =
        chain.UpstreamScanEdges(static_cast<IBlockConsumer<ScanBlock>*>(s11),
                                &spot, time_range, kAfterPlaybackMechanics);
    auto* s10 =
        nodes.Add<StageNode<PitEdgeBlock, ScanBlock>>(&mechanics, to_s11);
    auto* to_s10 = chain.UpstreamEdges(
        static_cast<IBlockConsumer<PitEdgeBlock>*>(s10), "disc_replicator",
        "D6", "m", EdgeRecordLayout::kPitEdge, arc_range, kAfterDiscReplicator);
    auto* s9 = nodes.Add<StageNode<PitEdgeBlock, PitEdgeBlock>>(
        replicator.get(), to_s10);
    auto* to_s9 = chain.UpstreamEdges(
        static_cast<IBlockConsumer<PitEdgeBlock>*>(s9), "disc_cutter", "D5",
        "m", EdgeRecordLayout::kPitEdge, arc_range, kAfterDiscCutter);
    auto* s8 =
        nodes.Add<StageNode<RecordedEdgeBlock, PitEdgeBlock>>(&cutter, to_s9);
    auto* to_s8 = chain.UpstreamEdges(
        static_cast<IBlockConsumer<RecordedEdgeBlock>*>(s8),
        "recording_limiter", "D4", "s", EdgeRecordLayout::kRecordedEdge,
        time_range, kAfterRecordingLimiter);
    auto* s7 = nodes.Add<StageNode<CarrierPhaseBlock, RecordedEdgeBlock>>(
        &limiter, to_s8);
    auto* to_s7 = chain.Upstream(
        static_cast<IBlockConsumer<CarrierPhaseBlock>*>(s7),
        {"recording_signal_combiner", "D3", "carrier amplitude = 1", fm_clock,
         fm_frame},
        kAfterRecordingSignalCombiner,
        TapSampleSelector<CarrierPhaseBlock>{&SliceLevelSamples});
    auto* s6 = nodes.Add<StageNode<CarrierPhaseBlock, CarrierPhaseBlock>>(
        signal_stages.Combiner(), to_s7);
    auto* to_s6 =
        chain.Upstream(static_cast<IBlockConsumer<CarrierPhaseBlock>*>(s6),
                       {"fm_phase_modulator", "D3", "rad", fm_clock, fm_frame},
                       kAfterFmPhaseModulator);
    auto* s5 = nodes.Add<StageNode<IreSampleBlock, CarrierPhaseBlock>>(
        &modulator, to_s6);
    auto* to_s5 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s5),
        {"video_pre_emphasis", "D2", level_unit, fm_clock, fm_frame},
        kAfterVideoPreEmphasis);
    auto* s4 = nodes.Add<StageNode<IreSampleBlock, IreSampleBlock>>(
        &pre_emphasis, to_s5);
    auto* to_s4 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s4),
        {"group_delay_predistorter", "D2", level_unit, fm_clock, fm_frame},
        kAfterGroupDelayPredistorter);
    auto* s3 = nodes.Add<StageNode<IreSampleBlock, IreSampleBlock>>(
        &predistorter, to_s4);
    auto* to_s3 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s3),
        {"video_rate_converter", "D2", level_unit, fm_clock, fm_frame},
        kAfterVideoRateConverter);
    auto* s2 = nodes.Add<StageNode<IreSampleBlock, IreSampleBlock>>(
        &rate_converter, to_s3);
    auto* to_s2 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s2),
        {"cvbs_input", "D1", level_unit, d1_clock, timing.samples_per_frame},
        kAfterCvbsInput);
    // Closing the chain finishes every stage and closes the RF file.
    RunVideoSource(&input, to_s2);
  }
  signal_stages.Finish();
  return {.clipped = capture.ClippedSamples(),
          .lowest = capture.LowestSampled(),
          .highest = capture.HighestSampled(),
          .vanished_pits = limiter.VanishedPits(),
          .vanished_lands = limiter.VanishedLands()};
}

// The dropout truth, and with defects the defect taps and the summary.
//
// With a playback schedule, the truth is of the RF as played: each dropout
// once for every read of it, in playback time, and frame_id counts the
// playback's frames from 0 (RF output, "Dropout truth"). The spans in
// which the readout has no signal (`no_signal`, playback time) are
// dropouts at full depth.
void WriteDropoutOutputs(const PreparedRun& run, const RunDefects* defects,
                         const PlaybackSchedule* schedule,
                         const std::vector<RunDropout>& no_signal,
                         IByteSinkFactory* sinks, ResolvedRecord* record,
                         RfRunResult* result) {
  const StandardTiming& timing = TimingFor(run.standard);
  const ProjectConfig& config = run.config;
  std::vector<RunDropout> played;
  if (defects != nullptr) {
    played = schedule != nullptr ? PlayedDropouts(defects->dropouts, *schedule)
                                 : defects->dropouts;
  }
  std::vector<RunDropout> truth_dropouts = played;
  truth_dropouts.insert(truth_dropouts.end(), no_signal.begin(),
                        no_signal.end());
  const std::vector<DropoutRunRow> rows =
      DropoutTruthRows(truth_dropouts, timing,
                       schedule != nullptr ? 0 : config.input.first_frame);
  // The rot's spans, as played, in a table of their own with their class,
  // so they neither merge with the losses nor change a run without rot.
  std::optional<std::vector<DropoutRunRow>> rot_rows;
  if (defects != nullptr && defects->rot) {
    rot_rows = DropoutTruthRows(
        schedule != nullptr ? PlayedDropouts(defects->rot_spans, *schedule)
                            : defects->rot_spans,
        timing, schedule != nullptr ? 0 : config.input.first_frame);
  }
  const std::vector<std::byte> truth = SerializeDropoutTruth(
      run.cvbs_file_id, rows, rot_rows ? &*rot_rows : nullptr);
  result->dropouts_path = DropoutTruthPath(config.output.rf_path);
  HashingByteSink truth_sink(sinks->Create(result->dropouts_path));
  truth_sink.Write(truth);
  truth_sink.Close();
  record->dropouts_sha256 = truth_sink.HexDigest();
  if (defects == nullptr) {
    return;
  }
  for (const TapConfig& tap : config.taps) {
    if (tap.stage != "disc_replicator") {
      continue;
    }
    const std::string text = DefectTapCsv(
        defects->map, defects->dropouts, FrameTime(timing, tap.first_frame),
        FrameTime(timing, tap.first_frame + tap.frame_count));
    const std::unique_ptr<IByteSink> sink =
        sinks->Create(DefectTapPath(tap.path));
    sink->Write(std::as_bytes(std::span(text.data(), text.size())));
    sink->Close();
  }
  result->defects = SummariseDefects(
      played, schedule != nullptr ? schedule->Duration()
                                  : FrameTime(timing, run.frame_count));
}

// The playback truth, and with analogue audio the played audio (RF output,
// "The playback truth").
void WritePlaybackOutputs(const PreparedRun& run,
                          const PlaybackSchedule& schedule,
                          std::int64_t rf_samples,
                          const RunOutputServices& services,
                          RfRunResult* result) {
  const ProjectConfig& config = run.config;
  const StandardTiming& timing = TimingFor(run.standard);
  std::optional<std::vector<PlayedEfmSegment>> efm;
  if (config.HasEfm()) {
    const std::unique_ptr<IByteSource> source =
        services.byte_sources->Open(config.input.efm_path.value_or(""));
    EfmInput input(source.get(), &run.efm_index, timing,
                   config.input.first_frame, run.frame_count);
    const std::unique_ptr<IByteSink> played =
        services.byte_sinks->Create(PlayedEfmPath(config.output.rf_path));
    efm = WritePlayedEfm(
        PlayedEfmBits(schedule, timing, config.input.first_frame), &input,
        played.get());
  }
  const std::string text =
      SerializePlaybackTruth(run, schedule, rf_samples,
                             config.HasAnalogueAudio(), efm ? &*efm : nullptr);
  result->playback_path = PlaybackTruthPath(config.output.rf_path);
  const std::unique_ptr<IByteSink> sink =
      services.byte_sinks->Create(result->playback_path);
  sink->Write(std::as_bytes(std::span(text.data(), text.size())));
  sink->Close();
  if (config.HasAnalogueAudio()) {
    const std::unique_ptr<IByteSource> wav =
        services.byte_sources->Open(run.audio_path);
    const std::unique_ptr<IByteSink> audio =
        services.byte_sinks->Create(PlayedAudioPath(config.output.rf_path));
    WritePlayedAudio(run, schedule, wav.get(), audio.get());
  }
}

}  // namespace

std::int64_t ReadoutSampleCount(const StandardTiming& timing,
                                std::int64_t frame_count) {
  return CeilRatio(timing, frame_count * timing.modelling_samples_per_frame,
                   static_cast<std::int64_t>(kReadoutRateHz));
}

std::int64_t CaptureSampleCount(const StandardTiming& timing,
                                std::int64_t frame_count) {
  return CeilRatio(timing, frame_count * timing.modelling_samples_per_frame,
                   kCaptureRateHz);
}

std::int64_t PlaybackReadoutSampleCount(const StandardTiming& timing,
                                        std::int64_t field_count) {
  return CeilFieldRatio(timing, field_count,
                        static_cast<std::int64_t>(kReadoutRateHz));
}

std::int64_t PlaybackCaptureSampleCount(const StandardTiming& timing,
                                        std::int64_t field_count) {
  return CeilFieldRatio(timing, field_count, kCaptureRateHz);
}

RfRunResult RunDisc(const PreparedRun& run,
                    const std::string& ld_creator_version, unsigned int threads,
                    const RunOutputServices& services) {
  assert(services.byte_sources != nullptr);
  assert(services.byte_sinks != nullptr);
  const ProjectConfig& config = run.config;
  const StandardTiming& timing = TimingFor(run.standard);

  ResolvedRecord record =
      HashRunInputs(run, ld_creator_version, services.byte_sources);

  // The level rule (S13 note, "Level"): a first pass, without taps or
  // output, measures the run's filtered RF at the converter's samples; the
  // second scales its peak-to-peak to level_fraction of the window. The
  // first pass leaves the disc's defects out, as an operator sets the gain
  // on the disc's programme RF: away from its defects a run's RF is then
  // the same disc's without them, and a deep defect's transient may clip.
  const std::unique_ptr<RunDefects> defects = MakeRunDefects(run);
  PreparedRun measuring = run;
  measuring.config.taps.clear();
  DiscardingRfSink discard;
  const ChainResult measured = RunDiscChain(
      measuring, nullptr, threads, services,
      [](double mean) { return MeasuringCaptureLevel(mean); }, &discard);

  auto rf_bytes = std::make_unique<HashingByteSink>(
      services.byte_sinks->Create(config.output.rf_path));
  HashingByteSink* rf_hash = rf_bytes.get();
  const std::unique_ptr<IRfWordSink> rf_words =
      MakeRfWordSink(config.output.format,
                     {.total_samples = RunCaptureSampleCount(run),
                      .threads = threads,
                      .encoder = "ld-creator " + ld_creator_version},
                     rf_bytes.get());
  RfSampleWriter writer(config.rf_capture.profile, rf_words.get());
  CaptureLevel level;
  const ChainResult written = RunDiscChain(
      run, defects.get(), threads, services,
      [&](double mean) {
        level = LevelFromExtremes(config.rf_capture, mean, measured.lowest,
                                  measured.highest);
        return level;
      },
      &writer);

  RfRunResult result;
  result.rf_samples = writer.SamplesWritten();
  result.clipped_samples = written.clipped;
  result.vanished_pits = written.vanished_pits;
  result.vanished_lands = written.vanished_lands;
  record.capture_peak_to_peak = level.peak_to_peak;
  record.capture_scale = level.scale;
  result.rf_sha256 = rf_hash->HexDigest();
  result.rf_samples_sha256 = writer.SamplesSha256();
  record.rf_sha256 = result.rf_sha256;
  record.rf_samples_sha256 = result.rf_samples_sha256;
  std::optional<PlaybackSchedule> schedule;
  if (const std::optional<PlaybackConfig>& playback =
          config.playback_mechanics.playback) {
    schedule.emplace(*playback, CuttingTrajectory(config.disc_cutter, timing),
                     timing, TrackRunoutFor(config.playback_mechanics));
    WritePlaybackOutputs(run, *schedule, result.rf_samples, services, &result);
  }
  std::vector<RunDropout> no_signal;
  if (schedule) {
    constexpr double kMetresPerUm = 1e-6;
    no_signal = NoSignalDropouts(
        *schedule,
        FocusSignalLimit(config.disc_cutter.track_pitch_um * kMetresPerUm,
                         config.optical_readout.numerical_aperture),
        config.playback_mechanics.focus_error_um * kMetresPerUm);
  }
  if (defects != nullptr || !no_signal.empty()) {
    WriteDropoutOutputs(run, defects.get(), schedule ? &*schedule : nullptr,
                        no_signal, services.byte_sinks, &record, &result);
  }
  result.resolved_path =
      WriteResolvedProjectFile(run, record, services.byte_sinks);
  return result;
}

}  // namespace ld_creator
