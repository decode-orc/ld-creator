# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of the playback comparator (J1, J5, J6) on synthetic data.

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import math
import unittest

import numpy as np

import cvbs_compare as cc
import playback_compare as pc
from test_cvbs_compare import biphase_line, blank_frame

PICTURE = 0xF00000  # §10.1.3: picture number n is 0xF0000 + its BCD digits


def picture_code(n: int) -> int:
    return PICTURE | int(str(n), 16)


def ntsc_frame(picture: int) -> np.ndarray:
    """A frame with its picture number on both fields' lines and a test
    signal that differs between the fields (lines 20 and 283)."""
    frame = blank_frame()
    for ln in (17, 18, 280, 281):
        frame[cc.row(ln)] = biphase_line(picture_code(picture))
    t = (np.arange(cc.LINE_SAMPLES) + cc.ORIGIN_SAMPLES) * cc.SAMPLE_US
    frame[cc.row(20)] += np.where((t > 12) & (t < 60), 80.0, 0.0)
    frame[cc.row(283)] += np.where((t > 12) & (t < 60), 20.0, 0.0)
    return frame


def read(i, frame, f, whole=True):
    return pc.Read(i, frame, f, whole, 0, 0, pc.field_codes(pc.NTSC, ntsc_frame(frame), f), True)


def decoded(frames):
    """The decode's fields of whole frames `frames` (picture numbers)."""
    reference = ntsc_frame(1)
    out = []
    for d, n in enumerate(frames):
        frame = ntsc_frame(n)
        for slot in (1, 2):
            out.append(pc.DecodedField(d, slot, pc.field_codes(pc.NTSC, frame, slot),
                                       pc.field_parity(pc.NTSC, frame, slot, reference)))
    return out


def reads_of(frames):
    out = []
    for n in frames:
        out += [read(len(out), n, 1), read(len(out) + 1, n, 2)]
    return out


class FieldIdentityTest(unittest.TestCase):
    def test_codes_and_parity_of_each_field(self):
        frame = ntsc_frame(7)
        one, two = pc.field_codes(pc.NTSC, frame, 1), pc.field_codes(pc.NTSC, frame, 2)
        self.assertEqual(one[1], picture_code(7))
        self.assertEqual(two[1], picture_code(7))
        self.assertEqual(pc.field_parity(pc.NTSC, frame, 1, frame), 1)
        self.assertEqual(pc.field_parity(pc.NTSC, frame, 2, frame), 2)

    def test_a_code_not_decoded_matches_any_but_one_must_match(self):
        self.assertTrue(pc.identity_matches((None, 5, None), (1, 5, 3)))
        self.assertFalse(pc.identity_matches((None, None, None), (1, 5, 3)))
        self.assertFalse(pc.identity_matches((None, 6, None), (1, 5, 3)))

    def test_swapped_fields_read_the_other_parity(self):
        frame = ntsc_frame(3)
        swapped = frame.copy()
        rows1 = [cc.row(ln) for ln in sorted(pc.NTSC.lines[0])]
        rows2 = [cc.row(ln) for ln in sorted(pc.NTSC.lines[1])]
        swapped[rows1], swapped[rows2] = frame[rows2], frame[rows1]
        self.assertEqual(pc.field_parity(pc.NTSC, swapped, 1, frame), 2)


class AlignmentTest(unittest.TestCase):
    def test_a_still_frame_pairs_every_read(self):
        reads = reads_of([5, 6, 6, 6, 7])
        a = pc.align(reads, decoded([5, 6, 6, 6, 7]))
        j1 = pc.j1_summary(reads, decoded([5, 6, 6, 6, 7]), a)
        self.assertEqual(j1["verdict"], "confirmed")
        self.assertEqual(j1["paired"], 10)

    def test_a_missing_read_of_a_still_frame_is_found(self):
        reads = reads_of([5, 6, 6, 6, 7])
        fields = decoded([5, 6, 6, 7])
        j1 = pc.j1_summary(reads, fields, pc.align(reads, fields))
        self.assertEqual(j1["verdict"], "refuted")
        self.assertEqual(len(j1["missing"]), 2)

    def test_an_extra_frame_is_invented(self):
        reads = reads_of([5, 6, 7])
        fields = decoded([5, 6, 6, 7])
        j1 = pc.j1_summary(reads, fields, pc.align(reads, fields))
        self.assertEqual(len(j1["invented"]), 2)
        self.assertEqual(j1["verdict"], "refuted")

    def test_the_decoders_start_and_end_are_reported_not_judged(self):
        reads = reads_of([3, 4, 5, 6, 7, 8])
        fields = decoded([5, 6, 7])
        j1 = pc.j1_summary(reads, fields, pc.align(reads, fields))
        self.assertEqual(j1["verdict"], "confirmed")
        self.assertEqual((j1["reads_before"], j1["reads_after"]), (4, 2))

    def test_a_partial_read_pairs_with_anything_or_nothing(self):
        reads = reads_of([5, 6])
        reads.insert(2, read(2, 9, 1, whole=False))
        reads.insert(3, read(3, 12, 1, whole=False))
        for k, r in enumerate(reads):
            r.index = k
        # The splice's field decoded as anything: frame 6's first field slot.
        fields = decoded([5, 6, 6])[:4] + decoded([6])[2:]
        j1 = pc.j1_summary(reads, decoded([5, 6]), pc.align(reads, decoded([5, 6])))
        self.assertEqual(j1["verdict"], "confirmed")
        self.assertTrue(fields)

    def test_wrong_parity_does_not_pair(self):
        reads = reads_of([5, 6, 7])
        fields = decoded([5, 6, 7])
        fields[2].parity, fields[3].parity = 2, 1
        j1 = pc.j1_summary(reads, fields, pc.align(reads, fields))
        self.assertEqual(j1["verdict"], "refuted")


