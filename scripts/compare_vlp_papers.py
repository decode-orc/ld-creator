# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Compare the readout and noise models with the Philips video-disc papers.

The papers are in the specification submodule (docs/laserdisc) and are
described in docs-tech/user/disc-model/secondary-sources.md:

- Hopkins, JOSA 69 (1979) 4: Fig. 13 (signal against tracking error) and
  Fig. 14 (intermodulation against the pit duty cycle);
- Bögels, IEEE Trans. CE-22 (1976): Fig. 12 (measured modulation transfer
  at three diameters), Fig. 14 (measured signal and disc noise spectra in
  30 kHz) and Fig. 17 (measured crosstalk against pitch and defocus);
- Bouwhuis & Braat, Appl. Opt. 17 (1978) 1993: Fig. 3, calculated curve B,
  which their measurement "virtually" coincides with;
- Jacobs, Appl. Opt. 17 (1978) 2001, and Bögels: the intermodulation a
  duty cycle away from one half causes.

It then tests an account of the video replica (outliers register P8) that
Velzel (Appl. Opt. 17 (1978) 2029) and Bouwhuis & Braat give as recording
practice: a pit length bias that offsets the replica. The measured replica
gains are the 0.1–0.5 MHz values of baseband_replica.py on real captures
(docs-tech/user/ntsc-round-trip-metrics.md, Task 4.2).

The figures' points were read by eye from the scans, to about ±0.5 dB,
±0.01 in a transfer and ±0.005 in a normalised signal. The phase-pit readout
here is written independently of ld-creator and of
rf_analysis.phase_pit_train, against which it is checked: it also takes any
duty cycle, focus error, and tracks of different pit frequency, which do not
interfere at the followed track's frequency (the case Hopkins treats).

    nix develop "git+file://$PWD" --command python3 -E -B scripts/compare_vlp_papers.py
