# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Derivations behind the audio and EFM stage notes (plan Phase 1).

Written from IEC 60857 Amendment 2 and the stage notes alone; imports
nothing from ld-creator.

    python3 -E -B scripts/audio_efm_derivations.py lowpass
        Figure 23 netlist by nodal analysis: the response against the
        13.1.2 table, with and without the bridged-T C8/R1-R3/L4; the
        all-pass sections' f0 and Q; the high-frequency asymptote
        (E2 note).
    python3 -E -B scripts/audio_efm_derivations.py lowpass-cutoff
        The tolerance of efm_signal_shaper.low_pass_cutoff_mhz: the
        frequency scales of the whole netlist that keep every 13.1.2
        point the nominal network meets inside its limit (the 1.75 and
        2 MHz levels and the five delay points), and every 13.1.2 limit
        at the two edges (E2 note, "Cutoff tolerance").
    python3 -E -B scripts/audio_efm_derivations.py levels [--standard pal]
        The analogue subcarrier level a_A: closed form against an exact
        numerical spectrum of a synthetic PWM pit train (S6 note, plan
        Task 1.3). PAL: the IEC 60856 subcarriers and carrier, -26 dB
        only, since a PAL disc never carries analogue audio with EFM
        (Amendment 2 13.4).
    python3 -E -B scripts/audio_efm_derivations.py efm-level <file.efm>
        The EFM level a_E from a digital-silence t-value stream, as
        Figure 25 measures it (30 kHz RBW, 400-500 kHz); the spectrum's
        shape; the peak and rms of e(t) (S6 and E2 notes).
    python3 -E -B scripts/audio_efm_derivations.py efm-statistics <file.efm>
        The statistics S6 calibrates its levels on, from the reference
        digital-silence stream (tests/functional/projects/
        ntsc_efm_digital_silence_videosynth.yaml): P_RBW, and |e| over the
        whole stream after the filters have settled, as the rms value of
        each of 64 equal-probability bins (S6 note, "Levels with EFM").
    python3 -E -B scripts/audio_efm_derivations.py audio-floor <file.efm>
        The AU4 noise floor with EFM (S6 note, "The audio floor with EFM";
        outliers plan Task 2.6), from the .efm of
        tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml
        (its Silence section): the arcsin's terms in each subcarrier band,
        through the reference demodulator's FM demodulation, 20 Hz-20 kHz and
        the 8.3 de-emphasis, at the nominal levels and the Task 8.2 edges,
        against the reference demodulator's AU4.
    python3 -E -B scripts/audio_efm_derivations.py audio-floor-measure <ref.wav>...
        AU4 of reference-demodulator WAVs of that programme, split into the
        lines at |f_II - f_I - n*7350 Hz| and the rest.
    python3 -E -B scripts/audio_efm_derivations.py level-readings <silence.efm> <programme.efm>
            [--standard pal]
        The recorded levels under each reading of "in the recorded frequency
        spectrum" (the D4 pit pattern, the Figure 22 sum before the limiter,
        the read signal), and the Figure 25 EFM level as an rms, sample,
        peak or quasi-peak detector reads it; the mean EFM density over
        400-500 kHz on programme against digital silence (outliers plan
        Task 3.1). The first file is the reference digital silence, the
        second the .efm of ntsc_audio_efm_round_trip_videosynth.yaml. PAL:
        the PAL track speeds and carrier, and the whole programme stream
        (pal_efm_digital_silence and pal_efm_audio of tests/functional/
        projects, say).

