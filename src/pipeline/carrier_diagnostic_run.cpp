/*
 * File:        carrier_diagnostic_run.cpp
 * Module:      pipeline
 * Purpose:     Runs S1–S6 and the carrier diagnostic, writing RF and taps
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/pipeline/carrier_diagnostic_run.h"

#include <cassert>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "ld_creator/carrier_diagnostic/carrier_diagnostic_renderer.h"
#include "ld_creator/diagnostics/tap_writer.h"
#include "ld_creator/fm_phase_modulator/fm_phase_modulator.h"
#include "ld_creator/group_delay_predistorter/group_delay_predistorter.h"
#include "ld_creator/pipeline/audio_chain.h"
#include "ld_creator/pipeline/block_chain.h"
#include "ld_creator/pipeline/disc_run.h"
#include "ld_creator/project/resolved_project.h"
#include "ld_creator/project/sha256.h"
#include "ld_creator/rf_sample_writer/rf_sample_writer.h"
#include "ld_creator/standards/standard_timing.h"
#include "ld_creator/video_pre_emphasis/video_pre_emphasis.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {

namespace {

// The chain's stage boundaries, numbered from the source: S1 → S2 … S4 →
// S5, S5 → S6, S6 → the carrier renderer, and kCarrierBoundaryCount follows
// the last, the renderer → S14.
enum CarrierBoundary : std::size_t {
  kAfterCvbsInput,
  kAfterVideoRateConverter,
  kAfterGroupDelayPredistorter,
  kAfterVideoPreEmphasis,
  kAfterFmPhaseModulator,
  kAfterRecordingSignalCombiner,
  kAfterCarrierRenderer,
  kCarrierBoundaryCount,
};

// Samples per S1 block: 31 850 (35 NTSC lines), cut at each frame's end.
// Affects memory and speed only.
constexpr std::int64_t kSamplesPerBlock = 31'850;

}  // namespace

RfRunResult RunCarrierDiagnostic(const PreparedRun& run,
                                 const std::string& ld_creator_version,
                                 unsigned int threads,
                                 const RunOutputServices& services) {
  assert(services.byte_sources != nullptr);
  assert(services.byte_sinks != nullptr);
  const ProjectConfig& config = run.config;

  ResolvedRecord record =
      HashRunInputs(run, ld_creator_version, services.byte_sources);
  const std::unique_ptr<IByteSource> video =
      services.byte_sources->Open(config.input.video_path);

  const StandardTiming& timing = TimingFor(run.standard);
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
  CarrierDiagnosticRenderer renderer(config.rf_capture,
                                     signal_stages.SlicePeak(), timing);

  auto rf_bytes = std::make_unique<HashingByteSink>(
      services.byte_sinks->Create(config.output.rf_path));
  HashingByteSink* rf_hash = rf_bytes.get();
  const std::unique_ptr<IRfWordSink> rf_words = MakeRfWordSink(
      config.output.format,
      {.total_samples = CaptureSampleCount(timing, run.frame_count),
       .threads = threads,
       .encoder = "ld-creator " + ld_creator_version},
      rf_bytes.get());
  RfSampleWriter writer(config.rf_capture.profile, rf_words.get());

  const SampleClock d1_clock{
      .rate_hz = timing.sample_rate_hz_value,
      .origin_samples = timing.stored_origin_samples_value};
  const SampleClock fm_clock{.rate_hz = timing.modelling_rate_hz_value,
                             .origin_samples = 0.0};
  const std::int64_t fm_frame = timing.modelling_samples_per_frame;
  const char* level_unit = timing.level_unit.c_str();

  // Source → S2 → S3 → S4 → S5 → renderer → S14: six boundaries.
  ChainBuilder chain(run, services.byte_sinks, threads, kCarrierBoundaryCount);
  ChainNodes& nodes = chain.Nodes();
  {
    auto* sink = nodes.Add<RfSinkConsumer>(&writer);
    IBlockConsumer<RfCodeBlock>* to_sink = sink;
    // No taps exist between the renderer and S14 in this mode.
    to_sink = chain.Handoff(to_sink, kAfterCarrierRenderer);
    auto* render_node = nodes.Add<StageNode<CarrierPhaseBlock, RfCodeBlock>>(
        &renderer, to_sink);
    IBlockConsumer<CarrierPhaseBlock>* to_render = chain.Upstream(
        static_cast<IBlockConsumer<CarrierPhaseBlock>*>(render_node),
        {"recording_signal_combiner", "D3", "carrier amplitude = 1", fm_clock,
         fm_frame},
        kAfterRecordingSignalCombiner,
        TapSampleSelector<CarrierPhaseBlock>{&SliceLevelSamples});
    auto* s6_node = nodes.Add<StageNode<CarrierPhaseBlock, CarrierPhaseBlock>>(
        signal_stages.Combiner(), to_render);
    IBlockConsumer<CarrierPhaseBlock>* to_s6 =
        chain.Upstream(static_cast<IBlockConsumer<CarrierPhaseBlock>*>(s6_node),
                       {"fm_phase_modulator", "D3", "rad", fm_clock, fm_frame},
                       kAfterFmPhaseModulator);
    auto* s5_node = nodes.Add<StageNode<IreSampleBlock, CarrierPhaseBlock>>(
        &modulator, to_s6);
    IBlockConsumer<IreSampleBlock>* to_s5 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s5_node),
        {"video_pre_emphasis", "D2", level_unit, fm_clock, fm_frame},
        kAfterVideoPreEmphasis);
    auto* s4_node = nodes.Add<StageNode<IreSampleBlock, IreSampleBlock>>(
        &pre_emphasis, to_s5);
    IBlockConsumer<IreSampleBlock>* to_s4 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s4_node),
        {"group_delay_predistorter", "D2", level_unit, fm_clock, fm_frame},
        kAfterGroupDelayPredistorter);
    auto* s3_node = nodes.Add<StageNode<IreSampleBlock, IreSampleBlock>>(
        &predistorter, to_s4);
    IBlockConsumer<IreSampleBlock>* to_s3 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s3_node),
        {"video_rate_converter", "D2", level_unit, fm_clock, fm_frame},
        kAfterVideoRateConverter);
    auto* s2_node = nodes.Add<StageNode<IreSampleBlock, IreSampleBlock>>(
        &rate_converter, to_s3);
    IBlockConsumer<IreSampleBlock>* to_s2 = chain.Upstream(
        static_cast<IBlockConsumer<IreSampleBlock>*>(s2_node),
        {"cvbs_input", "D1", level_unit, d1_clock, timing.samples_per_frame},
        kAfterCvbsInput);
    // Closing the chain finishes every stage and closes the RF file.
    RunVideoSource(&input, to_s2);
  }
  signal_stages.Finish();

  RfRunResult result;
  result.rf_samples = writer.SamplesWritten();
  result.clipped_samples = renderer.ClippedSamples();
  result.rf_sha256 = rf_hash->HexDigest();
  result.rf_samples_sha256 = writer.SamplesSha256();
  record.rf_sha256 = result.rf_sha256;
  record.rf_samples_sha256 = result.rf_samples_sha256;
  result.resolved_path =
      WriteResolvedProjectFile(run, record, services.byte_sinks);
  return result;
}

}  // namespace ld_creator