"""

from __future__ import annotations

import os

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")  # the pool is the parallelism

import math
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy import interpolate

import rf_analysis as ra

NA = 0.40
RIM_SIGMA = -math.log(0.23)
WAVELENGTH_M = 632.8e-9
NTSC_REV_HZ = 30000 / 1001
BOGELS_REV_HZ = 30.0  # the paper is written for 1800 r.p.m.
CARRIER_HZ = 8.1e6  # blanking
WALL_RUN_M = 103.74e-9  # 45° walls at the depth λ/(4n)

# Hopkins Fig. 13: (tracking error µm, signal over the on-track signal).
HOPKINS_13 = {
    1.46: [(0.8, 0.105), (0.9, 0.05), (1.04, 0.0), (1.2, -0.011), (1.42, 0.0), (1.67, 0.001)],
    2.5: [(0.85, 0.10), (1.0, 0.033), (1.15, 0.0), (1.28, -0.0045), (1.5, 0.0), (1.67, 0.0005)],
}
# Hopkins Fig. 14, curve A: (duty cycle, ratio of f0 ± f1 to the carrier).
HOPKINS_14 = [(0.35, -0.028), (0.38, 0.0), (0.40, 0.02), (0.45, 0.065), (0.50, 0.115),
              (0.55, 0.165), (0.60, 0.235), (0.62, 0.285)]
# Bögels Fig. 12: diameter mm -> (MHz, relative modulation).
BOGELS_12 = {
    290: [(2, .91), (4, .82), (6, .735), (8, .65), (10, .575), (13.2, .46), (16, .36),
          (18, .285), (20, .215)],
    200: [(2, .855), (4, .725), (6, .605), (8, .495), (10, .395), (13.2, .255), (16, .155),
          (18, .10)],
    110: [(2, .775), (4, .555), (6, .37), (8, .205), (10, .09)],
}
# Bögels Fig. 14: diameter mm -> (MHz, disc noise in 30 kHz re the low-frequency signal, dB).
BOGELS_14 = {
    110: [(2, -56), (4, -58.5), (5.3, -60.5), (6.8, -63), (8.6, -66), (9.5, -69),
          (10.8, -73.5), (12, -79)],
    290: [(2, -65), (4, -65), (5.3, -65), (6.8, -65), (8.6, -66), (10, -67), (12, -68)],
}
BOGELS_14_SIGNAL_8M6 = {110: -12.5, 290: -1.0}
# Bögels Fig. 17: defocus µm -> crosstalk dB at each pitch.
PITCHES_UM = (1.5, 1.6, 1.667, 1.8, 1.9)
BOGELS_17 = {0: (-35.6, -37.7, -39.4, -43.1, -45.4), 1: (-32.6, -34.6, -36.3, -40.6, -43.5),
             2: (-29.0, -31.2, -33.1, -38.0, -41.3), 3: (None, -28.4, -30.2, -35.7, -39.7)}
# Bouwhuis & Braat Fig. 3, curve B: (fraction of the cut-off, transfer).
BOUWHUIS_BRAAT_3 = [(.1, .885), (.2, .775), (.3, .66), (.4, .505), (.5, .355), (.6, .235),
                    (.7, .13), (.8, .055), (.9, .012)]
# Replica gain of captures: (radius mm, dB re carrier per MHz, sign re the
# unbiased model's), for the discs with a coherence γ² of 0.05 or more at
# three radii and a phase within 30° of 0 or 180°.
REPLICA = {
    "GGV1069, LD-V4300D 2019": [(55.5, -32.2, 1), (60, -29.1, 1), (65, -29.1, 1), (70, -29.4, 1),
                                (75, -30.0, 1), (80, -30.3, 1), (85, -29.9, 1), (90, -31.5, 1),
                                (96.2, -32.9, 1)],
    "GGV1069, LD-V4400": [(60, -29.9, 1), (65, -29.4, 1), (70, -30.2, 1), (75, -30.9, 1),
                          (80, -31.2, 1), (85, -31.0, 1), (90, -32.5, 1), (96.2, -33.2, 1)],
    "GGV1069, CLD-V2800": [(55.5, -26.2, 1), (60, -28.3, 1), (65, -29.9, 1), (70, -30.4, 1),
                           (75, -30.7, 1), (80, -31.1, 1), (85, -30.1, 1), (90, -31.7, 1),
                           (96.2, -32.5, 1)],
    "Dragon's Lair DS1": [(56.3, -28.3, 1), (81.2, -30.5, 1), (107.4, -35.6, 1)],
    "Computer Graphics Special": [(56.8, -24.0, -1), (96.3, -29.3, -1), (136.1, -40.3, -1)],
}
BIAS_GRID_NM = np.linspace(-300, 0, 7)
RADIUS_GRID_MM = np.array([55, 62, 70, 80, 92, 108, 125, 145.0])


def db(ratio: float) -> float:
    return 20 * math.log10(max(abs(ratio), 1e-9))


class PhasePits:
    """Phase-pit readout of straight tracks, each (offset m, cycles/m, duty)."""

    def __init__(self, width_m, wall_run_m=0.0, na=NA, sigma=RIM_SIGMA, wavelength=WAVELENGTH_M,
                 focus_waves=0.0):
        self.unit = na / wavelength
        self.sigma, self.focus = sigma, focus_waves
        self.width, self.run = width_m, wall_run_m
        self.contrast = np.expm1(1j * math.pi)
        self.gn, self.gw = np.polynomial.legendre.leggauss(40)
        self.tn, self.tw = np.polynomial.legendre.leggauss(12)

    def incident(self, r2):
        return np.exp(-self.sigma * r2 / 2 + 2j * np.pi * self.focus * r2)

    def cross_track(self, g):
        """Transform of the cross-track contrast: a floor and two linear walls."""
        eta = g * self.unit
        floor = self.width - self.run
        q = floor * np.sinc(eta * floor) + 0j
        if self.run:
            depth = 0.5 * (self.tn + 1)
            y = 0.5 * floor + self.run * (1 - depth)
            contrast = np.expm1(1j * math.pi * depth) / self.contrast
            q = q + self.run * np.sum(
                self.tw * contrast * np.cos(2 * np.pi * eta[..., None] * y), -1)
        return q * self.unit

    def diffracted(self, x, y, f, offsets, weights):
        d = x - f
        half = np.sqrt(np.clip(1 - d * d, 0, None))
        t = half[:, None] * self.gn
        g = y[:, None] - t
        amplitude = self.gw * self.incident(d[:, None] ** 2 + t * t) * self.cross_track(g)
        total = sum(w * np.sum(amplitude * np.exp(-2j * np.pi * g * self.unit * o), 1)
                    for o, w in zip(offsets, weights))
        return np.where(np.abs(d) < 1, total * half, 0)

    def pupil(self, breaks):
        x, wx = [], []
        for a, b in zip(breaks[:-1], breaks[1:]):
            if b - a > 1e-12:
                t = 0.5 * np.pi * (self.tn + 1)
                x.append(a + (b - a) * 0.5 * (1 - np.cos(t)))
                wx.append(self.tw * 0.25 * np.pi * (b - a) * np.sin(t))
        x, wx = np.concatenate(x), np.concatenate(wx)
        h = np.sqrt(1 - x * x)
        return (np.repeat(x, len(self.gn)), (h[:, None] * self.gn).ravel(),
                (wx[:, None] * h[:, None] * self.gw).ravel())

    def read(self, tracks, index=0):
        """Mean, fundamental and second-harmonic coefficients at a track's frequency.

        The other tracks have other pit frequencies, so only their mean
        reflectance adds to this one's field.
        """
        offset, cycles, duty = tracks[index]
        nu = cycles / self.unit
        top = math.ceil(2 / nu) - 1
        orders = range(-top, top + 1)
        x, y, w = self.pupil(sorted({-1.0, 1.0} | {b for m in orders
                                                   for b in (m * nu - 1, m * nu + 1)
                                                   if -1 < b < 1}))
        land = self.incident(x * x + y * y)
        field = np.array([
            land + self.contrast * self.diffracted(x, y, 0.0, [t[0] for t in tracks],
                                                   [t[2] for t in tracks]) if m == 0 else
            self.contrast * duty * np.sinc(m * duty)
            * self.diffracted(x, y, m * nu, [offset], [1.0]) for m in orders])
        power = np.sum(w * np.abs(land) ** 2)
        out = [np.sum(w * np.sum(field[k:] * np.conj(field[:len(field) - k]), 0)) / power
               for k in range(min(3, len(field)))]
        return np.array(out + [0.0] * (3 - len(out)))


def speed(radius_mm, rev_hz=NTSC_REV_HZ):
    return 2 * math.pi * radius_mm * 1e-3 * rev_hz


def self_check():
    own = PhasePits(0.6e-6).read([(0.0, 802e3, 0.5)])
    harmonics, mean = ra.phase_pit_train(802e3, 0.6e-6)[:2]
    worst = max(abs(own[0] - mean), abs(abs(own[1]) - abs(harmonics[1])))
    assert worst < 1e-6, worst
    return [f"Self-check against rf_analysis.phase_pit_train: {worst:.1e}"]


def hopkins():
    lines = ["Hopkins Fig. 13, signal against tracking error (NA 0.45, 1.67 µm; the pit period "
             "is not stated, so it is fitted):"]
    for sigma, points in HOPKINS_13.items():
        optics = PhasePits(0.5e-6, 0.05e-6, 0.45, sigma, 0.63e-6)
        best = None
        for period in np.arange(0.9, 1.61, 0.1):
            def signal(v):
                return optics.read([(v * 1e-6 + k * 1.67e-6, 1e6 / period, 0.5)
                                    for k in (0, -1, 1, -2, 2)])[1]
            centre = signal(0.0)
            rms = math.sqrt(np.mean([((signal(v) / centre).real - b) ** 2 for v, b in points]))
            best = min(best or (rms, period), (rms, period))
        lines.append(f"  sigma {sigma}: rms {best[0]:.4f} of the on-track signal, "
                     f"period {best[1]:.1f} µm")
    optics = PhasePits(0.5e-6, 0.0, 0.45, 1.46, 0.63e-6)

    def fundamental(duty):
        return optics.read([(k * 1.67e-6, 1 / 1.5e-6, duty) for k in (0, -1, 1, -2, 2)])[1]

    lines.append("Hopkins Fig. 14, f0 ± f1 against duty cycle (1.5 µm period, M = 0.2): "
                 "duty model (book)")
    row = []
    for duty, book in HOPKINS_14:
        slope = (fundamental(duty + 1e-3) - fundamental(duty - 1e-3)) / 2e-3
        row.append(f"{duty:.2f} {(0.2 * duty / 2 * slope / -fundamental(duty)).real:+.3f} "
                   f"({book:+.3f})")
    return lines + ["  " + "; ".join(row)]


def transfer(width_um):
    """The signal's roll-off against Bögels Fig. 12 and Bouwhuis & Braat Fig. 3."""
    cutoff = 2 * NA / WAVELENGTH_M
    if width_um == 0:
        name, curve = "linear H", ra.readout_transfer_spatial
    else:
        optics = PhasePits(width_um * 1e-6)
        grid = np.linspace(0.05, 0.98, 32) * cutoff
        values = [abs(optics.read([(0.0, f, 0.5)])[1]) for f in grid]
        # Towards zero frequency the roll-off is linear: extrapolate the first two points.
        zero = values[0] - (values[1] - values[0]) * grid[0] / (grid[1] - grid[0])
        table = interpolate.interp1d(np.concatenate([[0], grid]), np.array([zero, *values]) / zero)
        name, curve = f"{width_um} µm pits", lambda f: float(table(f))
    out = [f"  {name}:"]
    for diameter, points in BOGELS_12.items():
        error = [curve(f * 1e6 / speed(diameter / 2, BOGELS_REV_HZ)) - m for f, m in points]
        out.append(f"Bögels {diameter} mm mean {np.mean(error):+.3f}, "
                   f"worst {max(error, key=abs):+.3f};")
    error = [curve(x * cutoff) - m for x, m in BOUWHUIS_BRAAT_3]
    out.append(f"Bouwhuis & Braat mean {np.mean(error):+.3f}, "
               f"rms {math.sqrt(np.mean(np.square(error))):.3f}")
    return [" ".join(out)]


