# Optical Readout

Step 11 of 14 · Player · previous: [Playback mechanics](playback-mechanics.md) · next: [Player front end](player-front-end.md)

## In real playback

The player focuses a laser spot on the track through the disc's substrate. Light reflected from a pit floor and from the land around it interferes, so less light returns into the lens when the spot is over a pit. A photodiode measures the returning light, and its current follows the pit pattern, blurred by the size of the spot.

## What ld-creator does

ld-creator models the IEC 60857 §11.1 reference optics: a 632.8 nm laser, a numerical aperture of 0.40, and a beam whose intensity at the lens rim is 23 % of its centre. The spot's half-intensity diameter is 0.87 µm, wider than the shortest pits:

![The reading spot over three tracks, and the light it returns along the centre track](images/readout-spot.svg)

The detector signal is 1 on unpitted land and falls over the pits. ld-creator computes it at 80 MHz, from the exact pit edges, as the edge responses of every pit within ±20 µm of the spot added together.

### The readout loss

The spot cannot resolve detail finer than its optical cut-off, 2·NA/λ = 1264 cycles per mm. The response falls gradually towards that cut-off:

![The readout response against spatial frequency, in focus and with focus error or tilt](images/readout-transfer.svg)

The same carrier frequency is packed into finer detail where the track moves more slowly. At the inner CAV radius of 55 mm the track passes the spot at 10.4 m/s, so the cut-off is 13.1 MHz; at 145 mm it is 34.5 MHz. The carrier therefore comes out weaker at the inner radius. Its upper sidebands come out weaker than its lower ones too, so chroma demodulates larger relative to luma there. This is real physics, so it stays in the RF. A decoder has to compensate it; ld-decode does so by default.

The curves for focus error and tilt are at their IEC limits. They lower the response by a few percent at most. A tangential tilt also shifts the RF in time, which shows up as a delay of chroma against luma.

### Crosstalk

The spot's tails reach the neighbouring tracks, one track pitch either side, and their pits add a weak copy of the neighbours' signal. With `adjacent_tracks: recorded`, ld-creator reads the run's own neighbouring revolutions: the spiral one turn in and one turn out, beside the spot at the same disc angle.

![Each neighbour's crosstalk against track pitch, at the inner and outer radius](images/crosstalk.svg)

- **What changes in the RF.** Each neighbour adds its signal, at most −46 dB at 55 mm and −50 dB at 145 mm across the IEC 60857 §4.15 pitch range (0.8 µm pits), and −57 and −52 dB at the common 1.67 µm pitch. The level does not fall steadily with pitch: the spot's side-lobes make it rise and fall, as published measurements show. A [tracking offset](playback-mechanics.md#tracking-offset) moves the spot nearer one neighbour, which changes the level the same way.
- **CAV and CLV.** On a CAV disc one revolution is one frame, so the neighbours beside any line are the same line of the previous and next frames: the crosstalk is a faint copy of their picture in place. On a CLV disc the revolution time changes with radius, so the neighbours' lines slide past.
- **The run's ends.** The first revolution has no inner neighbour, and the last no outer one.

Crosstalk needs [pit geometry](replication.md#pit-geometry): pits read as stripes span every track, so there is no separate neighbour to read. IEC 60857 sets no crosstalk limit. Published measurements on similar optical discs give about −40 to −55 dB.

### Surface noise

The disc's [surface noise](replication.md#surface-noise) is read here, through the same spot, so it is shaped by the readout response and depends on the focus and tilt.

### Depth of modulation

`hfmi` sets how strongly the pits modulate the light, as the high-frequency modulation index of IEC 60857 §12.3. The default, 0.271, is the most this readout model can give, and it lies inside the Figure 18 band. With [pit geometry](replication.md#pit-geometry) the index follows from the pit's cross-section instead.

## Settings

| Block | Keys |
|-------|------|
| [`optical_readout`](../reference/project-file.md#optical_readout) | `numerical_aperture` (0.39–0.41 in tolerance), `rim_intensity` (0.22–0.24), `hfmi`, `adjacent_tracks` (`blank` or `recorded`) |

The readout and the capture filter take most of a run's time: about a second per frame with eight threads. Crosstalk makes a run about 2.6 times as long, and surface noise about twice as long.

## Checking it

The `optical_readout` [diagnostic tap](../reference/diagnostic-taps.md) writes the photodiode signal at 80 MHz, land = 1, with any crosstalk and surface noise. Subtracting the tap of the same project without `adjacent_tracks: recorded` gives the crosstalk alone.

## Technical detail

[S11 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s11-optical-readout.md){target="_blank"}: the pupil, the transfer function, the aberrations, the rendering, the neighbouring tracks and the noise rendering.
