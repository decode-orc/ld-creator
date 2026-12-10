/*
 * File:        test_readout_jumps.cpp
 * Module:      tests
 * Purpose:     Unit tests for the S11 renderers across track jumps
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/optical_readout/edge_sum_renderer.h"
#include "ld_creator/optical_readout/multi_track_renderer.h"
#include "ld_creator/optical_readout/readout_kernel.h"
#include "ld_creator/standards/standard_timing.h"
#include "pit_train.h"

namespace ld_creator {
namespace {

constexpr double kSpeed = 10.0;
constexpr double kPeriod = 1e-3 / 640.0;
constexpr double kRecordM = 6e-3;
// 0.5 mm reads at 10 m/s: 4000 samples at 80 MHz.
constexpr std::int64_t kSegmentSamples = 4000;
constexpr double kSegmentS =
    static_cast<double>(kSegmentSamples) / kReadoutRateHz;
// Where each read starts: 3 mm, back to 1 mm, on to 5 mm. Each is a whole
// number of sample spacings (v/80 MHz = 0.125 µm), so every played sample
// lands on a sample of the forward read.
constexpr std::array<double, 3> kStartsM = {3e-3, 1e-3, 5e-3};
constexpr double kSampleSpacingM = kSpeed / kReadoutRateHz;

const EdgeResponseTable& Spread() {
  static const EdgeResponseTable table = MakeReadoutEdgeResponse(0.40, 0.23);
  return table;
}

// Three forward reads at kSpeed, of kSegmentS each, from kStartsM.
class SteppingTrajectory final : public ISpotTrajectory {
 public:
  [[nodiscard]] double ArcLengthAt(double tau) const override {
    const std::size_t k = IndexAt(tau);
    return kStartsM.at(k) + (kSpeed * (tau - Start(k)));
  }
  [[nodiscard]] double SpeedAt(double /*tau*/) const override { return kSpeed; }
  // The first instant the spot reads at or beyond x.
  [[nodiscard]] double TimeAtArcLength(double x) const override {
    for (std::size_t k = 0; k < kStartsM.size(); ++k) {
      if (kStartsM.at(k) >= x) {
        return k == 0 ? 0.0
                      : std::nextafter(
                            Start(k), -std::numeric_limits<double>::infinity());
      }
      if (kStartsM.at(k) + (kSpeed * kSegmentS) >= x) {
        return Start(k) + ((x - kStartsM.at(k)) / kSpeed);
      }
    }
    return std::numeric_limits<double>::infinity();
  }
  [[nodiscard]] double LowestArcFrom(double tau) const override {
    double lowest = ArcLengthAt(tau);
    for (std::size_t k = IndexAt(tau) + 1; k < kStartsM.size(); ++k) {
      lowest = std::min(lowest, kStartsM.at(k));
    }
    return lowest;
  }

 private:
  static double Start(std::size_t k) {
    return static_cast<double>(k) * kSegmentS;
  }
  static std::size_t IndexAt(double tau) {
    return std::min<std::size_t>(
        static_cast<std::size_t>(std::max(0.0, std::floor(tau / kSegmentS))),
        kStartsM.size() - 1);
  }
};

// The pit train over the record as blocks of `per_block` edges, keeping
// only the edges within `margin_m` of a read when `margin_m` is given (as
// S10 passes only the read intervals).
std::vector<ScanBlock> Blocks(std::size_t per_block,
                              std::optional<double> margin_m) {
  std::vector<ScanBlock> blocks =
      test::PitTrain(kPeriod, kRecordM, kSpeed, per_block);
  if (margin_m) {
    for (ScanBlock& block : blocks) {
      std::erase_if(block.edges, [&](const PitEdge& edge) {
        return std::none_of(kStartsM.begin(), kStartsM.end(), [&](double s) {
          return edge.arc_length_m > s - *margin_m &&
                 edge.arc_length_m < s + (kSpeed * kSegmentS) + *margin_m;
        });
      });
    }
  }
  return blocks;
}

