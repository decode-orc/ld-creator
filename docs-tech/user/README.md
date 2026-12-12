# Feature notes and implementation plans

Developer-facing notes for individual features, and phased implementation
plans (AGENTS.md §10), live here. The overall design is in
[../design/high-level-design.md](../design/high-level-design.md).

Nothing here is published to the user site; user documentation belongs in
`docs/`.

| Document | Contents |
|----------|----------|
| [ntsc-video-modulation-plan.md](ntsc-video-modulation-plan.md) | Phased plan for NTSC video on a modelled disc |
| [ntsc-audio-and-efm-plan.md](ntsc-audio-and-efm-plan.md) | Phased plan for NTSC analogue audio, EFM digital audio and EFM data on the modelled disc |
| [real-disc-validation-plan.md](real-disc-validation-plan.md) | Phased plan for validating the disc model against real disc captures and mathematical checks |
| [disc-model/](disc-model/README.md) | Stage notes, parameter register, project-file schema and secondary sources for the disc model |
| [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md) | Alignment, measurements and thresholds for the NTSC round trip, the baseline results, and the results of the impairments, audio and EFM, dropouts, player profiles, playback events, and signal loss and artefacts |
| [ld-decode-findings.md](ld-decode-findings.md) | Discrepancies the round trip attributes to ld-decode, with their evidence |
| [ntsc-model-outliers-plan.md](ntsc-model-outliers-plan.md) | Register of every NTSC result that disagrees with its prediction, the standard, a source or a real disc, and the phased plan to settle them |
| [pal-parity-plan.md](pal-parity-plan.md) | Phased plan to bring PAL (IEC 60856) to parity with NTSC: a standard-neutral core, PAL video, analogue audio or EFM, verification, round trip, real discs and user documentation |
| [hld-open-points-plan.md](hld-open-points-plan.md) | Phased plan to close the HLD's open points: disc-space dropouts, the time-base spectrum, the register rows model RF can settle, profiling and the `.ddd.flac` output, on NTSC and PAL |
| [playback-events-plan.md](playback-events-plan.md) | Phased plan for player events: CAV track jumps (still, step, slow, fast, reverse, picture stop), unintended jumps on CAV and CLV, the lead-in and lead-out areas, their played truth and the decode metrics. Complete; the jump crossing it left was taken on by the signal-loss plan |
| [pal-round-trip-metrics.md](pal-round-trip-metrics.md) | Design of the PAL round trip: alignment on the non-orthogonal frame, the VITS measurements and their IEC 60856 thresholds, audio and EFM, the predictions, and the results of the round trip, the impairments, dropouts, the player profile, playback events, signal loss and artefacts, and GGV1011 |
| [signal-loss-and-artefacts-plan.md](signal-loss-and-artefacts-plan.md) | Phased plan for loss of tracking (track crossings, an open tracking loop, focus acquisition and the spindle's run-up), player spurs and laser rot on NTSC and PAL: the capture survey, the model, the truth and the decode metrics. Complete |
| [ld-decode-coverage-gaps.md](ld-decode-coverage-gaps.md) | What real captures contain that ld-decode handles and ld-creator did or did not generate, with each gap's status |
