# Replication

Step 15 of 20 · Factory · previous: [Disc cutting](disc-cutting.md) · next: [Playback mechanics](playback-mechanics.md)

## In real mastering

The developed glass master is electroplated with nickel to make a metal master. Further electroforming generations lead to the stampers, which mould the pits into a transparent plastic substrate. The substrate is coated with a reflective layer, and two of them are bonded back to back. The player reads each side through its substrate, so it sees each pit as a small relief in the reflective layer.

![Glass master, metal master, stamper and pressed disc in cross-section](images/replication.svg)

## What ld-creator does

At the ideal setting the pressed disc is an **exact copy** of the master: every pit edge is where the cutter put it. Isailović 1985 §2.5 gives exact reproduction as the ideal of each replication step, and measurements of real pressed discs found their resolution limited by the reading optics, not by mastering or pressing (BBC Research Report RD 1986/01 §3.7). No source quantifies how far a pressed disc departs from its master along the track, so the exact copy is the ideal (**No source yet**).

At the ideal setting the pits have no width or depth. The [optical readout](optical-readout.md) reads each pit as a stripe across the track, and the depth of modulation is set directly by the readout's `hfmi` key (**Model choice**: the HFMI of IEC 60857 Figure 18 (NTSC) and IEC 60856 Figure 19 (PAL) is what a disc is specified by, so it can be set without choosing a pit shape).

### Pit geometry

Set `pit_width_um` to give every pressed pit the same cross-section:

![The pit cross-section and its keys, with the reading spot to the same scale](images/pit-cross-section.svg)

- **Width** (`pit_width_um`): the width at half depth. It has no default, because the sources disagree: 0.8 µm (*Philips Technical Review* 33, 1973), 0.6 µm (*Philips Technical Review* 39; US 4,500,392), 0.4 µm (*Philips Technical Review* 40 and 42), and about 0.53 µm across the top on a LaserVision replica (Legierse and Pasman 1989, Fig. 3).
- **Depth** (`pit_depth_nm`, `depth_transfer`): the master's depth and the fraction of it that the pressed disc keeps. The default depth is λ/(4n) = 103.7 nm (Isailović 1985 §2.3.1.3). Light returning from the pit floor is then half a wavelength behind light from the land, so they cancel as fully as possible.
- **Wall angle** (`wall_angle_deg`): the walls' slope from the disc normal; 0 is vertical. The defaults, full depth transfer and vertical walls, are the ideal (**No source yet** for a pressed LaserVision disc; the ranges in the table below are for other discs or for masters).

