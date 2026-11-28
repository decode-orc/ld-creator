/*
 * File:        test_recording_limiter.cpp
 * Module:      tests
 * Purpose:     Unit tests for S7, the recording limiter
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
#include <stdexcept>
#include <string>
#include <vector>

#include "ld_creator/fm_phase_modulator/fm_phase_modulator.h"
#include "ld_creator/recording_limiter/recording_limiter.h"
#include "ld_creator/video_rate_converter/video_rate_converter.h"

namespace ld_creator {
namespace {

// S7 note: the edge-time budget for S2 + S5 + S7 (register S7.edge_budget).
constexpr double kEdgeBudgetS = 4e-12;

constexpr double kTwoPiValue = 2.0 * std::numbers::pi;

// D3 for a phase law φ(t) and frequency f(t), sampled at Fm.
template <typename Phase, typename Frequency>
CarrierPhaseBlock SampleCarrier(std::int64_t samples, Phase phase,
                                Frequency frequency) {
  CarrierPhaseBlock block;
  for (std::int64_t m = 0; m < samples; ++m) {
    const double t = static_cast<double>(m) / kModellingRateHz;
    block.phase_rad.push_back(phase(t));
    block.frequency_hz.push_back(frequency(t));
    block.slice_level.push_back(0.0);
    block.slice_slope_per_s.push_back(0.0);
  }
  return block;
}

// Runs the limiter over `input` split into blocks of `block` samples and
// returns every edge, checking the completion watermark on the way.
std::vector<RecordedEdge> RunLimiter(const CarrierPhaseBlock& input,
                                     std::size_t block) {
  RecordingLimiter limiter;
  std::vector<RecordedEdge> edges;
  RecordedEdgeBlock out;
  for (std::size_t start = 0; start < input.phase_rad.size(); start += block) {
    const std::size_t end = std::min(input.phase_rad.size(), start + block);
    const auto from = static_cast<std::ptrdiff_t>(start);
    const auto to = static_cast<std::ptrdiff_t>(end);
    CarrierPhaseBlock part;
    part.first_sample = static_cast<std::int64_t>(start);
    part.phase_rad.assign(input.phase_rad.begin() + from,
                          input.phase_rad.begin() + to);
    part.frequency_hz.assign(input.frequency_hz.begin() + from,
                             input.frequency_hz.begin() + to);
    part.slice_level.assign(input.slice_level.begin() + from,
                            input.slice_level.begin() + to);
    part.slice_slope_per_s.assign(input.slice_slope_per_s.begin() + from,
                                  input.slice_slope_per_s.begin() + to);
    // The breaks in the intervals that end at this part's samples.
    for (const SliceBreak& slice_break : input.slice_breaks) {
      if (slice_break.interval + 1 >= static_cast<std::int64_t>(start) &&
          slice_break.interval + 1 < static_cast<std::int64_t>(end)) {
        part.slice_breaks.push_back(slice_break);
      }
    }
    limiter.Process(part, &out);
    for (const RecordedEdge& edge : out.edges) {
      EXPECT_LE(edge.time_s, out.complete_until_s);
    }
    EXPECT_DOUBLE_EQ(out.complete_until_s,
                     static_cast<double>(end - 1) / kModellingRateHz);
    edges.insert(edges.end(), out.edges.begin(), out.edges.end());
  }
  limiter.Finish(&out);
  EXPECT_TRUE(out.edges.empty());
  return edges;
}

void ExpectAlternatingPolarity(const std::vector<RecordedEdge>& edges) {
  for (std::size_t i = 1; i < edges.size(); ++i) {
    ASSERT_NE(edges[i].polarity, edges[i - 1].polarity) << "edge " << i;
  }
}

class ConstantCarrierTest : public ::testing::TestWithParam<double> {};

// Plan Task 4.2 acceptance: on a constant-frequency input, edge intervals
// equal 1/(2f) to the documented bound, and edges alternate polarity. The
// frequencies are sync tip, blanking, white and the largest overshoot.
TEST_P(ConstantCarrierTest, EdgeIntervalsAreHalfACarrierPeriod) {
  const double frequency = GetParam();
  constexpr double kInitialPhase = 0.3;
  const CarrierPhaseBlock carrier = SampleCarrier(
      100000,
      [frequency](double t) {
        return kInitialPhase + (kTwoPiValue * frequency * t);
      },
      [frequency](double /*t*/) { return frequency; });
  const std::vector<RecordedEdge> edges = RunLimiter(carrier, 4096);

  const double duration = 99999.0 / kModellingRateHz;
  ASSERT_EQ(edges.size(),
            static_cast<std::size_t>(std::floor(
                (kInitialPhase + (kTwoPiValue * frequency * duration)) /
                    std::numbers::pi -
                0.5)) +
                1);
  ExpectAlternatingPolarity(edges);
  for (std::size_t i = 1; i < edges.size(); ++i) {
    ASSERT_NEAR(edges[i].time_s - edges[i - 1].time_s, 0.5 / frequency,
                kEdgeBudgetS)
        << "edge " << i;
  }
}