efm-level and efm-statistics read only t-values, so they serve both
standards (the PAL reference digital silence is
tests/functional/projects/pal_efm_digital_silence_videosynth.yaml).
audio-floor is NTSC's alone: on PAL the analogue audio never shares the
disc with EFM.
"""

import sys
from dataclasses import dataclass

import numpy as np

FH = 4.5e6 / 286.0
F_BIT = 343343.0 / 1250.0 * FH  # Amd 2 13.2: 98 Fs, Fs = 7007/2500 fH



@dataclass(frozen=True)
class Standard:
    name: str
    carrier_hz: float  # the blanking carrier
    f_i: float
    f_ii: float
    frame_bits: float  # channel bits per video frame
    analogue_targets_db: tuple
    track_speeds: dict  # label -> m/s
    programme_frames: tuple | None  # None: the whole programme stream


NTSC = Standard('NTSC', 514.8 * FH, 146.25 * FH, 178.75 * FH, F_BIT * 1001 / 30000,
                (-26.0, -30.0),
                {'CAV 55 mm': 2 * np.pi * 0.055 * 30, 'CAV 74.6 mm': 2 * np.pi * 0.0746 * 30,
                 'CAV 96.3 mm': 2 * np.pi * 0.0963 * 30, 'CAV 145 mm': 2 * np.pi * 0.145 * 30,
                 'CLV 10.1 m/s': 10.1, 'CLV 11.4 m/s': 11.4},
                # The sections of ntsc_audio_efm_round_trip_videosynth.yaml whose EFM
                # is programme (pair 1 tones, sweep and multitone): frames [120, 300).
                (120, 300))
PAL_FH = 15625.0
# IEC 60856: blanking 7.1 MHz (454.4 fH), 8: 43.75 fH and 68.25 fH;
# Amd 2 13.2: 172 872 channel bits per frame; 4.7: CAV 25 rev/s, CLV
# 8.4-9.5 m/s.
PAL = Standard('PAL', 454.4 * PAL_FH, 43.75 * PAL_FH, 68.25 * PAL_FH, 172_872.0, (-26.0,),
               {'CAV 55 mm': 2 * np.pi * 0.055 * 25, 'CAV 145 mm': 2 * np.pi * 0.145 * 25,
                'CLV 8.4 m/s': 8.4, 'CLV 9.5 m/s': 9.5},
               None)
STANDARDS = {'ntsc': NTSC, 'pal': PAL}

F_C = 1.75e6  # Figure 23: Fc = 1.75 MHz, the whole filter's -3 dB point (13.1.2)
T1_HP, T2_PE, T3_PE = 75e-6, 5e-6, 318e-9  # Figure 24

# Figure 23 component table (normalised: 1 ohm, omega = 1 at Fc).
C = dict(C1=.7436, C2=.1272, C3=1.5438, C4=.3534, C5=1.3275, C6=.8921,
         C7=.2969, C8=15.201, C9=1.2480, C10=17.4938, C11=1.2598,
         C12=8.7066, C13=1.2668, C14=4.2967, C15=1.2761, C16=2.4248,
         C17=.9335, C18=.7558, C19=.7558, C20=1.1887, C21=.4792, C22=.4792)
L = dict(L1=1.3817, L2=1.3645, L3=.7020, L4=15.201, L5=1.248, L6=1.2599,
         L7=1.2668, L8=1.2761, L9=1.5116, L10=1.3114, L11=.9584, L12=1.4283)
T = dict(T1=17.4938, T2=8.7065, T3=4.2967, T4=2.4248)
R = dict(R1=.0575, R2=.0575, R3=8.266)
COUPLING = 1.0 - 1e-6  # centre-tapped coils, tightly coupled (k = 1 is singular)

ALL_SECTIONS = ('lp', 'bt', 'ap0', 'ap1', 'ap2', 'ap3', 'b1', 'b2')
TYPE_A = (('C9', 'C10', 'L5', 'T1'), ('C11', 'C12', 'L6', 'T2'),
          ('C13', 'C14', 'L7', 'T3'), ('C15', 'C16', 'L8', 'T4'))



def netlist(sections):
    """Elements of the Figure 23 chain; a section left out is a short."""
    short = 1e-9
    el = []
    if 'lp' in sections:
        el += [('C', 'in', '0', C['C1']), ('L', 'in', 'b', L['L1']),
               ('C', 'in', 'b', C['C2']), ('C', 'b', '0', C['C3']),
               ('L', 'b', 'c', L['L2']), ('C', 'b', 'c', C['C4']),
               ('C', 'c', '0', C['C5']), ('L', 'c', 'd', L['L3']),
               ('C', 'c', 'd', C['C6']), ('C', 'd', '0', C['C7'])]
    else:
        el.append(('R', 'in', 'd', short))
    if 'bt' in sections:
        el += [('C', 'd', 'e', C['C8']), ('R', 'd', 'm', R['R1']),
               ('R', 'm', 'e', R['R2']), ('R', 'm', 'n', R['R3']),
               ('L', 'n', '0', L['L4'])]
    else:
        el.append(('R', 'd', 'e', short))
    prev = 'e'
    for i, (cb, cs, ls, coil) in enumerate(TYPE_A):
        nxt, tap, low = 'p%d' % i, 't%d' % i, 'u%d' % i
        if 'ap%d' % i in sections:
            el += [('C', prev, nxt, C[cb]), ('M', prev, tap, tap, nxt, T[coil]),
                   ('C', tap, low, C[cs]), ('L', low, '0', L[ls])]
        else:
            el.append(('R', prev, nxt, short))
        prev = nxt
    if 'b1' in sections:
        el += [('L', prev, 'g', L['L9']), ('C', prev, 'g', C['C17']),
               ('C', prev, 'x', C['C18']), ('C', 'g', 'x', C['C19']),
               ('L', 'x', '0', L['L10'])]
    else:
        el.append(('R', prev, 'g', short))
    if 'b2' in sections:
        el += [('L', 'g', 'out', L['L11']), ('C', 'g', 'out', C['C20']),
               ('C', 'g', 'y', C['C21']), ('C', 'out', 'y', C['C22']),
               ('L', 'y', '0', L['L12'])]
    else:
        el.append(('R', 'g', 'out', short))
    return el


def network_response(el, w):
    """Modified nodal analysis, 1 ohm source and load; 0 dB in the passband."""
    nodes = sorted({n for e in el for n in e[1:-1] if n != '0'} | {'src'})
    idx = {n: i for i, n in enumerate(nodes)}
    branches = 1 + sum(1 for e in el if e[0] == 'L') + 2 * sum(1 for e in el if e[0] == 'M')
    size = len(nodes) + branches
    out = np.empty(len(w), complex)
    for i, ww in enumerate(np.atleast_1d(w)):
        s = 1j * ww
        a = np.zeros((size, size), complex)
        b = np.zeros(size, complex)

        def admit(p, q, y):
            for r, c, v in ((p, p, y), (q, q, y), (p, q, -y), (q, p, -y)):
                if r != '0' and c != '0':
                    a[idx[r], idx[c]] += v

        def branch(k, p, q):
            for node, sign in ((p, 1), (q, -1)):
                if node != '0':
                    a[idx[node], k] += sign
                    a[k, idx[node]] += sign

        admit('src', 'in', 1.0)
        admit('out', '0', 1.0)
        k = len(nodes)
        a[idx['src'], k] = a[k, idx['src']] = 1.0
        b[k] = 1.0
        k += 1
        for e in el:
            if e[0] == 'R':
                admit(e[1], e[2], 1.0 / e[3])
            elif e[0] == 'C':
                admit(e[1], e[2], s * e[3])
            elif e[0] == 'L':
                branch(k, e[1], e[2])
                a[k, k] -= s * e[3]
                k += 1
            else:  # centre-tapped coil: two halves, total inductance e[5]
                half = e[5] / (2.0 + 2.0 * COUPLING)
                mutual = COUPLING * half
                branch(k, e[1], e[2])
                branch(k + 1, e[3], e[4])
                a[k, k] -= s * half
                a[k + 1, k + 1] -= s * half
                a[k, k + 1] -= s * mutual
                a[k + 1, k] -= s * mutual
                k += 2
        out[i] = 2.0 * np.linalg.solve(a, b)[idx['out']]
    return out


def normalisation(sections=ALL_SECTIONS):
    """The frequency of omega = 1 that puts the chain's -3 dB (re 0.5 MHz) at Fc.

    The table is normalised, and Figure 23 gives only Fc = 1.75 MHz; 13.1.2
    puts -3 dB at 1.75 MHz. Taking omega = 1 at Fc itself would put -3 dB
    at 1.77 MHz (E2 note).
    """
    el = netlist(set(sections))

    def drop(fn):
        h = network_response(el, np.array([0.5e6, F_C]) / fn)
        return 20 * np.log10(abs(h[1]) / abs(h[0]))

    lo, hi = 0.9 * F_C, 1.1 * F_C
    for _ in range(60):
        mid = (lo + hi) / 2
        if drop(mid) < -3.0:
            lo = mid
        else:
            hi = mid
    return (lo + hi) / 2


def lowpass(f, sections=ALL_SECTIONS):
    return network_response(netlist(set(sections)), np.asarray(f) / normalisation_for(sections))


_NORM = {}


def normalisation_for(sections):
    key = tuple(sorted(sections))
    if key not in _NORM:
        _NORM[key] = normalisation(sections)
    return _NORM[key]


def group_delay(f, sections, df=0.1):
    p1 = np.angle(lowpass(f + df, sections))
    p0 = np.angle(lowpass(f - df, sections))
    return -np.angle(np.exp(1j * (p1 - p0))) / (2 * np.pi * 2 * df)


def efm_shaper(f, sections=ALL_SECTIONS, t2=T2_PE):
    w = 2 * np.pi * np.asarray(f, float)
    hp = 1j * w * T1_HP / (1 + 1j * w * T1_HP)
    pe = (1 + 1j * w * T3_PE) / (1 + 1j * w * t2)
    return lowpass(np.maximum(f, 1.0), sections) * hp * pe


def cmd_lowpass():
    table_mag = [(1.75e6, -3.0, 0.5), (2.0e6, -26.0, 2.0)]
    table_gd = [(0.1e6, 0, 20), (0.8e6, -50, 20), (1.0e6, -100, 50),
                (1.2e6, -180, 50), (1.4e6, -350, 75)]
    for label, secs in (('whole netlist', ALL_SECTIONS),
                        ('without the bridged-T', tuple(s for s in ALL_SECTIONS if s != 'bt'))):
        print('omega = 1 at %.5f MHz for the %s' % (normalisation_for(secs) / 1e6, label))
        ref = abs(lowpass([0.5e6], secs)[0])
        gd_ref = group_delay(np.array([0.5e6]), secs)[0]
        print('Figure 23, %s (relative to 0.5 MHz):' % label)
        fp = np.linspace(0.01e6, 1.6e6, 1600)
        mp = 20 * np.log10(np.abs(lowpass(fp, secs)) / ref)
        print('  passband to 1.6 MHz: %+.3f .. %+.3f dB, peak at %.2f MHz (limit +-0.5)'
              % (mp.min(), mp.max(), fp[mp.argmax()] / 1e6))
        for f, nom, tol in table_mag:
            m = 20 * np.log10(abs(lowpass([f], secs)[0]) / ref)
            print('  %.2f MHz: %+.2f dB (limit %+.1f +- %.1f)' % (f / 1e6, m, nom, tol))
        fs = np.linspace(2.3e6, 40e6, 20000)
        ms = 20 * np.log10(np.abs(lowpass(fs, secs)) / ref)
        peaks = [i for i in range(1, len(ms) - 1) if ms[i] > ms[i - 1] and ms[i] > ms[i + 1]]
        print('  stop-band peaks above 2.3 MHz (limit < -50): %s'
              % ', '.join('%+.2f dB at %.2f MHz' % (ms[i], fs[i] / 1e6) for i in peaks))
        for f, nom, tol in table_gd:
            g = (group_delay(np.array([f]), secs)[0] - gd_ref) * 1e9
            print('  delay %.1f MHz: %+.1f ns (limit %+d +- %d)' % (f / 1e6, g, nom, tol))
    fn = normalisation_for(ALL_SECTIONS)
    print('Elliptic zeros: %s MHz' % ', '.join('%.3f' % (fn / 1e6 / np.sqrt(L[a] * C[b]))
                                                for a, b in (('L3', 'C6'), ('L2', 'C4'), ('L1', 'C2'))))
    print('All-pass sections, (s^2 - (w0/Q)s + w0^2)/(s^2 + (w0/Q)s + w0^2):')
    for sec, name in (('ap0', 'T1'), ('ap1', 'T2'), ('ap2', 'T3'), ('ap3', 'T4'),
                      ('b1', 'L9'), ('b2', 'L11')):
        ww = np.linspace(1e-3, 0.6, 600)
        h = network_response(netlist({sec}), ww)
        y = np.tan(-np.unwrap(np.angle(h)) / 2)  # = a w / (b - w^2)
        b_, a_ = np.linalg.lstsq(np.vstack([y, -ww]).T, y * ww ** 2, rcond=None)[0]
        w0 = np.sqrt(b_)
        print('  %-3s f0 %.4f MHz  Q %.3f  |H| %.6f..%.6f  delay at DC %.0f ns'
              % (name, w0 * fn / 1e6, w0 / a_, np.abs(h).min(), np.abs(h).max(),
                 2 * a_ / b_ / (2 * np.pi * fn) * 1e9))
    w = 1e4
    g = abs(network_response(netlist(set(ALL_SECTIONS)), [w])[0]) * w * 2 * np.pi * fn * T3_PE / T2_PE
    print('High-frequency asymptote of the whole shaper: g = %.4g 1/s' % g)


def scaled_lowpass(cutoff_hz):
    """The netlist scaled in frequency so that the frequency the nominal
    network puts at -3 dB (Fc) falls at cutoff_hz."""
    el = netlist(set(ALL_SECTIONS))
    unit = normalisation_for(ALL_SECTIONS) * cutoff_hz / F_C

    def h(f):
        return network_response(el, np.asarray(f, float) / unit)

    return h


def scaled_points(cutoff_hz):
    """The 13.1.2 magnitude points (dB re 0.5 MHz) and delay points (ns re
    0.5 MHz) of the scaled network, in the order of CUTOFF_POINTS."""
    h = scaled_lowpass(cutoff_hz)
    ref = abs(h([0.5e6])[0])

    def delay(f, df=0.1):
        p1, p0 = np.angle(h([f + df])[0]), np.angle(h([f - df])[0])
        return -np.angle(np.exp(1j * (p1 - p0))) / (2 * np.pi * 2 * df)

    gd0 = delay(0.5e6)
    out = []
    for kind, f, _, _ in CUTOFF_POINTS:
        if kind == 'dB':
            out.append(20 * np.log10(abs(h([f])[0]) / ref))
        else:
            out.append((delay(f) - gd0) * 1e9)
    return out


# The 13.1.2 points the nominal network meets, as (unit, frequency,
# nominal, tolerance). The two it misses as drawn, the passband peak and the
# stop band, are accepted departures (E2 note) and take no part.
CUTOFF_POINTS = [('dB', 1.75e6, -3.0, 0.5), ('dB', 2.0e6, -26.0, 2.0),
                 ('ns', 0.1e6, 0, 20), ('ns', 0.8e6, -50, 20), ('ns', 1.0e6, -100, 50),
                 ('ns', 1.2e6, -180, 50), ('ns', 1.4e6, -350, 75)]


def cmd_lowpass_cutoff():
    def inside(cutoff, i):
        _, _, nom, tol = CUTOFF_POINTS[i]
        return abs(scaled_points(cutoff)[i] - nom) <= tol

    # For each point, the edge of the range of cutoffs around Fc that keeps
    # it inside its limit, on each side, by bisection; each point's value is
    # monotonic in the cutoff over the 10 % searched.
    limits = []
    print('Range of cutoffs that keeps each 13.1.2 point inside its limit:')
    for i, (unit, f, nom, tol) in enumerate(CUTOFF_POINTS):
        assert inside(F_C, i), 'the nominal network misses %s' % (CUTOFF_POINTS[i],)
        side = []
        for far in (0.9 * F_C, 1.1 * F_C):
            if inside(far, i):
                side.append(far)
                continue
            near = F_C
            for _ in range(60):
                mid = (near + far) / 2
                if inside(mid, i):
                    near = mid
                else:
                    far = mid
            side.append(near)
        limits.append(side)
        print('  %4.2f MHz %s (%+g +- %g): %.5f .. %.5f MHz%s'
              % (f / 1e6, 'level' if unit == 'dB' else 'delay', nom, tol, side[0] / 1e6, side[1] / 1e6,
                 '  (search bound)' if side[0] == 0.9 * F_C or side[1] == 1.1 * F_C else ''))
    lower = max(s[0] for s in limits)
    upper = min(s[1] for s in limits)
    print('Intersection: %.5f .. %.5f MHz (%+.3f %% / %+.3f %%), set by %s and %s'
          % (lower / 1e6, upper / 1e6, 100 * (lower / F_C - 1), 100 * (upper / F_C - 1),
             '%.2f MHz' % (CUTOFF_POINTS[[s[0] for s in limits].index(lower)][1] / 1e6),
             '%.2f MHz' % (CUTOFF_POINTS[[s[1] for s in limits].index(upper)][1] / 1e6)))
    # 0.1 kHz: the lower edge is only 0.32 kHz below Fc, since the nominal
    # network's 2 MHz point is 0.04 dB inside its limit.
    rounded = (np.ceil(lower / 1e2) * 1e2, np.floor(upper / 1e2) * 1e2)
    print('Rounded inwards to 0.1 kHz: %.4f .. %.4f MHz' % (rounded[0] / 1e6, rounded[1] / 1e6))
    for cutoff in (rounded[0], F_C, rounded[1]):
        h = scaled_lowpass(cutoff)
        ref = abs(h([0.5e6])[0])
        fp = np.linspace(0.01e6, 1.6e6, 1600)
        mp = 20 * np.log10(np.abs(h(fp)) / ref)
        fs = np.linspace(2.3e6, 40e6, 20000)
        ms = 20 * np.log10(np.abs(h(fs)) / ref)
        v = scaled_points(cutoff)
        ok = all(abs(v[i] - p[2]) <= p[3] for i, p in enumerate(CUTOFF_POINTS))
        print('cutoff %.4f MHz: passband %+.3f..%+.3f dB; 1.75 MHz %+.2f dB; 2 MHz %+.2f dB; '
              'above 2.3 MHz %+.2f dB; delay 0.1/0.8/1.0/1.2/1.4 MHz %s ns; every included point %s'
              % (cutoff / 1e6, mp.min(), mp.max(), v[0], v[1], ms.max(),
                 ' / '.join('%+.1f' % x for x in v[2:]), 'inside' if ok else 'OUTSIDE'))


def cmd_levels(std=NTSC):
    fc, f1, f2 = std.carrier_hz, std.f_i, std.f_ii
    # A common period of all three: NTSC 514.8, 146.25 and 178.75 fH; PAL
    # 454.4, 43.75 and 68.25 fH, each a whole number of cycles in 20 lines.
    period = 20.0 / (FH if std is NTSC else PAL_FH)

    def closed(a, m=512):
        th = 2 * np.pi * np.arange(m) / m
        t1, t2 = np.meshgrid(th, th, indexing='ij')
        x = a * (np.cos(t1) + np.cos(t2))
        beta1 = 2 * np.mean(np.arcsin(x) * np.cos(t1))
        return 20 * np.log10(beta1 / (2 * np.mean(np.sqrt(1 - x ** 2)))), 20 * np.log10(beta1 / 2)

    def numeric(a):
        def s(t):
            return -a * (np.cos(2 * np.pi * f1 * t) + np.cos(2 * np.pi * f2 * t))

        def ds(t):
            return a * 2 * np.pi * (f1 * np.sin(2 * np.pi * f1 * t) + f2 * np.sin(2 * np.pi * f2 * t))

        edges = []
        for k in range(2 * int(round(fc * period))):
            t = (k + 0.5) / (2 * fc)
            for _ in range(60):
                step = (np.cos(2 * np.pi * fc * t) - s(t)) / (-2 * np.pi * fc * np.sin(2 * np.pi * fc * t) - ds(t))
                t -= step
                if abs(step) < 1e-22:
                    break
            edges.append(t)
        bounds = np.concatenate([[0.0], edges, [period]])
        level = np.where(np.arange(len(bounds) - 1) % 2 == 0, 1.0, -1.0)

        def line(f):
            e = np.exp(-2j * np.pi * f * bounds)
            return 2 * abs(np.sum(level * (e[1:] - e[:-1])) / (-2j * np.pi * f) / period)

        return 20 * np.log10(line(f1) / line(fc)), 20 * np.log10(line(f2) / line(fc))

    print('%s: carrier %.2f Hz, subcarriers %.2f and %.2f Hz' % (std.name, fc, f1, f2))
    for target in std.analogue_targets_db:
        a0 = a = 2 * 10 ** (target / 20)
        for _ in range(20):
            l0, l1 = closed(a)[0], closed(a * 1.0001)[0]
            a -= (l0 - target) / ((l1 - l0) / (a * 1e-4))
        lc, lc0 = closed(a)
        n1, n2 = numeric(a)
        print('%g dB: first-order a_A %.6f (gives %.4f dB); exact a_A %.6f' % (target, a0, closed(a0)[0], a))
        print('  closed form %.4f dB (against 4/pi: %.4f dB); pit train: channel I %.4f, II %.4f dB'
              % (lc, lc0, n1, n2))


def cmd_efm_level(path):
    t = (np.fromfile(path, dtype=np.uint8) & 0x0F).astype(np.int64)
    nrz = np.repeat(np.where(np.arange(len(t)) % 2 == 0, 1.0, -1.0), t)
    print('%d t-values, %d channel bits' % (len(t), len(nrz)))
    n = 1 << 17
    win = np.hanning(n)
    acc = np.zeros(n // 2 + 1)
    segs = (len(nrz) - n) // (n // 2)
    for i in range(segs):
        acc += np.abs(np.fft.rfft(nrz[i * n // 2:i * n // 2 + n] * win)) ** 2
    f = np.fft.rfftfreq(n, 1 / F_BIT)
    g_nrz = 2 * acc / segs / np.sum(win ** 2) / F_BIT * np.sinc(f / F_BIT) ** 2
    sel = (f > 1e3) & (f < 2.5e6)
    fs, df = f[sel], f[1] - f[0]
    sigma = 30e3 / (2 * np.sqrt(2 * np.log(2)))  # Gaussian RBW, -3 dB width 30 kHz

    def rbw_power(ge, centre):
        return np.sum(ge * np.exp(-0.5 * ((fs - centre) / sigma) ** 2)) * df

    for label, secs in (('whole netlist', ALL_SECTIONS),
                        ('without the bridged-T', tuple(s for s in ALL_SECTIONS if s != 'bt'))):
        ge = g_nrz[sel] * np.abs(efm_shaper(fs, secs)) ** 2
        p, centre = max((rbw_power(ge, c), c) for c in np.arange(400e3, 500.1e3, 1e3))
        a_e = np.sqrt(2 * 10 ** (-27 / 10) / p)
        print('%s: P_RBW %.4e at %.0f kHz; a_E for -27 dB = %.4f' % (label, p, centre / 1e3, a_e))
        if secs == ALL_SECTIONS:
            print('  level in 30 kHz relative to the carrier:')
            for c in (20e3, 50e3, 100e3, 200e3, 446e3, 600e3, 1e6, 1.2e6, 1.7e6, 1.9e6):
                print('    %6.0f kHz  %6.1f dB' % (c / 1e3, -27 + 10 * np.log10(rbw_power(ge, c) / p)))
        # e(t) in the time domain, 4 samples per bit, on the first 2 M bits.
        os_ = 4
        x = np.repeat(nrz[:2000000], os_)
        m = 1 << int(np.ceil(np.log2(len(x) + 200000)))
        fg = np.concatenate([np.linspace(0, 3e6, 30001), np.linspace(3e6, F_BIT * os_ / 2, 3001)[1:]])
        hg = efm_shaper(fg, secs)
        ff = np.fft.rfftfreq(m, 1 / (F_BIT * os_))
        h = np.interp(ff, fg, np.abs(hg)) * np.exp(1j * np.interp(ff, fg, np.unwrap(np.angle(hg))))
        e = np.fft.irfft(np.fft.rfft(x, m) * h, m)[:len(x)][int(1e-3 * F_BIT * os_):]
        print('  e(t): peak %.4f, rms %.4f; |s| on silence with -30 dB audio: %.3f'
              % (np.abs(e).max(), e.std(), 2 * 0.063025 + a_e * np.abs(e).max()))


def shaped_stream(t, oversample=4, chunk=1 << 22, overlap=1 << 20, t2=T2_PE):
    """e(t) at `oversample` points per channel bit for the whole stream, by
    overlap-save FFT filtering with the whole-netlist shaper response (its
    Figure 24 t2 as given); the stream starts from rest at bit 0."""
    nrz = np.repeat(np.where(np.arange(len(t)) % 2 == 0, 1.0, -1.0), t)
    x = np.concatenate([np.zeros(overlap), np.repeat(nrz, oversample)])
    rate = F_BIT * oversample
    fg = np.concatenate([np.linspace(0, 3e6, 30001), np.linspace(3e6, rate / 2, 3001)[1:]])
    hg = efm_shaper(fg, t2=t2)
    ff = np.fft.rfftfreq(chunk, 1 / rate)
    h = np.interp(ff, fg, np.abs(hg)) * np.exp(1j * np.interp(ff, fg, np.unwrap(np.angle(hg))))
    out = []
    step = chunk - overlap
    for start in range(0, len(x) - overlap, step):
        seg = x[start:start + chunk]
        seg = np.concatenate([seg, np.zeros(chunk - len(seg))])
        out.append(np.fft.irfft(np.fft.rfft(seg) * h, chunk)[overlap:])
    return np.concatenate(out)[:len(x) - overlap], rate


def cmd_efm_statistics(path):
    t = (np.fromfile(path, dtype=np.uint8) & 0x0F).astype(np.int64)
    nrz = np.repeat(np.where(np.arange(len(t)) % 2 == 0, 1.0, -1.0), t)
    n = 1 << 17
    win = np.hanning(n)
    acc = np.zeros(n // 2 + 1)
    segs = (len(nrz) - n) // (n // 2)
    for i in range(segs):
        acc += np.abs(np.fft.rfft(nrz[i * n // 2:i * n // 2 + n] * win)) ** 2
    f = np.fft.rfftfreq(n, 1 / F_BIT)
    g_nrz = 2 * acc / segs / np.sum(win ** 2) / F_BIT * np.sinc(f / F_BIT) ** 2
    sel = (f > 1e3) & (f < 2.5e6)
    fs, df = f[sel], f[1] - f[0]
    sigma = 30e3 / (2 * np.sqrt(2 * np.log(2)))
    ge = g_nrz[sel] * np.abs(efm_shaper(fs)) ** 2
    p, centre = max((np.sum(ge * np.exp(-0.5 * ((fs - c) / sigma) ** 2)) * df, c)
                    for c in np.arange(400e3, 500.1e3, 1e3))
    print('%d t-values, %d channel bits' % (len(t), len(nrz)))
    print('P_RBW = %.6e at %.0f kHz; first-order a_E for -27 dB = %.5f'
          % (p, centre / 1e3, np.sqrt(2 * 10 ** (-27 / 10) / p)))
    e, rate = shaped_stream(t)
    e = e[int(3e-3 * rate):]  # after 40 time constants of the 75 us high-pass
    print('e(t): %d samples; peak %.4f, rms %.5f, mean %.2e' % (len(e), np.abs(e).max(), e.std(), e.mean()))
    a = np.sort(np.abs(e))
    q = np.array([np.sqrt(np.mean(b ** 2)) for b in np.array_split(a, 64)])
    print('rms of |e| in each of 64 equal-probability bins:')
    for row in range(0, 64, 4):
        print('    ' + ', '.join('%.6f' % v for v in q[row:row + 4]) + ',')
    for m in (2, 4, 6):
        print('  E[e^%d]: samples %.6e, bins %.6e' % (m, np.mean(e ** m), np.mean(q ** m)))


# --- The AU4 floor with EFM (S6 note; outliers plan Task 2.6) -----------------

F_I, F_II = 146.25 * FH, 178.75 * FH  # IEC 60857 8: channel I and II subcarriers
SPACING = F_II - F_I  # 32.5 fH = 511 363.6 Hz
AUDIO_FULL_SCALE_HZ = 100e3  # 8.1: 100 % modulation is +-100 kHz
AUDIO_T1 = 75e-6  # 8.3 de-emphasis, as the reference demodulator applies it
AUDIO_BAND_HZ = (20.0, 20e3)  # AU4: rms 20 Hz-20 kHz, re a 100 % sine
EFM_FRAME_HZ = F_BIT / 588  # 7350 Hz: digital silence repeats frame for frame
FRAME_BITS = F_BIT * 1001 / 30000  # channel bits per video frame
# The Silence section of ntsc_audio_efm_round_trip_videosynth.yaml, frames
# [60, 120), less AU4's 0.1 s (three frames) at each end.
SILENCE_FRAMES = (63, 117)
LINE_HALF_WIDTH_HZ = 1.7  # +-3 bins of AU4's 1.8 s record
# The floor without EFM: the reference demodulator's AU4 on the analogue-only
# CAV 55 mm disc (-26 dB, a_A = 0.099367), channels I and II (metrics,
# "Audio and EFM baselines", which quotes channel I).
NO_EFM_FLOOR_DB = (-88.88, -83.96)
NO_EFM_A_A = 0.099367
# The Task 8.2 runs on the inner CAV disc: (label, a_A, a_E, t2, AU4 by the
# reference demodulator, I and II). a_A and a_E are ld-creator's solve for
# the run's levels ("Slice level" line of --validate); the AU4 values are
# measured from each run's reference WAV with `audio-floor-measure`.
FLOOR_CASES = (
    ('nominal (-30 dB, -27 dB)', 0.059260, 1.836891, 5.0e-6, (-71.57, -71.15)),
    ('analogue_level_db -31', 0.052851, 1.838307, 5.0e-6, (-71.53, -70.98)),
    ('efm_level_db -28', 0.059998, 1.654920, 5.0e-6, (-73.49, -72.84)),
    ('pre_emphasis_t2_us 5.1', 0.059260, 1.836891, 5.1e-6, (-71.88, -71.41)),
    ('analogue_level_db -29', 0.066435, 1.835111, 5.0e-6, (-71.60, -71.26)),
    ('efm_level_db -26', 0.058354, 2.033675, 5.0e-6, (-69.60, -69.32)),
)


def one_sided_power(x, window):
    """Power of x − mean in each rfft bin (Hann-weighted; sums to the mean square)."""
    spectrum = np.fft.rfft((x - x.mean()) * window)
    return 2 * np.abs(spectrum) ** 2 / (x.size * np.sum(window ** 2))


def audio_weight(nu):
    """Frequency noise nu^2 through the 8.3 de-emphasis, re a 100 % sine's power."""
    inside = (nu >= AUDIO_BAND_HZ[0]) & (nu <= AUDIO_BAND_HZ[1])
    return inside * nu ** 2 / (1 + (2 * np.pi * nu * AUDIO_T1) ** 2) / (AUDIO_FULL_SCALE_HZ ** 2 / 2)