def noise():
    table = ra.RoughnessTable()
    lines = ["Bögels Fig. 14, disc noise re its level at 8.6 MHz, dB: MHz model (measured)"]
    model = {}
    for diameter, points in BOGELS_14.items():
        v = speed(diameter / 2, BOGELS_REV_HZ)
        level = {f: 10 * math.log10(float(table(f * 1e6 / v)) / v) for f, _ in points}
        model[diameter] = level
        measured = dict(points)
        lines.append(f"  {diameter} mm: " + "; ".join(
            f"{f} {level[f] - level[8.6]:+.1f} ({measured[f] - measured[8.6]:+.1f})"
            for f, _ in points))
    lines.append(f"  110 over 290 mm at 2 MHz: model {model[110][2] - model[290][2]:+.1f}, "
                 f"measured {BOGELS_14[110][0][1] - BOGELS_14[290][0][1]:+.1f} dB")

    def cnr(radius_mm, f, rev_hz):
        v = speed(radius_mm, rev_hz)
        return db(ra.readout_transfer_spatial(f / v)) - 10 * math.log10(float(table(f / v)) / v)

    measured = {d: BOGELS_14_SIGNAL_8M6[d] - dict(p)[8.6] for d, p in BOGELS_14.items()}
    lines.append(f"  Carrier over noise at 8.6 MHz: measured {measured[110]:.1f} dB (110 mm), "
                 f"{measured[290]:.1f} dB (290 mm), rise {measured[290] - measured[110]:.1f}; model's "
                 f"rise {cnr(145, 8.6e6, BOGELS_REV_HZ) - cnr(55, 8.6e6, BOGELS_REV_HZ):.1f} dB")
    lines.append(f"  At 8.1 MHz, 55.5 to 96.2 mm: model's rise "
                 f"{cnr(96.2, CARRIER_HZ, NTSC_REV_HZ) - cnr(55.5, CARRIER_HZ, NTSC_REV_HZ):.1f} dB, "
                 "GGV1069 6.5 dB")
    return lines


