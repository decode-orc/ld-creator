# A2 — Audio compressor (`audio_compressor`)

## Physical process

The programme maker may compress the audio before pre-emphasis with the CX
noise-reduction system, which the player expands again (IEC 60857 §8.4).
A disc says so in its programme status code (§10.1.8, Appendix C).

## Sources

- IEC 60857-1986 §8.4: compression is optional, and when used is the
  Appendix B system; Appendix B and Figures B1–B3 describe the encoder.
- IEC 60857 Amendment 2: the replacement Figure B.3 (bilingual encoder),
  and the C.1 programme status code (CX on or off).
- [US 4 485 483](../../analogue-video-specifications/docs/laserdisc/US4485483-2-FM-Stereophonic-System-Incorporating-Companding-of-Difference-Signal/us4485483.md):
  the companding circuit.

## Model and equations

**Deferred (decision 7).** A2 is a pass-through: DA1 out equals DA1 in.
The CX model is plan Phase 7, after the Phase 6 baselines, so that CX
cannot confound them.

## Parameters

| Register row | Value |
|--------------|-------|
| `A2.enabled` | off (pass-through) |

## Assumptions and approximations

None: the stage is an identity.

## Input/output contract

- **In/out:** DA1, unchanged.

## Project YAML block

None yet. `audio_compressor` is a reserved block: it is accepted when
empty, and any key in it is a validation error until Phase 7.

## Ideal setting

Off, which §8.4 allows ("may be compressed").

## Verification

Identity unit test: DA1 out equals DA1 in.

## Diagnostic tap

None: the stage is an identity.

## Open items

- The CX model, its keys and its round trip (plan Phase 7).
- When CX is off, the programme status code in the VBI must say so. The
  code comes from videosynth, so this is a consistency check between the
  project and the input. It belongs to Phase 7.
