# ld-creator

An application for mastering PAL and NTSC LaserDiscs: it modulates CVBS video,
analogue audio and EFM digital audio into a LaserDisc RF signal.

📖 **[Read the documentation at decode-orc.github.io/ld-creator](https://decode-orc.github.io/ld-creator)**

**ld-creator** takes the composite video defined by the
[CVBS file format specification](https://github.com/decode-orc/cvbs-file-format-specification),
together with its associated audio and EFM streams, and produces the RF signal
a LaserDisc player's pickup would read from a disc mastered to IEC 60856 (PAL)
or IEC 60857 (NTSC).

Its purpose is to close a measurement loop:

```
videosynth ──CVBS/WAV/EFM──► ld-creator ──RF──► ld-decode ──CVBS/WAV/EFM──► compare with truth
```

[videosynth](https://github.com/decode-orc/videosynth) generates a signal
whose every sample is known; ld-creator turns it into RF;
[ld-decode](https://github.com/happycube/ld-decode) decodes that RF back. Any
difference between what went in and what came out is a measured error in the
decode chain.

> **Status:** in development. ld-creator writes the RF of a modelled PAL or
> NTSC disc (stages S1–S14) with video and, optionally, the two analogue
> audio channels (A1–A4) or EFM digital audio or data (E1–E2), as a
> DomesdayDuplicator capture would record it. NTSC records the analogue
> audio and the EFM together; PAL records one or the other (IEC 60856
> Amendment 2 §13.4). It runs the round trip of all three through ld-decode
> on both standards (with decode-orc for the EFM's PCM and sectors). The
> disc is ideal by default; cutting, pit geometry (read as phase pits),
> playback mechanics (with a time-base error of real players' spectrum),
> noise and crosstalk can be impaired, disc defects give dropouts with
> their truth, the player can start anywhere and jump tracks (still, step,
> slow, fast and reverse play, unintended jumps, a sticking player, reads
> into the lead-in and lead-out) with the played sequence as truth, and
> the analogue audio can be CX-compressed. The RF is
> written as a DomesdayDuplicator `.ddd.flac` capture, or as raw `.s16`.

---

## Quick start

```bash
git clone --recurse-submodules https://github.com/decode-orc/ld-creator
cd ld-creator
nix develop "git+file://$PWD" --command cmake -S . -B build -G Ninja
nix develop "git+file://$PWD" --command cmake --build build
nix develop "git+file://$PWD" --command ctest --test-dir build -L unit --output-on-failure
```

Full instructions — CMake options, the Nix package, the pinned sister tools and
the documentation build — are in [BUILDING.md](BUILDING.md).

---

## Repository layout

```
include/ld_creator/   Public headers, one directory per module
src/                  Library implementation and the CLI entry point
tests/                Unit and functional test suites (see TESTING.md)
tools/reference_demod/  The reference IEC 60857/60856 demodulator, sharing no code with src/
scripts/              Analysis tools, independent stage checks, the round-trip runner
                      and the documentation figures (doc_diagrams.py)
docs/                 MkDocs sources for the published user documentation
docs-tech/design/     High-level design specification
docs-tech/user/       Feature notes and implementation plans
docs-tech/user/disc-model/  Physical disc model: stage notes, parameter register, project schema
docs-tech/*-specification*/  Specification submodules: the CVBS format, and analogue video with the LaserVision IEC standards
flake.nix             Nix build, dev shell, and pinned videosynth / ld-decode / decode-orc
mkdocs.yml            Documentation site configuration
```

---

## Documentation

- [docs/](docs/) — user documentation, published at
  [decode-orc.github.io/ld-creator](https://decode-orc.github.io/ld-creator).
- [docs-tech/design/high-level-design.md](docs-tech/design/high-level-design.md) —
  design specification.
- [BUILDING.md](BUILDING.md) — building, running and pinned tools.
- [TESTING.md](TESTING.md) — testing vision, strategy and repository rules.
- [AGENTS.md](AGENTS.md) — contribution and coding standards.

---

## Licence

GNU General Public License v3.0 or later. See [LICENSE](LICENSE).