def frame_line_mask(nu):
    """Audio frequencies |SPACING − n·7350 Hz|, where digital silence puts its lines."""
    mask = np.zeros(nu.shape, bool)
    for n in range(int((SPACING - 25e3) / EFM_FRAME_HZ), int((SPACING + 25e3) / EFM_FRAME_HZ) + 2):
        mask |= np.abs(nu - abs(SPACING - n * EFM_FRAME_HZ)) <= LINE_HALF_WIDTH_HZ
    return mask


def floor_terms(e, rate, a_a, a_e):
    """The terms of the AU4 floor (powers re a 100 % sine) for one pair of
    amplitudes, from e(t) over the Silence section.

    b = (2/pi)·arcsin(x), x = a_A·(cos th_I + cos th_II) + x_E, x_E = a_E·e,
    expanded in a_A with x_E exact:
      a_A^0: arcsin(x_E), the EFM alone in each subcarrier's band (T0);
      a_A^1: a_A·(cos th_I + cos th_II)·g, g = 1/sqrt(1 − x_E^2): each
             subcarrier amplitude-modulated by g. On its own subcarrier that
             is AM, which the instantaneous frequency ignores; the other
             subcarrier's AM sidebands at f_II − f_I − nu fall at f_I + nu (T1);
      a_A^2: (a_A^2/2)·u^2·k, k = x_E/(1 − x_E^2)^(3/2), u^2 = 1 + cos(th_II −
             th_I) + cos(th_I + th_II) + cos(2th_I)/2 + cos(2th_II)/2 (T2).
    """
    n = e.size
    window = np.hanning(n)
    f = np.fft.rfftfreq(n, 1 / rate)
    x = a_e * e
    g = 1 / np.sqrt(1 - x ** 2)
    g_mean = g.mean()
    out = {'g_mean': g_mean}
    # T1: the subcarrier's complex envelope is 1 + g~/G (AM) + (g/G)·e^{+-j2pi SPACING t}
    # (the other subcarrier); phase = Im of the second; one-sided S_phi(nu) =
    # [S_g(SPACING − nu) + S_g(SPACING + nu)]/(4 G^2), frequency noise nu^2 S_phi.
    nu = np.abs(f - SPACING)
    near = nu <= AUDIO_BAND_HZ[1]
    lines = frame_line_mask(nu[near])
    for key, gg, gm in (('T1', g, g_mean), ('T1_cubic', 1 + x ** 2 / 2, 1 + np.mean(x ** 2) / 2)):
        pg = one_sided_power(gg, window)[near]
        p = pg * audio_weight(nu[near]) / (4 * gm ** 2)
        out[key] = p.sum()
        if key == 'T1':
            out['T1_lines'] = p[lines].sum()
            best = np.argmax(p)
            k = np.abs(nu[near] - nu[near][best]) <= LINE_HALF_WIDTH_HZ
            # |g_n|/E[g]: the line's two-sided coefficient, the phase tone's amplitude
            out['T1_peak'] = (nu[near][best], p[k].sum(), np.sqrt(np.sum(pg[k]) / 2) / gm)
    del g
    # T0 and T2: additive noise N near f_c against the line a_A·G (both
    # through (2/pi), which cancels): S_phi(nu) = [N(f_c + nu) + N(f_c − nu)]/A^2.
    amp = a_a * g_mean
    p_h = one_sided_power(np.arcsin(x), window)
    p_k = one_sided_power(x / (1 - x ** 2) ** 1.5, window)
    for ch, fc in (('I', F_I), ('II', F_II)):
        out['T0_' + ch] = np.sum(p_h * audio_weight(np.abs(f - fc))) / amp ** 2
        t2 = np.sum(p_k * audio_weight(np.abs(f - fc)))  # the u^2 mean, 1
        for fpsi, c in ((SPACING, 1.0), (F_I + F_II, 1.0), (2 * F_I, 0.5), (2 * F_II, 0.5)):
            for centre in (abs(fc - fpsi), fc + fpsi):
                t2 += c ** 2 / 4 * np.sum(p_k * audio_weight(np.abs(f - centre)))
        out['T2_' + ch] = (a_a ** 2 / 2) ** 2 * t2 / amp ** 2
    return out


