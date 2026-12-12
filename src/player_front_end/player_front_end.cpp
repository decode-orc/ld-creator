/*
 * File:        player_front_end.cpp
 * Module:      player_front_end
 * Purpose:     S12: the player's photodiode amplifier and RF test point
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include "ld_creator/player_front_end/player_front_end.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

#include "ld_creator/dsp/kaiser_window.h"
#include "ld_creator/dsp/parallel_for.h"
#include "ld_creator/dsp/portable_math.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/optical_readout/readout_noise.h"
#include "ld_creator/optical_readout/readout_transfer.h"

namespace ld_creator {

namespace {

// Register S12.profile_realisation: as the S13 DdD filter.
constexpr double kProfileTaperStartHz = 36.0e6;
constexpr double kProfileTaperEndHz = 40.0e6;

// Below this many samples the noise's worker threads are not started.
constexpr std::size_t kNoiseSamplesPerThreadMinimum = 4096;

// Kaiser (1974): the transition width for a kernel of length 2W,
// Δν = D/(2W) (KaiserTransitionProduct).
double KaiserTransitionWidthPerM() {
  const double product = KaiserTransitionProduct(kEqualiserStopbandDb);
  return product / (2.0 * kEqualiserHalfWidthM);
}

}  // namespace

double EqualiserBandEdgePerM(double cutoff_per_m) {
  return cutoff_per_m - (0.5 * KaiserTransitionWidthPerM());
}

EdgeResponseTable MakeBandLimitedEdgeResponse(double cutoff_per_m) {
  const double band_edge = EqualiserBandEdgePerM(cutoff_per_m);
  const double beta = KaiserBeta(kEqualiserStopbandDb);
  const auto kernel = [band_edge, beta](double u) {
    // 2·fe·sinc(2·fe·u), sinc x = sin(πx)/(πx).
    const double sinc = u == 0.0
                            ? 2.0 * band_edge
                            : SinTurns(band_edge * u) / (std::numbers::pi * u);
    return sinc * KaiserWindow(u / kEqualiserHalfWidthM, beta);
  };
  return {kernel, kEqualiserHalfWidthM, kEdgeTableSpacingM};
}

void ReferenceFrontEnd::Process(const ReadoutBlock& input,
                                PhotocurrentBlock* output) {
  *output = input.photocurrent;
}

void ReferenceFrontEnd::Finish(PhotocurrentBlock* output) {
  *output = PhotocurrentBlock{};
}

InverseMtfEqualiser::InverseMtfEqualiser(double numerical_aperture,
                                         double contrast,
                                         const ISpotTrajectory* trajectory,
                                         ReadoutExtent extent)
    // Band-limited at the readout's incoherent cut-off 2·NA/λ.
    : response_(MakeBandLimitedEdgeResponse(2.0 * numerical_aperture /
                                            kReadoutWavelengthM)),
      renderer_(&response_, trajectory, contrast, extent) {}

void InverseMtfEqualiser::Process(const ReadoutBlock& input,
                                  PhotocurrentBlock* output) {
  renderer_.Process(input.scan, output);
}

void InverseMtfEqualiser::Finish(PhotocurrentBlock* output) {
  renderer_.Finish(output);
}

ComplexValue Vlp830Response(double frequency_hz) {
  const double real = frequency_hz / kVlp830RealPoleHz;
  const double pair = frequency_hz / kVlp830PairHz;
  const ComplexValue one{.re = 1.0, .im = 0.0};
  return one /
         (ComplexValue{.re = 1.0, .im = real} *
          ComplexValue{.re = 1.0 - (pair * pair), .im = pair / kVlp830PairQ});
}

FirFilter DesignVlp830Fir() {
  return DesignResponseFir(Vlp830Response,
                           {.rate_hz = kReadoutRateHz,
                            .taper_start_hz = kProfileTaperStartHz,
                            .taper_end_hz = kProfileTaperEndHz});
}

bool NeedsProfiledFrontEnd(const PlayerFrontEndConfig& config) {
  return config.profile != PlayerProfile::kIecReference ||
         config.noise_cnr_db.has_value() || !config.spurs.empty();
}

ProfiledFrontEnd::ProfiledFrontEnd(const PlayerFrontEndConfig& config,
                                   double mean_level,
                                   std::unique_ptr<IPlayerFrontEnd> source,
                                   unsigned int threads)
    : source_(std::move(source)),
      mean_level_(mean_level),
      spurs_(ReferenceSpurLines(config.spurs)),
      threads_(std::max(threads, 1U)) {
  if (config.noise_cnr_db) {
    noise_.emplace(static_cast<std::uint64_t>(config.seed));
    noise_sigma_ = DetectorNoiseSigma(*config.noise_cnr_db);
  }
  if (config.profile == PlayerProfile::kBbcVlp830) {
    fir_.emplace(DesignVlp830Fir(), threads_);
  }
}

void ProfiledFrontEnd::Process(const ReadoutBlock& input,
                               PhotocurrentBlock* output) {
  source_->Process(input, &block_);
  Shape(false, output);
}

void ProfiledFrontEnd::Finish(PhotocurrentBlock* output) {
  source_->Finish(&block_);
  Shape(true, output);
}

void ProfiledFrontEnd::Shape(bool last, PhotocurrentBlock* output) {
  if (noise_) {
    const std::size_t count = block_.level.size();
    const unsigned int workers =
        count < kNoiseSamplesPerThreadMinimum ? 1U : threads_;
    ParallelForRanges(workers, count, [&](std::size_t first, std::size_t end) {
      for (std::size_t i = first; i < end; ++i) {
        block_.level[i] +=
            noise_sigma_ *
            (*noise_)(block_.first_sample + static_cast<std::int64_t>(i));
      }
    });
  }
  if (!fir_) {
    *output = std::move(block_);
    block_ = PhotocurrentBlock{};
    spurs_.Add(output->first_sample, &output->level);
    return;
  }
  centred_.clear();
  for (const double level : block_.level) {
    centred_.push_back(level - mean_level_);
  }
  output->first_sample = next_output_;
  output->level.clear();
  fir_->Process(centred_, &output->level);
  if (last) {
    fir_->Finish(&output->level);
  }
  for (double& level : output->level) {
    level += mean_level_;
  }
  spurs_.Add(output->first_sample, &output->level);
  next_output_ += static_cast<std::int64_t>(output->level.size());
}

}  // namespace ld_creator
