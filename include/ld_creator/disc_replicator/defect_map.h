/*
 * File:        defect_map.h
 * Module:      disc_replicator
 * Purpose:     S9: the disc's defects in disc space and where the spiral
 *              crosses them
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "ld_creator/disc_cutter/cutting_trajectory.h"
#include "ld_creator/project/project_config.h"

namespace ld_creator {

// The defect map's polar cells (S9 note, "Disc defects"): rings of
// kDefectCellRadialM, each divided into ⌈2π·r_mid / kDefectCellArcM⌉
// sectors. Fixed in disc space, so a cell's defects never depend on the run.
inline constexpr double kDefectCellRadialM = 1.0e-3;
inline constexpr double kDefectCellArcM = 1.0e-3;

// The programme area a scratch count is spread over: IEC 60857-1986 4.12
// and IEC 60856-1986 4.12, 55–145 mm.
inline constexpr double kDefectProgrammeInnerM = 55.0e-3;
inline constexpr double kDefectProgrammeOuterM = 145.0e-3;

enum class DefectKind : std::int8_t { kSpot = 0, kScratch = 1, kDefocused = 2 };

// D2: how a defect removes the signal.
enum class DefectLoss : std::int8_t {
  // S11 scales the readout by 1 − δ·(m ⊛ h).
  kReflectivity = 0,
  // The pits are not replicated: S9 removes their edges.
  kModulation = 1,
};

// One defect, in disc coordinates: the centre's radius and its angle in
// turns, measured so that the spiral's point at radius r is at angle
// frac(r/p) (the spiral advances one pitch per turn), whatever the run.
struct Defect {
  DefectKind kind = DefectKind::kSpot;
  DefectLoss loss = DefectLoss::kReflectivity;
  // The cell and the defect's index in it: unique on the disc side.
  std::int64_t ring = 0;
  std::int64_t sector = 0;
  std::int64_t index = 0;
  double radius_m = 0.0;
  double angle_turns = 0.0;
  // Spot: length along the track and width across it. Scratch: length and
  // width of the strip. Defocused: the diameter, twice.
  double length_m = 0.0;
  double width_m = 0.0;
  // Scratch: the strip's angle to the track, in radians, signed.
  double angle_rad = 0.0;
  // Defocused: distance from the information layer and the footprint's
  // radius there, z·tan(asin(NA/n)).
  double distance_m = 0.0;
  double footprint_radius_m = 0.0;
  // δ: the fraction of the signal lost at the centre.
  double depth = 0.0;
};

// Where the spiral's centre line crosses a defect: an interval of arc
// length, on the track at `track_radius_m`.
struct DefectCrossing {
  double start_m = 0.0;
  double end_m = 0.0;
  double track_radius_m = 0.0;
  // Index into DefectMap::Defects().
  std::size_t defect = 0;
};

// The footprint radius of a defect at `distance_m` from the information
// layer, read through the substrate (index kSubstrateIndex) at
// `numerical_aperture`: z·tan(asin(NA/n)) (S9 note, "Rendering").
double DefectFootprintRadiusM(double distance_m, double numerical_aperture);

// D4: the longest chord along the track of the largest defect each class
// can draw, in metres: a spot's largest size; a scratch's largest width over
// the sine of its smallest angle; a defocused defect's largest diameter plus
// its footprint at the largest distance on each side. 0 for a class with no
// defects.
struct LongestDefectChords {
  double spot_m = 0.0;
  double scratch_m = 0.0;
  double defocused_m = 0.0;
};
LongestDefectChords LongestDefectChordsFor(const DefectsConfig& config,
                                           double numerical_aperture);

// The defects of a disc side within reach of an interval of the spiral, and
// the spiral's crossings of them (S9 note, "Disc defects").
//
// Every cell's defects come from a counter-based generator addressed by the
// seed, the class, the cell and the draw (SplitMix64), so the map depends
// on neither the run's frames nor the block size nor the thread count:
// two runs that overlap draw the same cells and so the same defects. Only
// the rings within reach of the interval's radii are drawn. Per cell: a
// Poisson count with mean density × area (scratches: count_per_side over
// the 55–145 mm area); the centre uniform in the cell's area; each size,
// ratio, angle and depth uniform in its range, the spot's length from the
// size law truncated to [size_min, size_max]; the loss a modulation loss
// with probability modulation_share. Every transcendental function is the
// portable one, so the map is the same on every host.
//
// Crossings. The track at radius r_k = p·(k + a) meets the defect's angle
// a (turns) at turns n_k = (r_k − r₀)/p from t = 0, and arc length
// x_k = CuttingTrajectory::ArcLengthAtTurns(n_k). On that turn the track is
// the circle of radius r_k (its radial drift over a defect, p·s/(2πr), is
// under 0.03 µm for s ≤ 5 mm) and s is the arc from the defect's angle:
//   spot (ellipse, semi-axes A along, B across): the straight chord
//     |s| ≤ A·√(1 − (v/B)²), v = r_k − r_c (curvature error below
//     A²/(2r) = 6 nm at A = 25 µm, r = 55 mm);
//   defocused (disc of radius R): exact, |s| ≤ r_k·2·asin(√((R² − v²) /
//     (4·r_k·r_c)));
//   scratch (strip of length L, width w at angle α): the roots of the
//     signed distance from the strip's centre line on the circle (found on
//     64 intervals and bisected), each with the straight chord of the strip
//     through it.
// Each crossing is [x_k + s_a, x_k + s_b].
//
// Construction O(cells + defects × tracks crossed). Immutable; safe to
// share between threads.
class DefectMap {
 public:
  // The defects within reach of arc lengths [from_m, to_m] of `cutting`'s
  // spiral (from_m may be negative: the inner neighbour before the
  // record), and their crossings in that interval. `numerical_aperture`
  // sets the defocused footprints.
  DefectMap(const DefectsConfig& config, double numerical_aperture,
            const CuttingTrajectory& cutting, double from_m, double to_m);

  // A map of the given defects, placed rather than drawn (tests and
  // checks), with their crossings in [from_m, to_m]. A defocused defect's
  // footprint_radius_m is taken as given.
  DefectMap(std::vector<Defect> defects, const CuttingTrajectory& cutting,
            double from_m, double to_m);

  [[nodiscard]] const std::vector<Defect>& Defects() const { return defects_; }
  // Every crossing that overlaps [from_m, to_m], by start.
  [[nodiscard]] const std::vector<DefectCrossing>& Crossings() const {
    return crossings_;
  }
  // The crossings that overlap [from_m, to_m], by start. O(log n + found).
  [[nodiscard]] std::vector<DefectCrossing> CrossingsIn(double from_m,
                                                        double to_m) const;

  // The cells the map drew: rings first_ring … last_ring.
  [[nodiscard]] std::int64_t FirstRing() const { return first_ring_; }
  [[nodiscard]] std::int64_t LastRing() const { return last_ring_; }

 private:
  void DrawRing(const DefectsConfig& config, std::int64_t ring);
  // Crosses every defect and orders the crossings.
  void CrossAll(const CuttingTrajectory& cutting, double from_m, double to_m);
  void Cross(const CuttingTrajectory& cutting, std::size_t defect,
             double from_m, double to_m);

  double numerical_aperture_ = 0.0;
  std::uint64_t key_ = 0;
  std::int64_t first_ring_ = 0;
  std::int64_t last_ring_ = -1;
  std::vector<Defect> defects_;
  std::vector<DefectCrossing> crossings_;
  // max over crossings 0 … i of end_m, for CrossingsIn.
  std::vector<double> reach_end_m_;
};

// The number of sectors of ring `ring`: ⌈2π·(ring + ½)·kDefectCellRadialM /
// kDefectCellArcM⌉, at least 1.
std::int64_t DefectSectorCount(std::int64_t ring);

}  // namespace ld_creator