def crosstalk(width_um):
    """One neighbour's fundamental re the followed track's at the blanking carrier."""
    lines = []
    for radius in (55, 145):
        nu = CARRIER_HZ / speed(radius)

        def level(optics, pitch_um, offset_um=0.0):
            tracks = [((k * pitch_um - offset_um) * 1e-6, nu, 0.5) for k in (0, 1, -1, 2, -2)]
            return db(abs(optics.read(tracks, 1)[1] / optics.read(tracks, 0)[1]))

        for defocus in BOGELS_17:
            optics = PhasePits(width_um * 1e-6,
                               focus_waves=defocus * 1e-6 * NA ** 2 / 2 / WAVELENGTH_M)
            lines.append(f"  {width_um} µm, {radius} mm, defocus {defocus} µm: "
                         + " ".join(f"{level(optics, p):6.1f}" for p in PITCHES_UM))
        optics = PhasePits(width_um * 1e-6)
        lines.append(f"  {width_um} µm, {radius} mm, 1.667 µm, tracking offset 0/0.1/0.2/0.3 µm: "
                     + " ".join(f"{level(optics, 1.667, o):6.1f}" for o in (0, .1, .2, .3)))
    return lines


def replica_gain(width_um):
    """Signed replica gain, per MHz over the carrier, on the radius and bias grids."""
    optics = PhasePits(width_um * 1e-6, WALL_RUN_M)
    gain = np.empty((len(RADIUS_GRID_MM), len(BIAS_GRID_NM)))
    for i, radius in enumerate(RADIUS_GRID_MM):
        v = speed(radius)
        for j, bias in enumerate(BIAS_GRID_NM):
            low, mid, high = (optics.read([(0.0, f / v, 0.5 + bias * 1e-9 * f / v)])
                              for f in (CARRIER_HZ - 4e5, CARRIER_HZ, CARRIER_HZ + 4e5))
            gain[i, j] = -(high[0] - low[0]).real / 0.8 / (2 * abs(mid[1]))
    return interpolate.RectBivariateSpline(RADIUS_GRID_MM, BIAS_GRID_NM, gain, kx=3, ky=3)