class DisturbanceTest(unittest.TestCase):
    """Signal-loss plan, Phase 3: reads the truth marks off the track."""

    def disturbed_reads(self):
        # Frames 5, 6 read on the track; frame 9 read in a disturbance; 7, 8 on.
        reads = reads_of([5, 6, 9, 7, 8])
        reads[4].on_track = reads[5].on_track = False
        return reads

    def test_a_disturbed_read_pairs_with_any_field(self):
        reads = self.disturbed_reads()
        fields = decoded([5, 6, 3, 7, 8])
        j1 = pc.j1_summary(reads, fields, pc.align(reads, fields))
        self.assertEqual(j1["verdict"], "confirmed")
        self.assertEqual(j1["paired"], 8)
        self.assertEqual(j1["in_disturbance"], 2)

    def test_extra_fields_beside_a_disturbance_are_not_invented(self):
        reads = self.disturbed_reads()
        fields = decoded([5, 6, 3, 4, 4, 7, 8])
        a = pc.align(reads, fields)
        j1 = pc.j1_summary(reads, fields, a)
        self.assertEqual(j1["verdict"], "confirmed")
        self.assertEqual(len(a["in_disturbance"]), 4)
        self.assertEqual(j1["in_disturbance"], 6)

    def test_an_extra_frame_away_from_a_disturbance_is_invented(self):
        reads = self.disturbed_reads()
        fields = decoded([5, 5, 6, 9, 7, 8])
        j1 = pc.j1_summary(reads, fields, pc.align(reads, fields))
        self.assertEqual(j1["verdict"], "refuted")
        self.assertEqual(len(j1["invented"]), 2)

    def test_no_fields_from_a_disturbance_is_not_missing(self):
        reads = self.disturbed_reads()
        fields = decoded([5, 6, 7, 8])
        j1 = pc.j1_summary(reads, fields, pc.align(reads, fields))
        self.assertEqual(j1["verdict"], "confirmed")
        self.assertEqual(j1["in_disturbance"], 0)

    def test_overlapping_disturbances_are_one_with_their_kinds(self):
        playback = {"disturbances": [
            {"kind": "focus", "first_rf_sample": 0, "end_rf_sample": 100},
            {"kind": "no_signal", "first_rf_sample": 0, "end_rf_sample": 50},
            {"kind": "run_up", "first_rf_sample": 100, "end_rf_sample": 900},
            {"kind": "settling", "first_rf_sample": 900, "end_rf_sample": 950},
            {"kind": "crossing", "first_rf_sample": 2000, "end_rf_sample": 2100}]}
        groups = pc.disturbance_groups(playback)
        self.assertEqual(groups, [(0, 950, ["no_signal", "focus", "run_up", "settling"]),
                                  (2000, 2100, ["crossing"])])

    def test_recovery_counts_whole_reads_until_one_is_right(self):
        reads = reads_of([5, 6, 7])
        for k, r in enumerate(reads):
            r.first_rf_sample, r.end_rf_sample = 100 * k, 100 * (k + 1)
        reads[0].on_track = False
        a = {"pairs": [(k, k) for k in range(6)]}
        per_read = {1: {"j2": False, "j4": True}, 2: {"j2": None, "j4": False},
                    3: {"j2": True, "j4": True}}
        playback = {"disturbances": [{"kind": "crossing", "first_rf_sample": 0,
                                      "end_rf_sample": 100}]}
        row = pc.recovery_after_disturbances(reads, a, per_read, playback)[0]
        self.assertEqual(row["fields"], 2)
        self.assertEqual(row["kinds"], ["crossing"])

    def test_the_start_is_placed_in_fields_from_the_first_programme_read(self):
        reads = reads_of([5, 6, 7])
        for k, r in enumerate(reads):
            r.first_rf_sample, r.end_rf_sample = 1000 * k, 1000 * (k + 1)
            r.programme = k >= 2
        reads[0].on_track = reads[1].on_track = False
        fields = decoded([6, 7])
        a = pc.align(reads, fields)
        playback = {"field_period_s": 1e-3, "rf_sample_rate_hz": 1e6}
        j8 = pc.start_of_decode(reads, fields, a, playback, find_start_sample=1500)
        self.assertEqual(j8["first_programme"]["fields_from_programme"], 0)
        self.assertEqual(j8["decode_first_field"]["how"], "paired")
        self.assertEqual(j8["decode_first_field"]["fields_from_programme"], 0)
        self.assertEqual(j8["find_start"]["fields_from_programme"], -0.5)
        self.assertFalse(j8["find_start"]["on_track"])