def silence_stream(path, t2):
    t = (np.fromfile(path, dtype=np.uint8) & 0x0F).astype(np.int64)
    edges = np.concatenate([[0], np.cumsum(t)])
    first = np.searchsorted(edges, (SILENCE_FRAMES[0] - 5) * FRAME_BITS)  # 0.17 s to settle
    last = np.searchsorted(edges, SILENCE_FRAMES[1] * FRAME_BITS)
    e, rate = shaped_stream(t[first:last], t2=t2)
    lo = int(round((SILENCE_FRAMES[0] * FRAME_BITS - edges[first]) * rate / F_BIT))
    hi = int(round((SILENCE_FRAMES[1] * FRAME_BITS - edges[first]) * rate / F_BIT))
    return e[lo:hi], rate


def db(p):
    return 10 * np.log10(p)


def cmd_audio_floor(path):
    print('Silence section, frames %d-%d of the .efm; f_II - f_I = %.1f Hz, EFM frame rate %.1f Hz'
          % (SILENCE_FRAMES[0], SILENCE_FRAMES[1], SPACING, EFM_FRAME_HZ))
    streams = {}
    rows = []
    for label, a_a, a_e, t2, measured in FLOOR_CASES:
        if t2 not in streams:
            streams[t2] = silence_stream(path, t2)
        e, rate = streams[t2]
        r = floor_terms(e, rate, a_a, a_e)
        no_efm = [10 ** (fl / 10) * (NO_EFM_A_A / a_a) ** 2 for fl in NO_EFM_FLOOR_DB]
        total = [r['T1'] + r['T0_' + ch] + r['T2_' + ch] + no_efm[i] for i, ch in enumerate(('I', 'II'))]
        fixed = [r['T1'] + r['T0_' + ch] + r['T2_' + ch] + 10 ** (NO_EFM_FLOOR_DB[i] / 10)
                 for i, ch in enumerate(('I', 'II'))]
        rows.append((label, total, measured))
        print('\n%s: a_A %.6f, a_E %.6f, t2 %.1f us; e rms %.4f, peak %.4f; E[g] = %.6f'
              % (label, a_a, a_e, t2 * 1e6, e.std(), np.abs(e).max(), r['g_mean']))
        nu, p, ratio = r['T1_peak']
        print('  T1, the other subcarrier AM by g (independent of a_A): %.2f dB '
              '(cubic term alone, g = 1 + x_E^2/2: %.2f dB); on the frame-rate lines %.2f dB;'
              % (db(r['T1']), db(r['T1_cubic']), db(r['T1_lines'])))
        print('      largest line %.1f Hz at %.2f dB (|g_n|/E[g] = %.3e)' % (nu, db(p), ratio))
        print('  T0, EFM alone (∝ 1/a_A^2): I %.1f, II %.1f dB;  T2 (∝ a_A^2): I %.1f, II %.1f dB'
              % (db(r['T0_I']), db(r['T0_II']), db(r['T2_I']), db(r['T2_II'])))
        print('  floor without EFM, scaled by (%.6f/a_A)^2: I %.2f, II %.2f dB'
              % (NO_EFM_A_A, db(no_efm[0]), db(no_efm[1])))
        for i, ch in enumerate(('I', 'II')):
            print('  AU4 %-2s predicted %.2f dB (floor unscaled: %.2f); measured %.2f; difference %+.2f dB'
                  % (ch, db(total[i]), db(fixed[i]), measured[i], db(total[i]) - measured[i]))
    print('\nAgainst the nominal (the Task 8.2 A/B), predicted and measured change, I / II:')
    base = rows[0]
    for label, total, measured in rows[1:]:
        print('  %-24s %+.2f / %+.2f dB  measured %+.2f / %+.2f dB'
              % (label, db(total[0]) - db(base[1][0]), db(total[1]) - db(base[1][1]),
                 measured[0] - base[2][0], measured[1] - base[2][1]))


