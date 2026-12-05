/*
 * File:        efm_signal_shaper.h
 * Module:      efm_signal_shaper
 * Purpose:     E2: the filtered EFM signal e(t) at the modelling rate (DE2)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "ld_creator/diagnostics/tap_writer.h"
#include "ld_creator/dsp/complex_value.h"
#include "ld_creator/efm_input/efm_input.h"
#include "ld_creator/project/project_config.h"
#include "ld_creator/standards/standard_timing.h"

namespace ld_creator {

// The EFM grid: every channel-bit boundary, and every Fm sample, lies on a
// grid of 1/(per_sample·Fm). Bit b on a run from frame F is at grid
// position
//   per_sample·(M·o + b·Fm/f_bit − F·N_Fm) = origin + per_bit·b − per_frame·F
// with the datum M·o Fm samples after 0H (o the stored origin) and N_Fm the
// Fm samples per frame (E1 note, "Run times"); Fm sample n is at
// per_sample·n. per_sample is the least common denominator of Fm/f_bit and
// M·o:
//   NTSC: Fm/f_bit = 75 000/3773, M·o = 19/5: 18 865, 375 000, 71 687;
//   PAL:  Fm/f_bit = 709 379/28 812, M·o = 3: 28 812, 709 379, 86 436.
struct EfmGrid {
  std::int64_t per_sample = 0;
  std::int64_t per_bit = 0;
  std::int64_t origin = 0;
  // per_sample × Fm samples per frame.
  std::int64_t per_frame = 0;
  // 1/(Fm·per_sample) and 1/Fm, in seconds.
  double interval_s = 0.0;
  double sample_interval_s = 0.0;
};

// The grid for a standard, from its exact rationals. Throws
// std::overflow_error if the longest run's positions leave int64.
EfmGrid EfmGridFor(const StandardTiming& timing);

// The grid position of channel bit `bit` on a run from `first_frame`.
std::int64_t EfmGridPosition(const EfmGrid& grid, std::int64_t bit,
                             std::int64_t first_frame);

// One mode of the shaper's partial fractions, H_E(s) = Σ r/(s − p): a real
// pole, or one member (Im p > 0) of a conjugate pair, which stands for both.
struct EfmShaperMode {
  ComplexValue pole_per_s;
  ComplexValue residue_per_s;
  bool paired = false;
};

// IEC 60857-1986 Amendment 2 13.1.1–13.1.4, Figures 23 and 24 (IEC 60856-1986
// Amendment 2 13.1.1–13.1.4, Figures 24 and 25, the same filters): the EFM
// signal processing before the modulator (E2 note):
//   H_E(s) = H_LP(s) · s·t₁/(1 + s·t₁) · (1 + s·t₃)/(1 + s·t₂),
// the Figure 23 low-pass (efm_low_pass.h), scaled in frequency by
// low_pass_cutoff_mhz / 1.75 MHz, with the Figure 24 high-pass and shelf. H_E
// has 23 simple poles and relative degree 1, so it is exactly Σ r_i/(s − p_i).
// Each residue is found by the trapezoidal rule on a circle about its pole, a
// quarter of the way to the nearest other pole, which is exact for the pole's
// own term and converges geometrically for the rest.
//
// Throws std::invalid_argument if two poles coincide closely enough that the
// partial fractions lose accuracy (the keys put t₁ or t₂ on another time
// constant). Immutable after construction; thread-safe.
class EfmShaperResponse {
 public:
  explicit EfmShaperResponse(const EfmSignalShaperConfig& config);

  // H_E at complex frequency s (s⁻¹), from its factors.
  [[nodiscard]] ComplexValue At(ComplexValue s) const;
  // H_E(j·2π·f).
  [[nodiscard]] ComplexValue AtFrequency(double frequency_hz) const;

  [[nodiscard]] const std::vector<EfmShaperMode>& Modes() const {
    return modes_;
  }
  // g = lim s·H_E(s) = Σ r_i (s⁻¹): e′ jumps by g·Δu at each NRZ change.
  [[nodiscard]] double HighFrequencyGainPerS() const { return gain_per_s_; }
  // 1/min|Re p|, the slowest decay.
  [[nodiscard]] double SlowestTimeConstantS() const { return slowest_s_; }

 private:
  double t1_s_;
  double t2_s_;
  double t3_s_;
  // 2π times the frequency of the Figure 23 table's ω = 1.
  double unit_rad_per_s_;
  std::vector<EfmShaperMode> modes_;
  double gain_per_s_ = 0.0;
  double slowest_s_ = 0.0;
};

// The history E2 starts from: its filters are at rest this long before
// t = 0, 40 slowest time constants, after which the start's transient has
// decayed by e⁻⁴⁰ = 4 × 10⁻¹⁸ (E2 note, "Before the run").
inline constexpr double kEfmLeadInTimeConstants = 40.0;

// DE2: an NRZ level change inside a modelling-rate interval. e is continuous
// there and e′ jumps by g·Δu (E2 note, "The kink").
struct EfmTransition {
  // The interval (t_n, t_{n+1}] that holds the change: D3 index n.
  std::int64_t interval = 0;
  // (t − t_n)·Fm, in (0, 1].
  double fraction = 0.0;
  double value = 0.0;
  double slope_before_per_s = 0.0;
  double slope_after_per_s = 0.0;
};

// DE2 for Fm samples [first_sample, first_sample + value.size()): e and its
// right-hand slope e′(t⁺) at each sample, and the transitions in the
// intervals that end at those samples (n = first_sample − 1 …, n ≥ 0).
struct EfmSignalBlock {
  std::int64_t first_sample = 0;
  std::vector<double> value;
  std::vector<double> slope_per_s;
  std::vector<EfmTransition> transitions;
};

// A source of DE2, pulled in consecutive sample ranges.
class IEfmSignalSource {
 public:
  virtual ~IEfmSignalSource() = default;
  // Replaces `block` with DE2 for Fm samples [first_sample,
  // first_sample + count). Calls cover consecutive ranges from sample 0.
  virtual void Render(std::int64_t first_sample, std::int64_t count,
                      EfmSignalBlock* block) = 0;
  // Finishes the stage's taps; once, after the last Render().
  virtual void Finish() = 0;
};

// E2 efm_signal_shaper: DE1 → DE2. The NRZ level u(t) (±1 on a t-value, 0 in
// a gap and outside the stream) is piecewise constant, so each mode
// z′ = p·z + u is propagated exactly between events (the level changes and
// the Fm samples):
//   z(t + Δ) = e^{pΔ}·z(t) + u·(e^{pΔ} − 1)/p,
//   e = Σ w·Re(r·z),  e′ = Σ w·Re(r·(p·z + u)),  w = 2 for a pair, 1 if real,
// with e^{pΔ} from the portable exponential, sine and cosine. Every event
// lies on the EFM grid, so Δ is exact. The filters start at rest at the
// start of the first run E1 gives, which reaches back kEfmLeadInTimeConstants
// slowest time constants before t = 0.
//
// O(modes) per Fm sample and per transition. Block-size independent: the
// propagation steps do not depend on the split. Thread safety: one thread at
// a time. Ownership: borrows `runs`; owns the taps.
class EfmSignalShaper final : public IEfmSignalSource {
 public:
  // `runs` must give the runs that overlap [−lead-in, T_run) (EfmInput with
  // lead_in_s = kEfmLeadInTimeConstants · SlowestTimeConstantS()).
  EfmSignalShaper(const EfmShaperResponse& response,
                  const StandardTiming& timing, std::int64_t first_frame,
                  IEfmRunSource* runs,
                  std::vector<std::unique_ptr<SampledTapWriter>> taps = {});

  void Render(std::int64_t first_sample, std::int64_t count,
              EfmSignalBlock* block) override;
  void Finish() override;

 private:
  struct Mode {
    ComplexValue pole;
    ComplexValue residue;
    ComplexValue residue_pole;
    double weight = 1.0;
    // e^{p·h} and (e^{p·h} − 1)/p for one Fm interval h.
    ComplexValue step_decay;
    ComplexValue step_input;
  };

  // Moves the state to grid position `position`, at the present level.
  void AdvanceTo(std::int64_t position);
  [[nodiscard]] double Value() const;
  [[nodiscard]] double Slope() const;
  // Loads the next level change from `runs_` into next_change_.
  void FetchNextChange();

  EfmGrid grid_;
  std::int64_t first_frame_;
  IEfmRunSource* runs_;
  std::vector<std::unique_ptr<SampledTapWriter>> taps_;
  std::vector<Mode> modes_;
  std::vector<ComplexValue> state_;

  bool at_rest_ = true;
  std::int64_t position_ = 0;
  double level_ = 0.0;
  std::int64_t next_sample_ = 0;

  // The pending runs and the next level change.
  std::vector<EfmRun> buffer_;
  std::size_t buffer_next_ = 0;
  bool source_done_ = false;
  bool started_ = false;
  double scheduled_level_ = 0.0;
  std::int64_t last_end_bit_ = 0;
  bool have_change_ = false;
  std::int64_t change_position_ = 0;
  double change_level_ = 0.0;
};

}  // namespace ld_creator
