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
| [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md) | Alignment, measurements and thresholds for the NTSC round trip, and the baseline results |
| [ld-decode-findings.md](ld-decode-findings.md) | Discrepancies the round trip attributes to ld-decode, with their evidence |
| [ntsc-model-outliers-plan.md](ntsc-model-outliers-plan.md) | Register of every NTSC result that disagrees with its prediction, the standard, a source or a real disc, and the phased plan to settle them |
| [ntsc-disc-dropouts-plan.md](ntsc-disc-dropouts-plan.md) | Phased plan for physical dropouts (disc defects) as an RF-domain impairment |
| [ntsc-time-base-plan.md](ntsc-time-base-plan.md) | Phased plan for a time-base error with real players' harmonics and servo wander |
| [pal-parity-plan.md](pal-parity-plan.md) | Phased plan to bring PAL (IEC 60856) to parity with NTSC: a standard-neutral core, PAL video, analogue audio or EFM, verification, round trip, real discs and user documentation |
| [pal-round-trip-metrics.md](pal-round-trip-metrics.md) | Design of the PAL round trip: alignment on the non-orthogonal frame, the VITS measurements and their IEC 60856 thresholds, audio and EFM, the predictions, and the results of the round trip, the impairments and GGV1011 |
