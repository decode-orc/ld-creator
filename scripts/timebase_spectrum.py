# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Spectrum of a capture's line-timing error: rotation harmonics, speed, jitter.

The time base of a capture before the player's time-base corrector, from the
0H series of `line_lock.py` (sync edge refined by the burst phase). The
error e(t) = 0H − n·H is decomposed by least squares into:

- a quadratic in time: the constant, the line-period offset (spindle speed
  and the capture clock together, which one excerpt cannot separate) and a
  slow speed drift;
- the rotation rate f_rot and its harmonics k·f_rot, k = 1..K (default 10), each as a
  peak-to-peak magnitude. f_rot is the strongest line of the error's
  spectrum in 5–35 Hz, refined on the line times (they have gaps at every
  vertical interval). CAV turns at one frame per revolution (29.97 Hz);
  CLV at v/(2πr);
- the residual: its rms, and its rms in bands up to half the line rate
  (0.5–30 Hz is the spindle's speed variation below the rotation rate;
  above it, servo residuals and the measurement's jitter), from the residual interpolated across the gaps onto the
  line grid.

The IEC 60857 §4.19.1 check of `playback-mechanics.md` is applied to the
harmonics: each is weighted by W(f) = 1 up to the corner f_c and (f_c/f)²
above it, and the weighted sum is compared with the limit L. L and f_c are
interpolated linearly in radius between 55 and 145 mm and held beyond them
(CAV: L 10 → 4 µs, f_c 30 Hz; CLV: L 10 µs, f_c 30 → 10 Hz). With
`--standard pal` the timing is PAL's (`line_lock.py --standard pal`, 64 µs
lines, CAV at 25 Hz) and the check is IEC 60856 §4.19.1's (CAV: L 12 →
4.6 µs, f_c 25 Hz; CLV: L 12 µs, f_c 25 → 9 Hz), with the residual's top
band ending at half PAL's line rate. The
fundamental's magnitude is also given as the eccentricity that would make
it, e = r·sin(π f_rot · TBE_pp), from TBE_pp = 2r·arcsin(e/r)/v with
v = 2π f_rot r.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/timebase_spectrum.py \\
        <label>=<excerpt.s16>[@<radius mm>[,clv]] ... [--harmonics 5] [--json out.json] \\
        [--standard pal]

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from dataclasses import asdict, dataclass, field
from pathlib import Path

import numpy as np
from scipy import optimize

LINE_S = 1001 / 30000 / 525
ROTATION_SEARCH_HZ = (5.0, 35.0)
SEARCH_STEP_HZ = 0.05
HARMONICS = 10
JITTER_BANDS_HZ = ((0.5, 30), (30, 100), (100, 300), (300, 1000), (1000, 3000), (3000, 7867))
# IEC 60857 §4.19.1: (limit µs at 55 mm, at 145 mm, corner Hz at 55 mm, at 145 mm).
LIMITS = {"cav": (10.0, 4.0, 30.0, 30.0), "clv": (10.0, 10.0, 30.0, 10.0)}
INNER_MM, OUTER_MM = 55.0, 145.0

# PAL (IEC 60856): 64 µs lines; the residual's top band ends at fH/2.
PAL_LINE_S = 64e-6
PAL_JITTER_BANDS_HZ = JITTER_BANDS_HZ[:-1] + ((3000, 7812.5),)
# IEC 60856 §4.19.1: CAV 12 µs p-p at 55 mm and 4.6 µs at 145 mm, both
# above 25 Hz at 12 dB/octave; CLV 12 µs at 55 mm (25 Hz) and at 145 mm (9 Hz).
PAL_LIMITS = {"cav": (12.0, 4.6, 25.0, 25.0), "clv": (12.0, 12.0, 25.0, 9.0)}
STANDARD_TABLES = {"ntsc": (LINE_S, JITTER_BANDS_HZ, LIMITS),
                   "pal": (PAL_LINE_S, PAL_JITTER_BANDS_HZ, PAL_LIMITS)}


@dataclass
class TimebaseSpectrum:
    lines: int
    span_s: float
    rotation_hz: float
    harmonics_us_pp: list
    period_offset_ppm: float
    drift_ppm_per_s: float
    residual_ns_rms: float
    residual_bands_ns_rms: dict = field(default_factory=dict)
    total_us_pp: float = 0.0


def _design(times, f_rot, harmonics):
    t = times - times.mean()
    cols = [np.ones_like(t), t, t * t]
    for k in range(1, harmonics + 1):
        w = 2 * math.pi * k * f_rot * times
        cols += [np.cos(w), np.sin(w)]
    return np.column_stack(cols), t


def _residual_power(times, error, f_rot, harmonics):
    x, _ = _design(times, f_rot, harmonics)
    coef, *_ = np.linalg.lstsq(x, error, rcond=None)
    r = error - x @ coef
    return float(r @ r)


def find_rotation(times: np.ndarray, error: np.ndarray, search=ROTATION_SEARCH_HZ,
                  step=SEARCH_STEP_HZ, harmonics: int = HARMONICS) -> float:
    """The strongest line of the error in `search`, after a quadratic is
    removed; then refined by minimising the residual of the whole fit
    (quadratic and harmonics), which the other harmonics' leakage into the
    periodogram would bias."""
    e = error - np.polyval(np.polyfit(times, error, 2), times)
    grid = np.arange(search[0], search[1], step)
    power = [abs(np.sum(e * np.exp(-2j * math.pi * f * times))) for f in grid]
    guess = float(grid[int(np.argmax(power))])
    best = optimize.minimize_scalar(lambda f: _residual_power(times, error, f, harmonics),
                                    bounds=(guess - step, guess + step),
                                    method="bounded", options={"xatol": 1e-7})
    return float(best.x)