def read_float_wav(path):
    data = open(path, 'rb').read()
    pos, channels, payload = 12, 2, b''
    while pos + 8 <= len(data):
        tag, size = data[pos:pos + 4], int.from_bytes(data[pos + 4:pos + 8], 'little')
        if tag == b'fmt ':
            channels = int.from_bytes(data[pos + 10:pos + 12], 'little')
            if int.from_bytes(data[pos + 8:pos + 10], 'little') != 3:
                raise ValueError('%s: not a float WAV (the reference demodulator writes one)' % path)
        elif tag == b'data':
            payload = data[pos + 8:pos + 8 + size]
        pos += 8 + size + (size & 1)
    x = np.frombuffer(payload, dtype='<f4').astype(float)
    return x[:x.size - x.size % channels].reshape(-1, channels)


def cmd_audio_floor_measure(paths):
    """AU4 of the reference demodulator's WAV, split into the frame-rate lines and the rest."""
    lo = 8008 * 60 // 5 + 4800  # WAV sample of frame 60, plus 0.1 s (CVBS spec, 8008 per 5 frames)
    hi = 8008 * 120 // 5 - 4800
    for path in paths:
        x = read_float_wav(path)
        print(path)
        for c, ch in enumerate(('I', 'II')):
            y = x[lo:hi, c] - x[lo:hi, c].mean()
            f = np.fft.rfftfreq(y.size, 1 / 48000)
            p = 2 * np.abs(np.fft.rfft(y)) ** 2 / y.size ** 2 / 0.5
            band = (f >= AUDIO_BAND_HZ[0]) & (f <= AUDIO_BAND_HZ[1])
            lines = frame_line_mask(f) & band
            print('  %-2s AU4 %.2f dB; frame-rate lines %.2f dB; the rest %.2f dB'
                  % (ch, db(p[band].sum()), db(p[lines].sum()), db(p[band & ~lines].sum())))


