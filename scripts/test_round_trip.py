# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of the round-trip runner's A/B, sweep and audio run tables.

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import unittest

import round_trip as rt


def _scalar(text: str):
    text = text.strip()
    if text.startswith('"') and text.endswith('"'):
        return text[1:-1]
    for kind in (int, float):
        try:
            return kind(text)
        except ValueError:
            pass
    return text


def read_blocks(path) -> dict:
    """The stage blocks of a committed round-trip project.

    Enough YAML for these projects: top-level blocks of scalar keys, in
    block style, with comments. The project and output blocks are left out.
    """
    blocks, current = {}, None
    for line in path.read_text().splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        key, _, value = line.strip().partition(":")
        if not line.startswith(" "):
            current = blocks.setdefault(key, {})
        else:
            current[key] = _scalar(value)
    blocks.pop("project", None)
    blocks.pop("output", None)
    return blocks


def expected_blocks(v: rt.Variant, setup: rt.Setup) -> dict:
    project = rt.variant_project(v, "unused.s16", setup)
    project.pop("project")
    project.pop("output")
    return project


class CommittedVariants(unittest.TestCase):
    def check(self, setup):
        for name, v in setup.variants.items():
            path = rt.PROJECTS / f"{setup.prefix}_round_trip_{name}.yaml"
            with self.subTest(setup=setup.name, variant=name):
                self.assertTrue(path.exists())
                # Each project is its baseline plus the effect's keys alone.
                self.assertEqual(read_blocks(path), expected_blocks(v, setup))

    def test_ntsc(self):
        self.check(rt.NTSC)

    def test_pal(self):
        self.check(rt.PAL)

    def test_baselines(self):
        for setup in (rt.NTSC, rt.PAL):
            for name in rt.CUTTERS:
                if setup is rt.NTSC and name == "cav_outer":
                    # NTSC's sweep points start at 144.83 mm, 3.3 µm inside
                    # the committed baseline; their recorded results use it.
                    continue
                with self.subTest(setup=setup.name, baseline=name):
                    path = rt.PROJECTS / f"{setup.prefix}_round_trip_{name}.yaml"
                    self.assertEqual(read_blocks(path), rt.baseline_project(name, setup.cutters))

    def test_pal_references_resolve(self):
        sweeps = {v.name for v in rt.PAL.sweeps}
        for v in (*rt.PAL.variants.values(), *rt.PAL.sweeps):
            with self.subTest(run=v.name):
                self.assertIn(v.baseline, rt.PAL.baselines)
                if v.reference:
                    self.assertIn(v.reference, {*rt.PAL.variants, *sweeps})


class PalSweeps(unittest.TestCase):
    def test_names_unique(self):
        names = [v.name for v in rt.PAL.sweeps]
        self.assertEqual(len(names), len(set(names)))

    def test_no_ntsc_title(self):
        for v in (*rt.PAL.variants.values(), *rt.PAL.sweeps):
            with self.subTest(run=v.name):
                self.assertNotIn("10.1 m/s", v.title)
                self.assertNotIn("§9.1.7", v.title)

    def test_delay_edges(self):
        # IEC 60856 §9.1.6, Figure 11: +5/−25 ns at 2 MHz to −150/−250 ns
        # at 4.8 MHz (S3 note, PAL).
        self.assertEqual(rt.PAL_DELAY_EARLY[1], [2.0, 5])
        self.assertEqual(rt.PAL_DELAY_LATE[1], [2.0, -25])
        self.assertEqual(rt.PAL_DELAY_EARLY[-1], [4.8, -150])
        self.assertEqual(rt.PAL_DELAY_LATE[-1], [4.8, -250])

    def test_ntsc_sweeps_unchanged_by_pal(self):
        # The PAL tables are built beside NTSC's, never from a changed copy.
        self.assertTrue(any(v.name == "sweep_time_base_30hz" for v in rt.NTSC.sweeps))
        self.assertFalse(any(v.name == "sweep_time_base_30hz" for v in rt.PAL.sweeps))
        self.assertEqual(rt.NTSC.variants["cav_inner_eccentric"].blocks,
                         {"playback_mechanics": {"eccentricity_um": 51.7}})


class PalAudioRuns(unittest.TestCase):
    def test_analogue_or_efm(self):
        # IEC 60856 Amendment 2 §13.4: never both on one PAL disc.
        for run in rt.PAL_AUDIO_RUNS.values():
            with self.subTest(run=run.name):
                self.assertFalse(run.analogue and run.efm)

    def test_references(self):
        for run in rt.PAL_AUDIO_RUNS.values():
            if not run.group:
                continue
            with self.subTest(run=run.name):
                ref = rt.PAL_AUDIO_RUNS[run.reference]
                self.assertEqual((ref.programme, ref.analogue, ref.efm),
                                 (run.programme, run.analogue, run.efm))

    def test_groups(self):
        groups = {}
        for run in rt.PAL_AUDIO_RUNS.values():
            groups.setdefault(run.group, []).append(run)
        self.assertEqual(len(groups["impairment"]), 2 * len(rt.PAL_IMPAIRMENTS))
        self.assertEqual(len(groups["tolerance"]),
                         sum(len(edges) for _, _, edges, _ in rt.PAL_TOLERANCES))

    def test_cx_pairs(self):
        # The CX programme as NTSC's: A2 on against A2 off on the same disc,
        # analogue audio alone, the same geometries and the same project.
        cx = {n: r for n, r in rt.PAL_AUDIO_RUNS.items() if r.programme == "cx"}
        self.assertEqual(sorted(cx), sorted(n for n, r in rt.AUDIO_RUNS.items()
                                            if r.programme == "cx"))
        for name, run in cx.items():
            with self.subTest(run=name):
                self.assertTrue(run.analogue)
                self.assertFalse(run.efm)
                if run.compressor:
                    off = cx[run.reference]
                    self.assertFalse(off.compressor)
                    self.assertEqual(off.geometry, run.geometry)
                project = rt.audio_run_project(run, "x.s16", rt.PAL)
                self.assertEqual(project["audio_compressor"], {"enabled": run.compressor})
                self.assertEqual(project["input"]["video_path"], "{output}/cx_round_trip.cvbs")
                self.assertEqual(project["diagnostics"]["taps"][0]["frame_count"],
                                 rt.PAL_PROGRAMME_FRAMES["cx"])

    def test_cx_programme_is_the_analogue_programme(self):
        # Same sections and frames as the analogue disc; only the status code
        # and the audio levels differ.
        def sections(name):
            text = rt.PAL_VIDEOSYNTH_PROJECTS[name].read_text()
            return [(line.strip()) for line in text.splitlines()
                    if line.strip().startswith(("- name:", "duration_frames:"))]
        self.assertEqual(sections("cx"), sections("analogue"))
        cx = rt.PAL_VIDEOSYNTH_PROJECTS["cx"].read_text()
        self.assertIn('programme_status: "0x8DC000"', cx)
        self.assertNotIn('programme_status: "0x8BA000"', cx)


if __name__ == "__main__":
    unittest.main()
