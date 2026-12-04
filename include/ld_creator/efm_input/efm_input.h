/*
 * File:        efm_input.h
 * Module:      efm_input
 * Purpose:     E1: places an EFM t-value stream on the channel-bit clock (DE1)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "ld_creator/cvbs_input/cvbs_video_input.h"
#include "ld_creator/efm_input/efm_index.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// IEC 60857-1986 Amendment 2 13.2 and IEC 60856-1986 Amendment 2 13.2,
// with IEC 60908: the channel bit rate 98·Fs = 4 321 800 bit/s exactly on
// both standards (NTSC (343 343/1250)·fH, PAL (172 872/625)·fH; register
// E1.bit_rate).
inline constexpr std::int64_t kEfmChannelBitRateHz = 4'321'800;
// IEC 60908: 588 channel bits per EFM frame, which carries 6 stereo
// samples (registers E1.frame_bits).
inline constexpr std::int64_t kEfmChannelBitsPerFrame = 588;
inline constexpr std::int64_t kEfmSamplesPerFrame = 6;
// IEC 60908: run lengths T3–T11.
inline constexpr int kEfmShortestRun = 3;
inline constexpr int kEfmLongestRun = 11;

// E1 note, timing contract rule 2: S_k, the 44.1 kHz samples before video
// frame k, summed over the standard's per-frame sequence (register
// E1.frame_samples_44k). NTSC: n(j), j = (k mod 100) + 1, is 1471 for even
// j and for j = 23, 47 and 71, 1472 otherwise (147 147 per 100 frames);
// PAL: 1764 in every frame. k ≥ 0.
std::int64_t EfmSamplesBefore(const StandardTiming& timing, std::int64_t frame);

// E1 note, rule 2: A_k = ⌊S_k / 6⌋, the first EFM frame of video frame k's
// span. Video frame k spans channel bits [588·A_k, 588·A_{k+1}).
std::int64_t EfmFramesBefore(const StandardTiming& timing, std::int64_t frame);

// E1 note, "Run times": the time of channel bit `bit` (counted from the
// datum, bit 0 at frame 0's first stored sample) on a run from frame F:
//   t = o/4fsc + bit/f_bit − F/f_r = o/4fsc + (D·bit − N·F) / (D·f_bit),
// with N/D the bits per frame in lowest terms (NTSC 7 210 203/50, PAL
// 172 872/1) and o the stored origin; t = 0 at 0H of frame line 1 of frame
// F. The numerator is formed exactly.
double EfmBitTimeS(const StandardTiming& timing, std::int64_t bit,
                   std::int64_t first_frame);

// DE1: one run of the NRZ signal. A run of level ±1 is one t-value; a run
// of level 0 is a gap between stretches of the stream, where the disc
// carries no EFM (E1 note, rule 4). Before the first run and after the last,
// the level is 0.
struct EfmRun {
  // First channel bit, counted from the datum.
  std::int64_t start_bit = 0;
  std::int64_t length_bits = 0;
  std::int8_t level = 0;

  bool operator==(const EfmRun&) const = default;
};

// Places the t-values of an EFM stream frame by frame, by the E1 timing
// contract (videosynth HLD, ".efm timing contract"), and checks them (E1
// note, "Checks"):
//   - doubt (bits 7–4) must be 0, and t (bits 3–0) within 3–11;
//   - within a stretch, the bit position C_k after frame k's row satisfies
//     588·A_{k+1} − 11 ≤ C_k ≤ 588·A_{k+1} − 1 (rule 3);
//   - the first frame g of a gap holds one t-value, which ends the stretch
//     exactly at 588·A_g; the gap's other frames have none (rule 4);
//   - the file's last row ends exactly at 588·A_N (rule 5).
// Whether a row is the file's last is known only at Finish(), so a row's
// check completes when the next row is added.
//
// Thread safety: one thread at a time.
class EfmRunPlacer {
 public:
  // Starts at the first row of a stretch: frame 0, or a frame after one
  // with no t-values.
  EfmRunPlacer(const StandardTiming& timing, std::int64_t start_frame);

  // Adds frame `frame`'s t-values (the next frame in order), appending its
  // runs to `runs`. `file_offset` is the byte offset of its first t-value,
  // for messages. Returns an error naming the frame, or an empty string;
  // after an error the placer must not be used.
  std::string AddFrame(std::int64_t frame, std::span<const std::byte> t_values,
                       std::int64_t file_offset, std::vector<EfmRun>* runs);

  // Completes the last frame's check as the file's last row.
  std::string Finish();

 private:
  // Checks the end of the pending frame's row: rule 3, or rule 5 for the
  // file's last row.
  [[nodiscard]] std::string CheckFrameEnd(bool last_row) const;

  const StandardTiming* timing_;
  std::int64_t next_frame_;
  // The frame most recently added with t-values whose end is still to be
  // checked, and the bit position after it.
  bool in_stretch_ = false;
  bool pending_ = false;
  std::int64_t pending_frame_ = 0;
  std::int64_t position_ = 0;
  std::int8_t level_ = 1;
  // Where the current gap began, when between stretches.
  bool in_gap_ = false;
  std::int64_t gap_start_bit_ = 0;
};

// Reads every row of the stream and applies the EfmRunPlacer checks, a row
// at a time. `index` must have passed CheckEfmIndex(). Returns an error
// naming the frame, or an empty string. Throws std::runtime_error on a
// short read. O(file size), memory O(largest row).
std::string CheckEfmStream(const StandardTiming& timing, IByteSource* source,
                           const EfmIndex& index);

// A source of DE1 runs, in order.
class IEfmRunSource {
 public:
  virtual ~IEfmRunSource() = default;
  // Replaces `runs` with the next runs, in order (possibly none); returns
  // false once every run has been given.
  virtual bool ReadRuns(std::vector<EfmRun>* runs) = 0;
};

// E1 efm_input. Produces the DE1 runs that overlap [−lead_in, T_run) for a
// run of `frame_count` frames from `first_frame`. The lead-in is the history
// E2's filters start from (E2 note, "Before the run"). E1 reads from the
// first row of the stretch that holds the row of frame
// F − 1 − ⌈lead_in · frame rate⌉, since the runs that complete there are the
// first that can reach t = −lead_in (E1 note, "What is read"): back to the
// row after the nearest empty one, or row 0. It stops at the first run that
// starts at or after T_run.
//
// Thread safety: one thread at a time. Ownership: borrows `source` and
// `index`.
class EfmInput final : public IEfmRunSource {
 public:
  // `index` must have passed CheckEfmIndex(), and the stream
  // CheckEfmStream(). lead_in_s ≥ 0.
  EfmInput(IByteSource* source, const EfmIndex* index,
           const StandardTiming& timing, std::int64_t first_frame,
           std::int64_t frame_count, double lead_in_s = 0.0);

  // Replaces `runs` with the next runs, in order (one row's worth, possibly
  // none); returns false once every overlapping run has been given. Throws
  // std::runtime_error if the stream breaks a check.
  bool ReadRuns(std::vector<EfmRun>* runs) override;

 private:
  IByteSource* source_;
  const EfmIndex* index_;
  const StandardTiming* timing_;
  std::int64_t first_frame_;
  double begin_time_s_;
  double end_time_s_;
  std::int64_t next_row_;
  EfmRunPlacer placer_;
  bool done_ = false;
  std::vector<std::byte> buffer_;
  std::vector<EfmRun> placed_;
};

}  // namespace ld_creator