def replica(width_um):
    gain = replica_gain(width_um)
    biases = np.arange(-300, 1, 2.0)
    lines = []
    for disc, points in REPLICA.items():
        radius = np.array([p[0] for p in points])
        measured = np.array([p[2] * 10 ** (p[1] / 20) for p in points])
        model = gain(radius, biases)
        error = np.sqrt(np.mean((model / measured[:, None] - 1) ** 2, 0))
        best = int(np.argmin(error))
        fitted = model[:, best]
        agree = np.sign(fitted) == np.sign(measured)
        level = 20 * np.log10(np.abs(fitted / measured))
        unbiased = 20 * np.log10(np.abs(model[:, -1] / measured))
        duty = [0.5 + biases[best] * 1e-9 * CARRIER_HZ / speed(r) for r in (radius[0], radius[-1])]
        lines.append(f"  {width_um} µm, {disc}: bias {biases[best]:+.0f} nm, duty "
                     f"{duty[0]:.2f}–{duty[1]:.2f}, sign right at {agree.sum()} of {len(agree)}, "
                     f"level rms {math.sqrt(np.mean(level ** 2)):.1f} dB "
                     f"(no bias {math.sqrt(np.mean(unbiased ** 2)):.1f})")
    return lines


def duty_products():
    def product(ratio_db, duty):
        return ratio_db + db(math.cos(math.pi * duty))

    lines = ["Duty cycle, f0 ± fa = subcarrier over carrier × |cos πD|, at D = 0.6: "
             f"-14 dB subcarrier {product(-14, 0.6):.1f} (Jacobs -24); "
             f"-26 dB audio {product(-26, 0.6):.1f} (Bögels -36); "
             f"-16 dB chroma {product(-16, 0.6):.1f} (Bögels -26)"]
    offset = [math.asin(10 ** ((x + 14) / 20)) / math.pi for x in (-27, -30)]
    return lines + [f"  Jacobs's masters, -27 dB inner and -30 dB outer: |D - 0.5| = "
                    f"{offset[0]:.3f} and {offset[1]:.3f}"]


def main() -> None:
    with ProcessPoolExecutor(max_workers=4) as pool:  # memory-bandwidth bound beyond that
        jobs = [(None, pool.submit(self_check)), (None, pool.submit(hopkins))]
        jobs.append((None, pool.submit(duty_products)))
        jobs.append((None, pool.submit(noise)))
        for i, width in enumerate((0, 0.4, 0.5, 0.6)):
            jobs.append(("Signal roll-off, model minus paper (relative modulation):" if i == 0
                         else None, pool.submit(transfer, width)))
        measured = "; ".join(f"{d} µm: " + " ".join("—" if x is None else str(x) for x in row)
                             for d, row in BOGELS_17.items())
        for i, width in enumerate((0.4, 0.5, 0.6, 0.8)):
            jobs.append((f"Crosstalk per neighbour, dB, at pitches {PITCHES_UM} µm\n"
                         f"  Bögels Fig. 17 by defocus: {measured}" if i == 0 else None,
                         pool.submit(crosstalk, width)))
        for i, width in enumerate((0.4, 0.5, 0.6)):
            jobs.append(("Video replica with a constant pit length bias, fitted per disc:"
                         if i == 0 else None, pool.submit(replica, width)))
        for heading, job in jobs:
            if heading:
                print(heading)
            print("\n".join(job.result()), flush=True)


if __name__ == "__main__":
    main()