class EfmLocationTest(unittest.TestCase):
    def test_segments_are_found_onwards_in_the_decode(self):
        rng = np.random.default_rng(60857)
        disc = rng.integers(3, 12, size=20_000).astype(np.uint8)
        # A still frame: the same 3000 runs read three times, then on.
        reads = [(1000, 4000), (1000, 4000), (1000, 4000), (4000, 9000)]
        played = np.concatenate([disc[a:b] for a, b in reads])
        segments, at = [], 0
        for a, b in reads:
            segments.append({"first_played_t_value": at, "end_played_t_value": at + b - a})
            at += b - a
        # The decode: 500 runs of settling, a lost run at each splice.
        decoded = np.concatenate([rng.integers(3, 12, size=500).astype(np.uint8)]
                                 + [disc[a:b - 1] for a, b in reads])
        starts = pc.locate_segments(played, decoded, {"segments": segments})
        self.assertEqual(starts, [500, 500 + 2999, 500 + 2 * 2999, 500 + 3 * 2999])


class AudioTest(unittest.TestCase):
    def test_one_delay_and_polarity_for_a_tone(self):
        # A tone's correlation peaks every period: each segment takes the
        # decode's one delay, nearest the first field's placement, and the
        # same polarity.
        rate = pc.AUDIO_RATE_HZ
        t = np.arange(int(0.5 * rate)) / rate
        played = np.column_stack([0.3 * np.sin(2 * np.pi * 1000 * t), np.zeros_like(t)])
        g = -10 ** (pc.ac.LD_DECODE_GAIN_DB / 20)
        decoded = np.column_stack([g * np.roll(played[:, 0], 1), np.zeros_like(t)])
        playback = {"segments": [{"start_s": s, "end_s": s + 0.05}
                                 for s in np.arange(0.0, 0.5, 0.05)]}
        result = pc.audio_checks(played, decoded, playback, 0.0)
        rows = [r for r in result["segments"] if "channels" in r]
        self.assertGreater(len(rows), 5)
        for row in rows:
            self.assertAlmostEqual(row["delay_samples"], 1.0, places=3)
            self.assertEqual(row["channels"][0]["polarity"], "-")

    def test_each_segment_gain_and_delay(self):
        # A pure tone fixes the delay only to half its period, with the sign:
        # the gain's magnitude is judged, the polarity reported.
        rate = pc.AUDIO_RATE_HZ
        t = np.arange(int(0.5 * rate)) / rate
        played = np.column_stack([0.3 * np.sin(2 * np.pi * 1000 * t), np.zeros_like(t)])
        g = -10 ** (pc.ac.LD_DECODE_GAIN_DB / 20)
        # The decode starts 0.1 s into the playback and lags it by 3.4 samples.
        start, lag = 0.1, 3.4
        spectrum = np.fft.rfft(played[:, 0])
        k = np.fft.rfftfreq(t.size)
        late = np.fft.irfft(spectrum * np.exp(-2j * np.pi * k * lag), t.size)
        first = int(start * rate)
        decoded = np.column_stack([g * late[first:], np.zeros(t.size - first)])
        playback = {"segments": [{"start_s": 0.0, "end_s": 0.25}, {"start_s": 0.25,
                                                                   "end_s": 0.5}]}
        result = pc.audio_checks(played, decoded, playback, start)
        self.assertEqual(result["verdict"], "confirmed")
        for row in result["segments"]:
            if "channels" not in row:
                continue
            channel = row["channels"][0]
            self.assertAlmostEqual(channel["gain_db"], pc.ac.LD_DECODE_GAIN_DB, places=3)
            self.assertLess(channel["residual_db"], -60)
            self.assertFalse(row["channels"][1]["signal"])

    def test_a_wrong_level_is_refuted(self):
        rate = pc.AUDIO_RATE_HZ
        t = np.arange(int(0.3 * rate)) / rate
        played = np.column_stack([0.3 * np.sin(2 * np.pi * 1000 * t)] * 2)
        decoded = played * 10 ** ((pc.ac.LD_DECODE_GAIN_DB + 0.3) / 20)
        result = pc.audio_checks(played, decoded, {"segments": [{"start_s": 0.0,
                                                                  "end_s": 0.3}]}, 0.0)
        self.assertEqual(result["verdict"], "refuted")
        self.assertTrue(math.isclose(result["segments"][0]["channels"][0]["error_db"], 0.3,
                                     abs_tol=1e-6))


if __name__ == "__main__":
    unittest.main()
