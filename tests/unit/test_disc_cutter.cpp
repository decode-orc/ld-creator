/*
 * File:        test_disc_cutter.cpp
 * Module:      tests
 * Purpose:     Unit tests for S8, the disc cutter and cutting trajectory
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/disc_cutter/disc_cutter.h"
#include "ld_creator/pipeline/sampled_signal.h"
#include "ld_creator/recording_limiter/recording_limiter.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"
#include "ntsc_constants.h"

namespace ld_creator {
namespace {

constexpr double kStartRadiusM = 55e-3;
constexpr double kPitchM = 1.6667e-6;
constexpr double kVelocityMS = 11.0;

DiscCutterConfig CavConfig() {
  return DiscCutterConfig{.format = DiscFormat::kCav,
                          .start_radius_mm = 55.0,
                          .track_pitch_um = 1.6667,
                          .linear_velocity_m_s = std::nullopt};
}

DiscCutterConfig ClvConfig() {
  return DiscCutterConfig{.format = DiscFormat::kClv,
                          .start_radius_mm = 55.0,
                          .track_pitch_um = 1.6667,
                          .linear_velocity_m_s = kVelocityMS};
}

// Plan Task 4.3 acceptance: CAV turns once per frame (IEC 60857 §4.7.1), so
// after N revolutions the radius has grown by N track pitches.
TEST(CuttingTrajectoryTest, CavRadiusAfterNRevolutionsAddsNPitches) {
  const CuttingTrajectory trajectory(CavConfig(), NtscTiming());
  EXPECT_DOUBLE_EQ(trajectory.RadiusAt(0.0), kStartRadiusM);
  for (const double revolutions : {1.0, 100.0, 54000.0}) {
    EXPECT_NEAR(trajectory.RadiusAt(revolutions / ntsc::kFrameRateHz),
                kStartRadiusM + (revolutions * kPitchM), 1e-15)
        << revolutions;
  }
}

// One CAV revolution is a circle at its mean radius: the arc length of
// revolution N is 2π(r₀ + (N − ½)p).
TEST(CuttingTrajectoryTest, CavArcLengthPerRevolutionIsTheMeanCircumference) {
  const CuttingTrajectory trajectory(CavConfig(), NtscTiming());
  EXPECT_DOUBLE_EQ(trajectory.ArcLengthAt(0.0), 0.0);
  for (const double revolution : {1.0, 1000.0, 54000.0}) {
    const double length =
        trajectory.ArcLengthAt(revolution / ntsc::kFrameRateHz) -
        trajectory.ArcLengthAt((revolution - 1.0) / ntsc::kFrameRateHz);
    EXPECT_NEAR(length,
                2.0 * std::numbers::pi *
                    (kStartRadiusM + ((revolution - 0.5) * kPitchM)),
                1e-9)
        << revolution;
  }
}

// Plan Task 4.3 acceptance for CLV: the revolutions turned, counted
// independently as ∫ v/(2πr) dt, account for the radius gained at one
// pitch per revolution, and the arc length is v·t (§4.7.2).
TEST(CuttingTrajectoryTest, ClvRadiusGrowsOnePitchPerRevolution) {
  const CuttingTrajectory trajectory(ClvConfig(), NtscTiming());
  constexpr double kDurationS = 1800.0;
  constexpr int kSteps = 200000;  // even, for Simpson's rule
  const double h = kDurationS / kSteps;
  double sum = 0.0;
  for (int i = 0; i <= kSteps; ++i) {
    const double weight =
        (i == 0 || i == kSteps) ? 1.0 : ((i % 2 == 1) ? 4.0 : 2.0);
    sum += weight * kVelocityMS /
           (2.0 * std::numbers::pi * trajectory.RadiusAt(i * h));
  }
  const double revolutions = sum * h / 3.0;
  EXPECT_NEAR(trajectory.RadiusAt(kDurationS),
              kStartRadiusM + (revolutions * kPitchM), 1e-12);
  EXPECT_DOUBLE_EQ(trajectory.ArcLengthAt(kDurationS),
                   kVelocityMS * kDurationS);
}

// Records a constant carrier of `frequency` through S7.
RecordedEdgeBlock RecordConstantCarrier(
    double frequency, std::int64_t samples = 20000,
    const StandardTiming& timing = NtscTiming()) {
  CarrierPhaseBlock carrier;
  for (std::int64_t m = 0; m < samples; ++m) {
    const double t = static_cast<double>(m) / timing.modelling_rate_hz_value;
    carrier.phase_rad.push_back(2.0 * std::numbers::pi * frequency * t);
    carrier.frequency_hz.push_back(frequency);
    carrier.slice_level.push_back(0.0);
    carrier.slice_slope_per_s.push_back(0.0);
  }
  RecordingLimiter limiter(timing);
  RecordedEdgeBlock recorded;
  limiter.Process(carrier, &recorded);
  return recorded;
}

// Cuts a constant carrier of `frequency` through S7 and S8 (perfect step).
std::vector<PitEdge> CutConstantCarrier(
    const DiscCutterConfig& config, double frequency,
    const StandardTiming& timing = NtscTiming()) {
  const RecordedEdgeBlock recorded =
      RecordConstantCarrier(frequency, 20000, timing);
  DiscCutter cutter(config, timing, 1);
  PitEdgeBlock cut;
  cutter.Process(recorded, &cut);
  EXPECT_EQ(cut.edges.size(), recorded.edges.size());
  for (std::size_t i = 0; i < cut.edges.size(); ++i) {
    EXPECT_EQ(cut.edges[i].polarity, recorded.edges[i].polarity);
    EXPECT_DOUBLE_EQ(cut.edges[i].radius_m,
                     cutter.Trajectory().RadiusAt(recorded.edges[i].time_s));
  }
  EXPECT_DOUBLE_EQ(cut.complete_until_m,
                   cutter.Trajectory().ArcLengthAt(recorded.complete_until_s));
  return cut.edges;
}

// Cuts `recorded` with `config` in blocks of `block_edges` edges on
// `threads` threads, and checks that every edge lies at or after the
// watermark of the block before it.
std::vector<PitEdge> CutInBlocks(const DiscCutterConfig& config,
                                 const RecordedEdgeBlock& recorded,
                                 std::size_t block_edges,
                                 unsigned int threads = 1) {
  DiscCutter cutter(config, NtscTiming(), threads);
  std::vector<PitEdge> edges;
  double watermark = -1.0;
  const auto take = [&](const PitEdgeBlock& block) {
    for (const PitEdge& edge : block.edges) {
      EXPECT_GE(edge.arc_length_m, watermark);
      edges.push_back(edge);
    }
    watermark = block.complete_until_m;
  };
  for (std::size_t first = 0; first < recorded.edges.size();
       first += block_edges) {
    RecordedEdgeBlock block;
    const std::size_t last =
        std::min(recorded.edges.size(), first + block_edges);
    block.edges.assign(
        recorded.edges.begin() + static_cast<std::ptrdiff_t>(first),
        recorded.edges.begin() + static_cast<std::ptrdiff_t>(last));
    block.complete_until_s = last == recorded.edges.size()
                                 ? recorded.complete_until_s
                                 : recorded.edges[last].time_s;
    PitEdgeBlock out;
    cutter.Process(block, &out);
    take(out);
  }
  PitEdgeBlock out;
  cutter.Finish(&out);
  take(out);
  return edges;
}

DiscCutterConfig GaussianClv(double threshold, double fwhm_um = 0.6) {
  DiscCutterConfig config = ClvConfig();
  config.exposure_model = ExposureModel::kGaussianSpot;
  config.cutting_spot_fwhm_um = fwhm_um;
  config.exposure_threshold = threshold;
  return config;
}

constexpr double kFwhmPerSigma = 2.3548200450309493;

double NormalCdf(double z) {
  return 0.5 * (1.0 + std::erf(z / std::sqrt(2.0)));
}

// Independent prediction (S8 note, "Cutting exposure"): a 50 % laser train
// of period P, on for u ∈ [0, P/2), blurred by a Gaussian of standard
// deviation s, has exposure
//   E(u) = ½ + Σ_{n odd} (2/(nπ))·exp(−2π²s²n²/P²)·sin(2πnu/P).
// The pit starts where E rises through the threshold, at u₀, and by
// symmetry ends at P/2 − u₀, so its length is P/2 − 2u₀.
double PredictedPitLength(double period, double sigma, double threshold) {
  const auto exposure = [&](double u) {
    double e = 0.5;
    for (int n = 1; n < 400; n += 2) {
      const double k = 2.0 * std::numbers::pi * n / period;
      e += 2.0 / (n * std::numbers::pi) *
           std::exp(-0.5 * k * k * sigma * sigma) * std::sin(k * u);
    }
    return e;
  };
  double low = -0.25 * period;
  double high = 0.25 * period;
  for (int i = 0; i < 200; ++i) {
    const double mid = 0.5 * (low + high);
    (exposure(mid) < threshold ? low : high) = mid;
  }
  return (0.5 * period) - (2.0 * 0.5 * (low + high));
}

// The amplitude of harmonic `n` of the pit pattern over the pits that
// start in [first, last), measured from the edges: |(2/L)∫ p e^{−2πinx/P}|.
double PitHarmonic(const std::vector<PitEdge>& edges, std::size_t first,
                   std::size_t last, double period, int n) {
  const double w = 2.0 * std::numbers::pi * n / period;
  double re = 0.0;
  double im = 0.0;
  int pits = 0;
  for (std::size_t i = first; i + 1 < last; ++i) {
    if (edges[i].polarity != EdgePolarity::kPitStart) {
      continue;
    }
    const double s = edges[i].arc_length_m;
    const double e = edges[i + 1].arc_length_m;
    // ∫_s^e e^{−iwx} dx = (sin(we) − sin(ws))/w + i(cos(we) − cos(ws))/w.
    re += (std::sin(w * e) - std::sin(w * s)) / w;
    im += (std::cos(w * e) - std::cos(w * s)) / w;
    ++pits;
  }
  // One period per pit.
  return 2.0 / (pits * period) * std::hypot(re, im);
}

// Plan Task 4.3 acceptance: the pit spatial frequency matches the IEC 60857
// Figure 18 note, V = f / (2πR·fr). At the 8.1 MHz blanking carrier and
// 55 mm that is 782.09 pits/mm, inside the HFMI band of 802 ± 26 pits/mm.
TEST(DiscCutterTest, CavPitSpatialFrequencyMatchesFigure18) {
  constexpr double kFrequencyHz = 8.1e6;
  const std::vector<PitEdge> edges =
      CutConstantCarrier(CavConfig(), kFrequencyHz);
  std::vector<const PitEdge*> starts;
  for (const PitEdge& edge : edges) {
    if (edge.polarity == EdgePolarity::kPitStart) {
      starts.push_back(&edge);
    }
  }
  ASSERT_GT(starts.size(), 1000U);
  for (std::size_t i = 1; i < starts.size(); ++i) {
    const double pits_per_mm =
        1e-3 / (starts[i]->arc_length_m - starts[i - 1]->arc_length_m);
    const double radius_mm =
        0.5e3 * (starts[i]->radius_m + starts[i - 1]->radius_m);
    const double figure18 = kFrequencyHz / (2.0 * std::numbers::pi * radius_mm *
                                            ntsc::kFrameRateHz);
    ASSERT_NEAR(pits_per_mm, figure18, 1e-6 * figure18) << "pit " << i;
  }
  EXPECT_NEAR(1e-3 / (starts[1]->arc_length_m - starts[0]->arc_length_m),
              782.09, 0.01);
}

// Plan Task 8.2: with the US 4,456,914 threshold of half the peak
// exposure, a 50 % carrier is cut exactly where the laser switches: the
// symmetric blur crosses ½ at every edge.
TEST(DiscCutterTest, HalfThresholdLeavesFiftyPercentCarrierUnchanged) {
  const RecordedEdgeBlock recorded = RecordConstantCarrier(8.1e6);
  const std::vector<PitEdge> ideal = CutInBlocks(ClvConfig(), recorded, 64);
  const std::vector<PitEdge> exposed =
      CutInBlocks(GaussianClv(0.5), recorded, 64);
  ASSERT_EQ(ideal.size(), exposed.size());
  // The record's first and last few edges have a neighbour on one side
  // only.
  for (std::size_t i = 10; i + 10 < ideal.size(); ++i) {
    ASSERT_NEAR(exposed[i].arc_length_m, ideal[i].arc_length_m, 1e-13) << i;
    ASSERT_EQ(exposed[i].polarity, ideal[i].polarity);
  }
}

// Plan Task 8.2 acceptance: the edge shifts and the pit pattern's 2nd
// harmonic follow from the exposure model. A threshold below ½ lengthens
// every pit of a constant carrier to the length the Fourier series
// predicts; the duty cycle D then gives a 2nd harmonic of |sin 2πD|/π.
TEST(DiscCutterTest, ThresholdSetsDutyCycleAndSecondHarmonic) {
  constexpr double kFrequencyHz = 8.1e6;
  const double period = kVelocityMS / kFrequencyHz;
  const RecordedEdgeBlock recorded = RecordConstantCarrier(kFrequencyHz);
  for (const double threshold : {0.3, 0.4, 0.6}) {
    for (const double fwhm : {0.4, 0.6}) {
      const std::vector<PitEdge> edges =
          CutInBlocks(GaussianClv(threshold, fwhm), recorded, 100);
      const double sigma = fwhm * 1e-6 / kFwhmPerSigma;
      const double length = PredictedPitLength(period, sigma, threshold);
      ASSERT_GT(edges.size(), 100U);
      for (std::size_t i = 10; i + 10 < edges.size(); ++i) {
        const double run = edges[i + 1].arc_length_m - edges[i].arc_length_m;
        const bool pit = edges[i].polarity == EdgePolarity::kPitStart;
        ASSERT_NEAR(run, pit ? length : period - length, 1e-12)
            << threshold << " " << fwhm << " " << i;
      }
      const double duty = length / period;
      EXPECT_NEAR(
          PitHarmonic(edges, 10, edges.size() - 10, period, 2),
          std::abs(std::sin(2.0 * std::numbers::pi * duty)) / std::numbers::pi,
          1e-6)
          << threshold << " " << fwhm;
      // Threshold ½ would give D = ½ and no 2nd harmonic.
      EXPECT_GT(std::abs(duty - 0.5), 0.005) << threshold << " " << fwhm;
    }
  }
}

// A long isolated pit is lengthened by 2s·Φ⁻¹(1 − threshold) (S8 note).
TEST(DiscCutterTest, LongPitIsLengthenedByTheThresholdOffset) {
  constexpr double kLengthM = 5e-6;
  RecordedEdgeBlock recorded;
  recorded.edges = {{.time_s = 1e-6, .polarity = EdgePolarity::kPitEnd},
                    {.time_s = 2e-6, .polarity = EdgePolarity::kPitStart},
                    {.time_s = 2e-6 + kLengthM / kVelocityMS,
                     .polarity = EdgePolarity::kPitEnd},
                    {.time_s = 4e-6, .polarity = EdgePolarity::kPitStart}};
  recorded.complete_until_s = 5e-6;
  for (const double threshold : {0.2, 0.5, 0.7}) {
    const std::vector<PitEdge> edges =
        CutInBlocks(GaussianClv(threshold), recorded, 1);
    ASSERT_EQ(edges.size(), 4U);
    const double sigma = 0.6e-6 / kFwhmPerSigma;
    // Φ(z) = 1 − threshold.
    double low = -10.0;
    double high = 10.0;
    for (int i = 0; i < 200; ++i) {
      const double mid = 0.5 * (low + high);
      (NormalCdf(mid) < 1.0 - threshold ? low : high) = mid;
    }
    const double bias = 2.0 * sigma * 0.5 * (low + high);
    EXPECT_NEAR(edges[2].arc_length_m - edges[1].arc_length_m, kLengthM + bias,
                1e-13)
        << threshold;
  }
}

// A pit shorter than the spot never reaches the threshold and is not cut;
// its two edges vanish together.
TEST(DiscCutterTest, PitTooShortForTheSpotIsNotCut) {
  RecordedEdgeBlock recorded;
  const double t = 2e-6;
  const double length = 0.2e-6 / kVelocityMS;
  recorded.edges = {{.time_s = 1e-6, .polarity = EdgePolarity::kPitStart},
                    {.time_s = 1.5e-6, .polarity = EdgePolarity::kPitEnd},
                    {.time_s = t, .polarity = EdgePolarity::kPitStart},
                    {.time_s = t + length, .polarity = EdgePolarity::kPitEnd},
                    {.time_s = 3e-6, .polarity = EdgePolarity::kPitStart},
                    {.time_s = 3.5e-6, .polarity = EdgePolarity::kPitEnd}};
  recorded.complete_until_s = 4e-6;
  const std::vector<PitEdge> edges = CutInBlocks(GaussianClv(0.5), recorded, 2);
  ASSERT_EQ(edges.size(), 4U);
  EXPECT_EQ(edges[0].polarity, EdgePolarity::kPitStart);
  EXPECT_EQ(edges[1].polarity, EdgePolarity::kPitEnd);
  EXPECT_LT(edges[1].arc_length_m, t * kVelocityMS);
  EXPECT_GT(edges[2].arc_length_m, (t + length) * kVelocityMS);
}

// The cut does not depend on how the input is split into blocks, for an FM
// carrier whose pits and lands vary in length.
TEST(DiscCutterTest, ExposureIsBlockSizeIndependent) {
  CarrierPhaseBlock carrier;
  double phase = 0.0;
  for (std::int64_t m = 0; m < 40000; ++m) {
    const double t = static_cast<double>(m) / kModellingRateHz;
    const double f =
        8.1e6 + (1.5e6 * std::sin(2.0 * std::numbers::pi * 1e6 * t));
    carrier.phase_rad.push_back(phase);
    carrier.frequency_hz.push_back(f);
    carrier.slice_level.push_back(0.0);
    carrier.slice_slope_per_s.push_back(0.0);
    phase += 2.0 * std::numbers::pi * f / kModellingRateHz;
  }
  RecordingLimiter limiter(NtscTiming());
  RecordedEdgeBlock recorded;
  limiter.Process(carrier, &recorded);
  const DiscCutterConfig config = GaussianClv(0.45);
  const std::vector<PitEdge> whole =
      CutInBlocks(config, recorded, recorded.edges.size());
  for (const std::size_t block : {1U, 7U, 300U}) {
    const std::vector<PitEdge> split = CutInBlocks(config, recorded, block);
    ASSERT_EQ(split.size(), whole.size()) << block;
    for (std::size_t i = 0; i < whole.size(); ++i) {
      ASSERT_EQ(split[i].arc_length_m, whole[i].arc_length_m) << block;
      ASSERT_EQ(split[i].polarity, whole[i].polarity) << block;
    }
  }
}

DiscCutterConfig CorrectedClv(double threshold, double fwhm_um = 0.6) {
  DiscCutterConfig config = GaussianClv(threshold, fwhm_um);
  config.aperture_corrector = ApertureCorrector::kCosine;
  return config;
}

// k = 4π(s·f_c/v)², the inverse Gaussian MTF's log-slope at f_c = 1/(4τ)
// (S8 note, "Aperture corrector"): 0.4365 for 0.6 µm at 10.357 m/s (CAV
// 55 mm) and 33 ns.
TEST(DiscCutterTest, ApertureCorrectorStrengthMatchesTheSpotMtf) {
  const double speed = 2.0 * std::numbers::pi * 0.055 * ntsc::kFrameRateHz;
  EXPECT_NEAR(ApertureCorrectorStrength(0.6, 33.0, speed), 0.43650, 5e-5);
  // The slope of ln(1 − 2k·cos 2πfτ) at f_c is 4πkτ; of the inverse MTF,
  // 4π²s²f_c/v².
  const double sigma = 0.6e-6 / kFwhmPerSigma;
  const double tau = 33e-9;
  const double fc = 1.0 / (4.0 * tau);
  const double k = ApertureCorrectorStrength(0.6, 33.0, speed);
  EXPECT_NEAR(4.0 * std::numbers::pi * k * tau,
              4.0 * std::numbers::pi * std::numbers::pi * sigma * sigma * fc /
                  (speed * speed),
              1e-15);
}

// A 50 % carrier at f_c = 1/(4τ): the taps at ±d are a quarter period
// either side, so P(x − d) + P(x + d) = 1 and the drive is unchanged; at
// θ ½ the cut is the laser pattern.
TEST(DiscCutterTest, ApertureCorrectorLeavesACarrierAtItsCrossoverUnchanged) {
  const RecordedEdgeBlock recorded = RecordConstantCarrier(1.0 / (4.0 * 33e-9));
  const std::vector<PitEdge> ideal = CutInBlocks(ClvConfig(), recorded, 64);
  const std::vector<PitEdge> corrected =
      CutInBlocks(CorrectedClv(0.5), recorded, 64);
  ASSERT_EQ(ideal.size(), corrected.size());
  for (std::size_t i = 10; i + 10 < ideal.size(); ++i) {
    ASSERT_NEAR(corrected[i].arc_length_m, ideal[i].arc_length_m, 1e-13) << i;
    ASSERT_EQ(corrected[i].polarity, ideal[i].polarity);
  }
}

RecordedEdgeBlock RecordFmCarrier() {
  CarrierPhaseBlock carrier;
  double phase = 0.0;
  for (std::int64_t m = 0; m < 40000; ++m) {
    const double t = static_cast<double>(m) / kModellingRateHz;
    const double f =
        8.1e6 + (1.5e6 * std::sin(2.0 * std::numbers::pi * 1e6 * t));
    carrier.phase_rad.push_back(phase);
    carrier.frequency_hz.push_back(f);
    carrier.slice_level.push_back(0.0);
    carrier.slice_slope_per_s.push_back(0.0);
    phase += 2.0 * std::numbers::pi * f / kModellingRateHz;
  }
  RecordingLimiter limiter(NtscTiming());
  RecordedEdgeBlock recorded;
  limiter.Process(carrier, &recorded);
  return recorded;
}

// Independent check of the corrected cut on an FM carrier. The drive's
// equalised, clipped pattern max(0, P − k(P(x − d) + P(x + d) − 1)) is
// built here segment by segment from the laser edges, and its exposure
// summed with std::erf. At every cut edge it equals the threshold, and
// between two cut edges it stays on the side the polarity says.
TEST(DiscCutterTest, ApertureCorrectorCutMatchesAnIndependentExposure) {
  const RecordedEdgeBlock recorded = RecordFmCarrier();
  constexpr double kThreshold = 0.5;
  const DiscCutterConfig config = CorrectedClv(kThreshold);
  const std::vector<PitEdge> edges = CutInBlocks(config, recorded, 50);
  const CuttingTrajectory trajectory(config, NtscTiming());

  std::vector<double> laser;
  for (const RecordedEdge& edge : recorded.edges) {
    laser.push_back(trajectory.ArcLengthAt(edge.time_s));
  }
  // The first recorded edge leaves the laser in its state; before it the
  // drive is the opposite.
  const double before =
      recorded.edges.front().polarity == EdgePolarity::kPitStart ? 0.0 : 1.0;
  const auto drive = [&](double x) {
    const auto passed = static_cast<std::size_t>(
        std::upper_bound(laser.begin(), laser.end(), x) - laser.begin());
    return passed % 2 == 0 ? before : 1.0 - before;
  };
  const double tap = 33e-9 * kVelocityMS;
  const double k = ApertureCorrectorStrength(0.6, 33.0, kVelocityMS);
  std::vector<double> breaks;
  for (const double x : laser) {
    breaks.insert(breaks.end(), {x - tap, x, x + tap});
  }
  std::sort(breaks.begin(), breaks.end());
  std::vector<double> level(breaks.size() - 1);
  for (std::size_t i = 0; i + 1 < breaks.size(); ++i) {
    const double mid = 0.5 * (breaks[i] + breaks[i + 1]);
    level[i] = std::max(
        0.0, drive(mid) - (k * (drive(mid - tap) + drive(mid + tap) - 1.0)));
  }
  const double sigma = 0.6e-6 / kFwhmPerSigma;
  const auto exposure = [&](double u) {
    double e = 0.0;
    for (std::size_t i = 0; i + 1 < breaks.size(); ++i) {
      if (breaks[i + 1] < u - (10.0 * sigma) ||
          breaks[i] > u + (10.0 * sigma)) {
        continue;
      }
      e += level[i] * (NormalCdf((u - breaks[i]) / sigma) -
                       NormalCdf((u - breaks[i + 1]) / sigma));
    }
    return e;
  };

  ASSERT_GT(edges.size(), 1000U);
  // Away from the record's ends, where the drive has neighbours on both
  // sides.
  for (std::size_t i = 20; i + 20 < edges.size(); ++i) {
    // The cutter solves each crossing to 1e-15 m; at the corrected
    // exposure's slope of up to about 3e6 per metre that is 3e-9.
    ASSERT_NEAR(exposure(edges[i].arc_length_m), kThreshold, 5e-9) << i;
    ASSERT_NE(edges[i].polarity, edges[i + 1].polarity) << i;
    const double mid =
        0.5 * (edges[i].arc_length_m + edges[i + 1].arc_length_m);
    if (edges[i].polarity == EdgePolarity::kPitStart) {
      ASSERT_GT(exposure(mid), kThreshold) << i;
    } else {
      ASSERT_LT(exposure(mid), kThreshold) << i;
    }
  }
  // The corrector moves the cut: against the uncorrected spot the edges
  // differ.
  const std::vector<PitEdge> plain =
      CutInBlocks(GaussianClv(kThreshold), recorded, 50);
  ASSERT_EQ(plain.size(), edges.size());
  double largest = 0.0;
  for (std::size_t i = 20; i + 20 < edges.size(); ++i) {
    largest = std::max(largest,
                       std::abs(edges[i].arc_length_m - plain[i].arc_length_m));
  }
  EXPECT_GT(largest, 1e-9);
}

TEST(DiscCutterTest, ApertureCorrectorIsBlockSizeIndependent) {
  const RecordedEdgeBlock recorded = RecordFmCarrier();
  const DiscCutterConfig config = CorrectedClv(0.45);
  const std::vector<PitEdge> whole =
      CutInBlocks(config, recorded, recorded.edges.size());
  for (const std::size_t block : {1U, 7U, 300U}) {
    const std::vector<PitEdge> split = CutInBlocks(config, recorded, block);
    ASSERT_EQ(split.size(), whole.size()) << block;
    for (std::size_t i = 0; i < whole.size(); ++i) {
      ASSERT_EQ(split[i].arc_length_m, whole[i].arc_length_m) << block;
      ASSERT_EQ(split[i].polarity, whole[i].polarity) << block;
    }
  }
}

// The crossings found on several threads are the serial ones, bit for bit,
// whole and in blocks, with and without the corrector.
TEST(DiscCutterTest, ExposureIsThreadCountIndependent) {
  const RecordedEdgeBlock recorded = RecordFmCarrier();
  for (const DiscCutterConfig& config :
       {GaussianClv(0.45), CorrectedClv(0.45)}) {
    for (const std::size_t block : {recorded.edges.size(), std::size_t{300}}) {
      const std::vector<PitEdge> serial =
          CutInBlocks(config, recorded, block, 1);
      for (const unsigned int threads : {3U, 8U}) {
        const std::vector<PitEdge> parallel =
            CutInBlocks(config, recorded, block, threads);
        ASSERT_EQ(parallel.size(), serial.size()) << threads;
        for (std::size_t i = 0; i < serial.size(); ++i) {
          ASSERT_EQ(parallel[i].arc_length_m, serial[i].arc_length_m)
              << threads << " " << block;
          ASSERT_EQ(parallel[i].radius_m, serial[i].radius_m);
          ASSERT_EQ(parallel[i].polarity, serial[i].polarity);
        }
      }
    }
  }
}

// PAL parity plan Task 3.3 (S8 note, PAL): CAV at 25 rev/s, CLV at
// 8.4–9.5 m/s; the equations are NTSC's.

TEST(CuttingTrajectoryTest, PalCavTurnsTwentyFiveTimesASecond) {
  const CuttingTrajectory trajectory(CavConfig(), PalTiming());
  for (const double revolutions : {1.0, 100.0, 54000.0}) {
    EXPECT_NEAR(trajectory.RadiusAt(revolutions / 25.0),
                kStartRadiusM + (revolutions * kPitchM), 1e-15)
        << revolutions;
    const double length = trajectory.ArcLengthAt(revolutions / 25.0) -
                          trajectory.ArcLengthAt((revolutions - 1.0) / 25.0);
    EXPECT_NEAR(length,
                2.0 * std::numbers::pi *
                    (kStartRadiusM + ((revolutions - 0.5) * kPitchM)),
                1e-9)
        << revolutions;
  }
  // 2π · 25 · 55 mm = 8.6394 m/s; 54 000 frames end at 145.0 mm.
  EXPECT_NEAR(trajectory.SpeedAt(0.0), 8.6394, 5e-5);
  EXPECT_NEAR(trajectory.RadiusAt(54000.0 / 25.0), 0.1450018, 1e-7);
}

TEST(CuttingTrajectoryTest, PalClvRadiusGrowsOnePitchPerRevolution) {
  for (const double velocity : {8.4, 9.5}) {
    DiscCutterConfig config = ClvConfig();
    config.linear_velocity_m_s = velocity;
    const CuttingTrajectory trajectory(config, PalTiming());
    constexpr double kDurationS = 1800.0;
    constexpr int kSteps = 200000;
    const double h = kDurationS / kSteps;
    double sum = 0.0;
    for (int i = 0; i <= kSteps; ++i) {
      const double weight =
          (i == 0 || i == kSteps) ? 1.0 : ((i % 2 == 1) ? 4.0 : 2.0);
      sum += weight * velocity /
             (2.0 * std::numbers::pi * trajectory.RadiusAt(i * h));
    }
    EXPECT_NEAR(trajectory.RadiusAt(kDurationS),
                kStartRadiusM + (sum * h / 3.0 * kPitchM), 1e-12)
        << velocity;
    EXPECT_DOUBLE_EQ(trajectory.ArcLengthAt(kDurationS), velocity * kDurationS);
  }
}

TEST(DiscCutterTest, PalCavBlankingCarrierHasTheFigureNineteenFrequency) {
  // 7.1 MHz at CAV 55 mm and 25 rev/s: 821.82 pits/mm at the first pit,
  // and f/(2πR·25) at every pit.
  constexpr double kFrequencyHz = 7.1e6;
  const std::vector<PitEdge> edges =
      CutConstantCarrier(CavConfig(), kFrequencyHz, PalTiming());
  std::vector<const PitEdge*> starts;
  for (const PitEdge& edge : edges) {
    if (edge.polarity == EdgePolarity::kPitStart) {
      starts.push_back(&edge);
    }
  }
  ASSERT_GT(starts.size(), 1000U);
  for (std::size_t i = 1; i < starts.size(); ++i) {
    const double pits_per_mm =
        1e-3 / (starts[i]->arc_length_m - starts[i - 1]->arc_length_m);
    const double radius_mm =
        0.5e3 * (starts[i]->radius_m + starts[i - 1]->radius_m);
    const double figure19 =
        kFrequencyHz / (2.0 * std::numbers::pi * radius_mm * 25.0);
    ASSERT_NEAR(pits_per_mm, figure19, 1e-6 * figure19) << "pit " << i;
  }
  EXPECT_NEAR(1e-3 / (starts[1]->arc_length_m - starts[0]->arc_length_m),
              821.82, 0.01);
}

TEST(DiscCutterTest, PalApertureCorrectorStrengthAtTheInnerRadius) {
  // S8 note, PAL: the default 37.65 ns (33 × 81/71 = 37.648) and the 0.6 µm
  // spot at CAV 55 mm (8.6394 m/s) give k = 0.4819, and the crossover
  // 1/(4τ) = 6.640 MHz.
  const double speed = 2.0 * std::numbers::pi * 0.055 * 25.0;
  EXPECT_NEAR(ApertureCorrectorStrength(0.6, kPalCorrectorDelayNs, speed),
              0.4819, 1e-4);
  EXPECT_NEAR(1.0 / (4.0 * kPalCorrectorDelayNs * 1e-9), 6.640e6, 1e3);
  EXPECT_NEAR(ApertureCorrectorStrength(0.6, kPalCorrectorDelayNs, 9.5), 0.3986,
              1e-4);
  EXPECT_GE(ApertureCorrectorStrength(0.6, kPalCorrectorDelayNs, 8.4), 0.5);
}

}  // namespace
}  // namespace ld_creator