# --- Readings of the recorded level (outliers plan Task 3.1) ------------------

RBW_SIGMA_HZ = 30e3 / (2 * np.sqrt(2 * np.log(2)))  # Gaussian power response, -3 dB at 30 kHz
EFM_BAND = (400e3, 500e3)  # Figure 25
QP_CHARGE_S, QP_DISCHARGE_S = 1e-3, 160e-3  # CISPR 16-1-1 band B quasi-peak detector
MAX_HOLD_SWEEPS = (10, 100)


def stream_frames(path, frames, frame_bits=FRAME_BITS):
    """e(t) of the stream's frames [first, last), settled from 5 frames before."""
    t = (np.fromfile(path, dtype=np.uint8) & 0x0F).astype(np.int64)
    edges = np.concatenate([[0], np.cumsum(t)])
    first = np.searchsorted(edges, max(frames[0] - 5, 0) * frame_bits)
    last = min(np.searchsorted(edges, frames[1] * frame_bits), len(t))
    e, rate = shaped_stream(t[first:last])
    lo = int(round(max(frames[0] * frame_bits - edges[first], 0) * rate / F_BIT))
    return e[lo:], rate


def rbw_envelopes(e, rate, centres, out_rate=240e3):
    """Complex envelope through a Gaussian 30 kHz RBW at each centre, at out_rate."""
    n = len(e)
    spectrum = np.fft.rfft(e)
    f = np.fft.rfftfreq(n, 1 / rate)
    m = int(round(n * out_rate / rate))
    out = []
    for c in centres:
        sel = np.abs(f - c) < 6 * RBW_SIGMA_HZ
        k = np.flatnonzero(sel)
        base = np.zeros(m, dtype=complex)
        shift = (k - int(round(c * n / rate))) % m
        base[shift] = spectrum[k] * np.exp(-0.25 * ((f[k] - c) / RBW_SIGMA_HZ) ** 2)
        out.append(np.fft.ifft(base) * m / n * 2)
    return np.array(out), out_rate