INSTANTIATE_TEST_SUITE_P(CarrierFrequencies, ConstantCarrierTest,
                         ::testing::Values(7.614286e6, 8.1e6, 9.314286e6,
                                           12.15e6));

// The same check through the real S5 output for constant −40, 0 and 100 IRE:
// the carrier S7 sees is the one S5 integrates.
TEST(RecordingLimiterTest, CutsTheFmModulatorCarrierAtHalfPeriods) {
  for (const double ire : {-40.0, 0.0, 100.0}) {
    FmPhaseModulator modulator(FmPhaseModulatorConfig{});
    IreSampleBlock video;
    video.ire.assign(50000, ire);
    CarrierPhaseBlock carrier;
    modulator.Process(video, &carrier);
    const std::vector<RecordedEdge> edges = RunLimiter(carrier, 1000);
    const double frequency = 8.1e6 + (ire * 1.7e6 / 140.0);
    ExpectAlternatingPolarity(edges);
    // Away from the run's start, where the integration rule sees the
    // 0 IRE outside the run.
    for (std::size_t i = 10; i < edges.size(); ++i) {
      ASSERT_NEAR(edges[i].time_s - edges[i - 1].time_s, 0.5 / frequency,
                  kEdgeBudgetS)
          << ire << " IRE, edge " << i;
    }
  }
}

// A linear frequency sweep has quadratic phase, which the cubic Hermite
// interpolant reproduces exactly, so every edge must land on the analytic
// root of 2π(f₀t + at²/2) = (k + ½)π. This exercises the solver where the
// interpolant is not a straight line.
TEST(RecordingLimiterTest, EdgesOfASweptCarrierMatchTheAnalyticRoots) {
  constexpr double kStartHz = 8.1e6;
  // 8.1 → 9.3 MHz over 1 ms.
  constexpr double kSweepHzPerS = 1.2e9;
  const CarrierPhaseBlock carrier = SampleCarrier(
      85910,
      [](double t) {
        return kTwoPiValue * ((kStartHz * t) + (0.5 * kSweepHzPerS * t * t));
      },
      [](double t) { return kStartHz + (kSweepHzPerS * t); });
  const std::vector<RecordedEdge> edges = RunLimiter(carrier, 777);
  ASSERT_GT(edges.size(), 17000U);
  for (std::size_t k = 0; k < edges.size(); ++k) {
    // a·t²/2 + f₀·t − c = 0 with c = (k + ½)/2, in the stable form.
    const double c = (static_cast<double>(k) + 0.5) / 2.0;
    const double expected = 2.0 * c /
                            (kStartHz + std::sqrt((kStartHz * kStartHz) +
                                                  (2.0 * kSweepHzPerS * c)));
    ASSERT_NEAR(edges[k].time_s, expected, kEdgeBudgetS) << "edge " << k;
  }
}

// S7 note: the pit is where cos φ > 0. Starting at φ = 0 the track is in a
// pit, so the first edge, at φ = π/2, ends it.
TEST(RecordingLimiterTest, FirstEdgeFromZeroPhaseEndsAPit) {
  const CarrierPhaseBlock carrier = SampleCarrier(
      100, [](double t) { return kTwoPiValue * 8.1e6 * t; },
      [](double /*t*/) { return 8.1e6; });
  const std::vector<RecordedEdge> edges = RunLimiter(carrier, 100);
  ASSERT_FALSE(edges.empty());
  EXPECT_EQ(edges.front().polarity, EdgePolarity::kPitEnd);
  EXPECT_NEAR(edges.front().time_s, 0.25 / 8.1e6, 1e-15);
  ASSERT_GE(edges.size(), 2U);
  EXPECT_EQ(edges[1].polarity, EdgePolarity::kPitStart);
}

