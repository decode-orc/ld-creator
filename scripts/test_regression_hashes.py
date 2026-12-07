# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for regression_hashes.py: which projects belong to each
standard, the input each reads, and the tap run's project text. Nothing is
run; the projects are small YAML files in a temporary directory, and the
committed projects are only classified."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

import regression_hashes as rh


def videosynth(standard: str, video: str) -> str:
    return (f"cvbs_presets:\n  video_standard_preset: {standard}\n"
            f"output:\n  video_path: \"{{output}}/{video}.cvbs\"\n")


def creator(video: str, rf: str) -> str:
    return (f"input:\n  video_path: \"{{output}}/{video}.cvbs\"\n"
            f"output:\n  rf_path: \"{{output}}/{rf}.s16\"\n")


class Classification(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        files = {
            "ntsc_bars_videosynth.yaml": videosynth("NTSC", "ntsc_bars"),
            "ntsc_round_trip_videosynth.yaml": videosynth("NTSC", "round_trip"),
            "pal_round_trip_videosynth.yaml": videosynth("PAL", "round_trip"),
            "pal_bars_videosynth.yaml": videosynth("PAL", "pal_bars"),
            "pal_only_videosynth.yaml": videosynth("PAL", "shared_name_pal_only"),
            "ntsc_disc.yaml": creator("ntsc_bars", "ntsc_disc"),
            "ntsc_round_trip.yaml": creator("round_trip", "ntsc_rt"),
            "pal_round_trip.yaml": creator("round_trip", "pal_rt"),
            "pal_bars_disc.yaml": creator("pal_bars", "pal_bars_disc"),
            "only_pal_input.yaml": creator("shared_name_pal_only", "x"),
            "ideal-pal-cav.yaml": creator("pal_cav", "ideal_pal_cav"),
        }
        for name, text in files.items():
            (root / name).write_text(text)
        self.dirs = [root]

    def tearDown(self):
        self.tmp.cleanup()

    def names(self, standard):
        programmes, projects = rh.find_projects(standard, self.dirs)
        return set(programmes), {p.name for p in projects}

    def test_ntsc(self):
        programmes, projects = self.names("ntsc")
        self.assertEqual(programmes, {"ntsc_bars", "round_trip"})
        self.assertEqual(projects, {"ntsc_disc.yaml", "ntsc_round_trip.yaml"})

    def test_pal(self):
        programmes, projects = self.names("pal")
        self.assertEqual(programmes, {"round_trip", "pal_bars", "shared_name_pal_only"})
        self.assertEqual(projects, {"pal_round_trip.yaml", "pal_bars_disc.yaml",
                                    "only_pal_input.yaml", "ideal-pal-cav.yaml"})

    def test_aliases_name_a_programme_of_their_standard(self):
        for standard in rh.STANDARDS:
            programmes, _ = rh.find_projects(standard)
            for stem, source in rh.INPUT_ALIASES[standard].items():
                self.assertIn(source, programmes, f"{standard}: {stem} -> {source}")


class CommittedProjects(unittest.TestCase):
    def test_every_project_has_one_standard_and_an_input(self):
        seen = {}
        for standard in rh.STANDARDS:
            programmes, projects = rh.find_projects(standard)
            self.assertTrue(projects, standard)
            for path in projects:
                self.assertNotIn(path, seen, f"{path} is {seen.get(path)} and {standard}")
                seen[path] = standard
                stem = rh.input_stem(path.read_text())
                self.assertIsNotNone(stem, path)
                source = rh.INPUT_ALIASES[standard].get(stem, stem)
                self.assertIn(source, programmes, f"{path}: no {standard} programme writes {stem}")

    def test_pal_projects_are_named_for_pal(self):
        _, projects = rh.find_projects("pal")
        for path in projects:
            self.assertTrue(path.name.startswith("pal_") or "pal" in path.stem, path)
        _, projects = rh.find_projects("ntsc")
        for path in projects:
            self.assertFalse(path.name.startswith("pal_"), path)


class TapProject(unittest.TestCase):
    def test_two_frames_and_one_tap_per_stage(self):
        text = creator("round_trip", "pal_rt") + "diagnostics:\n  taps: []\n"
        tapped = rh.tap_project(text, "pal_rt", ["disc_cutter", "rf_capture"])
        self.assertIn(f"frame_count: {rh.TAP_RUN_FRAMES}", tapped)
        self.assertIn('rf_path: "{output}/taps/pal_rt/rf.s16"', tapped)
        self.assertEqual(tapped.count("diagnostics:"), 1)
        self.assertEqual(tapped.count(f"first_frame: {rh.TAP_FRAME}"), 2)

    def test_work_root_normalised_for_both_standards(self):
        for standard in rh.STANDARDS:
            text = f'path: "/x/build/{standard}_hashes/inputs/a.cvbs"\n'
            self.assertEqual(rh.normalised(text), 'path: "{work}/inputs/a.cvbs"\n')


if __name__ == "__main__":
    unittest.main()