// Runs a renderer over `blocks` as the block chain does: each output, then
// Drain until it has nothing more.
template <typename Renderer>
std::vector<double> RenderAll(Renderer* renderer,
                              const std::vector<ScanBlock>& blocks) {
  std::vector<double> levels;
  PhotocurrentBlock out;
  const auto take = [&] {
    EXPECT_EQ(out.first_sample, static_cast<std::int64_t>(levels.size()));
    levels.insert(levels.end(), out.level.begin(), out.level.end());
  };
  for (const ScanBlock& block : blocks) {
    renderer->Process(block, &out);
    take();
    while (renderer->Drain(&out)) {
      take();
    }
  }
  renderer->Finish(&out);
  take();
  while (renderer->Drain(&out)) {
    take();
  }
  return levels;
}

// The played samples against the forward read's at the same arc lengths.
void ExpectPlayedEqualsForward(const std::vector<double>& played,
                               const std::vector<double>& forward) {
  ASSERT_EQ(played.size(), 3U * kSegmentSamples);
  for (std::size_t k = 0; k < kStartsM.size(); ++k) {
    const auto shift = static_cast<std::size_t>(
        std::llround(kStartsM.at(k) / kSampleSpacingM));
    for (std::size_t m = 0; m < kSegmentSamples; ++m) {
      const std::size_t n = (k * kSegmentSamples) + m;
      ASSERT_NEAR(played[n], forward[shift + m], 1e-9) << k << " " << m;
    }
  }
}

constexpr std::int64_t kForwardSamples = 46'000;
constexpr ReadoutExtent kForwardExtent{.sample_count = kForwardSamples,
                                       .end_arc_length_m = kRecordM};
constexpr ReadoutExtent kPlayedExtent{.sample_count = 3 * kSegmentSamples,
                                      .end_arc_length_m = kRecordM};

TEST(ReadoutJumpTest, EdgeSumRendererReadsEachSegmentAsAForwardRead) {
  const test::ConstantSpeedTrajectory forward_spot(kSpeed);
  EdgeSumRenderer forward(&Spread(), &forward_spot, 0.8, kForwardExtent);
  const std::vector<double> reference = RenderAll(&forward, Blocks(200, {}));
  ASSERT_EQ(reference.size(), static_cast<std::size_t>(kForwardSamples));
  const SteppingTrajectory spot;
  for (const std::optional<double> margin :
       {std::optional<double>{}, std::optional<double>{50e-6}}) {
    for (const std::size_t per_block : {std::size_t{37}, std::size_t{5000}}) {
      EdgeSumRenderer renderer(&Spread(), &spot, 0.8, kPlayedExtent);
      ExpectPlayedEqualsForward(RenderAll(&renderer, Blocks(per_block, margin)),
                                reference);
    }
  }
}

TEST(ReadoutJumpTest, MultiTrackRendererReadsEachSegmentAsAForwardRead) {
  const CuttingTrajectory cutting({.format = DiscFormat::kCav,
                                   .start_radius_mm = 55.0,
                                   .track_pitch_um = 1.6667,
                                   .linear_velocity_m_s = std::nullopt},
                                  TimingFor(VideoStandard::kNtsc));
  // Surface noise is a function of the arc read, so it repeats with it.
  for (const std::optional<SurfaceNoise> noise :
       {std::optional<SurfaceNoise>{},
        std::optional<SurfaceNoise>{
            SurfaceNoise{.kernel = &Spread(), .scale = 1e-5, .seed = 7}}}) {
    const test::ConstantSpeedTrajectory forward_spot(kSpeed);
    MultiTrackRenderer forward({{.response = &Spread(), .turns = 0}}, &cutting,
                               &forward_spot, 0.8, kForwardExtent, noise);
    const std::vector<double> reference = RenderAll(&forward, Blocks(200, {}));
    ASSERT_EQ(reference.size(), static_cast<std::size_t>(kForwardSamples));
    const SteppingTrajectory spot;
    for (const std::optional<double> margin :
         {std::optional<double>{}, std::optional<double>{50e-6}}) {
      MultiTrackRenderer renderer({{.response = &Spread(), .turns = 0}},
                                  &cutting, &spot, 0.8, kPlayedExtent, noise);
      ExpectPlayedEqualsForward(RenderAll(&renderer, Blocks(61, margin)),
                                reference);
    }
  }
}

}  // namespace
}  // namespace ld_creator