TEST(RecordingLimiterTest, OutputDoesNotDependOnBlockSize) {
  const CarrierPhaseBlock carrier = SampleCarrier(
      20000,
      [](double t) {
        return 1.0 + (kTwoPiValue * 8.1e6 * t) +
               (0.4 * std::sin(kTwoPiValue * 1.0e6 * t));
      },
      [](double t) {
        return 8.1e6 + (0.4 * 1.0e6 * std::cos(kTwoPiValue * 1.0e6 * t));
      });
  const std::vector<RecordedEdge> whole = RunLimiter(carrier, 20000);
  for (const std::size_t block : {1U, 2U, 7U, 4096U}) {
    const std::vector<RecordedEdge> split = RunLimiter(carrier, block);
    ASSERT_EQ(split.size(), whole.size()) << block;
    for (std::size_t i = 0; i < whole.size(); ++i) {
      ASSERT_EQ(split[i].time_s, whole[i].time_s) << block << ", " << i;
      ASSERT_EQ(split[i].polarity, whole[i].polarity) << block << ", " << i;
    }
  }
}

// D3 for a phase law φ(t), frequency f(t) and slice level s(t) with slope
// s′(t), sampled at Fm.
template <typename Phase, typename Frequency, typename Slice, typename Slope>
CarrierPhaseBlock SampleSlicedCarrier(std::int64_t samples, Phase phase,
                                      Frequency frequency, Slice slice,
                                      Slope slope) {
  CarrierPhaseBlock block = SampleCarrier(samples, phase, frequency);
  for (std::int64_t m = 0; m < samples; ++m) {
    const double t = static_cast<double>(m) / kModellingRateHz;
    block.slice_level[static_cast<std::size_t>(m)] = slice(t);
    block.slice_slope_per_s[static_cast<std::size_t>(m)] = slope(t);
  }
  return block;
}

// Plan Task 3.4: for constant s, a pit (cos φ > s) lasts arccos(s)/π of a
// carrier period and a land arccos(−s)/π.
TEST(RecordingLimiterTest, ConstantSliceLevelSetsThePitFraction) {
  constexpr double kFrequency = 8.1e6;
  for (const double s : {-0.8, -0.3, 0.2, 0.7}) {
    const CarrierPhaseBlock carrier = SampleSlicedCarrier(
        20000, [](double t) { return 0.3 + (kTwoPiValue * kFrequency * t); },
        [](double /*t*/) { return kFrequency; },
        [s](double /*t*/) { return s; }, [](double /*t*/) { return 0.0; });
    const std::vector<RecordedEdge> edges = RunLimiter(carrier, 4096);
    ASSERT_GT(edges.size(), 100U);
    ExpectAlternatingPolarity(edges);
    double worst_pit = 0.0;
    double worst_land = 0.0;
    for (std::size_t i = 1; i < edges.size(); ++i) {
      const double fraction =
          (edges[i].time_s - edges[i - 1].time_s) * kFrequency;
      if (edges[i - 1].polarity == EdgePolarity::kPitStart) {
        worst_pit = std::max(
            worst_pit, std::abs(fraction - (std::acos(s) / std::numbers::pi)));
      } else {
        worst_land =
            std::max(worst_land,
                     std::abs(fraction - (std::acos(-s) / std::numbers::pi)));
      }
    }
    EXPECT_LT(worst_pit, 1e-12) << s;
    EXPECT_LT(worst_land, 1e-12) << s;
  }
}

