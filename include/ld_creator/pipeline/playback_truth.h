/*
 * File:        playback_truth.h
 * Module:      pipeline
 * Purpose:     The played sequence of a run with playback events
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ld_creator/cvbs_input/cvbs_video_input.h"
#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/pipeline/dropout_truth.h"
#include "ld_creator/pipeline/run_setup.h"
#include "ld_creator/playback_mechanics/playback_schedule.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// <stem>.playback.json beside the RF (RF output, "The playback truth").
std::string PlaybackTruthPath(const std::string& rf_path);

// <stem>.played.wav beside the RF: the input's audio as played.
std::string PlayedAudioPath(const std::string& rf_path);

// <stem>.played.efm beside the RF: the input's EFM t-values as played.
std::string PlayedEfmPath(const std::string& rf_path);

// One disc field as the spot read it: a span of the RF over which the spot
// reads one field of one input frame in one forward read. `whole` when the
// span runs from the field's start to its end (RF output, "The playback
// truth").
struct PlayedField {
  std::int64_t first_rf_sample = 0;
  std::int64_t end_rf_sample = 0;
  // The input file's frame (input.first_frame + its index in the run).
  std::int64_t frame = 0;
  // 1 or 2.
  int field = 1;
  bool whole = false;
  // No part of the span is off the track, out of focus or at a speed
  // other than nominal (S10 note, "Loss of tracking").
  bool on_track = true;
};

// The disc position on one side of a splice.
struct SplicePosition {
  std::int64_t frame = 0;
  int field = 1;
  // Frame line, 1 to lines per frame, and the time from its 0H.
  std::int64_t line = 1;
  double line_time_s = 0.0;
};

// A track jump in the RF.
struct PlaybackSplice {
  std::int64_t rf_sample = 0;
  double playback_time_s = 0.0;
  bool commanded = false;
  // The tracking loop closing on the nearest track (S10 note, "Loss of
  // tracking").
  bool loop_closed = false;
  std::int64_t tracks = 0;
  SplicePosition from;
  SplicePosition to;
};

// The played fields, in playback order, of `schedule` on a run from input
// frame `first_frame`: each segment's span cut at the disc's field
// boundaries (multiples of the field period in recording time), with RF
// samples at 40 MHz from playback time 0 (the first sample at or after
// each instant). Recording times are the locked spot's: the truth holds no
// time-base error, like the dropout truth. Pure function.
std::vector<PlayedField> PlayedFields(const PlaybackSchedule& schedule,
                                      const StandardTiming& timing,
                                      std::int64_t first_frame);

// The splices of `schedule`, one per segment after the first. Pure
// function.
std::vector<PlaybackSplice> PlaybackSplices(const PlaybackSchedule& schedule,
                                            const StandardTiming& timing,
                                            std::int64_t first_frame);

// A span of the playback in which the spot is off the track or out of
// focus, the spindle is off its speed, or the readout has no signal (RF
// output, "The playback truth"; S10 note, "Loss of tracking").
struct PlaybackDisturbance {
  // "focus", "run_up", "open_loop", "crossing", "settling" or
  // "no_signal".
  std::string kind;
  double start_s = 0.0;
  double end_s = 0.0;
  std::int64_t first_rf_sample = 0;
  std::int64_t end_rf_sample = 0;
};

// Whether `schedule` has anything PlaybackDisturbances reports.
bool HasPlaybackDisturbances(const PlaybackSchedule& schedule);

// The disturbances of `schedule`, by start: its tracking spans, the
// start-up's run-up, and where the focus error exceeds `focus_limit_m`
// (FocusSignalLimit) with the static focus error `static_focus_m`, the
// span with no signal. Pure function.
std::vector<PlaybackDisturbance> PlaybackDisturbances(
    const PlaybackSchedule& schedule, double focus_limit_m,
    double static_focus_m);

// The defect index of a dropout that is a span with no signal.
inline constexpr std::size_t kNoSignalDefect = static_cast<std::size_t>(-1);

// The spans with no signal as dropouts at full depth, in playback time
// (defect kNoSignalDefect). Pure function.
std::vector<RunDropout> NoSignalDropouts(const PlaybackSchedule& schedule,
                                         double focus_limit_m,
                                         double static_focus_m);

// The disc's dropouts as played: each dropout of `disc` (recording time)
// once for every segment that reads it, in playback time, clipped to the
// segment, in playback order. Pure function.
std::vector<RunDropout> PlayedDropouts(const std::vector<RunDropout>& disc,
                                       const PlaybackSchedule& schedule);

// A span of EFM channel bits, counted from the datum (E1 note, "Run
// times"): [first_bit, end_bit).
struct EfmBitSpan {
  std::int64_t first_bit = 0;
  std::int64_t end_bit = 0;

  bool operator==(const EfmBitSpan&) const = default;
};

// The channel bits each segment of `schedule` reads, in playback order, on
// a run from input frame `first_frame`: the first bit at or after the
// segment's first recording time, to the first at or after its end. Pure
// function.
std::vector<EfmBitSpan> PlayedEfmBits(const PlaybackSchedule& schedule,
                                      const StandardTiming& timing,
                                      std::int64_t first_frame);

// One segment's part of the played EFM: its t-values are
// [first_t_value, end_t_value) of <stem>.played.efm, and they are the runs
// that start at or after `runs.first_bit` and end at or before
// `runs.end_bit`. The bits of the segment's span outside `runs` belong to
// runs the splices cut. With no whole run, the t-value range is empty and
// `runs` is the segment's span.
struct PlayedEfmSegment {
  std::int64_t first_t_value = 0;
  std::int64_t end_t_value = 0;
  EfmBitSpan runs;

  bool operator==(const PlayedEfmSegment&) const = default;
};

// Writes the played EFM (RF output, "The played EFM"): for each span of
// `spans` in order, the t-values of the EFM runs (level ±1) wholly within
// it, one byte each as in the input (t-value in bits 3–0, doubt 0). A gap
// in the stream (level 0) has no t-values, as in the input. `runs` gives
// the input's runs in order and must cover every span. Memory: the runs
// within the spans' union, 16 bytes a run. Returns one entry per span.
std::vector<PlayedEfmSegment> WritePlayedEfm(
    const std::vector<EfmBitSpan>& spans, IEfmRunSource* runs, IByteSink* sink);

// The text of <stem>.playback.json (RF output, "The playback truth").
// `audio` adds the played spans of the run's audio; `efm`, when not null,
// the played EFM, one entry per segment.
std::string SerializePlaybackTruth(const PreparedRun& run,
                                   const PlaybackSchedule& schedule,
                                   std::int64_t rf_sample_count, bool audio,
                                   const std::vector<PlayedEfmSegment>* efm);

// Writes the played audio WAV: for each 48 kHz sample of the playback, the
// input WAV's sample frame nearest the recording time the spot reads then
// (RF output, "The played audio"). The WAV is RIFF, 24-bit stereo at
// 48 kHz, as the input. Throws std::runtime_error on a short read.
void WritePlayedAudio(const PreparedRun& run, const PlaybackSchedule& schedule,
                      IByteSource* wav, IByteSink* sink);

}  // namespace ld_creator
