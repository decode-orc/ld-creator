# Home

Welcome to the ld-creator documentation.

## What is ld-creator?

**ld-creator** masters PAL and NTSC LaserDiscs in software. It takes a composite video recording in the [CVBS file format](https://github.com/decode-orc/cvbs-file-format-specification){target="_blank"}, together with its analogue audio and EFM digital audio, and produces the RF signal a LaserDisc player would read from a disc mastered to IEC 60856 (PAL) or IEC 60857 (NTSC).

Its main use is measuring decoder accuracy. Paired with its sister tools it closes a loop in which every sample of the original is known:

```
videosynth ──CVBS/WAV/EFM──► ld-creator ──RF──► ld-decode ──CVBS/WAV/EFM──► compare with the original
```

- [videosynth](https://github.com/decode-orc/videosynth){target="_blank"} generates standards-accurate test signals — the *truth*.
- ld-creator modulates that truth into LaserDisc RF.
- [ld-decode](https://github.com/happycube/ld-decode){target="_blank"} decodes the RF back to CVBS, audio and EFM.

Any difference between what went in and what came out is a measured error in the decode chain.

## Development status

!!! warning "Early development"
    ld-creator is in early development. It writes RF from a modelled **NTSC disc** (the video path, the two analogue audio channels and the EFM digital channel) or **PAL disc** (the video path and either the two analogue audio channels or the EFM digital channel, never both, as IEC 60856 Amendment 2 §13.4 requires), from the CVBS input to the capture device's samples (see the [Mastering flow](mastering-process/mastering-flow.md)). The disc is ideal by default; impairments (cutting exposure, the recorder's aperture corrector, pit geometry, eccentricity, a time-base error with real players' spectrum (rotation harmonics, servo wander, a speed offset and drift), focus error, tilt, tracking offset, disc and detector noise, crosstalk, a measured player's response and dropouts from disc defects, with their truth) can be switched on. The player can start anywhere and jump tracks: still, step, slow, fast and reverse play, unintended jumps and a sticking player, and reads into the lead-in and lead-out, with the played sequence as truth; the round trip judges ld-decode's decode of each against it. The analogue audio can be CX-compressed. The NTSC RF is checked against IEC 60857 by an independent reference decoder, round-tripped through ld-decode (video, analogue audio and EFM), and compared with a real disc capture; ld-decode's remaining disagreements are unattributed (see [Round-trip testing](user-manual/round-trip-testing.md)). The PAL RF is checked against IEC 60856 by the same independent tools and reference decoder, and round-tripped through ld-decode (video, analogue audio and EFM, on the carrier diagnostic, the ideal disc and the impaired discs, and at each toleranced setting's IEC 60856 limits). ld-decode's disagreements on PAL are unattributed as well; among them, it finds no picture when the video carrier lies at the lower edge of its IEC 60856 tolerance. The PAL model is compared with real captures of one test disc (readout against radius, subcarrier levels, the video replica, noise and time base); PAL CLV, PAL EFM and the outer radius are not yet compared with a real disc. Pages in this documentation say explicitly where a feature is planned rather than available.

## Where to start

- [Installation](getting-started/installation.md) — build ld-creator from source.
- [Quick Start](getting-started/quick-start.md) — first run, NTSC or PAL.
- [Mastering flow](mastering-process/mastering-flow.md) — the mastering and playback processes ld-creator models, one page each.
- [Round-trip testing](user-manual/round-trip-testing.md) — how ld-creator fits between videosynth and ld-decode.
- [Reference](reference/cli-options.md) — command-line options, input files and the RF output format.

If you spot a mistake, or would like to report an issue or contribute, please use the main repository:

[ld-creator GitHub repository](https://github.com/decode-orc/ld-creator){target="_blank"}