def detector_readings(env, rate, quasi_peak=False):
    """Each detector's reading of one RBW envelope, as a power (its square for voltages)."""
    from scipy import signal
    v = np.abs(env)
    # VBW 30 kHz: one pole on the detected voltage.
    alpha = 1 - np.exp(-2 * np.pi * 30e3 / rate)
    w = signal.lfilter([alpha], [1, alpha - 1], v, zi=[v[0] * (1 - alpha)])[0]
    p = w ** 2
    out = {'rms (power average)': np.mean(v ** 2),
           'sample, log-averaged': 10 ** np.mean(np.log10(p)),
           'sample, median': np.median(p)}
    # Max hold: the mean of the largest of n independent samples, taken
    # 1 ms apart (beyond the envelope's correlation).
    q = np.sort(p[::int(rate * 1e-3)])
    ranks = np.arange(1, len(q) + 1) / len(q)
    for n_sweeps in MAX_HOLD_SWEEPS:
        weights = ranks ** n_sweeps - (ranks - 1 / len(q)) ** n_sweeps
        out['positive peak, max hold %d sweeps' % n_sweeps] = float(np.sum(q * weights))
    if quasi_peak:
        step = 5
        x, dt, qp = w[::step], step / rate, 0.0
        trace = np.empty_like(x)
        for i, value in enumerate(x):
            qp += (value - qp) * dt / QP_CHARGE_S if value > qp else -qp * dt / QP_DISCHARGE_S
            trace[i] = qp
        out['quasi-peak (CISPR band B)'] = float(np.mean(trace[len(trace) // 2:]) ** 2)
    return out


def band_density(e, rate, band=EFM_BAND):
    window = np.hanning(1 << 16)
    acc, count = 0.0, 0
    for start in range(0, len(e) - len(window), len(window) // 2):
        p = one_sided_power(e[start:start + len(window)], window)
        acc, count = acc + p, count + 1
    f = np.fft.rfftfreq(len(window), 1 / rate)
    sel = (f >= band[0]) & (f < band[1])
    return float(np.mean((acc / count)[sel]))


def cmd_level_readings(silence_path, programme_path, std=NTSC):
    import rf_analysis as ra

    def closed(a, m=512):
        th = 2 * np.pi * np.arange(m) / m
        t1, t2 = np.meshgrid(th, th, indexing='ij')
        x = a * (np.cos(t1) + np.cos(t2))
        beta1 = 2 * np.mean(np.arcsin(x) * np.cos(t1))
        return 20 * np.log10(beta1 / (2 * np.mean(np.sqrt(1 - x ** 2))))

    print('%s. Analogue subcarriers, no EFM: D4 level when the -26 / -30 dB is read elsewhere'
          % std.name)
    for target, a_d4 in ((-26.0, 0.099367), (-30.0, 0.063025))[:len(std.analogue_targets_db)]:
        a_pre = 10 ** (target / 20)  # the Figure 22 sum: carrier amplitude 1, line amplitude a
        print('  %g dB before the limiter: a_A %.6f (decision 5: %.6f); D4 level %.3f dB, '
              'change %+.3f dB' % (target, a_pre, a_d4, closed(a_pre), closed(a_pre) - target))
    print('  EFM read before the limiter: the carrier line is 1, not 4/pi, and the EFM 1, not 2/pi:'
          ' a_E halves, change %+.3f dB' % (20 * np.log10(0.5)))

    print('Read signal through the IEC reference readout (NA 0.40, rim 0.23): T = H(f_I/v)/H(%.1f MHz/v)'
          % (std.carrier_hz / 1e6))
    fc, f_i = std.carrier_hz, std.f_i
    for label, v in std.track_speeds.items():
        t_db = 20 * np.log10(ra.readout_transfer_spatial(f_i / v) / ra.readout_transfer_spatial(fc / v))
        print('  %-13s v %.2f m/s: T %+.2f dB; a level read there puts the D4 level, and every '
              'capture, %+.2f dB from decision 5' % (label, v, t_db, -t_db))

    print('Figure 25 detectors on digital silence and on programme, at a fixed a_E')
    centres = np.arange(EFM_BAND[0], EFM_BAND[1] + 1, 2e3)
    results = {}
    for label, (path, frames) in (('digital silence', (silence_path, None)),
                                  ('programme', (programme_path, std.programme_frames))):
        if frames is None:
            t = (np.fromfile(path, dtype=np.uint8) & 0x0F).astype(np.int64)
            e, rate = shaped_stream(t)
            e = e[int(3e-3 * rate):]
        else:
            e, rate = stream_frames(path, frames, std.frame_bits)
        env, env_rate = rbw_envelopes(e, rate, centres)
        env = env[:, int(2e-3 * env_rate):-int(2e-3 * env_rate)]
        readings = [detector_readings(z, env_rate) for z in env]
        top = int(np.argmax([r['rms (power average)'] for r in readings]))
        qp = detector_readings(env[top], env_rate, quasi_peak=True)['quasi-peak (CISPR band B)']
        names = list(readings[0])
        best = {n: max(r[n] for r in readings) for n in names}
        best['quasi-peak (CISPR band B), at the rms maximum'] = qp
        names.append('quasi-peak (CISPR band B), at the rms maximum')
        print('  %s: rms maximum at %.0f kHz' % (label, centres[top] / 1e3))
        results[label] = (best, band_density(e, rate))
        print('  %s (%.2f s): reading at the band maximum, re the rms detector' % (label, len(e) / rate))
        for n in names:
            change = 10 * np.log10(best[n] / best['rms (power average)'])
            print('    %-36s %+6.2f dB; a_E, and the disc EFM level, %+6.2f dB' % (n, change, -change))
    (_, dens_s), (_, dens_p) = results['digital silence'], results['programme']
    rms_s = results['digital silence'][0]['rms (power average)']
    rms_p = results['programme'][0]['rms (power average)']
    print('  mean density 400-500 kHz, programme re digital silence: %+.2f dB '
          '(band maximum in 30 kHz: %+.2f dB)' % (10 * np.log10(dens_p / dens_s), 10 * np.log10(rms_p / rms_s)))


def main(argv):
    std = NTSC
    if '--standard' in argv:
        i = argv.index('--standard')
        std = STANDARDS[argv[i + 1].lower()]
        argv = argv[:i] + argv[i + 2:]
    if std is not NTSC and len(argv) >= 2 and argv[1] not in (
            'levels', 'level-readings', 'efm-level', 'efm-statistics', 'lowpass', 'lowpass-cutoff'):
        print('%s is NTSC only: a PAL disc never carries analogue audio with EFM' % argv[1])
        return 2
    if len(argv) >= 2 and argv[1] == 'lowpass':
        cmd_lowpass()
    elif len(argv) >= 2 and argv[1] == 'lowpass-cutoff':
        cmd_lowpass_cutoff()
    elif len(argv) >= 2 and argv[1] == 'levels':
        cmd_levels(std)
    elif len(argv) >= 3 and argv[1] == 'efm-level':
        cmd_efm_level(argv[2])
    elif len(argv) >= 3 and argv[1] == 'efm-statistics':
        cmd_efm_statistics(argv[2])
    elif len(argv) >= 3 and argv[1] == 'audio-floor':
        cmd_audio_floor(argv[2])
    elif len(argv) >= 4 and argv[1] == 'level-readings':
        cmd_level_readings(argv[2], argv[3], std)
    elif len(argv) >= 3 and argv[1] == 'audio-floor-measure':
        cmd_audio_floor_measure(argv[2:])
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
