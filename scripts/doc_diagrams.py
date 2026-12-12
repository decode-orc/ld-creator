# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Draws the diagrams of the published site's Mastering Process pages.

The figures are SVG, written directly (no plotting library), so the output
is plain text that reviews well and does not change between runs. Curves
are computed from the stage notes' equations: the readout ones with the
independent functions in rf_analysis.py, the EFM filters with
audio_efm_derivations.py and the CX curve with cx_model.py.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/doc_diagrams.py
    nix develop "git+file://$PWD" --command python3 -E -B scripts/doc_diagrams.py --check

The first writes docs/mastering-process/images/*.svg; --check redraws them
in memory and fails if any committed figure differs or is missing.
"""

from __future__ import annotations

import argparse
import math
import sys
import warnings
from pathlib import Path

import numpy as np
from scipy import integrate, interpolate, special

sys.path.insert(0, str(Path(__file__).resolve().parent))
import audio_efm_derivations  # noqa: E402
import cx_model  # noqa: E402
import rf_analysis  # noqa: E402

OUTPUT_DIR = Path(__file__).resolve().parent.parent / "docs" / "mastering-process" / "images"

# Colours: readable on the white panel each figure draws, in either site theme.
INK = "#24292f"
MUTED = "#57606a"
GRID = "#d0d7de"
PANEL = "#ffffff"
BLUE = "#0969da"
ORANGE = "#bc4c00"
GREEN = "#1a7f37"
PURPLE = "#8250df"
RED = "#cf222e"
PIT = "#6e7781"
LAND = "#eaeef2"
SUBSTRATE = "#ddf4ff"
METAL = "#afb8c1"
RESIST = "#fff8c5"

FONT = "-apple-system, 'Segoe UI', Helvetica, Arial, sans-serif"


def f1(v: float) -> str:
    """A coordinate to 0.1 px, without a negative zero."""
    text = f"{v:.1f}"
    return "0.0" if text == "-0.0" else text


class Svg:
    def __init__(self, width: int, height: int, title: str):
        self.width, self.height = width, height
        self.parts = [
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            f'viewBox="0 0 {width} {height}" role="img" font-family="{FONT}" font-size="13">',
            f"<title>{title}</title>",
            f'<rect x="0.5" y="0.5" width="{width - 1}" height="{height - 1}" rx="6" '
            f'fill="{PANEL}" stroke="{GRID}"/>',
            "<defs>"
            f'<marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" '
            f'markerHeight="7" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" '
            f'fill="{INK}"/></marker>'
            '<radialGradient id="spot"><stop offset="0" stop-color="#cf222e" stop-opacity="0.85"/>'
            '<stop offset="0.45" stop-color="#cf222e" stop-opacity="0.45"/>'
            '<stop offset="1" stop-color="#cf222e" stop-opacity="0"/></radialGradient>'
            "</defs>",
        ]

    def add(self, element: str) -> None:
        self.parts.append(element)

    def line(self, x1, y1, x2, y2, stroke=INK, width=1.0, dash=None, arrow=False,
             arrow_start=False):
        extra = f' stroke-dasharray="{dash}"' if dash else ""
        if arrow:
            extra += ' marker-end="url(#arrow)"'
        if arrow_start:
            extra += ' marker-start="url(#arrow)"'
        self.add(f'<line x1="{f1(x1)}" y1="{f1(y1)}" x2="{f1(x2)}" y2="{f1(y2)}" '
                 f'stroke="{stroke}" stroke-width="{width}"{extra}/>')

    def polyline(self, xs, ys, stroke=BLUE, width=2.0, dash=None, fill="none"):
        points = " ".join(f"{f1(x)},{f1(y)}" for x, y in zip(xs, ys))
        extra = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<polyline points="{points}" fill="{fill}" stroke="{stroke}" '
                 f'stroke-width="{width}" stroke-linejoin="round"{extra}/>')

    def polygon(self, xs, ys, fill, stroke="none", opacity=1.0):
        points = " ".join(f"{f1(x)},{f1(y)}" for x, y in zip(xs, ys))
        self.add(f'<polygon points="{points}" fill="{fill}" stroke="{stroke}" '
                 f'fill-opacity="{opacity}"/>')

    def rect(self, x, y, w, h, fill, stroke="none", rx=0.0, opacity=1.0):
        self.add(f'<rect x="{f1(x)}" y="{f1(y)}" width="{f1(w)}" height="{f1(h)}" rx="{rx}" '
                 f'fill="{fill}" stroke="{stroke}" fill-opacity="{opacity}"/>')

    def circle(self, cx, cy, r, fill="none", stroke=INK, width=1.0, dash=None):
        extra = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<circle cx="{f1(cx)}" cy="{f1(cy)}" r="{f1(r)}" fill="{fill}" '
                 f'stroke="{stroke}" stroke-width="{width}"{extra}/>')

    def path(self, d, stroke=INK, width=1.0, fill="none", dash=None, arrow=False):
        extra = f' stroke-dasharray="{dash}"' if dash else ""
        if arrow:
            extra += ' marker-end="url(#arrow)"'
        self.add(f'<path d="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{width}"{extra}/>')

    def text(self, x, y, content, anchor="start", size=13, fill=INK, weight="normal",
             italic=False):
        style = ' font-style="italic"' if italic else ""
        content = content.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        self.add(f'<text x="{f1(x)}" y="{f1(y)}" text-anchor="{anchor}" font-size="{size}" '
                 f'fill="{fill}" font-weight="{weight}"{style}>{content}</text>')

    def write(self) -> str:
        return "\n".join(self.parts + ["</svg>"]) + "\n"


class Plot:
    """A rectangular plot area with linear or logarithmic x."""

    def __init__(self, svg: Svg, x0, y0, w, h, xr, yr, xlog=False):
        self.svg, self.x0, self.y0, self.w, self.h = svg, x0, y0, w, h
        self.xr, self.yr, self.xlog = xr, yr, xlog

    def x(self, v):
        lo, hi = self.xr
        if self.xlog:
            return self.x0 + self.w * (math.log10(v) - math.log10(lo)) / (
                math.log10(hi) - math.log10(lo))
        return self.x0 + self.w * (v - lo) / (hi - lo)

    def y(self, v):
        lo, hi = self.yr
        return self.y0 + self.h * (1 - (v - lo) / (hi - lo))

    def axes(self, xticks, yticks, xlabel, ylabel, xfmt=str, yfmt=str):
        s = self.svg
        for t in xticks:
            s.line(self.x(t), self.y0, self.x(t), self.y0 + self.h, stroke=GRID)
            s.text(self.x(t), self.y0 + self.h + 16, xfmt(t), anchor="middle", size=12,
                   fill=MUTED)
        for t in yticks:
            s.line(self.x0, self.y(t), self.x0 + self.w, self.y(t), stroke=GRID)
            s.text(self.x0 - 6, self.y(t) + 4, yfmt(t), anchor="end", size=12, fill=MUTED)
        s.rect(self.x0, self.y0, self.w, self.h, fill="none", stroke=MUTED)
        s.text(self.x0 + self.w / 2, self.y0 + self.h + 34, xlabel, anchor="middle")
        s.add(f'<text x="{f1(self.x0 - 44)}" y="{f1(self.y0 + self.h / 2)}" '
              f'text-anchor="middle" fill="{INK}" '
              f'transform="rotate(-90 {f1(self.x0 - 44)} {f1(self.y0 + self.h / 2)})">'
              f"{ylabel}</text>")

    def curve(self, xs, ys, **style):
        self.svg.polyline([self.x(v) for v in xs], [self.y(v) for v in ys], **style)


def legend(svg: Svg, x, y, entries):
    for i, (label, colour, dash) in enumerate(entries):
        yy = y + 18 * i
        svg.line(x, yy - 4, x + 26, yy - 4, stroke=colour, width=2.5, dash=dash)
        svg.text(x + 32, yy, label, size=12)


# ---------------------------------------------------------------------------
# Signal processing (S3–S7)
# ---------------------------------------------------------------------------

def monotone_cubic(xs, ys):
    """The model's target curve (src/dsp/monotone_cubic.cpp): a monotone cubic
    with Fritsch–Butland interior slopes and zero slope at both ends."""
    slopes = [0.0] * len(xs)
    for i in range(1, len(xs) - 1):
        h_l, h_r = xs[i] - xs[i - 1], xs[i + 1] - xs[i]
        s_l, s_r = (ys[i] - ys[i - 1]) / h_l, (ys[i + 1] - ys[i]) / h_r
        if s_l == 0 or s_r == 0 or (s_l > 0) != (s_r > 0):
            continue
        w_l, w_r = 2 * h_r + h_l, h_r + 2 * h_l
        slopes[i] = (w_l + w_r) / (w_l / s_l + w_r / s_r)
    return interpolate.CubicHermiteSpline(xs, ys, slopes)


def group_delay() -> str:
    """IEC 60857 §9.1.7: the pre-distortion delay table and its tolerance band."""
    table_f = [0.5, 2.0, 3.0, 3.58, 4.0, 4.2]
    table_d = [0, -15, -45, -80, -135, -200]
    tol = [15, 15, 15, 15, 30, 50]
    svg = Svg(720, 360, "Group-delay pre-distortion: IEC 60857 Figure 8")
    plot = Plot(svg, 80, 30, 600, 260, (0, 4.5), (-260, 30))
    plot.axes([0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5], range(-250, 31, 50),
              "Video frequency (MHz)", "Delay relative to 0.5 MHz (ns)",
              xfmt=lambda t: f"{t:g}", yfmt=lambda t: f"{t}".replace("-", "−"))
    band_f = [0.0] + table_f
    upper = [15] + [d + t for d, t in zip(table_d, tol)]
    lower = [-15] + [d - t for d, t in zip(table_d, tol)]
    svg.polygon([plot.x(f) for f in band_f + band_f[::-1]],
                [plot.y(v) for v in upper + lower[::-1]], fill=BLUE, opacity=0.12)
    # The model's curve: through (0, 0) and the table.
    curve = monotone_cubic([0.0] + table_f, [0.0] + table_d)
    fs = np.linspace(0.0, 4.2, 160)
    plot.curve(fs, curve(fs), stroke=BLUE, width=2.5)
    for f, d in zip(table_f, table_d):
        svg.circle(plot.x(f), plot.y(d), 4, fill=BLUE, stroke=PANEL)
        svg.text(plot.x(f) + 8, plot.y(d) - 8, f"{d}".replace("-", "−"), size=12, fill=BLUE)
    svg.text(plot.x(0.2), plot.y(-150), "Tolerance band (Figure 8)", size=12, fill=MUTED)
    svg.text(plot.x(0.2), plot.y(-170), "High frequencies leave the disc early,", size=12,
             fill=MUTED)
    svg.text(plot.x(0.2), plot.y(-188), "so a player's low-pass can delay them back.", size=12,
             fill=MUTED)
    return svg.write()


def group_delay_pal() -> str:
    """IEC 60856 §9.1.6: the PAL delay table and Figure 11's tolerance band."""
    table_f = [0.5, 2.0, 3.0, 4.0, 4.43, 4.8]
    table_d = [0, -10, -35, -85, -135, -200]
    svg = Svg(720, 360, "Group-delay pre-distortion (PAL): IEC 60856 Figure 11")
    plot = Plot(svg, 80, 30, 600, 260, (0, 6), (-260, 30))
    plot.axes([0, 0.5, 1, 2, 3, 4, 5, 5.5, 6], range(-250, 31, 50),
              "Video frequency (MHz)", "Delay relative to 0.5 MHz (ns)",
              xfmt=lambda t: f"{t:g}", yfmt=lambda t: f"{t}".replace("-", "−"))
    # Figure 11: ±15 ns below 0.5 MHz, narrowing to the reference at
    # 0.5 MHz, then straight lines between the tolerance points.
    band_f = [0.0, 0.5, 2.0, 3.0, 4.0, 4.43, 4.8]
    upper = [15, 0, 5, -20, -65, -115, -150]
    lower = [-15, 0, -25, -50, -105, -155, -250]
    svg.polygon([plot.x(f) for f in band_f + band_f[::-1]],
                [plot.y(v) for v in upper + lower[::-1]], fill=BLUE, opacity=0.12)
    # The model's target: through (0, 0) and the table, held at −200 ns
    # above 4.8 MHz through the 5.5 MHz video band.
    curve = monotone_cubic([0.0] + table_f, [0.0] + table_d)
    fs = np.linspace(0.0, 4.8, 160)
    plot.curve(fs, curve(fs), stroke=BLUE, width=2.5)
    plot.curve([4.8, 5.5], [-200, -200], stroke=BLUE, width=2.5, dash="6 4")
    for f, d in zip(table_f, table_d):
        svg.circle(plot.x(f), plot.y(d), 4, fill=BLUE, stroke=PANEL)
        svg.text(plot.x(f) + 8, plot.y(d) + (20 if f == 4.8 else -8),
                 f"{d}".replace("-", "−"), size=12, fill=BLUE)
    svg.line(plot.x(3.75), plot.y(20), plot.x(3.75), plot.y(-250), stroke=MUTED, dash="2 3")
    svg.text(plot.x(3.75) + 4, plot.y(15), "pilot burst 3.75 MHz", size=12, fill=MUTED)
    svg.text(plot.x(0.2), plot.y(-150), "Tolerance band (Figure 11)", size=12, fill=MUTED)
    svg.text(plot.x(0.2), plot.y(-170), "Dashed: −200 ns held to the 5.5 MHz", size=12,
             fill=MUTED)
    svg.text(plot.x(0.2), plot.y(-188), "video band, where §9.1.6 is silent.", size=12,
             fill=MUTED)
    return svg.write()


def pre_emphasis_plot(title, t1, t2, fsc, y_max, label_y, anchor="start"):
    """(1 + jωt₁)/(1 + jωt₂) on a logarithmic frequency axis."""
    svg = Svg(720, 340, title)
    plot = Plot(svg, 80, 30, 600, 240, (0.05, 10), (0, y_max), xlog=True)
    plot.axes([0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10], range(0, y_max + 1, 2),
              "Video frequency (MHz, logarithmic)", "Gain (dB)", xfmt=lambda t: f"{t:g}")
    fs = np.logspace(math.log10(0.05), math.log10(10), 200)
    w = 2 * np.pi * fs * 1e6
    gain = 20 * np.log10(np.abs((1 + 1j * w * t1) / (1 + 1j * w * t2)))
    shelf = 20 * math.log10(t1 / t2)
    plot.curve([0.05, 10], [shelf] * 2, stroke=MUTED, width=1, dash="5 4")
    svg.text(plot.x(0.06), plot.y(shelf) - 6, f"t₁/t₂ = +{shelf:.2f} dB", size=12, fill=MUTED)
    plot.curve(fs, gain, stroke=ORANGE, width=2.5)
    for f, label in [(1 / (2 * math.pi * t1) / 1e6, "zero"),
                     (1 / (2 * math.pi * t2) / 1e6, "pole")]:
        text = f"{label} {f * 1000:.0f} kHz" if f < 1 else f"{label} {f:.2f} MHz"
        svg.line(plot.x(f), plot.y(0), plot.x(f), plot.y(y_max), stroke=MUTED, dash="2 3")
        svg.text(plot.x(f) + 4, plot.y(0.4), text, size=12, fill=MUTED)
    g = 20 * math.log10(abs((1 + 2j * math.pi * fsc * 1e6 * t1) /
                            (1 + 2j * math.pi * fsc * 1e6 * t2)))
    svg.circle(plot.x(fsc), plot.y(g), 4, fill=ORANGE, stroke=PANEL)
    svg.text(plot.x(fsc) + (6 if anchor == "start" else 0), plot.y(g) + label_y,
             f"colour subcarrier +{g:.2f} dB", anchor=anchor, size=12, fill=ORANGE)
    return svg.write()


def pre_emphasis() -> str:
    """IEC 60857 §9.2.4: (1 + jωt₁)/(1 + jωt₂)."""
    return pre_emphasis_plot("Video pre-emphasis: IEC 60857 Figure 9", 320e-9, 120e-9,
                             3.579545, 10, 26)


def pre_emphasis_pal() -> str:
    """IEC 60856 §9.2.4: (1 + jωt₁)/(1 + jωt₂), t₁ = 400 ns, t₂ = 100 ns."""
    return pre_emphasis_plot("Video pre-emphasis (PAL): IEC 60856 Figure 12", 400e-9,
                             100e-9, 4.43361875, 14, -14, anchor="end")


def fm_plot(title, unit, levels_named, law, x_range, y_range, y_ticks, x_ticks,
            footer, excursions, minus=lambda t: t):
    """The frequency law and a carrier following the video; `minus` sets
    how negative levels are written."""
    svg = Svg(720, 400, title)
    # Left: the frequency law.
    plot = Plot(svg, 80, 30, 260, 250, x_range, y_range)
    plot.axes(x_ticks, y_ticks, f"Video level ({unit})", "Carrier (MHz)",
              yfmt=lambda t: f"{t:.1f}", xfmt=lambda t: minus(f"{t:g}"))
    plot.curve(list(x_range), [law(v) for v in x_range], stroke=BLUE, width=2.5)
    for level, label in levels_named:
        f = law(level)
        svg.circle(plot.x(level), plot.y(f), 4, fill=BLUE, stroke=PANEL)
        svg.text(plot.x(level) + 8, plot.y(f) + 16, f"{label} {f:.3f}", size=12, fill=BLUE)
    # Right: a carrier that speeds up as the video rises (frequencies scaled down).
    x0, x1 = 400, 700
    svg.text(x0, 44, "Video level", size=12, fill=MUTED)
    low, high = levels_named[0][0], levels_named[-1][0]
    steps = [(0.0, 0.25, low), (0.25, 0.55, 0), (0.55, 1.0, high)]
    top, bottom = 60, 140

    def level_y(v):
        return bottom - (v - low) / (high - low) * (bottom - top)

    xs, ys = [], []
    for a, b, v in steps:
        xs += [x0 + a * (x1 - x0), x0 + b * (x1 - x0)]
        ys += [level_y(v)] * 2
    svg.polyline(xs, ys, stroke=INK, width=2)
    for a, b, v in steps:
        text = minus(f"{v:+d} {unit}") if v else f"0 {unit}"
        svg.text(x0 + (a + b) / 2 * (x1 - x0), level_y(v) - 6, text, anchor="middle", size=12)
    svg.text(x0, 176, "Carrier cos φ (cycles drawn far fewer, swing exaggerated)", size=12,
             fill=MUTED)
    n = 1500
    u = np.linspace(0, 1, n)
    v = np.where(u < 0.25, float(low), np.where(u < 0.55, 0.0, float(high)))
    freq = 10.0 * (1 + 0.9 * (v / (high - low)))  # exaggerated deviation
    phase = 2 * np.pi * np.cumsum(freq) / n * 2.2
    wave = np.cos(phase)
    svg.polyline(x0 + u * (x1 - x0), 230 - 34 * wave, stroke=BLUE, width=1.5)
    svg.text(x0, 300, "Every zero crossing of the carrier", size=12, fill=MUTED)
    svg.text(x0, 316, "becomes a pit edge in the cut.", size=12, fill=MUTED)
    svg.text(80, 340, footer, size=12)
    svg.text(80, 360, excursions, size=12, fill=MUTED)
    return svg.write()


def fm_modulation() -> str:
    """IEC 60857 §9.2.1–9.2.3: the frequency law and a carrier following the video."""
    return fm_plot(
        "Frequency modulation of the video carrier", "IRE",
        [(-40, "sync tip"), (0, "blanking"), (100, "white")],
        lambda ire: 8.1 + 1.7 / 140 * ire, (-50, 110), (7.4, 9.5),
        [7.5, 8.0, 8.5, 9.0, 9.5], [-40, 0, 50, 100],
        "Positive FM: white gives the highest frequency. "
        "k = 1.7 MHz / 140 IRE = 12.14 kHz per IRE.",
        "Pre-emphasis overshoots on sharp edges reach about 4.8–12.2 MHz.")


def fm_modulation_pal() -> str:
    """IEC 60856 §9.2.1–9.2.3: the PAL frequency law, in mV."""
    return fm_plot(
        "Frequency modulation of the video carrier (PAL)", "mV",
        [(-300, "sync tip"), (0, "blanking"), (700, "white")],
        lambda mv: 7.1 + 0.8 / 700 * mv, (-400, 800), (6.5, 8.1),
        [6.6, 7.0, 7.4, 7.8], [-300, 0, 350, 700],
        "Positive FM: white gives the highest frequency. "
        "k = 800 kHz / 700 mV = 1.143 kHz per mV.",
        "Pilot trough (−600 mV) 6.414 MHz; pre-emphasis overshoots on sharp edges "
        "reach about 2.0–12.4 MHz.", minus=lambda t: t.replace("-", "−"))


def recording_limiter() -> str:
    """S7: the limited carrier and the pits it cuts."""
    svg = Svg(720, 306, "Recording limiter: carrier zero crossings become pit edges")
    x0, x1 = 90, 690
    n = 1200
    u = np.linspace(0, 1, n)
    freq = 5.0 + 2.0 * u  # a slow chirp, for illustration
    phase = 2 * np.pi * np.cumsum(freq) / n + 0.3
    wave = np.cos(phase)
    mid = 80
    svg.line(x0, mid, x1, mid, stroke=GRID)
    svg.text(x0 - 10, mid + 4, "cos φ", anchor="end")
    svg.polyline(x0 + u * (x1 - x0), mid - 45 * wave, stroke=BLUE, width=2)
    pit = wave > 0
    edges = np.nonzero(np.diff(pit.astype(int)))[0]
    for e in edges:
        x = x0 + u[e] * (x1 - x0)
        svg.line(x, mid - 50, x, 260, stroke=MUTED, width=0.8, dash="3 3")
    level = 170
    svg.text(x0 - 10, level + 4, "laser", anchor="end")
    svg.polyline(x0 + u * (x1 - x0), np.where(pit, level - 20, level + 20), stroke=ORANGE,
                 width=2)
    svg.text(x1 + 4, level - 16, "on", size=11, fill=ORANGE)
    svg.text(x1 + 4, level + 24, "off", size=11, fill=ORANGE)
    track = 232
    svg.text(x0 - 10, track + 4, "track", anchor="end")
    svg.rect(x0, track - 12, x1 - x0, 24, fill=LAND)
    start = None
    for i in range(n):
        if pit[i] and start is None:
            start = i
        if (not pit[i] or i == n - 1) and start is not None:
            a, b = x0 + u[start] * (x1 - x0), x0 + u[i] * (x1 - x0)
            svg.rect(a, track - 9, b - a, 18, fill=PIT, rx=4)
            start = None
    svg.text(x0, 276, "Pit where cos φ > 0, land where cos φ < 0. The edges sit at "
             "φ = (k + ½)π,", size=12)
    svg.text(x0, 292, "so the video is carried by the spacing of the pits alone.", size=12)
    return svg.write()


# ---------------------------------------------------------------------------
# Cutting (S8)
# ---------------------------------------------------------------------------

def cutting_spiral() -> str:
    """S8: the spiral and the two speed laws."""
    svg = Svg(720, 360, "The laser beam recorder cuts a spiral track")
    cx, cy = 190, 180
    svg.circle(cx, cy, 160, fill=SUBSTRATE, stroke=MUTED)
    svg.circle(cx, cy, 14, fill=PANEL, stroke=MUTED)
    r0, pitch = 55.0, 10.0
    theta = np.linspace(0, 2 * np.pi * 9.4, 1600)
    r = r0 + pitch * theta / (2 * np.pi)
    # Anticlockwise seen from the read side (IEC 60857 §4.6); drawn from above.
    svg.polyline(cx + r * np.cos(theta), cy - r * np.sin(theta), stroke=BLUE, width=1.2)
    end = theta[-1]
    re = r[-1]
    sx, sy = cx + re * math.cos(end), cy - re * math.sin(end)
    svg.circle(sx, sy, 7, fill="url(#spot)", stroke="none")
    svg.circle(sx, sy, 2.5, fill=RED, stroke="none")
    svg.line(sx - 4, sy - 4, 40, sy - 40, stroke=RED)
    svg.text(16, sy - 46, "cutting spot", size=12, fill=RED)
    svg.line(cx, cy, cx + r0, cy, stroke=INK, arrow=True)
    svg.text(cx + 18, cy - 6, "r₀", size=12)
    svg.path(f"M {f1(cx - 120)} {f1(cy - 120)} A 170 170 0 0 0 {f1(cx - 165)} {f1(cy - 10)}",
             stroke=INK, width=1.5, arrow=True)
    svg.text(14, cy + 12, "rotation", size=12)
    svg.text(cx, 352, "Track pitch drawn about 6000× too large", anchor="middle", size=11,
             fill=MUTED)
    x = 390
    svg.text(x, 50, "Recording time becomes a place on the disc", weight="bold")
    rows = [
        ("CAV", "one revolution per frame (§4.7.1)"),
        ("", "r(t) = r₀ + p·fr·t"),
        ("", "track speed grows with radius, 55 → 145 mm:"),
        ("", "NTSC 10.4 → 27.3 m/s, PAL 8.6 → 22.8 m/s"),
        ("CLV", "constant track speed (§4.7.2):"),
        ("", "NTSC 10.1–11.4 m/s, PAL 8.4–9.5 m/s"),
        ("", "r(t) = √(r₀² + p·v·t/π)"),
        ("", "the disc slows as the radius grows"),
    ]
    for i, (tag, content) in enumerate(rows):
        y = 84 + 22 * i + (12 if i >= 4 else 0)
        if tag:
            svg.text(x, y, tag, weight="bold", fill=BLUE)
        svg.text(x + 44, y, content, size=12)
    svg.text(x, 288, "p: track pitch, 1.4–2.0 µm (§4.15)", size=12, fill=MUTED)
    svg.text(x, 306, "fr: frame rate, NTSC 30000/1001 Hz, PAL 25 Hz", size=12, fill=MUTED)
    svg.text(x, 324, "Programme area 55–145 mm (§4.10–4.12)", size=12, fill=MUTED)
    svg.text(x, 342, "IEC 60857 (NTSC) and IEC 60856 (PAL), same clauses", size=11,
             fill=MUTED)
    return svg.write()


def cutting_exposure() -> str:
    """S8 gaussian_spot: exposure of a laser pattern and the pits two thresholds cut."""
    fwhm = 0.6
    sigma = fwhm / (2 * math.sqrt(2 * math.log(2)))
    on = [(0.6, 1.24), (1.88, 2.18), (2.70, 3.34), (3.98, 5.30)]
    u = np.linspace(0, 6, 3001)
    exposure = np.zeros_like(u)
    for a, b in on:
        exposure += special.ndtr((u - a) / sigma) - special.ndtr((u - b) / sigma)

    svg = Svg(720, 450, "Cutting exposure: a Gaussian spot and the resist threshold")
    plot = Plot(svg, 110, 30, 570, 190, (0, 6), (0, 1.1))
    plot.axes([0, 1, 2, 3, 4, 5, 6], [0, 0.4, 0.5, 1.0], "Position along the track (µm)",
              "Exposure", yfmt=lambda t: f"{t:g}")
    laser_x, laser_y = [0.0], [0.0]
    for a, b in on:
        laser_x += [a, a, b, b]
        laser_y += [0.0, 1.0, 1.0, 0.0]
    laser_x.append(6.0)
    laser_y.append(0.0)
    plot.curve(laser_x, laser_y, stroke=ORANGE, width=1.5, dash="4 3")
    plot.curve(u, exposure, stroke=BLUE, width=2.5)
    plot.curve([0, 6], [0.5, 0.5], stroke=GREEN, width=1.5)
    plot.curve([0, 6], [0.4, 0.4], stroke=PURPLE, width=1.5)
    legend(svg, 120, 280, [("laser on/off", ORANGE, "4 3"),
                           ("exposure E(u), 0.6 µm FWHM spot", BLUE, None)])
    svg.text(400, 280, "threshold θ = 0.5", size=12, fill=GREEN)
    svg.text(400, 298, "threshold θ = 0.4", size=12, fill=PURPLE)
    rows = [("laser", ORANGE, None), ("θ = 0.5", GREEN, 0.5), ("θ = 0.4", PURPLE, 0.4)]
    for i, (label, colour, theta) in enumerate(rows):
        y = 330 + 30 * i
        svg.text(plot.x0 - 10, y + 5, label, anchor="end", size=12, fill=colour)
        svg.rect(plot.x(0), y - 10, plot.x(6) - plot.x(0), 20, fill=LAND)
        if theta is None:
            spans = on
        else:
            above = exposure > theta
            spans, start = [], None
            for i_, flag in enumerate(above):
                if flag and start is None:
                    start = u[i_]
                if not flag and start is not None:
                    spans.append((start, u[i_]))
                    start = None
        for a, b in spans:
            svg.rect(plot.x(a), y - 8, plot.x(b) - plot.x(a), 16, fill=PIT, rx=4)
    svg.text(plot.x0, 426, "A pit is cut where the exposure exceeds θ. At θ = 0.5 the long "
             "pits keep their length, but the 0.3 µm pit is too", size=12)
    svg.text(plot.x0, 442, "short to develop and vanishes. At θ = 0.4 it survives, and every "
             "pit is longer and every land shorter.", size=12)
    return svg.write()


# ---------------------------------------------------------------------------
# Replication (S9)
# ---------------------------------------------------------------------------

def replication() -> str:
    """S9: master → metal master → stamper → pressed disc."""
    svg = Svg(750, 300, "Replication: from glass master to pressed disc")
    steps = [
        ("Glass master", "resist developed away"),
        ("Metal master", "electroplated copy"),
        ("Stamper", "further electroforming"),
        ("Pressed disc", "moulded, coated, bonded"),
    ]
    w, gap, x = 150, 30, 30
    for i, (title, note) in enumerate(steps):
        x0 = x + i * (w + gap)
        svg.text(x0 + w / 2, 36, title, anchor="middle", weight="bold")
        svg.text(x0 + w / 2, 54, note, anchor="middle", size=12, fill=MUTED)
        top = 120
        pits = [(18, 46), (70, 92), (112, 136)]
        if i == 0:
            svg.rect(x0, top + 14, w, 46, fill=SUBSTRATE, stroke=MUTED)
            svg.text(x0 + w / 2, top + 44, "glass", anchor="middle", size=12)
            prev = 0
            for a, b in pits:
                svg.rect(x0 + prev, top, a - prev, 14, fill=RESIST, stroke=MUTED)
                prev = b
            svg.rect(x0 + prev, top, w - prev, 14, fill=RESIST, stroke=MUTED)
            svg.text(x0 + w / 2, top - 10, "resist", anchor="middle", size=12, fill=MUTED)
        elif i in (1, 2):
            svg.rect(x0, top - 34, w, 34, fill=METAL, stroke=MUTED)
            for a, b in pits:
                svg.rect(x0 + a, top, b - a, 14, fill=METAL, stroke=MUTED)
            svg.text(x0 + w / 2, top - 14, "nickel", anchor="middle", size=12)
            if i == 2:
                svg.text(x0 + w / 2, top + 40, "(same relief, one generation on)",
                         anchor="middle", size=11, fill=MUTED)
        else:
            svg.rect(x0, top, w, 60, fill=SUBSTRATE, stroke=MUTED)
            svg.rect(x0, top - 22, w, 22, fill=LAND, stroke=MUTED)
            d = f"M {f1(x0)} {f1(top)}"
            for a, b in pits:
                svg.rect(x0 + a, top, b - a, 14, fill=LAND)
                d += f" L {f1(x0 + a)} {f1(top)} L {f1(x0 + a)} {f1(top + 14)}"
                d += f" L {f1(x0 + b)} {f1(top + 14)} L {f1(x0 + b)} {f1(top)}"
            d += f" L {f1(x0 + w)} {f1(top)}"
            svg.path(d, stroke=INK, width=3)
            svg.text(x0 + w / 2, top - 7, "glue, second side", anchor="middle", size=11)
            svg.text(x0 + w / 2, top + 42, "substrate n = 1.525", anchor="middle", size=12)
            svg.line(x0 + w / 2, top + 110, x0 + w / 2, top + 66, stroke=RED, width=2,
                     arrow=True)
            svg.text(x0 + w / 2, top + 126, "read through the substrate", anchor="middle",
                     size=12, fill=RED)
        if i < 3:
            svg.line(x0 + w + 4, top + 20, x0 + w + gap - 4, top + 20, stroke=INK, arrow=True)
    svg.text(30, 270, "Each step is ideally an exact copy, the relief inverting at each "
             "generation. The reflective layer (thick line)", size=12)
    svg.text(30, 286, "follows the pits, and the player sees each one through the substrate, "
             "about a quarter wavelength deep.", size=12)
    return svg.write()


def spot_intensity(r_m: np.ndarray, numerical_aperture: float = 0.40,
                   rim_intensity: float = 0.23) -> np.ndarray:
    """The reading spot's intensity at radius r, normalised to 1 at the centre.

    The Hankel transform of the pupil amplitude a(ρ) = exp(−β·ρ²/2) (S11
    note, "Pupil"), by Gauss–Legendre over the unit pupil.
    """
    beta = -math.log(rim_intensity)
    nodes, weights = np.polynomial.legendre.leggauss(64)
    rho = 0.5 * (nodes + 1)
    amplitude = np.exp(-0.5 * beta * rho * rho) * rho * 0.5 * weights
    k = 2 * math.pi * numerical_aperture / rf_analysis.READOUT_WAVELENGTH_M
    field = special.j0(k * np.asarray(r_m)[:, None] * rho[None, :]) @ amplitude
    return (field / amplitude.sum()) ** 2


def pit_cross_section() -> str:
    """S9: the pit cross-section keys, with the reading spot to scale."""
    width_um, depth_um, wall_deg = 0.6, 0.10374, 45.0
    run = depth_um * math.tan(math.radians(wall_deg))
    scale = 220.0  # px per µm across
    depth_scale = 3 * scale  # depth exaggerated 3×
    reach = 1.4
    svg = Svg(720, 360, "Pit cross-section across the track")
    cx, top = 360, 80
    half_top = (width_um + run) / 2
    half_floor = (width_um - run) / 2
    floor = top + depth_um * depth_scale
    bottom = top + 150
    left, right = cx - reach * scale, cx + reach * scale
    svg.rect(left, top - 30, right - left, 30, fill=LAND)
    svg.text(left + 8, top - 10, "reflective layer, glue", size=12, fill=MUTED)
    xs = [left, cx - half_top * scale, cx - half_floor * scale, cx + half_floor * scale,
          cx + half_top * scale, right]
    ys = [top, top, floor, floor, top, top]
    svg.polygon([left, xs[1], xs[2], xs[3], xs[4], right, right, left],
                [top, top, floor, floor, top, top, bottom, bottom], fill=SUBSTRATE)
    svg.polyline(xs, ys, stroke=INK, width=3)
    svg.text(left + 8, bottom - 10, "substrate, read from below", size=12, fill=MUTED)
    half = top + depth_um * depth_scale / 2
    svg.line(cx - width_um / 2 * scale, half, cx + width_um / 2 * scale, half, stroke=BLUE,
             arrow=True, arrow_start=True)
    svg.text(cx, floor + 20, "w: width at half depth", anchor="middle", size=12, fill=BLUE)
    dx = cx + half_top * scale + 70
    svg.line(dx, top, dx, floor, stroke=ORANGE, arrow=True, arrow_start=True)
    svg.text(dx + 8, (top + floor) / 2 + 4, "d: pit_depth_nm × depth_transfer", size=12,
             fill=ORANGE)
    # The wall angle α from the disc normal, at the left wall's top.
    wx = cx - half_top * scale
    svg.line(wx, top, wx, top + 46, stroke=PURPLE, dash="3 3")
    angle = math.radians(wall_deg)
    svg.path(f"M {f1(wx)} {f1(top + 34)} A 34 34 0 0 0 "
             f"{f1(wx + 34 * math.sin(angle))} {f1(top + 34 * math.cos(angle))}", stroke=PURPLE)
    svg.text(wx - 8, top + 50, "α: wall angle", anchor="end", size=12, fill=PURPLE)
    # The reading spot's intensity across the track, to the same horizontal scale.
    us = np.linspace(-reach, reach, 281)
    base = bottom + 90
    svg.polyline(cx + us * scale, base - 70 * spot_intensity(np.abs(us) * 1e-6), stroke=RED,
                 width=2)
    svg.line(left, base, right, base, stroke=GRID)
    svg.text(cx, base + 20, "reading spot intensity across the track, IEC reference optics "
             "(same horizontal scale)", anchor="middle", size=12, fill=RED)
    svg.text(30, 28, "Drawn for w = 0.6 µm, d = 103.7 nm (λ/4n), α = 45°; depth "
             "exaggerated 3×.", size=12, fill=MUTED)
    return svg.write()


def pit_width_transfer() -> str:
    """S9 + S11: the readout response of stripes and of pits of finite width."""
    nus = np.linspace(0, 1260, 64)
    stripe = [rf_analysis.readout_transfer_spatial(v * 1e3) for v in nus]
    curves = [("stripe (no geometry)", stripe, BLUE, None)]
    for width, colour, dash in [(0.8, ORANGE, "6 3"), (0.6, PURPLE, "2 3")]:
        curves.append((f"pit {width} µm wide",
                       [rf_analysis.readout_transfer_pit(v * 1e3, width * 1e-6) for v in nus],
                       colour, dash))
    svg = Svg(720, 350, "Readout response of pits of finite width")
    plot = Plot(svg, 80, 30, 600, 240, (0, 1300), (0, 1.0))
    plot.axes(range(0, 1301, 200), [0, 0.2, 0.4, 0.6, 0.8, 1.0],
              "Spatial frequency along the track (cycles per mm)", "Response",
              yfmt=lambda t: f"{t:.1f}")
    lo, hi = 735, 899
    svg.rect(plot.x(lo), plot.y(1.0), plot.x(hi) - plot.x(lo), plot.h, fill=GREEN,
             opacity=0.1)
    svg.text(plot.x((lo + hi) / 2), plot.y0 - 6, "NTSC carrier, CAV 55 mm", anchor="middle",
             size=11, fill=GREEN)
    for label, values, colour, dash in curves:
        plot.curve(nus, values, stroke=colour, width=2.5, dash=dash)
    legend(svg, plot.x(900), plot.y(0.9), [(c[0], c[2], c[3]) for c in curves])
    svg.text(plot.x(900), plot.y(0.9) + 54, "vertical walls, depth λ/4n", size=11,
             fill=MUTED)
    svg.text(80, 330, "A pit narrower than the spot modulates less of the light: "
             "the whole response falls, its value at 0 included.", size=12)
    return svg.write()


def phase_pits() -> str:
    """S11 phase-pit readout: a 50 % pit train's photocurrent against frequency."""
    depth = rf_analysis.READOUT_WAVELENGTH_M / (4 * rf_analysis.SUBSTRATE_INDEX)
    run = depth  # 45° walls: the run equals the depth
    nus = np.arange(300, 1251, 50)
    svg = Svg(720, 440, "Phase-pit photocurrent of a pit train against frequency")
    plot = Plot(svg, 80, 30, 600, 250, (300, 1260), (0, 1.0))
    plot.axes(range(300, 1201, 100), [0, 0.2, 0.4, 0.6, 0.8, 1.0],
              "Pit frequency along the track (pits per mm)", "Photocurrent (land = 1)",
              yfmt=lambda t: f"{t:.1f}")
    lo, hi = 735, 899
    svg.rect(plot.x(lo), plot.y(1.0), plot.x(hi) - plot.x(lo), plot.h, fill=GREEN,
             opacity=0.1)
    svg.text(plot.x((lo + hi) / 2), plot.y0 - 6, "NTSC carrier, CAV 55 mm", anchor="middle",
             size=11, fill=GREEN)
    entries = []
    for width, colour in ((0.4, BLUE), (0.8, ORANGE)):
        trains = [rf_analysis.phase_pit_train(v * 1e3, width * 1e-6, run) for v in nus]
        plot.curve(nus, [t[1] for t in trains], stroke=colour, width=2.5)
        plot.curve(nus, [t[2] for t in trains], stroke=colour, width=1.2, dash="4 3")
        plot.curve(nus, [t[3] for t in trains], stroke=colour, width=1.2, dash="4 3")
        entries.append((f"phase pits {width} µm: mean", colour, None))
    # The linear model's 0.8 µm pits: the mean is the same at every frequency.
    width = 0.8e-6
    g0 = rf_analysis.readout_transfer_pit(0.0, width, run)
    lows, highs = [], []
    for v in nus:
        nu = v * 1e3
        harmonics = [(k, rf_analysis.readout_transfer_pit(k * nu, width, run))
                     for k in range(1, 30, 2) if k * nu < 2 * 0.40 / rf_analysis.READOUT_WAVELENGTH_M]
        phase = np.linspace(0, 1, 512, endpoint=False)
        wave = sum(2 / (math.pi * k) * h * np.sin(2 * math.pi * k * phase) for k, h in harmonics)
        level = 1 - (0.5 * g0 + wave)
        lows.append(level.min())
        highs.append(level.max())
    plot.curve(nus, [1 - 0.5 * g0] * len(nus), stroke=MUTED, width=2.0)
    plot.curve(nus, lows, stroke=MUTED, width=1.0, dash="2 3")
    plot.curve(nus, highs, stroke=MUTED, width=1.0, dash="2 3")
    entries.append(("linear model, 0.8 µm: mean", MUTED, None))
    entries.append(("each model's extremes", INK, "4 3"))
    legend(svg, 90, 338, entries[:2])
    legend(svg, 400, 338, entries[2:])
    svg.text(400, 374, "45° walls, depth λ/4n", size=11, fill=MUTED)
    svg.text(80, 404, "Denser phase pits send more light outside the lens, so the mean falls "
             "as the frequency rises;", size=12)
    svg.text(80, 422, "the FM carrier then puts a replica of the video below it. The linear "
             "model's mean stays put.", size=12)
    return svg.write()


# ---------------------------------------------------------------------------
# Playback (S10)
# ---------------------------------------------------------------------------

def eccentricity() -> str:
    """S10: an off-centre track and the time-base error it gives."""
    svg = Svg(720, 380, "Eccentricity: the track centre is off the spindle axis")
    ox, oy = 170, 190
    e = 26.0
    r = 130.0
    beta = math.radians(60)
    cx, cy = ox + e * math.cos(beta), oy - e * math.sin(beta)
    svg.circle(cx, cy, r, stroke=BLUE, width=2)
    sx = cx + math.sqrt(r * r - (cy - oy) ** 2)
    sy = oy
    svg.line(ox - 150, oy, ox + 170, oy, stroke=GRID, dash="4 4")
    svg.circle(ox, oy, 4, fill=INK, stroke="none")
    svg.text(ox - 8, oy + 18, "spindle", anchor="end", size=12)
    svg.circle(cx, cy, 4, fill=BLUE, stroke="none")
    svg.text(cx - 6, cy - 8, "track centre", anchor="end", size=12, fill=BLUE)
    svg.line(ox, oy, cx, cy, stroke=ORANGE, width=2)
    svg.text((ox + cx) / 2 + 6, (oy + cy) / 2 + 2, "e", size=13, fill=ORANGE, italic=True)
    svg.line(cx, cy, sx, sy, stroke=MUTED, dash="3 3")
    svg.text((cx + sx) / 2, (cy + sy) / 2 - 8, "r", size=13, fill=MUTED, italic=True)
    svg.circle(sx, sy, 9, fill="url(#spot)", stroke="none")
    svg.circle(sx, sy, 2.5, fill=RED, stroke="none")
    svg.text(sx + 12, sy + 4, "spot (fixed", size=12, fill=RED)
    svg.text(sx + 12, sy + 20, "in the player)", size=12, fill=RED)
    svg.text(ox - 150, 360, "Offset and pitch exaggerated; the radial servo keeps the "
             "spot on the track.", size=11, fill=MUTED)
    # Right: what one revolution does at 55 mm, e = 50 µm (CAV).
    radius, ecc = 55e-3, 50e-6
    v = 2 * math.pi * (30000 / 1001) * radius
    psi = np.linspace(0, 2 * np.pi, 200)
    tbe = -radius * np.arcsin(ecc / radius * np.sin(psi)) / v * 1e6
    freq = 8.1e3 * (ecc / radius) * np.cos(psi)
    top = Plot(svg, 450, 40, 230, 110, (0, 360), (-6, 6))
    top.axes([0, 90, 180, 270, 360], [-5, 0, 5], "", "Time error (µs)")
    top.curve(np.degrees(psi), tbe, stroke=ORANGE, width=2.5)
    bottom = Plot(svg, 450, 200, 230, 110, (0, 360), (-9, 9))
    bottom.axes([0, 90, 180, 270, 360], [-8, 0, 8], "Disc angle over one revolution (°)",
                "Carrier shift (kHz)")
    bottom.curve(np.degrees(psi), freq, stroke=BLUE, width=2.5)
    svg.text(450, 28, f"NTSC, e = 50 µm at 55 mm (CAV): {2 * tbe.max():.2f} µs p-p, "
             f"±{freq.max():.1f} kHz", size=12)
    return svg.write()


def crossing_shape(s_: np.ndarray, a: float = 0.01, b: float = 0.15) -> np.ndarray:
    """S10's crossing S(s): the measured trapezoid of cross-track speed."""
    v = 1 / (1 - a / 2 - b / 2)
    return np.where(s_ <= a, v * s_ ** 2 / (2 * a),
                    np.where(s_ <= 1 - b, v * (s_ - a / 2), 1 - v * (1 - s_) ** 2 / (2 * b)))


def run_up_shape(x: np.ndarray, k: float = 0.85) -> np.ndarray:
    """S10's run-up f(x): even acceleration for k of it, then easing into nominal."""
    c = 2 / (1 + k)
    return np.where(x <= k, c * x, 1 - c * (1 - x) ** 2 / (2 * (1 - k)))


def loss_of_tracking() -> str:
    """S10 → S11: a crossing with its carrier envelope, the settling and the run-up."""
    pitch = 1.6667e-6
    depth = rf_analysis.READOUT_WAVELENGTH_M / (4 * rf_analysis.SUBSTRATE_INDEX)
    width, wall = 0.8e-6, depth * math.tan(math.radians(45))
    svg = Svg(720, 500, "Loss of tracking and start-up")
    # Left: a jump of two tracks crossing in 1 ms, landing 0.15 µm out.
    crossing_ms, tracks, residual = 1.0, 2, 0.15e-6
    t = np.linspace(0.0, 1.2, 241)
    s_ = np.clip(t / crossing_ms, 0.0, 1.0)
    shape = crossing_shape(s_)
    q = (tracks * pitch + residual) * shape
    top = Plot(svg, 80, 40, 260, 150, (0, 1.2), (-0.2, 2.4))
    top.axes([0, 0.4, 0.8, 1.2], [0, 1, 2], "", "Offset (tracks)",
             xfmt=lambda v: f"{v:g}")
    top.curve(t, q / pitch, stroke=BLUE, width=2.5)
    svg.text(80, 30, "A jump of 2 tracks crossing in 1 ms", size=12)
    v = 2 * math.pi * 0.055 / rf_analysis.NTSC_FRAME_PERIOD_S
    nu = 8.1e6 / v
    on = rf_analysis.readout_transfer_pit(nu, width, wall)
    envelope = []
    for u in q[::2]:
        j = round(u / pitch)
        eps = u - j * pitch
        power = sum(rf_analysis.readout_transfer_pit(nu, width, wall, offset_m=k * pitch - eps) ** 2
                    for k in (-1, 0, 1))
        envelope.append(10 * math.log10(power / on ** 2))
    bottom = Plot(svg, 80, 250, 260, 150, (0, 1.2), (-14, 1))
    bottom.axes([0, 0.4, 0.8, 1.2], [-12, -8, -4, 0], "Time (ms)", "Carrier (dB)",
                xfmt=lambda v: f"{v:g}")
    bottom.curve(t[::2], envelope, stroke=ORANGE, width=2.5)
    svg.text(80, 466, "The carrier dips each time the spot is half-way between two tracks",
             size=11, fill=MUTED)
    svg.text(80, 482, "(8.1 MHz at 55 mm, 0.8 µm pits, the tracks' carriers uncorrelated).",
             size=11, fill=MUTED)
    # Right top: the settling from 0.2 µm.
    zeta, wn, r = 0.35, 250.0, 0.2
    ts = np.linspace(0.0, 0.04, 201)
    wd = wn * math.sqrt(1 - zeta ** 2)
    qs = r * np.exp(-zeta * wn * ts) * (np.cos(wd * ts) + zeta / math.sqrt(1 - zeta ** 2)
                                        * np.sin(wd * ts))
    settle = Plot(svg, 430, 40, 250, 150, (0, 40), (-0.1, 0.22))
    settle.axes([0, 10, 20, 30, 40], [-0.1, 0, 0.1, 0.2], "", "Offset (µm)",
                yfmt=lambda v: f"{v:g}")
    settle.curve(ts * 1e3, qs, stroke=GREEN, width=2.5)
    svg.text(430, 30, "Settling from 0.2 µm (ζ 0.35, ω_n 250 rad/s)", size=12)
    # Right bottom: the start-up's speed.
    s0, hold, ramp = 0.3, 4.0, 50.0
    d = np.linspace(0.0, 70.0, 281)
    x = np.clip((d - hold) / ramp, 0.0, 1.0)
    speed = np.where(d <= hold, s0, s0 + (1 - s0) * run_up_shape(x))
    run_up = Plot(svg, 430, 250, 250, 150, (0, 70), (0, 1.1))
    run_up.axes([0, 20, 40, 60], [0, 0.5, 1], "Time (ms)", "Speed (× nominal)",
                yfmt=lambda v: f"{v:g}")
    svg.rect(run_up.x(0), run_up.y0, run_up.x(hold) - run_up.x(0), run_up.h, fill=RED,
             opacity=0.1)
    run_up.curve(d, speed, stroke=PURPLE, width=2.5)
    svg.text(430, 240, "Start-up: focus path (shaded), then run-up", size=12)
    svg.text(430, 466, "Every frequency read, carrier, audio and EFM,", size=11, fill=MUTED)
    svg.text(430, 482, "is scaled by the speed.", size=11, fill=MUTED)
    return svg.write()


def focus_and_tilt() -> str:
    """S10 → S11: the reading cone in focus, defocused and through a tilted disc."""
    svg = Svg(720, 330, "Focus error and tilt")
    panels = [("In focus", 0.0, 0.0), ("Focus error Δz", 26.0, 0.0), ("Tilt", 0.0, 9.0)]
    for i, (title, dz, tilt_deg) in enumerate(panels):
        cx = 130 + 230 * i
        svg.text(cx, 32, title, anchor="middle", weight="bold")
        plane = 90.0
        thick = 120.0
        t = math.radians(tilt_deg)
        # The disc: substrate below the information plane, rotated about the focus.
        def rot(x, y):
            return (cx + (x - cx) * math.cos(t) - (y - plane) * math.sin(t),
                    plane + (x - cx) * math.sin(t) + (y - plane) * math.cos(t))
        corners = [rot(cx - 95, plane), rot(cx + 95, plane), rot(cx + 95, plane + thick),
                   rot(cx - 95, plane + thick)]
        svg.polygon([p[0] for p in corners], [p[1] for p in corners], fill=SUBSTRATE,
                    stroke=MUTED)
        a, b = rot(cx - 95, plane), rot(cx + 95, plane)
        svg.line(a[0], a[1], b[0], b[1], stroke=INK, width=3)
        # The objective and the cone (straight rays, refraction not drawn).
        lens_y = 290
        svg.add(f'<ellipse cx="{f1(cx)}" cy="{lens_y}" rx="62" ry="9" fill="{LAND}" '
                f'stroke="{MUTED}"/>')
        fy = plane + dz
        for side in (-1, 1):
            svg.line(cx + side * 55, lens_y - 6, cx, fy, stroke=RED, width=1.5)
        svg.circle(cx, fy, 3, fill=RED, stroke="none")
        if dz:
            svg.line(cx + 70, plane, cx + 70, fy, stroke=ORANGE, arrow=True, arrow_start=True)
            svg.text(cx + 76, (plane + fy) / 2 + 4, "Δz", size=12, fill=ORANGE)
        if tilt_deg:
            svg.line(cx, plane, cx, plane - 50, stroke=MUTED, dash="3 3")
            n = rot(cx, plane - 50)
            svg.line(cx, plane, n[0], n[1], stroke=PURPLE, width=1.5)
            svg.text(cx + 12, plane - 44, "tilt", size=12, fill=PURPLE)
        svg.text(cx - (45 if tilt_deg else 0), plane - 12 - (8 if tilt_deg else 0),
                 "information plane", anchor="middle", size=11, fill=MUTED)
    svg.text(30, 322, "Both blur the spot. A tangential tilt also makes it lopsided along "
             "the track (coma), which delays the RF slightly.", size=12)
    return svg.write()


# ---------------------------------------------------------------------------
# Readout (S11)
# ---------------------------------------------------------------------------

def readout_spot() -> str:
    """S11: the spot over the track and the photocurrent it gives."""
    speed = 2 * math.pi * (30000 / 1001) * 55e-3  # CAV 55 mm
    # One stretch at sync tip, one at white: whole cycles, so the pattern is periodic.
    segments = [(7.614286e6, 4), (9.314286e6, 6)]
    edges, x = [], 0.0
    for freq, cycles in segments:
        half = speed / freq / 2
        for _ in range(cycles):
            edges.append((x, x + half))
            x += 2 * half
    scale_len = x
    n = 4096
    grid = np.arange(n) * scale_len / n
    pattern = np.zeros(n)
    for a, b in edges:
        pattern[(grid >= a) & (grid < b)] = 1.0
    k = np.fft.rfftfreq(n, d=scale_len / n)
    h = np.array([rf_analysis.readout_transfer_spatial(v) for v in k])
    current = 1.0 - np.fft.irfft(np.fft.rfft(pattern) * h, n)

    svg = Svg(720, 470, "Optical readout: the spot blurs the pits")
    x0, x1 = 80, 690
    px = (x1 - x0) / scale_len
    pitch = 1.6667e-6
    centre = 140
    for t in (-1, 0, 1):
        y = centre + t * pitch * px
        svg.rect(x0, y - 0.3e-6 * px, x1 - x0, 0.6e-6 * px, fill=LAND)
        offset = 0.37e-6 * (t + 2)
        for a, b in edges:
            for shift in (-scale_len, 0.0):
                aa, bb = a + offset + shift, b + offset + shift
                aa, bb = max(aa, 0.0), min(bb, scale_len)
                if bb > aa:
                    svg.rect(x0 + aa * px, y - 0.3e-6 * px, (bb - aa) * px, 0.6e-6 * px,
                             fill=PIT, rx=3)
    spot_x = x0 + 2.0e-6 * px
    sigma_px = 0.871e-6 / (2 * math.sqrt(2 * math.log(2))) * px
    svg.circle(spot_x, centre, 3 * sigma_px, fill="url(#spot)", stroke="none")
    svg.circle(spot_x, centre, 0.871e-6 / 2 * px, stroke=RED, width=1.2, dash="3 2")
    svg.text(spot_x + 0.6e-6 * px, centre - 0.83e-6 * px + 4, "reading spot "
             "(dashed: half intensity, 0.87 µm)", size=12, fill=RED)
    svg.text(x0, 26, "Three tracks, 1.67 µm apart. The centre track carries sync tip, "
             "then white, at 55 mm (NTSC CAV).", size=12, fill=MUTED)
    plot = Plot(svg, x0, 270, x1 - x0, 130, (0, scale_len * 1e6), (0, 1))
    for a, b in edges:
        svg.rect(plot.x(a * 1e6), plot.y(1), plot.x(b * 1e6) - plot.x(a * 1e6), plot.h,
                 fill=LAND)
    plot.axes([0, 2, 4, 6, 8, 10, 12], [0, 0.5, 1], "Position along the centre track (µm)",
              "Light", yfmt=lambda t: f"{t:g}")
    plot.curve(grid * 1e6, current, stroke=BLUE, width=2.5)
    svg.text(x0, 458, "Shaded: the pits. Blue: the light returned to the detector. The "
             "shorter pits (white) give a smaller swing.", size=12)
    return svg.write()


def lens_polygon(cx_a, cx_b, cy, r):
    """The overlap of two circles of radius r centred at (cx_a, cy) and (cx_b, cy)."""
    theta = np.linspace(0, 2 * np.pi, 361)
    points = []
    for c, other in ((cx_a, cx_b), (cx_b, cx_a)):
        xs, ys = c + r * np.cos(theta), cy + r * np.sin(theta)
        keep = (xs - other) ** 2 + (ys - cy) ** 2 <= r * r * (1 + 1e-9)
        points += list(zip(xs[keep], ys[keep]))
    if not points:
        return [], []
    mx = (cx_a + cx_b) / 2
    points.sort(key=lambda p: math.atan2(p[1] - cy, p[0] - mx))
    return [p[0] for p in points], [p[1] for p in points]


def pupil_orders() -> str:
    """S11: the zeroth and first diffracted orders in the lens's pupil.

    A pattern of spatial frequency f along the track diffracts the light
    into orders shifted by λf/NA pupil radii. Only where a first order
    overlaps the zeroth inside the lens do the two interfere into signal, so
    the response is (for a weak pattern) the Gaussian-weighted overlap, and
    it vanishes at λf/NA = 2: the cut-off 2NA/λ.
    """
    na, wavelength = 0.40, 632.8e-9
    cases = [(300, "300 cycles/mm"), (820, "820 cycles/mm (NTSC carrier, 55 mm)"),
             (1200, "1200 cycles/mm")]
    svg = Svg(780, 250, "Diffracted orders in the lens pupil")
    r = 36.0
    for i, (f_mm, label) in enumerate(cases):
        shift = wavelength * f_mm * 1e3 / na
        cx, cy = 130 + 260 * i, 80
        d = shift * r
        svg.add(f'<circle cx="{f1(cx)}" cy="{f1(cy)}" r="{f1(r)}" fill="{BLUE}" '
                f'fill-opacity="0.12" stroke="none"/>')
        for side in (-1, 1):
            xs, ys = lens_polygon(cx, cx + side * d, cy, r)
            if xs:
                svg.polygon(xs, ys, fill=GREEN, opacity=0.55)
        svg.circle(cx, cy, r, stroke=BLUE, width=2.0)
        for side in (-1, 1):
            svg.circle(cx + side * d, cy, r, stroke=ORANGE, width=1.8, dash="5 3")
            svg.text(cx + side * d, cy - r - 6, "+1" if side > 0 else "−1", anchor="middle",
                     size=11, fill=ORANGE)
        svg.text(cx, cy + 4, "0", anchor="middle", size=12, fill=BLUE, weight="bold")
        h = rf_analysis.readout_transfer_spatial(f_mm * 1e3)
        svg.text(cx, cy + r + 26, label, anchor="middle", size=12)
        svg.text(cx, cy + r + 44, f"shift λf/NA = {shift:.2f} · response H = {h:.2f}",
                 anchor="middle", size=12, fill=MUTED)
    legend(svg, 40, 196, [("zeroth order = the lens pupil (the light the detector collects)",
                           BLUE, None),
                          ("first orders, diffracted by the pits", ORANGE, "5 3")])
    svg.rect(450, 184, 26, 12, fill=GREEN, opacity=0.55)
    svg.text(482, 195, "overlap: the only light that carries the signal", size=12)
    svg.text(450, 214, "At λf/NA = 2 (f = 2NA/λ = 1264 per mm) the overlap", size=12)
    svg.text(450, 230, "vanishes: the readout's cut-off.", size=12)
    return svg.write()


def readout_transfer() -> str:
    """S11: H against spatial frequency, nominal and aberrated."""
    nus = np.linspace(0, 1264, 80)
    nominal = [rf_analysis.readout_transfer_spatial(v * 1e3) for v in nus]
    focus = rf_analysis.pupil_aberration(1.3e-6, 0.0, 0.0)
    tilt = rf_analysis.pupil_aberration(0.0, 0.0, 10e-3)
    defocused = [abs(rf_analysis.readout_transfer_aberrated(v * 1e3, focus, order=96))
                 for v in nus]
    tilted = [abs(rf_analysis.readout_transfer_aberrated(v * 1e3, tilt, order=96))
              for v in nus]
    svg = Svg(720, 360, "Readout transfer function")
    plot = Plot(svg, 80, 30, 600, 240, (0, 1300), (0, 1.0))
    plot.axes(range(0, 1301, 200), [0, 0.2, 0.4, 0.6, 0.8, 1.0],
              "Spatial frequency along the track (cycles per mm)", "Response",
              yfmt=lambda t: f"{t:.1f}")
    for lo, hi, label in [(279, 341, "NTSC carrier, CAV 145 mm"), (735, 899, "NTSC carrier, CAV 55 mm")]:
        svg.rect(plot.x(lo), plot.y(1.0), plot.x(hi) - plot.x(lo), plot.h, fill=GREEN,
                 opacity=0.1)
        svg.text(plot.x((lo + hi) / 2), plot.y0 - 6, label, anchor="middle", size=11,
                 fill=GREEN)
    svg.line(plot.x(1264), plot.y(0), plot.x(1264), plot.y(1), stroke=MUTED, dash="3 3")
    svg.text(plot.x(1264) - 4, plot.y(0.3), "cut-off 2NA/λ", anchor="end", size=11, fill=MUTED)
    plot.curve(nus, nominal, stroke=BLUE, width=2.5)
    plot.curve(nus, defocused, stroke=ORANGE, width=2.5, dash="6 3")
    plot.curve(nus, tilted, stroke=PURPLE, width=2.5, dash="2 3")
    legend(svg, plot.x(880), plot.y(0.9), [
        ("in focus, no tilt", BLUE, None),
        ("focus error 1.3 µm", ORANGE, "6 3"),
        ("tangential tilt 10 mrad", PURPLE, "2 3"),
    ])
    svg.text(80, 340, "The FM spectrum sits high on this curve at the inner radius, so its "
             "upper sidebands come out weaker than the lower.", size=12)
    return svg.write()


# ---------------------------------------------------------------------------
# Noise, crosstalk and the player (S9, S11, S12)
# ---------------------------------------------------------------------------

def surface_noise() -> str:
    """S9/S11: the surface noise's density against frequency at two radii."""
    table = rf_analysis.RoughnessTable()
    carrier = 0.5 * rf_analysis.reference_carrier_amplitude() ** 2
    svg = Svg(720, 380, "Surface noise spectrum")
    plot = Plot(svg, 80, 30, 600, 250, (0, 20), (-100, -40))
    plot.axes(range(0, 21, 2), range(-100, -39, 10), "Frequency (MHz)",
              "Noise in 30 kHz (dB re carrier)")
    lo, hi = 7.6, 9.3
    svg.rect(plot.x(lo), plot.y0, plot.x(hi) - plot.x(lo), plot.h, fill=GREEN, opacity=0.1)
    svg.text(plot.x((lo + hi) / 2), plot.y0 - 6, "NTSC carrier", anchor="middle", size=11,
             fill=GREEN)
    fc = 2 * 0.40 / rf_analysis.READOUT_WAVELENGTH_M
    for radius, colour, dash in ((0.055, BLUE, None), (0.145, ORANGE, "6 3")):
        v = 2 * math.pi * radius / rf_analysis.NTSC_FRAME_PERIOD_S
        # Up to the cut-off fc·v, or the plot's −100 dB floor.
        freqs = np.linspace(0.05e6, min(20e6, 0.999 * fc * v), 240)
        density = rf_analysis.surface_noise_density(freqs, v, 60.0, table)
        level = 10 * np.log10(np.maximum(density * 30e3 / carrier, 1e-30))
        keep = level >= -100
        plot.curve(freqs[keep] / 1e6, level[keep], stroke=colour, width=2.5, dash=dash)
    detector = 10 * math.log10(rf_analysis.detector_noise_density(70.0) * 30e3 / carrier)
    plot.curve([0, 20], [detector, detector], stroke=PURPLE, width=2.0, dash="2 3")
    cutoff = fc * 2 * math.pi * 0.055 / rf_analysis.NTSC_FRAME_PERIOD_S / 1e6
    svg.line(plot.x(cutoff), plot.y(-100), plot.x(cutoff), plot.y(-40), stroke=MUTED,
             dash="3 3")
    svg.text(plot.x(cutoff) + 4, plot.y(-96), "cut-off at 55 mm", size=11, fill=MUTED)
    legend(svg, plot.x(14.3), plot.y(-78), [
        ("surface noise, NTSC CAV 55 mm", BLUE, None),
        ("surface noise, NTSC CAV 145 mm", ORANGE, "6 3"),
        ("detector noise, 70 dB", PURPLE, "2 3"),
    ])
    svg.text(80, 335, "Surface noise at noise_cnr_db = 60, relative to the reference carrier. "
             "Read through the spot, it falls", size=12)
    svg.text(80, 353, "towards the readout cut-off; the faster track at 145 mm spreads it "
             "over a wider band, lower at low frequencies.", size=12)
    return svg.write()


def crosstalk() -> str:
    """S11: each neighbour's crosstalk against track pitch, at two radii."""
    depth = rf_analysis.READOUT_WAVELENGTH_M / (4 * rf_analysis.SUBSTRATE_INDEX)
    width, wall = 0.8e-6, depth * math.tan(math.radians(45))
    pitches = np.linspace(1.3, 2.1, 41)
    svg = Svg(720, 380, "Crosstalk against track pitch")
    plot = Plot(svg, 80, 30, 600, 250, (1.3, 2.1), (-80, -30))
    plot.axes([1.3, 1.4, 1.5, 1.6, 1.7, 1.8, 1.9, 2.0, 2.1], range(-80, -29, 10),
              "Track pitch (µm)", "Crosstalk of one neighbour (dB)",
              xfmt=lambda t: f"{t:.1f}")
    svg.rect(plot.x(1.4), plot.y0, plot.x(2.0) - plot.x(1.4), plot.h, fill=GREEN, opacity=0.08)
    svg.text(plot.x(1.7), plot.y0 - 6, "IEC 60857 and IEC 60856 §4.15: 1.4–2.0 µm", anchor="middle",
             size=11, fill=GREEN)
    for radius, colour, dash in ((0.055, BLUE, None), (0.145, ORANGE, "6 3")):
        v = 2 * math.pi * radius / rf_analysis.NTSC_FRAME_PERIOD_S
        nu = 8.1e6 / v
        on = rf_analysis.readout_transfer_pit(nu, width, wall)
        level = [20 * math.log10(max(abs(rf_analysis.readout_transfer_pit(
            nu, width, wall, offset_m=p * 1e-6) / on), 1e-4)) for p in pitches]
        plot.curve(pitches, np.maximum(level, -80), stroke=colour, width=2.5, dash=dash)
    legend(svg, plot.x(1.83), plot.y(-34), [
        ("NTSC blanking carrier, CAV 55 mm", BLUE, None),
        ("NTSC blanking carrier, CAV 145 mm", ORANGE, "6 3"),
    ])
    svg.text(80, 335, "0.8 µm pits with 45° walls, read on the track centre. The spot's "
             "side-lobes make the level rise", size=12)
    svg.text(80, 353, "and fall with pitch rather than fall steadily; the dips are where a "
             "neighbour's signal cancels.", size=12)
    return svg.write()


# BBC RD 1986/01 Fig. 8 as digitised (scripts/fit_vlp830_response.py).
FIGURE_8_POINTS = [
    (1, 0.0), (2, -0.1), (3, -0.1), (4, -0.1), (5, -0.1), (6, -0.2), (7, -0.2), (8, -0.3),
    (9, -0.3), (10, -0.3), (11, -0.5), (12, -0.6), (13, -0.9), (14, -1.2), (15, -1.8),
    (16, -2.4), (17, -3.4), (18, -4.1), (19, -5.4), (20, -6.8), (21, -7.4), (22, -8.7),
    (23, -9.4), (24, -10.8),
]


def vlp830_response() -> str:
    """S12: the bbc_vlp830 profile against the digitised BBC Fig. 8."""
    freqs = np.linspace(0.0, 30e6, 301)
    response = 20 * np.log10(np.abs(rf_analysis.vlp830_response(freqs)))
    svg = Svg(720, 378, "Player profile bbc_vlp830")
    plot = Plot(svg, 80, 30, 600, 240, (0, 30), (-16, 2))
    plot.axes(range(0, 31, 5), range(-16, 3, 4), "Frequency (MHz)", "Response (dB)")
    svg.rect(plot.x(3.9), plot.y0, plot.x(13.5) - plot.x(3.9), plot.h, fill=GREEN, opacity=0.08)
    svg.text(plot.x(8.7), plot.y0 - 6, "NTSC FM signal: carrier and sidebands", anchor="middle",
             size=11, fill=GREEN)
    plot.curve(freqs / 1e6, response, stroke=BLUE, width=2.5)
    for mhz, db in FIGURE_8_POINTS:
        svg.circle(plot.x(mhz), plot.y(db), 3.0, fill=PANEL, stroke=ORANGE, width=1.5)
    legend(svg, plot.x(1.0), plot.y(-10), [("fitted response (minimum phase)", BLUE, None)])
    svg.circle(plot.x(1.0) + 13, plot.y(-10) + 14, 3.0, fill=PANEL, stroke=ORANGE, width=1.5)
    svg.text(plot.x(1.0) + 32, plot.y(-10) + 18, "BBC RD 1986/01 Fig. 8, digitised", size=12)
    svg.text(80, 340, "A real pole at 13.17 MHz and a pole pair at 16.63 MHz (Q 1.14), "
             "about 22 ns of delay:", size=12)
    svg.text(80, 358, "−0.23 dB at the NTSC blanking carrier (8.1 MHz), −0.19 dB at "
             "PAL's (7.1 MHz).", size=12)
    return svg.write()


# ---------------------------------------------------------------------------
# Audio and EFM (A2–A4, E2, S6)
# ---------------------------------------------------------------------------

def minus(t) -> str:
    return f"{t:g}".replace("-", "−")


def cx_static_curve() -> str:
    """A2: the model's steady output against IEC 60857 Figure B1."""
    svg = Svg(720, 380, "CX compression: the static curve against IEC 60857 and IEC 60856 Figure B1")
    plot = Plot(svg, 80, 30, 600, 250, (-70, 0), (-50, 0))
    plot.axes(range(-70, 1, 10), range(-50, 1, 10), "Input level (dB re 100 % modulation)",
              "Output level (dB)", xfmt=minus, yfmt=minus)
    knee_out = 20 * math.log10(cx_model.V_K)  # −21.94 dB: output at the knee
    knee_in = 2 * knee_out  # 2:1 above it
    plot.curve([-70, knee_in, 0], [-70 - knee_in + knee_out, knee_out, 0], stroke=MUTED,
               width=1.5, dash="6 4")
    k = cx_model.rectifier_scale()
    levels = sorted({-70.0, -60.0, knee_in, *np.arange(-55.0, 0.1, 2.5)})
    for f, colour in ((1e3, BLUE), (100.0, ORANGE)):
        plot.curve(levels, [cx_model.steady_output_db(v, f, k) for v in levels],
                   stroke=colour, width=2.5)
    legend(svg, plot.x(-36), plot.y(-34), [("1 kHz, the model", BLUE, None),
                                           ("100 Hz, the model", ORANGE, None),
                                           ("Figure B1: 2:1 above the knee, linear below",
                                            MUTED, "6 4")])
    svg.circle(plot.x(knee_in), plot.y(knee_out), 4, fill=MUTED, stroke=PANEL)
    svg.text(plot.x(knee_in) + 8, plot.y(knee_out) + 18, f"knee: {minus(round(knee_in, 2))} dB "
             f"in, {minus(round(knee_out, 2))} dB out", size=12, fill=MUTED)
    svg.text(80, 340, "Steady state of each tone. Below the knee the gain is +21.94 dB; "
             "above it the output rises 1 dB per 2 dB.", size=12)
    svg.text(80, 358, "The 500 Hz high-pass hides low notes from the control path, so they "
             "are compressed less.", size=12, fill=MUTED)
    return svg.write()


def audio_pre_emphasis() -> str:
    """A3: IEC 60857 Figure 5, 1 + jωt₁, and the §8.1 limit for a full-scale tone."""
    svg = Svg(720, 360, "Audio pre-emphasis: IEC 60857 and IEC 60856 Figure 5")
    plot = Plot(svg, 80, 30, 600, 230, (20, 20e3), (0, 20), xlog=True)
    plot.axes([20, 50, 100, 200, 500, 1e3, 2e3, 5e3, 10e3, 20e3], range(0, 21, 4),
              "Audio frequency (Hz, logarithmic)", "Gain (dB)",
              xfmt=lambda t: f"{t / 1e3:g}k" if t >= 1e3 else f"{t:g}")
    fs = np.logspace(math.log10(20), math.log10(20e3), 240)

    def gain(t1):
        return 20 * np.log10(np.abs(1 + 2j * np.pi * fs * t1))

    for t1 in (73.5e-6, 76.5e-6):
        plot.curve(fs, gain(t1), stroke=ORANGE, width=1, dash="3 3")
    plot.curve(fs, gain(75e-6), stroke=ORANGE, width=2.5)
    limit = 20 * math.log10(1.5)
    plot.curve([20, 20e3], [limit, limit], stroke=RED, width=1.2, dash="6 4")
    f_limit = math.sqrt(1.5 ** 2 - 1) / (2 * math.pi * 75e-6)
    svg.circle(plot.x(f_limit), plot.y(limit), 4, fill=RED, stroke=PANEL)
    svg.text(plot.x(25), plot.y(limit) - 8, "a full-scale tone reaches ±150 kHz (§8.1)",
             size=12, fill=RED)
    svg.text(plot.x(f_limit) + 8, plot.y(limit) + 18, f"{f_limit / 1e3:.2f} kHz", size=12,
             fill=RED)
    f0 = 1 / (2 * math.pi * 75e-6)
    svg.line(plot.x(f0), plot.y(0), plot.x(f0), plot.y(20), stroke=MUTED, dash="2 3")
    svg.text(plot.x(f0) + 4, plot.y(17), f"zero {f0 / 1e3:.2f} kHz", size=12, fill=MUTED)
    svg.text(80, 320, "t₁ = 75 µs (solid) and the ±1.5 µs tolerance (dashed). Full scale "
             "deviates ±100 kHz at low frequencies,", size=12)
    svg.text(80, 338, "so the gain above 3.52 dB is where a full-scale tone would break "
             "the §8.1 limit.", size=12, fill=MUTED)
    return svg.write()


def low_band() -> str:
    """A4, E2, S6: where the subcarriers and the EFM sit below the video carrier."""
    svg = Svg(720, 340, "The low band: EFM, the audio subcarriers and the video carrier")
    plot = Plot(svg, 80, 40, 600, 200, (0, 10), (-60, 30))
    plot.axes(range(0, 11, 1), range(-60, 31, 15), "Frequency (MHz)",
              "EFM filters (dB re 0.5 MHz)", yfmt=minus)
    fs = np.linspace(0.02e6, 3.5e6, 350)
    h = np.abs(audio_efm_derivations.efm_shaper(fs))
    ref = abs(audio_efm_derivations.efm_shaper(np.array([0.5e6]))[0])
    plot.curve(fs / 1e6, np.maximum(20 * np.log10(h / ref), -60), stroke=GREEN, width=2.5)
    svg.text(plot.x(0.25), plot.y(22), "EFM, filtered (E2)", size=12, fill=GREEN)
    fh = 4.5e6 / 286
    for name, fa in (("I", 146.25 * fh), ("II", 178.75 * fh)):
        a, b = (fa - 150e3) / 1e6, (fa + 150e3) / 1e6
        svg.rect(plot.x(a), plot.y0, plot.x(b) - plot.x(a), plot.h, fill=BLUE, opacity=0.15)
        svg.line(plot.x(fa / 1e6), plot.y0, plot.x(fa / 1e6), plot.y0 + plot.h, stroke=BLUE,
                 width=2)
        svg.text(plot.x(fa / 1e6) + (-4 if name == "I" else 4), plot.y0 - 6,
                 f"{name} {fa / 1e6:.3f}", anchor="end" if name == "I" else "start", size=12,
                 fill=BLUE)
    a, b = 7.614, 9.314
    svg.rect(plot.x(a), plot.y0, plot.x(b) - plot.x(a), plot.h, fill=ORANGE, opacity=0.15)
    svg.text(plot.x((a + b) / 2), plot.y0 - 6, "video carrier 7.6–9.3", anchor="middle",
             size=12, fill=ORANGE)
    svg.text(80, 300, "Subcarriers: ±150 kHz, the §8.1 peak deviation (shaded). EFM: the "
             "Figure 23 low-pass, the Figure 24 high-pass", size=12)
    svg.text(80, 318, "and shelf. The carrier's FM sidebands, not drawn, extend about 4 MHz "
             "either side.", size=12, fill=MUTED)
    return svg.write()


def subcarrier_line_db(a: float, m: int, n: int, grid: int = 512) -> float:
    """S6 note, "Analogue level": the baseband line at m·f_I + n·f_II of the cut
    pit pattern, re the carrier line, for unmodulated subcarriers of amplitude a:
    20·log10(|2·E[arcsin(x)·cos(mθ_I + nθ_II)]| / (2·E[√(1 − x²)])),
    x = a·(cos θ_I + cos θ_II), by the periodic trapezoidal rule."""
    th = 2 * np.pi * np.arange(grid) / grid
    t1, t2 = np.meshgrid(th, th, indexing="ij")
    x = a * (np.cos(t1) + np.cos(t2))
    line = 2 * np.mean(np.arcsin(x) * np.cos(m * t1 + n * t2))
    return 20 * math.log10(abs(line) / (2 * np.mean(np.sqrt(1 - x ** 2))))


def subcarrier_amplitude(level_db: float) -> float:
    """S6 note: a_A whose subcarrier line is `level_db`, by the secant method."""
    a0, a1 = 0.09, 0.11
    l0, l1 = subcarrier_line_db(a0, 1, 0), subcarrier_line_db(a1, 1, 0)
    for _ in range(30):
        if abs(l1 - level_db) < 1e-12:
            break
        a0, a1 = a1, a1 + (level_db - l1) * (a1 - a0) / (l1 - l0)
        l0, l1 = l1, subcarrier_line_db(a1, 1, 0)
    return a1


def low_band_pal() -> str:
    """A4, S6 (PAL): the subcarriers below the PAL video carrier, at their levels."""
    svg = Svg(720, 340, "The low band on PAL: the audio subcarriers and the video carrier")
    plot = Plot(svg, 80, 40, 600, 200, (0, 10), (-100, 0))
    plot.axes(range(0, 11, 1), range(-100, 1, 20), "Frequency (MHz)",
              "Level (dB re the carrier)", yfmt=minus)
    fh = 15625.0
    f1, f2 = 43.75 * fh, 68.25 * fh  # IEC 60856 §8
    a = subcarrier_amplitude(-26.0)  # IEC 60856 §7.2.2
    for name, fa in (("I", f1), ("II", f2)):
        lo, hi = (fa - 150e3) / 1e6, (fa + 150e3) / 1e6
        svg.rect(plot.x(lo), plot.y0, plot.x(hi) - plot.x(lo), plot.h, fill=BLUE, opacity=0.15)
        svg.line(plot.x(fa / 1e6), plot.y(-100), plot.x(fa / 1e6),
                 plot.y(subcarrier_line_db(a, 1, 0)), stroke=BLUE, width=2.5)
        svg.text(plot.x(fa / 1e6) + (-4 if name == "I" else 4), plot.y0 - 6,
                 f"{name} {fa / 1e6:.3f}", anchor="end" if name == "I" else "start", size=12,
                 fill=BLUE)
    for m, n in ((2, -1), (-1, 2)):
        f = (m * f1 + n * f2) / 1e6
        svg.line(plot.x(f), plot.y(-100), plot.x(f), plot.y(subcarrier_line_db(a, m, n)),
                 stroke=MUTED, width=2)
    level = subcarrier_line_db(a, 2, -1)
    svg.text(plot.x(1.55), plot.y(-80), f"third order, 2·I − II and 2·II − I: "
             f"{level:.1f} dB".replace("-", "−"), size=12, fill=MUTED)
    svg.text(plot.x(1.25), plot.y(-22), f"−26 dB (a = {a:.6f})", size=12, fill=BLUE)
    lo, hi = 7.1 - 0.3 * 8 / 7, 7.9  # sync tip to white (IEC 60856 §9.2.2, §9.2.3)
    svg.rect(plot.x(lo), plot.y0, plot.x(hi) - plot.x(lo), plot.h, fill=ORANGE, opacity=0.15)
    svg.text(plot.x((lo + hi) / 2), plot.y0 - 6, f"video carrier {lo:.2f}–{hi:.1f}",
             anchor="middle", size=12, fill=ORANGE)
    svg.text(80, 300, "Subcarriers: ±150 kHz, the §8.1 peak deviation (shaded). Lines: the "
             "cut pit pattern with silent audio.", size=12)
    svg.text(80, 318, "A PAL disc carries these or the EFM, never both (Amendment 2 §13.4). "
             "The carrier's FM sidebands are not drawn.", size=12, fill=MUTED)
    return svg.write()


def low_band_pal_efm() -> str:
    """E2, S6 (PAL): the EFM below the PAL video carrier, with no subcarriers."""
    svg = Svg(720, 340, "The low band on a PAL disc with EFM: the EFM and the video carrier")
    plot = Plot(svg, 80, 40, 600, 200, (0, 10), (-60, 30))
    plot.axes(range(0, 11, 1), range(-60, 31, 15), "Frequency (MHz)",
              "EFM filters (dB re 0.5 MHz)", yfmt=minus)
    fs = np.linspace(0.02e6, 3.5e6, 350)
    h = np.abs(audio_efm_derivations.efm_shaper(fs))
    ref = abs(audio_efm_derivations.efm_shaper(np.array([0.5e6]))[0])
    plot.curve(fs / 1e6, np.maximum(20 * np.log10(h / ref), -60), stroke=GREEN, width=2.5)
    svg.text(plot.x(1.25), plot.y(10), "EFM, filtered (E2)", size=12, fill=GREEN)
    fh = 15625.0
    for name, fa in (("I", 43.75 * fh), ("II", 68.25 * fh)):  # IEC 60856 §8
        svg.line(plot.x(fa / 1e6), plot.y0, plot.x(fa / 1e6), plot.y0 + plot.h, stroke=MUTED,
                 dash="2 3")
        svg.text(plot.x(fa / 1e6) + (-4 if name == "I" else 4), plot.y0 - 6,
                 f"{name} {fa / 1e6:.3f}", anchor="end" if name == "I" else "start", size=12,
                 fill=MUTED)
    lo, hi = 7.1 - 0.3 * 8 / 7, 7.9  # sync tip to white (IEC 60856 §9.2.2, §9.2.3)
    svg.rect(plot.x(lo), plot.y0, plot.x(hi) - plot.x(lo), plot.h, fill=ORANGE, opacity=0.15)
    svg.text(plot.x((lo + hi) / 2), plot.y0 - 6, f"video carrier {lo:.2f}–{hi:.1f}",
             anchor="middle", size=12, fill=ORANGE)
    svg.text(80, 300, "Dashed: where the audio subcarriers would be; with EFM they are not "
             "recorded (Amendment 2 §13.4).", size=12)
    svg.text(80, 318, "EFM: the Figure 24 low-pass, the Figure 25 high-pass and shelf, "
             "at −27 dB. FM sidebands not drawn.", size=12, fill=MUTED)
    return svg.write()


def efm_low_pass() -> str:
    """E2: the Figure 23 low-pass against the §13.1.2 table, magnitude and delay."""
    svg = Svg(720, 380, "EFM low-pass: IEC 60857 Amendment 2 Figure 23 (IEC 60856 Figure 24) against §13.1.2")
    mag = Plot(svg, 70, 30, 270, 260, (0, 3), (-60, 5))
    mag.axes([0, 0.5, 1, 1.5, 2, 2.5, 3], range(-60, 1, 10), "Frequency (MHz)",
             "Magnitude (dB re 0.5 MHz)", xfmt=lambda t: f"{t:g}", yfmt=minus)
    fs = np.linspace(0.01e6, 3e6, 300)
    ref = abs(audio_efm_derivations.lowpass([0.5e6])[0])
    db = 20 * np.log10(np.abs(audio_efm_derivations.lowpass(fs)) / ref)
    svg.rect(mag.x(0.0), mag.y(0.5), mag.x(1.6) - mag.x(0.0), mag.y(-0.5) - mag.y(0.5),
             fill=GREEN, opacity=0.35)
    svg.rect(mag.x(2.3), mag.y(-50), mag.x(3.0) - mag.x(2.3), mag.y(-60) - mag.y(-50),
             fill=RED, opacity=0.18)
    for f, lo, hi in ((1.75, -3.5, -2.5), (2.0, -28, -24)):
        svg.line(mag.x(f), mag.y(lo), mag.x(f), mag.y(hi), stroke=GREEN, width=6)
    mag.curve(fs / 1e6, np.maximum(db, -60), stroke=BLUE, width=2.2)
    svg.text(mag.x(2.35), mag.y(-55), "< −50 dB", size=11, fill=RED)
    gd = Plot(svg, 430, 30, 260, 260, (0, 1.6), (-450, 50))
    gd.axes([0, 0.4, 0.8, 1.2, 1.6], range(-450, 51, 100), "Frequency (MHz)",
            "Delay re 0.5 MHz (ns)", xfmt=lambda t: f"{t:g}", yfmt=minus)
    fg = np.linspace(0.05e6, 1.5e6, 150)
    tau0 = audio_efm_derivations.group_delay(np.array([0.5e6]), audio_efm_derivations.ALL_SECTIONS)[0]
    tau = (audio_efm_derivations.group_delay(fg, audio_efm_derivations.ALL_SECTIONS) - tau0) * 1e9
    for f, nominal, tol in ((0.1, 0, 20), (0.8, -50, 20), (1.0, -100, 50), (1.2, -180, 50),
                            (1.4, -350, 75)):
        svg.line(gd.x(f), gd.y(nominal - tol), gd.x(f), gd.y(nominal + tol), stroke=GREEN,
                 width=6)
    gd.curve(fg / 1e6, tau, stroke=BLUE, width=2.2)
    svg.text(70, 340, "Green: the §13.1.2 limits (passband, −3 dB at 1.75 MHz, −26 dB at "
             "2 MHz, delay points); red: the stop band.", size=12)
    svg.text(70, 358, "The delay falls with frequency: a pre-distortion for the player's own "
             "low-pass.", size=12, fill=MUTED)
    return svg.write()


def efm_shaping() -> str:
    """E2: the whole EFM chain, the low-pass with Figure 24's high-pass and shelf."""
    svg = Svg(720, 340, "EFM filters: IEC 60857 Amendment 2 Figures 23 and 24 (IEC 60856 Figures 24 and 25)")
    plot = Plot(svg, 80, 30, 600, 210, (1e3, 4e6), (-50, 5), xlog=True)
    plot.axes([1e3, 1e4, 1e5, 1e6, 4e6], range(-50, 1, 10), "Frequency (Hz, logarithmic)",
              "Gain (dB)", xfmt=lambda t: {1e3: "1k", 1e4: "10k", 1e5: "100k", 1e6: "1M",
                                           4e6: "4M"}[t], yfmt=minus)
    fs = np.logspace(3, math.log10(4e6), 300)
    db = 20 * np.log10(np.abs(audio_efm_derivations.efm_shaper(fs)))
    plot.curve(fs, np.maximum(db, -50), stroke=GREEN, width=2.5)
    for t, label in ((75e-6, "high-pass 2.1 kHz"), (5e-6, "shelf pole 31.8 kHz"),
                     (318e-9, "shelf zero 500 kHz")):
        f = 1 / (2 * math.pi * t)
        svg.line(plot.x(f), plot.y(-50), plot.x(f), plot.y(5), stroke=MUTED, dash="2 3")
        svg.text(plot.x(f) + 4, plot.y(-44), label, size=12, fill=MUTED)
    svg.text(80, 300, "The shelf falls 23.9 dB (t₂/t₃ = 15.7) between 31.8 kHz and 500 kHz; "
             "the low-pass cuts off at 1.75 MHz.", size=12)
    svg.text(80, 318, "The level on the disc is set in Signal combination, not here.", size=12,
             fill=MUTED)
    return svg.write()


def pulse_width_modulation() -> str:
    """S6, S7: a slice level s moves both edges of each pit, d = arccos(s)/π."""
    svg = Svg(720, 320, "Pulse-width modulation: the slice level moves both pit edges")
    x0, x1 = 90, 690
    n = 2400
    u = np.linspace(0, 1, n)
    phase = 2 * np.pi * 14 * u
    wave = np.cos(phase)
    s = -0.55 * np.sin(2 * np.pi * 1.0 * u)  # exaggerated: the real |s| is about 0.1
    mid = 90
    svg.line(x0, mid, x1, mid, stroke=GRID)
    svg.text(x0 - 10, mid + 4, "cos φ", anchor="end")
    svg.polyline(x0 + u * (x1 - x0), mid - 50 * wave, stroke=BLUE, width=1.8)
    svg.polyline(x0 + u * (x1 - x0), mid - 50 * s, stroke=ORANGE, width=2.2, dash="6 3")
    svg.text(x1 + 4, mid - 50 * s[-1] + 4, "s", size=13, fill=ORANGE)
    pit = wave > s
    track = 200
    svg.text(x0 - 10, track + 4, "track", anchor="end")
    svg.rect(x0, track - 12, x1 - x0, 24, fill=LAND)
    start = None
    for i in range(n):
        if pit[i] and start is None:
            start = i
        if (not pit[i] or i == n - 1) and start is not None:
            a, b = x0 + u[start] * (x1 - x0), x0 + u[i] * (x1 - x0)
            svg.rect(a, track - 9, b - a, 18, fill=PIT, rx=3)
            start = None
    svg.text(x0, 250, "A pit is cut while cos φ > s: long pits where s is low, short where it "
             "is high.", size=12)
    svg.text(x0, 268, "The pit centres stay on the carrier's cycles, so the video is "
             "unchanged; the duty cycle d = arccos(s)/π", size=12)
    svg.text(x0, 286, "carries the audio and EFM. (s exaggerated about five times, cycles "
             "drawn far fewer.)", size=12, fill=MUTED)
    return svg.write()


FIGURES = {
    "group-delay.svg": group_delay,
    "group-delay-pal.svg": group_delay_pal,
    "pre-emphasis.svg": pre_emphasis,
    "pre-emphasis-pal.svg": pre_emphasis_pal,
    "fm-modulation.svg": fm_modulation,
    "fm-modulation-pal.svg": fm_modulation_pal,
    "recording-limiter.svg": recording_limiter,
    "cutting-spiral.svg": cutting_spiral,
    "cutting-exposure.svg": cutting_exposure,
    "replication.svg": replication,
    "pit-cross-section.svg": pit_cross_section,
    "pit-width-transfer.svg": pit_width_transfer,
    "phase-pits.svg": phase_pits,
    "eccentricity.svg": eccentricity,
    "focus-and-tilt.svg": focus_and_tilt,
    "loss-of-tracking.svg": loss_of_tracking,
    "readout-spot.svg": readout_spot,
    "pupil-orders.svg": pupil_orders,
    "readout-transfer.svg": readout_transfer,
    "surface-noise.svg": surface_noise,
    "crosstalk.svg": crosstalk,
    "vlp830-response.svg": vlp830_response,
    "cx-static-curve.svg": cx_static_curve,
    "audio-pre-emphasis.svg": audio_pre_emphasis,
    "low-band.svg": low_band,
    "low-band-pal.svg": low_band_pal,
    "low-band-pal-efm.svg": low_band_pal_efm,
    "efm-low-pass.svg": efm_low_pass,
    "efm-shaping.svg": efm_shaping,
    "pulse-width-modulation.svg": pulse_width_modulation,
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true",
                        help="fail if a committed figure differs from a fresh drawing")
    parser.add_argument("--only", nargs="*", help="draw only these figures")
    args = parser.parse_args()
    # Near the optical cut-off the adaptive quadrature cannot reach its
    # tolerance; the error is far below a pixel.
    warnings.simplefilter("ignore", integrate.IntegrationWarning)
    names = args.only or list(FIGURES)
    stale = []
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    for name in names:
        content = FIGURES[name]()
        path = OUTPUT_DIR / name
        if args.check:
            if not path.exists() or path.read_text(encoding="utf-8") != content:
                stale.append(name)
        else:
            path.write_text(content, encoding="utf-8")
            print(f"wrote {path.relative_to(OUTPUT_DIR.parent.parent.parent)}")
    if args.check:
        extra = sorted(p.name for p in OUTPUT_DIR.glob("*.svg") if p.name not in FIGURES)
        for name in stale:
            print(f"stale or missing: {name}")
        for name in extra:
            print(f"not drawn by this script: {name}")
        if stale or extra:
            print("redraw with: python3 -E -B scripts/doc_diagrams.py")
            return 1
        print(f"{len(names)} figures up to date")
    return 0


if __name__ == "__main__":
    sys.exit(main())