// Plan Task 3.4: for a sinusoidal s, each edge is the analytic root of
// cos φ = s to well within the S7 budget. s is 0 for the first half and
// then the two subcarriers, so the video-only and sliced intervals meet.
TEST(RecordingLimiterTest, SinusoidalSliceLevelEdgesAreTheAnalyticRoots) {
  constexpr double kCarrier = 8.1e6;
  constexpr double kFirst = 2301136.0;
  constexpr double kSecond = 2812500.0;
  constexpr double kAmplitude = 0.1;
  constexpr std::int64_t kSamples = 60000;
  const double onset = 30000.0 / kModellingRateHz;
  const auto slice = [onset](long double t) {
    if (t < onset) {
      return 0.0L;
    }
    const long double u = t - onset;
    return -kAmplitude *
           (std::sin(2.0L * std::numbers::pi_v<long double> * kFirst * u) +
            std::sin(2.0L * std::numbers::pi_v<long double> * kSecond * u));
  };
  const auto slope = [onset](long double t) {
    if (t < onset) {
      return 0.0L;
    }
    const long double u = t - onset;
    const long double w1 = 2.0L * std::numbers::pi_v<long double> * kFirst;
    const long double w2 = 2.0L * std::numbers::pi_v<long double> * kSecond;
    return -kAmplitude * ((w1 * std::cos(w1 * u)) + (w2 * std::cos(w2 * u)));
  };
  const auto phase = [](long double t) {
    return 2.0L * std::numbers::pi_v<long double> * kCarrier * t;
  };
  const CarrierPhaseBlock carrier = SampleSlicedCarrier(
      kSamples, [&](double t) { return static_cast<double>(phase(t)); },
      [](double /*t*/) { return kCarrier; },
      [&](double t) { return static_cast<double>(slice(t)); },
      [&](double t) { return static_cast<double>(slope(t)); });
  const std::vector<RecordedEdge> edges = RunLimiter(carrier, 4096);
  ExpectAlternatingPolarity(edges);
  // Every root of g = cos φ − s, by Newton from each edge in long double.
  double worst = 0.0;
  for (const RecordedEdge& edge : edges) {
    long double t = edge.time_s;
    for (int iteration = 0; iteration < 20; ++iteration) {
      const long double g = std::cos(phase(t)) - slice(t);
      const long double derivative = (-2.0L * std::numbers::pi_v<long double> *
                                      kCarrier * std::sin(phase(t))) -
                                     slope(t);
      t -= g / derivative;
    }
    worst = std::max(worst, static_cast<double>(std::abs(t - edge.time_s)));
  }
  RecordProperty("worst_edge_error_ps", std::to_string(worst * 1e12));
  EXPECT_LT(worst, 0.1e-12);
  // One edge per half-cycle: as many as the video-only count.
  const double duration = static_cast<double>(kSamples - 1) / kModellingRateHz;
  EXPECT_NEAR(static_cast<double>(edges.size()), 2.0 * kCarrier * duration,
              2.0);
}

// Plan Task 4.4: an EFM transition puts a kink in s. A triangle wave s,
// whose slope jumps between ±S at points off the sample grid, given with
// its breaks: each piece is linear, which the split Hermite interpolant
// reproduces exactly, so every edge is the analytic root of cos φ = s.
TEST(RecordingLimiterTest, SplitsAnIntervalAtASliceBreak) {
  constexpr double kCarrier = 8.1e6;
  constexpr double kAmplitude = 0.3;
  constexpr std::int64_t kSamples = 20000;
  const double period = 50.37 / kModellingRateHz;
  const double offset = 0.123 / kModellingRateHz;
  const double slope_magnitude = 4.0 * kAmplitude / period;
  // Triangle: +A at offset + j·period, −A half a period later.
  const auto slice = [&](long double t) {
    const long double x = (t - offset) / period;
    const long double phase = x - std::floor(x);
    return phase < 0.5L ? kAmplitude * (1.0L - (4.0L * phase))
                        : kAmplitude * ((4.0L * phase) - 3.0L);
  };
  const auto slope_after = [&](long double t) {
    const long double x = (t - offset) / period;
    const long double phase = x - std::floor(x);
    return phase < 0.5L ? -slope_magnitude : slope_magnitude;
  };
  const auto phase = [](long double t) {
    return 2.0L * std::numbers::pi_v<long double> * kCarrier * t;
  };
  CarrierPhaseBlock carrier = SampleSlicedCarrier(
      kSamples, [&](double t) { return static_cast<double>(phase(t)); },
      [](double /*t*/) { return kCarrier; },
      [&](double t) { return static_cast<double>(slice(t)); },
      [&](double t) { return static_cast<double>(slope_after(t)); });
  // The kinks, at offset + j·period/2.
  for (int j = 0;; ++j) {
    const double t = offset + (0.5 * j * period);
    const double position = t * kModellingRateHz;
    const auto interval = static_cast<std::int64_t>(std::ceil(position)) - 1;
    if (interval + 1 >= kSamples) {
      break;
    }
    if (interval < 0) {
      continue;
    }
    const double down = j % 2 == 0 ? -slope_magnitude : slope_magnitude;
    carrier.slice_breaks.push_back(
        {.interval = interval,
         .fraction = position - static_cast<double>(interval),
         .slice_level = j % 2 == 0 ? kAmplitude : -kAmplitude,
         .slope_before_per_s = -down,
         .slope_after_per_s = down});
  }
  for (const std::size_t block : {1U, 7U, 4096U}) {
    const std::vector<RecordedEdge> edges = RunLimiter(carrier, block);
    ExpectAlternatingPolarity(edges);
    double worst = 0.0;
    for (const RecordedEdge& edge : edges) {
      long double t = edge.time_s;
      for (int iteration = 0; iteration < 20; ++iteration) {
        const long double g = std::cos(phase(t)) - slice(t);
        const long double derivative =
            (-2.0L * std::numbers::pi_v<long double> * kCarrier *
             std::sin(phase(t))) -
            slope_after(t);
        t -= g / derivative;
      }
      worst = std::max(worst, static_cast<double>(std::abs(t - edge.time_s)));
    }
    EXPECT_LT(worst, 1e-16) << block;
    const double duration =
        static_cast<double>(kSamples - 1) / kModellingRateHz;
    EXPECT_NEAR(static_cast<double>(edges.size()), 2.0 * kCarrier * duration,
                2.0);
  }
  // Without the breaks, the cubic across each kink errs by about
  // Δs′·h/4 in s: hundreds of ps here.
  CarrierPhaseBlock unsplit = carrier;
  unsplit.slice_breaks.clear();
  const std::vector<RecordedEdge> rough = RunLimiter(unsplit, 4096);
  double worst = 0.0;
  for (const RecordedEdge& edge : rough) {
    long double t = edge.time_s;
    for (int iteration = 0; iteration < 20; ++iteration) {
      t -= (std::cos(phase(t)) - slice(t)) /
           ((-2.0L * std::numbers::pi_v<long double> * kCarrier *
             std::sin(phase(t))) -
            slope_after(t));
    }
    worst = std::max(worst, static_cast<double>(std::abs(t - edge.time_s)));
  }
  EXPECT_GT(worst, 1e-12);
}

