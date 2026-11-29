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
    python3 -E -B scripts/audio_efm_derivations.py levels
        The analogue subcarrier level a_A: closed form against an exact
        numerical spectrum of a synthetic PWM pit train (S6 note, plan
        Task 1.3).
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
"""

import sys

import numpy as np

FH = 4.5e6 / 286.0
F_BIT = 343343.0 / 1250.0 * FH  # Amd 2 13.2: 98 Fs, Fs = 7007/2500 fH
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


def efm_shaper(f, sections=ALL_SECTIONS):
    w = 2 * np.pi * np.asarray(f, float)
    hp = 1j * w * T1_HP / (1 + 1j * w * T1_HP)
    pe = (1 + 1j * w * T3_PE) / (1 + 1j * w * T2_PE)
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


def cmd_levels():
    fc, f1, f2 = 514.8 * FH, 146.25 * FH, 178.75 * FH
    period = 20.0 / FH  # a common period of all three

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

    for target in (-26.0, -30.0):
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


def shaped_stream(t, oversample=4, chunk=1 << 22, overlap=1 << 20):
    """e(t) at `oversample` points per channel bit for the whole stream, by
    overlap-save FFT filtering with the whole-netlist shaper response; the
    stream starts from rest at bit 0."""
    nrz = np.repeat(np.where(np.arange(len(t)) % 2 == 0, 1.0, -1.0), t)
    x = np.concatenate([np.zeros(overlap), np.repeat(nrz, oversample)])
    rate = F_BIT * oversample
    fg = np.concatenate([np.linspace(0, 3e6, 30001), np.linspace(3e6, rate / 2, 3001)[1:]])
    hg = efm_shaper(fg)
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


def main(argv):
    if len(argv) >= 2 and argv[1] == 'lowpass':
        cmd_lowpass()
    elif len(argv) >= 2 and argv[1] == 'lowpass-cutoff':
        cmd_lowpass_cutoff()
    elif len(argv) >= 2 and argv[1] == 'levels':
        cmd_levels()
    elif len(argv) >= 3 and argv[1] == 'efm-level':
        cmd_efm_level(argv[2])
    elif len(argv) >= 3 and argv[1] == 'efm-statistics':
        cmd_efm_statistics(argv[2])
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