def analyse(numbers: np.ndarray, times: np.ndarray, rotation_hz: float | None = None,
            harmonics: int = HARMONICS, line_s: float = LINE_S,
            bands=JITTER_BANDS_HZ) -> TimebaseSpectrum:
    error = times - numbers * line_s
    f_rot = rotation_hz if rotation_hz else find_rotation(times, error, harmonics=harmonics)
    x, t = _design(times, f_rot, harmonics)
    coef, *_ = np.linalg.lstsq(x, error, rcond=None)
    residual = error - x @ coef
    pp = [2 * math.hypot(coef[3 + 2 * k], coef[4 + 2 * k]) * 1e6 for k in range(harmonics)]

    # Residual on the whole line grid (linear across the gaps), for its bands.
    grid = np.arange(numbers[0], numbers[-1] + 1)
    r = np.interp(grid, numbers, residual)
    spec = np.fft.rfft(r - r.mean())
    freq = np.fft.rfftfreq(grid.size, line_s)
    power = np.abs(spec) ** 2 * 2 / grid.size ** 2      # one-sided, sums to the variance
    bands = {f"{lo}-{hi} Hz": float(np.sqrt(np.sum(power[(freq >= lo) & (freq < hi)])) * 1e9)
             for lo, hi in bands}
    return TimebaseSpectrum(
        lines=int(numbers.size), span_s=float(times[-1] - times[0]), rotation_hz=f_rot,
        harmonics_us_pp=pp, period_offset_ppm=float(coef[1] * 1e6),
        drift_ppm_per_s=float(2 * coef[2] * 1e6),
        residual_ns_rms=float(np.std(residual) * 1e9), residual_bands_ns_rms=bands)


def limit_and_corner(radius_mm: float, fmt: str = "cav", limits=LIMITS) -> tuple[float, float]:
    """§4.19.1 limit (µs p-p) and corner (Hz) at a radius."""
    l_in, l_out, c_in, c_out = limits[fmt]
    q = min(max((radius_mm - INNER_MM) / (OUTER_MM - INNER_MM), 0.0), 1.0)
    return l_in + q * (l_out - l_in), c_in + q * (c_out - c_in)


def weight(frequency_hz: float, corner_hz: float) -> float:
    return 1.0 if frequency_hz <= corner_hz else (corner_hz / frequency_hz) ** 2


def weighted_total(spectrum: TimebaseSpectrum, radius_mm: float, fmt: str = "cav",
                   limits=LIMITS) -> float:
    _, corner = limit_and_corner(radius_mm, fmt, limits)
    return sum(pp * weight((k + 1) * spectrum.rotation_hz, corner)
               for k, pp in enumerate(spectrum.harmonics_us_pp))


def eccentricity_um(tbe_pp_us: float, rotation_hz: float, radius_mm: float) -> float:
    """e from TBE_pp = 2r·arcsin(e/r)/v, v = 2π f r: e = r·sin(π f TBE_pp)."""
    return radius_mm * 1e3 * math.sin(math.pi * rotation_hz * tbe_pp_us * 1e-6)


def tbe_pp_us(eccentricity: float, rotation_hz: float, radius_mm: float) -> float:
    return math.asin(eccentricity / (radius_mm * 1e3)) / (math.pi * rotation_hz) * 1e6


def measure(path: Path, standard: str = "ntsc"):
    import line_lock as ll
    rf = np.memmap(path, dtype="<i2", mode="r")
    return ll.line_timing(rf, ll.STANDARDS[standard])


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("sources", nargs="+", metavar="LABEL=FILE[@RADIUS[,clv]]")
    parser.add_argument("--harmonics", type=int, default=HARMONICS)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--standard", choices=sorted(STANDARD_TABLES), default="ntsc")
    args = parser.parse_args(argv)
    line_s, bands, limits = STANDARD_TABLES[args.standard]
    out = {}
    print("| Excerpt | Radius | f_rot (Hz) | Harmonics 1–K (µs p-p) | Eccentricity (µm) | "
          "Weighted / limit (µs) | Period offset (ppm) | Drift (ppm/s) | Residual (ns rms) | "
          "Residual by band (ns rms) |")
    print("|---|---|---|---|---|---|---|---|---|---|")
    for item in args.sources:
        label, _, rest = item.partition("=")
        path, _, where = rest.partition("@")
        radius, _, fmt = where.partition(",")
        fmt = fmt or "cav"
        numbers, times = measure(Path(path), args.standard)
        s = analyse(numbers, times, harmonics=args.harmonics, line_s=line_s, bands=bands)
        row = asdict(s)
        if radius:
            r = float(radius)
            limit, _ = limit_and_corner(r, fmt, limits)
            s.total_us_pp = weighted_total(s, r, fmt, limits)
            row.update(radius_mm=r, format=fmt, limit_us=limit, total_us_pp=s.total_us_pp,
                       eccentricity_um=eccentricity_um(s.harmonics_us_pp[0], s.rotation_hz, r))
        out[label] = row
        print(f"| {label} | {radius or '—'} mm | {s.rotation_hz:.3f} | "
              f"{' / '.join(f'{v:.3f}' for v in s.harmonics_us_pp)} | "
              f"{row.get('eccentricity_um', float('nan')):.1f} | "
              f"{s.total_us_pp:.2f} / {row.get('limit_us', float('nan')):.2f} | "
              f"{s.period_offset_ppm:+.1f} | {s.drift_ppm_per_s:+.2f} | {s.residual_ns_rms:.2f} | "
              f"{', '.join(f'{v:.2f}' for v in s.residual_bands_ns_rms.values())} |", flush=True)
    if args.json:
        args.json.write_text(json.dumps(out, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
