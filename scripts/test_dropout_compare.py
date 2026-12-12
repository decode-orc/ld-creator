# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for dropout_compare.py: events on the truth's axis, matching,
the comparator's self-check, the touched lines, the line control, clicks
and the EFM bound."""

from __future__ import annotations

import contextlib
import io
import math
import sqlite3
import tempfile
import unittest
from pathlib import Path

import numpy as np

import dropout_compare as dc

PER_FRAME_NTSC = dc.FRAME_SAMPLES["NTSC"]


def rows(*runs, frame=0):
    return [(frame, s, c, v) for s, c, v in runs]


class EventsTest(unittest.TestCase):
    def test_frame_split_runs_are_one_event(self):
        per = dc.FRAME_SAMPLES["PAL"]
        ev = dc.events([(3, per - 5, 5, 80), (4, 0, 7, 90)], "PAL")
        self.assertEqual(len(ev), 1)
        self.assertEqual((ev[0].start, ev[0].end, ev[0].severity), (4 * per - 5, 4 * per + 7, 90))

    def test_line_split_runs_merge_within_the_gap(self):
        ev = dc.events(rows((900, 10, 100), (912, 30, 100)), "NTSC", gap=2)
        self.assertEqual([(e.start, e.end) for e in ev], [(900, 942)])
        ev = dc.events(rows((900, 10, 100), (913, 30, 100)), "NTSC", gap=2)
        self.assertEqual(len(ev), 2)

    def test_decoded_frames_carried_to_the_truth(self):
        ev = dc.events([(0, 100, 10, 100), (5, 0, 1, 100)], "NTSC", frame_map={0: 52})
        self.assertEqual([(e.start, e.end) for e in ev],
                         [(52 * PER_FRAME_NTSC + 100, 52 * PER_FRAME_NTSC + 110)])


class MatchTest(unittest.TestCase):
    def test_hits_misses_and_false_alarms(self):
        truth = dc.events(rows((1000, 50, 100), (5000, 20, 80)), "NTSC")
        decoded = dc.events(rows((1003, 45, 100), (9000, 10, 100)), "NTSC")
        s = dc.match(truth, decoded, tolerance=5)
        self.assertEqual([(t.start, a, b) for t, a, b in s.hits], [(1000, 3, -2)])
        self.assertEqual([t.start for t in s.misses], [5000])
        self.assertEqual([d.start for d in s.false_alarms], [9000])

    def test_tolerance_reaches_a_nearby_decode(self):
        truth = dc.events(rows((1000, 10, 100)), "NTSC")
        decoded = dc.events(rows((1014, 3, 100)), "NTSC")
        self.assertEqual(len(dc.match(truth, decoded, 5).hits), 1)
        self.assertEqual(len(dc.match(truth, decoded, 3).hits), 0)

    def test_a_long_truth_event_split_into_many_decoded_runs(self):
        truth = dc.events(rows((1000, 91_000, 100)), "NTSC")
        decoded = dc.events([(0, 1000 + 910 * k, 900, 100) for k in range(100)], "NTSC")
        s = dc.match(truth, decoded, 2)
        self.assertEqual(len(s.hits), 1)
        self.assertFalse(s.false_alarms)
        _, a, b = s.hits[0]
        self.assertEqual((a, b), (0, 1000 + 910 * 99 + 900 - 92_000))


class ScoreTest(unittest.TestCase):
    def test_self_check_on_both_standards(self):
        for standard in ("NTSC", "PAL"):
            per = dc.FRAME_SAMPLES[standard]
            truth = [(52, 1000, 30, 100), (52, 400_000, 5, 76), (53, per - 3, 3, 90),
                     (54, 0, 12, 90), (60, 2000, 2000, 100)]
            with self.subTest(standard=standard):
                r = dc.self_check(truth, standard)
                self.assertTrue(r["ok"], r)
                self.assertEqual(r["truth_vs_truth"], {"hits": 4, "misses": 0, "false_alarms": 0})
                self.assertEqual(r["moved"]["hits"], 0)

    def test_unpaired_frames_are_not_scored(self):
        truth = [(10, 100, 20, 100), (11, 100, 20, 100)]
        decoded = [(0, 100, 20, 100)]
        r = dc.score_run(truth, decoded, [(10, 0, "x")], "NTSC", 0.5e-6)
        self.assertEqual((r["hits"], r["misses"], r["unscored"], r["false_alarms"]), (1, 0, 1, 0))

    def test_judged_class(self):
        rate = dc.RATE_HZ["NTSC"]
        long = int(1e-6 * rate)
        truth = [(0, 1000, long, 100), (0, 9000, 3, 100), (0, 20_000, long, 90)]
        r = dc.score_run(truth, [(0, 1000, long, 100)], [(0, 0, "x")], "NTSC", 0.5e-6)
        self.assertEqual((r["judged"], r["judged_missed"], r["do2"]), (1, 0, "confirmed"))
        r = dc.score_run(truth, [], [(0, 0, "x")], "NTSC", 0.5e-6)
        self.assertEqual(r["do2"], "refuted")

    def test_bins(self):
        rate = dc.RATE_HZ["PAL"]
        truth = [(0, 1000, int(3e-6 * rate), 80), (0, 200_000, int(20e-6 * rate), 100)]
        r = dc.score_run(truth, truth, [(0, 0, "x")], "PAL", 0.5e-6)
        self.assertEqual({x["bin"]: x["hits"] for x in r["by_depth"]},
                         {"0.75-0.89": 1, "1 (full or modulation loss)": 1})
        self.assertEqual({x["bin"]: x["truth"] for x in r["by_length"]},
                         {"2-10 µs": 1, "10-100 µs": 1})


class ReadRunsTest(unittest.TestCase):
    def test_missing_file_is_no_rows(self):
        self.assertEqual(dc.read_runs(Path("/nonexistent/x.dropouts.meta")), [])

    def test_reads_the_extension(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "x.dropouts.meta"
            con = sqlite3.connect(path)
            con.execute("CREATE TABLE dropout_run (cvbs_file_id INTEGER, frame_id INTEGER, "
                        "sample_start INTEGER, sample_count INTEGER, severity INTEGER)")
            con.executemany("INSERT INTO dropout_run VALUES (1, ?, ?, ?, ?)",
                            [(2, 50, 3, 100), (1, 7, 4, 80)])
            con.commit()
            con.close()
            self.assertEqual(dc.read_runs(path), [(1, 7, 4, 80), (2, 50, 3, 100)])


class RotTest(unittest.TestCase):
    """R1 (signal-loss plan, Phase 3)."""

    def test_reads_the_rot_spans(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "x.dropouts.meta"
            con = sqlite3.connect(path)
            con.execute("CREATE TABLE ld_creator_truth_span (cvbs_file_id INTEGER, "
                        "frame_id INTEGER, sample_start INTEGER, sample_count INTEGER, "
                        "class TEXT)")
            con.executemany("INSERT INTO ld_creator_truth_span VALUES (1, ?, ?, ?, ?)",
                            [(2, 50, 3, "rot"), (1, 7, 4, "rot"), (1, 9, 4, "other")])
            con.commit()
            con.close()
            self.assertEqual(dc.read_spans(path), [(1, 7, 4), (2, 50, 3)])

    def test_no_table_is_no_spans(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "x.dropouts.meta"
            sqlite3.connect(path).close()
            self.assertEqual(dc.read_spans(path), [])

    def test_self_check(self):
        rot = [(0, 1000, 5000), (1, 200, 300), (3, 0, 9000)]
        for standard in ("NTSC", "PAL"):
            self.assertTrue(dc.rot_self_check(rot, standard)["ok"])

    def test_marks_near_a_loss_are_not_counted(self):
        # A loss inside the rot, and a decoded dropout on it within the
        # tolerance (8 samples); another decoded dropout in sound disc.
        rot = [(0, 0, 100_000)]
        losses = [(0, 50_000, 100, 100)]
        decoded = [(0, 49_995, 110, 100), (0, 300_000, 50, 100)]
        pairs = [(0, 0, "frame 0")]
        r = dc.rot_scores(losses, rot, decoded, pairs, "NTSC", 0.5e-6)
        self.assertEqual(r["marked_in_rot"], 0)
        self.assertEqual(r["marked_outside_rot"], 50)
        self.assertEqual((r["events_in_rot"], r["events_outside_rot"]), (0, 1))
        self.assertEqual(r["rot_samples"] + r["other_samples"]
                         + 100 + 2 * int(math.ceil(0.5e-6 * dc.RATE_HZ["NTSC"])),
                         dc.FRAME_SAMPLES["NTSC"])


class LinesTest(unittest.TestCase):
    def test_ntsc_lines_with_the_margin(self):
        touched = dc.touched_lines([(5, 910 * 19 + 10, 20, 100)], "NTSC")
        self.assertEqual(touched, {5: {19, 20, 21}})

    def test_pal_line_of_a_sample(self):
        # 0H of line 2 is at 1135.0064 - 0.5 = 1134.5064.
        self.assertEqual(dc.sample_line(1134, "PAL"), 1)
        self.assertEqual(dc.sample_line(1135, "PAL"), 2)

    def test_margin_crosses_the_frame(self):
        per = dc.FRAME_SAMPLES["NTSC"]
        touched = dc.touched_lines([(5, per - 5, 5, 100)], "NTSC")
        self.assertEqual(touched, {5: {524, 525}, 6: {1}})

    def test_command_line(self):
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name, runs in (("truth", [(2, 5000, 40, 100), (9, 100, 20, 100)]),
                               ("decoded", [(0, 4998, 44, 100), (7, 99, 22, 100)])):
                path = Path(d) / f"{name}.dropouts.meta"
                con = sqlite3.connect(path)
                con.execute("CREATE TABLE dropout_run (cvbs_file_id INTEGER, frame_id INTEGER, "
                            "sample_start INTEGER, sample_count INTEGER, severity INTEGER)")
                con.executemany("INSERT INTO dropout_run VALUES (1, ?, ?, ?, ?)", runs)
                con.commit()
                con.close()
                paths.append(path)
            out = Path(d) / "r.json"
            with contextlib.redirect_stdout(io.StringIO()):
                code = dc.main([str(paths[0]), str(paths[1]), "--standard", "ntsc",
                                "--frame-offset", "2", "--json", str(out)])
            self.assertEqual(code, 0)
            import json
            r = json.loads(out.read_text())["score"]
            self.assertEqual((r["hits"], r["misses"], r["false_alarms"]), (2, 0, 0))


class _Frames:
    def __init__(self, frames):
        self._f = frames

    def frame(self, i):
        return self._f[i]


class ControlTest(unittest.TestCase):
    def test_untouched_lines_judged_touched_reported(self):
        a = np.zeros((525, 910))
        b = a.copy()
        b[49, :] += 5.0  # line 50, touched
        b[99, :] += 0.5  # line 100, untouched, within ±1 IRE
        truth = [(52, 910 * 49 + 300, 10, 100)]
        c = dc.line_control(_Frames([a]), _Frames([b]), [(52, 0, "p")], [(52, 0, "p")],
                            truth, "NTSC")
        self.assertEqual(c["verdict"], "confirmed")
        self.assertAlmostEqual(c["touched_worst"], 5.0)
        self.assertAlmostEqual(c["untouched_worst"], 0.5)
        self.assertEqual(c["untouched_worst_at"], [52, 100])
        b[149, :] += 2.0
        c = dc.line_control(_Frames([a]), _Frames([b]), [(52, 0, "p")], [(52, 0, "p")],
                            truth, "NTSC")
        self.assertEqual((c["verdict"], c["untouched_over"]), ("refuted", 1))


class ClicksTest(unittest.TestCase):
    def test_a_click_at_the_defect(self):
        rate = 48000.0
        n = 48000
        rng = np.random.default_rng(1)
        truth = np.stack([np.sin(2 * np.pi * 1000 * np.arange(n) / rate)] * 2, axis=1)
        decoded = 0.5 * truth + 1e-5 * rng.standard_normal(truth.shape)
        # A defect at 0.5 s of the video's clock; a click on channel 0 there.
        at = int(0.5 * dc.RATE_HZ["NTSC"])
        decoded[24000:24010, 0] += 0.1
        r = dc.clicks(truth, decoded, [(0, at, 10, 100)], "NTSC", rate)
        self.assertEqual(r["defects"], 1)
        self.assertEqual([c["clicks"] for c in r["channels"]], [1, 0])

    def test_no_floor_when_every_sample_is_near_a_defect(self):
        rate = 48000.0
        n = 4800
        truth = np.stack([np.sin(2 * np.pi * 1000 * np.arange(n) / rate)] * 2, axis=1)
        decoded = 0.5 * truth
        decoded[2400:2410, 0] += 0.1
        # A defect every 4 ms leaves no sample 5 ms from every one.
        rows = [(0, int(k * 4e-3 * dc.RATE_HZ["NTSC"]), 10, 100) for k in range(25)]
        r = dc.clicks(truth, decoded, rows, "NTSC", rate)
        ch = r["channels"][0]
        self.assertIsNone(ch["floor_dbfs"])
        self.assertIsNone(ch["clicks"])
        self.assertGreater(ch["measured"], 0)
        self.assertIsNotNone(ch["worst_dbfs"])


class EfmBoundTest(unittest.TestCase):
    def test_blocks_per_defect(self):
        rate = dc.RATE_HZ["NTSC"]
        r = dc.efm_bound([(0, 0, 10, 100), (0, 1_000_000 % 477_750, int(200e-6 * rate), 90)],
                         "NTSC")
        self.assertEqual(r["defects"], 2)
        self.assertEqual(r["bound_blocks"], 2 + 1 + 2)


if __name__ == "__main__":
    unittest.main()
