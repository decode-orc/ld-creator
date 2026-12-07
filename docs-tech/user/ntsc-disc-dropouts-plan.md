# NTSC disc dropouts — plan

Physical dropouts (disc defects) as an RF-domain impairment, so that a
decoder's RF dropout detection and concealment can be measured against a
known defect map. The HLD puts them in scope (§1.1) and the S9 note leaves
them to later work ("Disc defects"). This plan comes from the outliers
plan's Task 6.2 (gap G11; it also bears on P3, the BLER real discs show
beyond the model's noise).

Scope: NTSC and PAL, CAV and CLV, video, analogue audio and EFM. The
defects are properties of the disc in space, so the stages take them on
both standards through the run's standard timing, and the round trip runs
on both ([PAL plan](pal-parity-plan.md), scope). The sources and
measurements below are NTSC's; on PAL the limits are IEC 60856's §12.
CVBS-domain dropouts stay in videosynth and are never used by the round
trip (HLD §1.1, non-goals).

What the sources give
([secondary sources](disc-model/secondary-sources.md), S9 rows;
[S9 note](disc-model/s09-disc-replicator.md), open items):

- Isailović §6.2.2, §6.5.2, §6.6: lengths of one pit on metal-film masters,
  one to two on photoresist masters, up to about six for an inclusion in
  the plastic; count against duration fitted by `a·e^(−bx)`, `a/x²` or
  `a·e^(−b√x)`; totals vary "by several orders" with plastic quality;
  stamper 2–9× the master's rate, replica about 4× the stamper's; a uniform
  defect density gives a rate proportional to radius in CAV.
- IEC 60857 §12.2.1: dropout length at most 100 µs.
- US 4,500,392: about 15 dropouts per frame as a background count, about 50
  per frame "borderline" after chroming a poor stamper.

No source gives a typical disc's rate, or the RF shape of a dropout.

---

## Ground rules

The ground rules of the [modulation plan](ntsc-video-modulation-plan.md#ground-rules)
and the [real-disc plan](real-disc-validation-plan.md#ground-rules) apply
unchanged: the prediction is written first, captures are named by catalogue
label only, the judge is the IEC reference demodulator, and a fit becomes a
`calibrated` register row only if it is checked on data it was not fitted
to. In addition:

- Defects are fixed to the disc (radius and angle), as surface noise is, and
  seeded from the project, so a CAV still frame shows the same defect on
  every read.
- The off setting is the ideal disc, byte-identical to the RF without the
  feature.

---

## Phase 1 — The RF shape of a dropout, from captures

### Task 1.1 — Find and classify dropouts on real captures

- Write `scripts/dropout_survey.py`: on the catalogue's captures, locate
  dropouts in the RF (the carrier's envelope against its local median, and
  the FM's loss of lock), and record each one's radius, length, depth and
  envelope shape.
- Use the captures already catalogued (`scripts/capture_catalogue.py`).
- **Acceptance:** a table per capture of count per frame, length
  distribution and depth, in the metrics document; the length bound of
  §12.2.1 checked; unit tests of the detector on synthetic RF.

### Task 1.2 — Choose the model with the user

- From Task 1.1, propose the RF shape: an amplitude loss of the readout
  (reflectivity), a loss of modulation depth (pits not replicated), or both,
  and its edge shape.
- Decide with the user the stage (S9, as a defect map read through S11, or
  S11) and the keys: rate, length distribution and its law, depth.
- **Acceptance:** the S9 (or S11) note's dropout section, written before
  implementation, with the equations, the register rows and their status.

---

## Phase 2 — Implementation

### Task 2.1 — Defect map and its rendering

- Implement the decided model: a seeded map of defects in disc
  coordinates, the distribution and rate from the keys, and the rendering
  into the readout.
- Validator: the length bound (§12.2.1) as a tolerance; the rate is a
  project choice.
- Write the truth: a sidecar of each defect's field, line and sample range,
  for the round trip.
- **Acceptance:** unit tests (map statistics against the law; byte-identical
  RF with defects off; same map for the same seed at any thread count); the
  user docs and the project-file reference updated.

### Task 2.2 — Verification against the note

- `scripts/` independent checks of the rendered dropouts' count, length and
  depth against the keys.
- **Acceptance:** each check within its stated tolerance; the S9 note's
  Verification section updated.

---

## Phase 3 — The round trip

### Task 3.1 — Dropout metrics

- Define in the metrics document: detection (ld-decode's dropout list
  against the truth sidecar: hits, misses, false alarms, timing), and the
  effect on the judged video, audio and EFM measurements of the lines and
  blocks touched.
- **Acceptance:** the measurements and thresholds written before the runs,
  with a comparator self-check on synthetic input.

### Task 3.2 — Runs and triage

- A/B runs at the rates of Task 1.1's captures and of US 4,500,392, at 55
  and 145 mm and on CLV, with audio and EFM.
- Triage decoder findings into [ld-decode-findings.md](ld-decode-findings.md).
- **Acceptance:** results recorded in the metrics document; P3's real-disc
  BLER compared with the model's at the captures' measured rates, and the
  outliers register updated.