TEST(RecordingLimiterTest, SlicedEdgesDoNotDependOnTheBlockSplit) {
  const CarrierPhaseBlock carrier = SampleSlicedCarrier(
      20000, [](double t) { return kTwoPiValue * 8.5e6 * t; },
      [](double /*t*/) { return 8.5e6; },
      [](double t) { return 0.15 * std::sin(kTwoPiValue * 2.8125e6 * t); },
      [](double t) {
        return 0.15 * kTwoPiValue * 2.8125e6 *
               std::cos(kTwoPiValue * 2.8125e6 * t);
      });
  const std::vector<RecordedEdge> whole = RunLimiter(carrier, 20000);
  for (const std::size_t block : {1U, 7U, 4096U}) {
    const std::vector<RecordedEdge> split = RunLimiter(carrier, block);
    ASSERT_EQ(split.size(), whole.size()) << block;
    for (std::size_t i = 0; i < whole.size(); ++i) {
      ASSERT_EQ(split[i].time_s, whole[i].time_s) << block << ", " << i;
    }
  }
}

TEST(RecordingLimiterTest, RejectsASliceLevelThatChangesFasterThanTheCarrier) {
  CarrierPhaseBlock carrier = SampleCarrier(
      10, [](double t) { return kTwoPiValue * 8.1e6 * t; },
      [](double /*t*/) { return 8.1e6; });
  carrier.slice_level[5] = 0.5;
  carrier.slice_slope_per_s[5] = 1e9;
  RecordingLimiter limiter;
  RecordedEdgeBlock out;
  EXPECT_THROW(limiter.Process(carrier, &out), std::runtime_error);
}

TEST(RecordingLimiterTest, RejectsAPhaseThatDoesNotIncrease) {
  CarrierPhaseBlock carrier;
  carrier.phase_rad = {0.0, 0.5, 0.4};
  carrier.frequency_hz = {8.1e6, 8.1e6, 8.1e6};
  carrier.slice_level = {0.0, 0.0, 0.0};
  carrier.slice_slope_per_s = {0.0, 0.0, 0.0};
  RecordingLimiter limiter;
  RecordedEdgeBlock out;
  EXPECT_THROW(limiter.Process(carrier, &out), std::runtime_error);
}

}  // namespace
}  // namespace ld_creator
