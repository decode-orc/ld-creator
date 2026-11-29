# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Analogue audio subcarrier and EFM levels, and audio products, in raw RF.

Audio and EFM plan Task 8.3. Measures the same quantities the same way on
any NTSC RF at 40 MSPS (ld-creator's `.s16`, or a DomesdayDuplicator capture
cut with ld-cut), so that the model's RF is the prediction for a capture:

- **Carrier**: the RF's envelope at blanking (8.2–9.0 µs after 0H, after
  the burst), demodulated and line-locked as `vits_measure.py rf` does
  (4–18.5 MHz band). It is the carrier's amplitude A_c at 8.1 MHz through
  the readout and the player and capture chain.
- **Subcarriers I and II** (146.25 fH and 178.75 fH, IEC 60857 §8): the RF's
  power within ±150 kHz of each (the §8.1 peak deviation), less the
  background density of the gap between them (2.45–2.66 MHz) over the same
  width, as an amplitude √(2P) relative to A_c. FM keeps a carrier's power
  whatever its modulation, so the audio content does not matter.
- **EFM**: the mean density over 400–500 kHz times 30 kHz (Amendment 2
  Figure 25's resolution bandwidth), relative to A_c²/2.
- **Background** near the subcarriers: the gap's density in 30 kHz,
  relative to A_c²/2.
- **Products** 2f_I − f_II (1.789 MHz) and 2f_II − f_I (3.324 MHz), the two
  third-order products of the subcarriers that do not move with the video
  carrier (S6 note, "Lines"): the power within ±5 kHz less the density
  10–40 kHz either side, relative to A_c²/2. Their lines are narrow only
  while the audio is quiet; a product not above its background is reported
  as an upper bound, the background over the same 10 kHz.

Every level is of the RF as read, so it carries the transfer of the readout
and the player at the subcarrier against the carrier. The model's RF,
measured here, predicts that transfer for the IEC reference chain.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/audio_efm_levels.py \\
        <label>=<file.s16> [<label>=<file.s16> ...] [--json out.json]

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np
from scipy import signal

import reference_demod as rd
import vits_measure as vm

FH_HZ = 4.5e6 / 286
SUBCARRIERS_HZ = {"I": 146.25 * FH_HZ, "II": 178.75 * FH_HZ}  # IEC 60857 §8
PEAK_DEVIATION_HZ = 150e3  # IEC 60857 §8.1: every peak below ±150 kHz
GAP_HZ = (2.45e6, 2.66e6)  # between the subcarriers' ±150 kHz bands
EFM_BAND_HZ = (400e3, 500e3)  # Amendment 2 Figure 25
RBW_HZ = 30e3  # Figure 25's resolution bandwidth
PRODUCTS = {"2f_I − f_II": 2 * SUBCARRIERS_HZ["I"] - SUBCARRIERS_HZ["II"],
            "2f_II − f_I": 2 * SUBCARRIERS_HZ["II"] - SUBCARRIERS_HZ["I"]}
LINE_HALF_HZ = 5e3
FLANK_HZ = (10e3, 40e3)
SEGMENT = 1 << 16  # Welch segments: 610 Hz bins at 40 MSPS
BLANKING_US = (8.2, 9.0)
MAX_SAMPLES = 40 * 1_334_667  # 40 frames


def carrier_amplitude(x: np.ndarray) -> tuple[float, int]:
    """Mean envelope at blanking over every line-locked line, and the count."""
    values = []
    start = 0
    us = rd.RF_RATE_HZ * 1e-6
    while start + 2 * vm.PAD < x.size:
        stop = min(start + vm.BLOCK, x.size)
        block = x[start:stop]
        video, env = vm.demodulate_block(block, vm.RF_BAND_HZ, False)
        edges = vm.sync_edges(video)
        lo, hi = (vm.PAD if start else 0), video.size - vm.PAD
        for i, h in enumerate(edges):
            if not lo <= h < hi or h + vm.LINE_RF + 50 > video.size:
                continue
            if vm.local_timebase(edges, i) is None:
                continue
            values.append(env[int(h + BLANKING_US[0] * us):int(h + BLANKING_US[1] * us)].mean())
        if stop == x.size:
            break
        start = stop - 2 * vm.PAD
    return float(np.mean(values)), len(values)


def measure(x: np.ndarray) -> dict:
    a_c, lines = carrier_amplitude(x)
    carrier_power = a_c * a_c / 2
    f, p = signal.welch(x - x.mean(), rd.RF_RATE_HZ, nperseg=SEGMENT)
    df = f[1] - f[0]

    def density(lo, hi):
        sel = (f >= lo) & (f < hi)
        return float(p[sel].mean())

    def power(lo, hi):
        sel = (f >= lo) & (f < hi)
        return float(p[sel].sum() * df)

    gap = density(*GAP_HZ)
    out = {"carrier_amplitude": a_c, "lines": lines,
           "background_db": 10 * math.log10(gap * RBW_HZ / carrier_power),
           "efm_db": 10 * math.log10(density(*EFM_BAND_HZ) * RBW_HZ / carrier_power)}
    for name, fa in SUBCARRIERS_HZ.items():
        total = power(fa - PEAK_DEVIATION_HZ, fa + PEAK_DEVIATION_HZ)
        net = total - gap * 2 * PEAK_DEVIATION_HZ
        out[f"subcarrier_{name}_db"] = 10 * math.log10(net / carrier_power)
    products = {}
    for name, fp in PRODUCTS.items():
        line = power(fp - LINE_HALF_HZ, fp + LINE_HALF_HZ)
        flank = 0.5 * (density(fp - FLANK_HZ[1], fp - FLANK_HZ[0])
                       + density(fp + FLANK_HZ[0], fp + FLANK_HZ[1]))
        floor = flank * 2 * LINE_HALF_HZ
        excess = line - floor
        # A line is taken as present when it is at least 3 dB above its
        # background over the same 10 kHz.
        if excess > floor:
            products[name] = {"db": 10 * math.log10(excess / carrier_power), "bound": False}
        else:
            products[name] = {"db": 10 * math.log10(floor / carrier_power), "bound": True}
    out["products"] = products
    return out


def table(results: dict) -> list:
    labels = list(results)
    rows = [("Carrier envelope at blanking (codes)",
             lambda r: f"{r['carrier_amplitude']:.0f} ({r['lines']} lines)"),
            ("Subcarrier I re carrier", lambda r: f"{r['subcarrier_I_db']:+.2f} dB"),
            ("Subcarrier II re carrier", lambda r: f"{r['subcarrier_II_db']:+.2f} dB"),
            ("EFM, 400–500 kHz in 30 kHz, re carrier", lambda r: f"{r['efm_db']:+.2f} dB"),
            ("Background 2.45–2.66 MHz in 30 kHz, re carrier",
             lambda r: f"{r['background_db']:+.2f} dB")]
    rows += [(f"Product {name} re carrier",
              lambda r, n=name: ("< " if r["products"][n]["bound"] else "")
              + f"{r['products'][n]['db']:+.1f} dB") for name in PRODUCTS]
    out = ["| Quantity | " + " | ".join(labels) + " |",
           "|---|" + "---|" * len(labels)]
    out += [f"| {title} | " + " | ".join(fn(results[k]) for k in labels) + " |"
            for title, fn in rows]
    return out


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("sources", nargs="+", help="<label>=<file.s16>")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)
    results = {}
    for source in args.sources:
        label, _, path = source.partition("=")
        x = np.fromfile(path, dtype="<i2", count=MAX_SAMPLES).astype(np.float64)
        results[label] = measure(x)
    print("\n".join(table(results)))
    if args.json:
        args.json.write_text(json.dumps(results, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