The pits are still placed exactly where they were cut along the track. What changes is how the [optical readout](optical-readout.md) sees them. With pit geometry it reads them as [phase pits](optical-readout.md#phase-pits): the light from pit floor and land interferes. In the linear model (`optical_readout.model: linear`), a pit narrower than the spot modulates only part of the light, so the whole response falls; sloping walls also soften each pit's edges:

![Linear-model readout response of stripes and of 0.6 and 0.8 µm pits](images/pit-width-transfer.svg)

With pit geometry, the depth of modulation follows from the cross-section, so `optical_readout.hfmi` must not be set. ld-creator predicts the disc's HFMI from the geometry and checks it against the IEC 60857 Figure 18 band (IEC 60856 Figure 19 on PAL: the same drawing and limits, so the check and its result are the same on both standards). The phase-pit model gives 0.27–0.30 for 0.4–0.8 µm pits at the optimum depth, inside the band (computed by the model, the HFMI equation below). The width matters for the RF as well: the narrower the pits, the weaker the video replica the phase-pit model puts below the carrier.

!!! warning
    With `optical_readout.model: linear`, pits narrower than about 0.69 µm predict an HFMI below the HFMI band (IEC 60857 Figure 18, IEC 60856 Figure 19): 0.105 at 0.4 µm and 0.151 at 0.6 µm (from the linear-model HFMI equation below). That is a limitation of the linear model. To run such widths with it, list `disc_replicator.pit_width_um` in `allow_out_of_tolerance`.

### Surface noise

A pressed disc's surfaces are not perfectly smooth. The fine roughness of the substrate and its reflective layer gives the reflected light a small random phase, so the photodiode signal carries noise everywhere, on pits and on land alike. In a real player this is the main source of noise. Set `noise_cnr_db` to give the disc this noise.

ld-creator treats the roughness as a fine random pattern fixed to the disc, the same in every direction, and reads it through the spot's linear response, with either readout model (**Model choice**, after the noise mechanism of Isailović 1985 §6.3 and §6.5; captures of GGV1069 and of the PAL disc GGV1011 show an extra phase-only noise that is not modelled). So the noise falls with the readout response towards the optical cut-off, as the BBC measured on a blank silvered disc (RD 1986/01 Fig. 9f):

![The surface noise's spectrum at the inner and outer radius, and white detector noise](images/surface-noise.svg)

- **The key.** `noise_cnr_db` is a carrier-to-noise ratio in a 30 kHz bandwidth, the spectrum convention of IEC 60857 and IEC 60856. It is measured on a fixed reference, the same on both standards: the ideal disc's 8.1 MHz carrier at 802 pits/mm, the HFMI reference frequency (IEC 60857 §12.3.1, IEC 60856 §12.3.1), read at 10.1 m/s, the slowest NTSC CLV speed (IEC 60857 §4.7.2). The choice of reference is a **Model choice**, so that one value describes one disc at any radius. Typical discs are 58–63 dB (Badger & Allen, Pioneer, 1982).
- **What changes in the RF.** Noise is added, fixed to its place on the disc; `seed` chooses which disc. Because the noise is fixed to the track, its density in time falls as the track speeds up, so the outer radius of a CAV disc is cleaner than the inner one. The noise does not depend on the pits, so a disc whose carrier is weaker, for example with narrow pits, has a lower carrier-to-noise ratio at the same key.
- **The IEC limit.** IEC 60857 §12.2.2 and IEC 60856 §12.2.2 require an unweighted video signal-to-noise ratio of at least 30 dB at blanking. ld-creator predicts it at the run's slower end. On NTSC, at a key of 60 dB the prediction is 35.2 dB at 55 mm and 44.1 dB at 145 mm (CAV). The limit is reached at 54.8 dB at 55 mm, 45.9 dB at 145 mm and 55.3 dB on a 10.1 m/s CLV disc. These figures follow from the signal-to-noise equation below, for the ideal disc's pits. The PAL figures are in [On PAL](#on-pal).

The noise is off by default: the ideal disc is noiseless.

### Disc defects

A pressed disc has defects: inclusions in the plastic, pin-holes in the reflective layer, areas where pits were never pressed, and scratches. Where the track crosses one, the player reads less light or no pits, and the decoder sees a **dropout**. Set [`disc_replicator.defects`](../reference/project-file.md#disc_replicatordefects) to give the disc defects, so that a decoder's dropout detection can be measured against a known truth.

- **Three kinds**, from a survey of 97 real NTSC captures and the PAL test disc GGV1011 (S9 developer note):
  - *spots* at the information layer, elliptical, a few µm long (median 3.9 µm), with sharp edges; a median disc has 10 per cm²;
  - *scratches*, long thin strips at an angle to the track, which cross many revolutions; none were seen in the captures, so they are off by default;
  - *defocused* defects, discs 130–680 µm across inside the substrate, 0.2–1.2 mm from the layer. The beam is out of focus there, so they are read through its footprint, and their edges take several µs. They are the only dropouts on the captures longer than IEC 60857 §12.2.1's 100 µs, and only damaged discs have them, so they are off by default.
- **Fixed to the disc.** The defects are drawn in fixed cells of the disc from `seed`, so a defect is in the same place whichever part of the disc a run reads. A CAV still frame shows the same defects on every revolution, a defect wider than the track pitch reappears on the next revolutions, and two runs that overlap share their defects.
- **Two losses.** A *reflectivity loss* keeps 1 − δ of the signal across the defect, smoothed by the reading spot (or by the beam's footprint for a defocused defect). A *modulation loss* has no pits at all: the carrier is gone across it. Which one a real defect is cannot be measured on captures (the player's RF polarity is unknown), so the default is a reflectivity loss, the dropout IEC 60857 §12.2.1 defines; `modulation_share` makes a share of spots or scratches modulation losses (**Model choice**, decided with the user).
- **The truth.** A run with defects writes the dropouts the followed track meets to `<name>.dropouts.meta`, in the input's frames and samples, so a decoder's dropout list can be scored against it (see [RF output](../reference/rf-output.md#dropout-truth)). The run's log gives the number met, the longest and the share of the run in dropout.
- **The IEC limit.** IEC 60857 §12.2.1 (IEC 60856 §12.2.1 on PAL) allows dropouts of up to 100 µs. ld-creator checks the longest dropout the keys allow at the run's slowest track speed; the defocused defaults reach 128.6 µs at 55 mm on NTSC, like the worst real discs, so turning them on needs `allow_out_of_tolerance` or narrower ranges.

- **Laser rot.** Corrosion of the reflective layer, through the lacquer or a poor bond, makes the carrier noisy and a little weaker. `defects.rot` rots the disc's 1 mm cells with probability `coverage`; a rotted cell adds surface noise from its own seeded field at a local key, and keeps less of the signal, both worsening outward. The defaults are calibrated on a disc with rot against two sound copies of the same title: the noise key falls from 68.5 dB at 55 mm by 0.204 dB per mm, and the carrier loss grows by 0.032 dB per mm (its level at 55 mm cannot be measured and is taken as 0). The rot's spans are written to the dropout truth in a table of their own.

The defects are off by default: the ideal disc has none.

### On PAL

Replication, the pit geometry, the surface noise and the defects are properties of the disc in space, so they are the same on both standards: IEC 60856 repeats IEC 60857's substrate, reflectivity, dropout and HFMI clauses value for value, and the HFMI is defined at 802 pits/mm on both (IEC 60856 Figure 19, Amendment 2).

- **The key keeps its reference.** `noise_cnr_db` is measured on the same reference on both standards: the ideal disc's carrier at 802 pits/mm read at 10.1 m/s, in 30 kHz (**Model choice**). So one key is one disc surface whichever standard is recorded on it, and the NTSC captures' measured levels can set a PAL run. PAL has no reference of the same kind: its slowest CLV disc puts the 7.1 MHz blanking carrier at 845 pits/mm, outside Figure 19's 802 ± 26 pits/mm. At a fixed spatial frequency the carrier-to-noise ratio is proportional to the track speed, so a PAL blanking carrier at 802 pits/mm (CAV 56.4 mm, 8.853 m/s) reads 0.57 dB below the key.
- **The video signal-to-noise ratio** is predicted with PAL's values: the 7.1 MHz blanking carrier (IEC 60856 §9.2.2), the 800 kHz deviation from blanking to white (§9.2.3), the Figure 12 de-emphasis (§9.2.4) and a 5.5 MHz video band. At the same key it is about 7.8 dB below NTSC's at the inner radius: PAL's smaller deviation (−3.6 dB), wider band (−4.6 dB) and slower track (−4.5 dB) outweigh its de-emphasis (+3.2 dB) and lower carrier (+1.7 dB). IEC 60856 §12.2.2 sets the same 30 dB limit as IEC 60857, applied in the same way at the run's slower end. Predicted on the ideal disc:

| PAL disc | Track speed | Blanking carrier | Video SNR at a key of 60 dB | Key that reaches 30 dB |
|----------|-------------|------------------|-----------------------------|------------------------|
| CAV, 55 mm | 8.639 m/s | 821.8 pits/mm | 27.4 dB | 62.6 dB |
| CAV, 145 mm | 22.777 m/s | 311.7 pits/mm | 39.7 dB | 50.3 dB |
| CLV, 8.4 m/s | 8.400 m/s | 845.2 pits/mm | 26.5 dB | 63.5 dB |
| CLV, 9.5 m/s | 9.500 m/s | 747.4 pits/mm | 30.0 dB | 60.0 dB |

So a PAL inner-radius run needs a key of about 63 dB, the top of the range Badger & Allen give for typical discs. One PAL disc has been measured: captures of the test disc GGV1011 give a key of about 60.5 dB at 55.5 mm and 63 dB at 94.2 mm, with a phase-only part 2–6 dB above it. Its video signal-to-noise ratio at 55.5 mm is 30.9 dB, 3–6 dB better than this page's equations predict at its key, so the prediction at PAL's slower speeds is in question (S9 developer note, PAL).

### The equations

The pressed disc's pit edges are those of the [disc cutter](disc-cutting.md), unchanged. The equations below describe the pit's cross-section and the surface noise, which the [optical readout](optical-readout.md) reads.

**The pit's depth and walls.** The pressed pit keeps a fraction of the master's depth. Each wall slopes at an angle from the disc normal, so it runs a horizontal distance across and along the track. Light reflected from the pit floor travels further, through the substrate and back, than light from the land (the optimum depth is Isailović 1985 §2.3.1.3; the rest is **Derived** geometry):

\[
d = d_m\, t_d, \qquad d_m = \frac{\lambda}{4 n} \text{ by default}, \qquad s = d \tan\alpha, \qquad \varphi = \frac{4\pi n d}{\lambda}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(w\) | Pit width at half depth, `pit_width_um` | required; no default | 0.4–0.8 µm in the sources: *Philips Technical Review* 33 (0.8), 39 and US 4,500,392 (0.6), 40 and 42 (0.4); Legierse and Pasman 1989 Fig. 3 (0.53 top width) ([register `S9.pit_width`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}) |
| \(d_m\) | Master pit depth, `pit_depth_nm` | \(\lambda/(4n)\) = 103.74 nm | the depth of maximum readout modulation, Isailović 1985 §2.3.1.3 |
| \(t_d\) | Depth transfer, pressed depth over master depth, `depth_transfer` | 1 | No source yet: the ideal; 0.72–0.96 for CD moulding (Hougum 1996) |
| \(\alpha\) | Wall angle from the disc normal, `wall_angle_deg` | 0° (vertical) | No source yet: the ideal; the design in US 4,230,915 is 45–50°, acceptable 30–65° |
| \(d\), \(s\) | Pressed depth, and each wall's horizontal run; \(s\) must be less than \(w\) | — | the equation above |
| \(\varphi\) | Round-trip phase of the pit floor against the land | \(\pi\) at the default depth | Derived: the equation above |
| \(\lambda\) | Reading wavelength | 632.8 nm | IEC 60857 §11.1.1, IEC 60856 §11.1.1 |
| \(n\) | Substrate refractive index | 1.525 | IEC 60857 §5.1, IEC 60856 §5.1, Figure 1a (the design point of the reference objective) |

**The pit's contrast.** The term of the reflected light that is linear in the pit pattern has a strength proportional to \(1 - \cos\varphi\) (**Derived**: the interference of floor and land light). ld-creator normalises it to 1 at the optimum depth, where \(\varphi = \pi\) (**Model choice**: then \(m\) replaces the stripe contrast that `hfmi` sets). On a wall the depth falls linearly from \(d\) to 0, so at the fraction \(f\) of the full depth the wall has the relative contrast \(q\):

\[
m = \frac{1 - \cos\varphi}{2}, \qquad q(f) = \frac{1 - \cos(\varphi f)}{1 - \cos\varphi}
\]

\(m\) is 1 at \(\lambda/(4n)\) and falls with the square of the depth error near it: 0.905 for 80 % depth transfer (from the equation above). In the linear readout \(m\) takes the place of the contrast that `optical_readout.hfmi` sets for stripes.

**Across the track.** The pit's contrast profile across the track is 1 on its floor, of half-width \(a = (w - s)/2\), \(q\) on its two walls, and 0 outside. The readout uses its spectrum (**Derived**: the cosine transform of the profile):

\[
Q(\nu_y) = \int q(y) \cos(2\pi\nu_y y)\,dy = \frac{\sin(2\pi\nu_y a)}{\pi\nu_y} + 2\int_a^{a+s} q\!\left(\frac{a + s - y}{s}\right) \cos(2\pi\nu_y y)\,dy
\]

At \(\varphi = \pi\) the walls average one half, so \(Q(0) = w\).

**Along the track.** Each pit end has the same wall. The contrast rises across a pit start as \(r(u) = q(u/s + \tfrac12)\) for \(\lvert u\rvert \le s/2\), and falls across a pit end as \(r(-u)\). The readout takes the symmetric part of each wall (**Model choice**: it keeps the edge positions of the cutter), whose transfer is

\[
S(\nu) = \int_{-s/2}^{s/2} r'(u) \cos(2\pi\nu u)\,du, \qquad r'(u) = \frac{\varphi \sin\!\bigl(\varphi\,(u/s + \tfrac12)\bigr)}{s\,(1 - \cos\varphi)}
\]

\(S = 1\) for vertical walls. The odd part, which is left out, would move each edge by the centroid of \(r'\) (**Derived** from the equation above): 0 at the optimum depth, 4.1 nm at 45° and 90 % depth, and at most 15.6 nm (65°, 72 % depth), well below the cutter's length-bias scale of ±0.13 µm (the [disc cutting](disc-cutting.md) length bias at the 40–60 % duty-cycle acceptance limit of Isailović 1985 §2.3.1.6).

**What the readout sees.** In the linear model the pits' transfer along the track is the spot's two-dimensional transfer function \(H_2\) ([optical readout](optical-readout.md)) weighted by the pit's cross-track spectrum and integrated over the optics' pass band (**Derived**: the pit's 2-D spectrum through the spot's 2-D transfer):

\[
H_\text{eff}(\nu) = S(\nu) \int_{-Y}^{Y} H_2(\nu, \nu_y)\, Q(\nu_y)\, d\nu_y, \qquad Y = \sqrt{\nu_c^2 - \nu^2}, \quad \nu_c = \frac{2\,\text{NA}}{\lambda}
\]

A tracking offset multiplies the integrand by a phase ([playback mechanics](playback-mechanics.md#tracking-offset)). For wide pits with vertical walls \(H_\text{eff}\) is the stripe model's \(H\). \(H_\text{eff}(0)\), the fraction of the spot's light that falls on a long pit, is 0.72 at 0.8 µm (from the equation above).

**The predicted HFMI.** With pit geometry the depth of modulation follows from the cross-section, at nominal focus on the §11 reference optics of IEC 60857 and IEC 60856 (the same on both), where §12.3 measures it (the HFMI belongs to the disc, so the player's `optical_readout` optics do not change it), at the HFMI reference frequency \(\nu_\text{ref}\). In the linear model it is the fundamental of a 50 % pit train, peak to peak (**Derived**: the fundamental of a square wave is \(4/\pi\) of its peak-to-peak):

\[
\text{HFMI} = m \cdot \frac{4}{\pi} \cdot \bigl\lvert H_\text{eff}(\nu_\text{ref}) \bigr\rvert
\]

In the phase-pit model it is the peak-to-peak of the same train's photocurrent, computed by the [optical readout](optical-readout.md#phase-pits). Either is checked against the HFMI band of IEC 60857 Figure 18 (NTSC) or IEC 60856 Figure 19 (PAL), the same limits on both, which ld-creator takes as linear in the track pitch \(p\) between the values read from the figure at 1.4 and 2.0 µm (**Model choice**: the figure's limit lines are read at their ends only):

\[
\text{HFMI}_\text{min} = 0.16 + 0.02\,\frac{p - 1.4\ \mu\text{m}}{0.6\ \mu\text{m}}, \qquad \text{HFMI}_\text{max} = 0.40 + 0.02\,\frac{p - 1.4\ \mu\text{m}}{0.6\ \mu\text{m}}
\]

At 1.6667 µm (the example projects' pitch, [disc cutting](disc-cutting.md)) the band is 0.169–0.409, from the equation above. Outside 1.4–2.0 µm the figure defines no band, and the check fails.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\nu\), \(\nu_y\) | Spatial frequency along and across the track | — | — |
| \(H_2\) | The spot's two-dimensional transfer function | — | [Optical readout](optical-readout.md) |
| \(\text{NA}\) | Numerical aperture of the objective | 0.40 | IEC 60857 §11.1.2, IEC 60856 §11.1.2 (Amendment 2 in both) |
| \(\nu_c\) | Optical cut-off, \(2\,\text{NA}/\lambda\) | 1264 cycles/mm | Derived: \(2 \times 0.40 / 632.8\ \text{nm}\) |
| \(\nu_\text{ref}\) | HFMI reference frequency | 802 pits/mm | IEC 60857 Figure 18, IEC 60856 Figure 19 (Amendment 2 in both), §12.3.1 |
| Band at 1.4 and 2.0 µm | The HFMI limits | 0.16–0.40 and 0.18–0.42, on both standards | IEC 60857 Figure 18, IEC 60856 Figure 19 (Amendment 2 in both), read from the figure |

**Surface noise.** The roughness is white across the disc's surface, the same in every direction, and read through the spot's linear response (**Model choice**, as above; the fall towards the optical cut-off agrees with BBC RD 1986/01 Fig. 9(f)). Along the track its spatial power spectrum is the spot's response squared and summed across the track. Read at track speed \(v\), the noise's one-sided density in time is:

\[
P(\nu) = \rho\, R(\nu), \qquad R(\nu) = \int_{-Y}^{Y} \bigl\lvert H_2(\nu, \nu_y) \bigr\rvert^2 d\nu_y, \qquad N(f) = \frac{2\rho\, R(f/v)}{v}
\]

So the density falls as \(1/v\): the outer radius of a CAV disc is cleaner. The disc's constant \(\rho\) is set so that the reference carrier, an ideal disc's carrier at \(\nu_\text{ref}\) read at \(v_\text{ref}\), has the configured carrier-to-noise ratio in the bandwidth \(B\). The reference carrier's power is \(A_\text{ref}^2/2\), and its noise in \(B\) is \(N(f) B\) (**Derived**):

\[
\rho = \frac{(A_\text{ref}^2/2)\; v_\text{ref}}{2\, R_\text{ref}(\nu_\text{ref})\, B\, 10^{\text{CNR}/10}}, \qquad A_\text{ref} = \frac{2}{\pi}\, H(\nu_\text{ref}) = 0.13571
\]

\(R_\text{ref}\) and \(H\) are those of the §11 reference optics (IEC 60857, IEC 60856), in focus, with pits as stripes. \(\rho\) then describes the disc whatever the run's radius, speed, pits or optics. The rendered noise uses \(R\) through the run's own optics, including any focus error and tilt.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| CNR | Carrier-to-noise ratio of the reference carrier in \(B\), `noise_cnr_db` | unset: no noise | typical discs 58–63 dB (Badger & Allen, AES preprint 1935, 1982) |
| \(\rho\) | The disc's roughness density, in the photocurrent (land = 1) | from CNR | the equation above |
| \(v_\text{ref}\) | Reference track speed | 10.1 m/s, so the reference carrier is 8.1 MHz; the same on PAL | IEC 60857 §4.7.2, the slowest NTSC CLV disc; kept on PAL so that one key is one surface (Model choice) |
| \(B\) | Noise bandwidth of the key | 30 kHz | IEC 60857 Amendment 2 Figure 25, IEC 60856 Amendment 2 Figure 26 (RBW 30 kHz); the bandwidth of Badger & Allen's figure is inferred from it |
| \(A_\text{ref}\) | Reference carrier's amplitude, the fundamental of a 50 % stripe train | 0.13571 | Derived: \((2/\pi) H(802\ \text{pits/mm})\) with the §11 reference optics of IEC 60857 and IEC 60856 |
| \(v\) | The run's track speed | — | [Disc cutting](disc-cutting.md) |
| `seed` | Chooses which disc's roughness | 0 | Model choice: any seed gives a valid disc; 0 reproduces the committed results ([register `S9.seed`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"} |

**The predicted video signal-to-noise ratio.** With noise far below the carrier, the noise's quadrature part phase-modulates the carrier, so after demodulation it is frequency noise of density \(f^2\,[N(f_b + f) + N(f_b - f)]/A_c^2\) at video frequency \(f\). It is de-emphasised, integrated over the video band, and compared with the deviation of 100 IRE on NTSC, or of 700 mV, blanking to white, on PAL (**Derived**: small-noise FM theory; the flat receiver and unweighted band are a **Model choice**, matching the unweighted limit of §12.2.2):

\[
\sigma_f^2 = \int_0^{B_v} f^2 \,\lvert D(f) \rvert^2\, \frac{N(f_b + f) + N(f_b - f)}{A_c^2}\, df, \qquad
\lvert D(f) \rvert^2 = \frac{1 + (2\pi f t_2)^2}{1 + (2\pi f t_1)^2}, \qquad
\text{SNR} = 20 \log_{10} \frac{\Delta_{100}}{\sigma_f}
\]

ld-creator evaluates it at the slower of the run's two ends, and the key is out of tolerance if it is below 30 dB.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_b\) | Carrier at blanking | NTSC: 8.1 MHz. PAL: 7.1 MHz | IEC 60857 §9.2.2, IEC 60856 §9.2.2; [FM modulation](fm-modulation.md) |
| \(A_c\) | The run's blanking carrier amplitude, in focus: \(m \cdot (2/\pi) \cdot \lvert H_\text{eff}(f_b/v) \rvert\) in the linear model, the 50 % train's fundamental in the phase-pit model | — | [Optical readout](optical-readout.md) |
| \(t_1\), \(t_2\) | De-emphasis time constants, the inverse of pre-emphasis | NTSC: 320 ns, 120 ns. PAL: 400 ns, 100 ns | IEC 60857 §9.2.4; IEC 60856 §9.2.4, Figure 12; [Pre-emphasis](pre-emphasis.md) |
| \(\Delta_{100}\) | Signal deviation. NTSC: 100 IRE, \(\tfrac{100}{140}\) of the sync-to-white deviation. PAL: blanking to white, 700 mV | NTSC: 1.214 MHz. PAL: 800 kHz | IEC 60857 §9.2.3, IEC 60856 §9.2.3; [FM modulation](fm-modulation.md) |
| \(B_v\) | Video band, unweighted | NTSC: 4.2 MHz. PAL: 5.5 MHz | NTSC luminance bandwidth, SMPTE 170M-2004. PAL: the System I video band (Model choice) |
| — | Minimum video signal-to-noise ratio at blanking, unweighted | 30 dB | IEC 60857 §12.2.2, IEC 60856 §12.2.2 |

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Wall integrals in \(Q\) and \(S\) | 16-point Gauss–Legendre over each wall; the floor of \(Q\) in closed form | Model choice: \(S\) matches the closed form of the half-cosine rise within \(10^{-12}\) |
| Cross-track integral in \(H_\text{eff}\) | 32-point Gauss–Legendre in \(t\), with \(\nu_y = Y(1 - t^2)\) on each half | Model choice: the substitution clusters points towards the cut-off, where the integrand is not smooth. \(H_\text{eff}\) matches an independent finite-width integral within \(2 \times 10^{-6}\), and a whole frame's fundamental and 3rd harmonic match independent SciPy quadrature within \(2 \times 10^{-8}\) |
| Cross-track integral in \(R\) | 32-point Gauss–Legendre, the same substitution | Model choice: matches an independent Simpson integration within \(10^{-6}\) |
| Video band integral | 64-point Gauss–Legendre over the standard's video band, 0–4.2 MHz (NTSC) or 0–5.5 MHz (PAL) | Model choice: within \(2 \times 10^{-9}\) dB of a 4001-point Simpson integration over 0–4.2 MHz |
| Rendering the noise | A grid of 0.25 µm along the track; the noise kernel, the inverse transform of \(\sqrt{R}\) at 32 × 16 Gauss–Legendre frequencies, used unchanged within ±5 µm and tapered to zero by a raised cosine over the next 5 µm | Model choice, set by the [optical readout](optical-readout.md#surface-noise); the grid's Nyquist frequency, 2000 cycles/mm, is above the cut-off, so the noise is stationary. The rendered density matches \(N(f)\) within ±0.4 dB in 1 MHz bands to 12 MHz, and an independent check within 0.05 dB |

## Settings

| Block | Keys |
|-------|------|
| [`disc_replicator`](../reference/project-file.md#disc_replicator) | `pit_width_um`, `pit_depth_nm`, `depth_transfer`, `wall_angle_deg`; `noise_cnr_db`, `seed`; [`defects`](../reference/project-file.md#disc_replicatordefects). Empty for the ideal disc |

Pit geometry takes a few seconds at the start of each pass to compute the readout's response. Surface noise roughly doubles a run's time.

## Checking it

The `disc_replicator` [tap](../reference/diagnostic-taps.md) writes the pressed disc's pit edges: those of the `disc_cutter` tap, except inside a modulation loss. With defects it also writes a table of every defect the run meets and where the track crosses it. The geometry's, the noise's and the reflectivity loss's effects appear in the `optical_readout` tap. Running the same project with and without `noise_cnr_db` and subtracting the two taps gives the noise alone. Running it with and without `defects` and dividing the two RF envelopes gives the dropouts alone, which is how `scripts/verify_stages.py` checks them against the truth on both standards.

## Technical detail

[S9 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s09-disc-replicator.md){target="_blank"}: the pit contrast, the cross-track integration, the HFMI prediction, the surface noise's model, calibration and video signal-to-noise ratio, and the disc defects' survey, map and rendering, with a PAL (IEC 60856) section.
