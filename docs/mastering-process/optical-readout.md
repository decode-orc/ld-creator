# Optical Readout

Step 17 of 20 · Player · previous: [Playback mechanics](playback-mechanics.md) · next: [Player front end](player-front-end.md)

## In real playback

The player focuses a laser spot on the track through the disc's substrate. Light reflected from a pit floor and from the land around it interferes, so less light returns into the lens when the spot is over a pit. A photodiode measures the returning light, and its current follows the pit pattern, blurred by the size of the spot.

## What ld-creator does

ld-creator models the IEC 60857 §11.1 reference optics: a 632.8 nm laser, a numerical aperture of 0.40, and a beam whose intensity at the lens rim is 23 % of its centre. The spot's half-intensity diameter is 0.87 µm, wider than the shortest pits:

![The reading spot over three tracks, and the light it returns along the centre track](images/readout-spot.svg)

The detector signal is 1 on unpitted land and falls over the pits. ld-creator computes it at 80 MHz, from the exact pit edges, in one of two ways:

- **Linear model**, for pits read as stripes across the track (no [pit geometry](replication.md#pit-geometry)), or when `model: linear` is set: the edge responses of every pit within ±20 µm of the spot, added together. This is the ideal disc's readout.
- **Phase-pit model**, the default with pit geometry: the light reflected from the pit floors and the land interferes, and the detector measures the power the lens collects (see [Phase pits](#phase-pits) below).

### The readout loss

The spot cannot resolve detail finer than its optical cut-off, 2·NA/λ = 1264 cycles per mm. The response falls gradually towards that cut-off:

![The readout response against spatial frequency, in focus and with focus error or tilt](images/readout-transfer.svg)

The same carrier frequency is packed into finer detail where the track moves more slowly. At the inner CAV radius of 55 mm the track passes the spot at 10.4 m/s, so the cut-off is 13.1 MHz; at 145 mm it is 34.5 MHz. The carrier therefore comes out weaker at the inner radius. Its upper sidebands come out weaker than its lower ones too, so chroma demodulates larger relative to luma there. This is real physics, so it stays in the RF. A decoder has to compensate it; ld-decode does so by default.

The curves for focus error and tilt are at their IEC limits. They lower the response by a few percent at most. A tangential tilt also shifts the RF in time, which shows up as a delay of chroma against luma.

#### The spot and its response

The laser beam fills the objective lens with a Gaussian profile, brighter at the centre than at the rim. Across the lens's opening (the pupil), with coordinates \(\eta = (\eta_x, \eta_y)\) along and across the track, scaled so that the rim is at \(\lvert\eta\rvert = 1\), the light's amplitude and phase are

\[
P(\eta) = e^{-\beta\lvert\eta\rvert^2/2}\; e^{i 2\pi W(\eta)/\lambda}, \qquad \lvert\eta\rvert \le 1, \qquad \beta = -\ln I_\text{rim}
\]

The second factor is the wavefront error \(W\) of a focus error or tilt (below); in focus it is 1. A grating of spatial frequency \(\nu\) on the disc sends light into the pupil shifted by \(\bar\nu = \nu\lambda/\mathrm{NA}\). The detector collects all the light in the pupil, so the part of its signal that follows the pit pattern is the overlap of the pupil with its shifted copy, normalised so that a constant passes unchanged:

\[
H(\bar\nu_x, \bar\nu_y) = \frac{\displaystyle\int P(\eta)\,P^{*}(\eta - \bar\nu)\,\mathrm{d}^2\eta}{\displaystyle\int \lvert P(\eta)\rvert^2\,\mathrm{d}^2\eta},
\qquad
\int \lvert P\rvert^2\,\mathrm{d}^2\eta = \frac{\pi\,(1 - e^{-\beta})}{\beta}
\]

The zeroth order is the pupil itself; the pits diffract first orders shifted to either side. Only where they overlap the zeroth order inside the lens does light interfere into signal, and the overlap shrinks as the frequency rises:

![The zeroth and first diffracted orders in the lens pupil at 300, 820 and 1200 cycles per mm, with their overlap shaded](images/pupil-orders.svg)

The two circles stop overlapping when they are a full diameter apart, at \(\lvert\bar\nu\rvert = 2\), so the cut-off is

\[
f_c = \frac{2\,\mathrm{NA}}{\lambda} = 1264.2 \text{ cycles/mm}
\]

Pits read as stripes across the track see only the along-track slice \(H(\nu) = H(\bar\nu, 0)\). A pit pattern moving past at speed \(v\) is a signal of frequency \(f = \nu v\), so the temporal cut-off is \(f_c v\).

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\lambda\) | Laser wavelength | 632.8 nm (fixed) | IEC 60857 §11.1.1 |
| \(\mathrm{NA}\) | Numerical aperture | 0.40 (0.39–0.41 in tolerance) | IEC 60857 §11.1.2 |
| \(I_\text{rim}\) | Intensity at the lens rim, against the centre | 0.23 (0.22–0.24) | IEC 60857 §11.1.3 |
| \(\beta\) | Gaussian exponent | \(-\ln 0.23 = 1.4697\) | the definition of \(I_\text{rim}\) |
| \(\eta\) | Pupil coordinate, rim at 1 | — | — |
| \(\nu\), \(\bar\nu\) | Spatial frequency in cycles per metre, and normalised to \(\mathrm{NA}/\lambda\) = 632.1 cycles/mm | — | — |
| \(W(\eta)\) | Wavefront error of the incident light | 0 in focus | [below](#focus-error-and-tilt-in-the-pupil) |
| \(f_c\) | Optical cut-off | 1264.2 cycles/mm | BBC RD 1986/01 §1.2; §3.6 measured about 1250 |
| \(v\) | Track speed | 10.36 m/s at 55 mm CAV, 27.30 m/s at 145 mm | [Disc cutting](disc-cutting.md) |

The numbers the page quotes follow from these:

| Result | Value | Check |
|--------|-------|-------|
| Light inside the pupil, \(1 - e^{-\beta}\) | 0.77 of the beam | Philips Tech. Rev. 33 (1973) p. 186: about 80 % |
| Half-intensity spot diameter | 0.871 µm | Philips Tech. Rev. 33: about 0.9 µm |
| First diffraction ring | 0.72 % of the peak | IEC 60857 §11.1.4: below 2 % |
| \(H\) at 802 cycles/mm | 0.21317 | register S11.mtf_at_reference |
| Temporal cut-off \(f_c v\) | 13.09 MHz at 55 mm, 34.52 MHz at 145 mm | — |

The response falls as \((2 - \bar\nu)^{3/2}\) at the cut-off and has a corner at \(\nu = 0\), \(H \approx 1 - \kappa\lvert\nu\rvert\), as every circular pupil does.

#### The edge response

The spot reads the pit pattern through its line-spread function: the spot's light, added up across the track. It is the inverse transform of \(H\), and the edge response \(E\) is its running integral, the signal that one pit edge gives as the spot passes it:

\[
\mathrm{LSF}(u) = 2\int_0^{f_c} \bigl[\operatorname{Re}H(\nu)\cos 2\pi\nu u - \operatorname{Im}H(\nu)\sin 2\pi\nu u\bigr]\,\mathrm{d}\nu,
\qquad
k(u) = \mathrm{LSF}(-u)\,w(u),
\qquad
E(u) = \int_{-u_w}^{u} k(t)\,\mathrm{d}t
\]

\[
w(u) = \begin{cases} 1, & \lvert u\rvert \le 10\ \mu\text{m} \\ \tfrac12\bigl(1 + \cos\pi(\lvert u\rvert - 10\ \mu\text{m})/10\ \mu\text{m}\bigr), & 10 < \lvert u\rvert < 20\ \mu\text{m} \\ 0, & \lvert u\rvert \ge u_w = 20\ \mu\text{m} \end{cases}
\]

The spot at \(x_s\) sees the pattern at \(x\) through \(\mathrm{LSF}(x - x_s)\), which is why the kernel is mirrored; for a symmetric spot (\(\operatorname{Im}H = 0\)) the mirror changes nothing. The line-spread function is the light of a real spot, so it is never negative. It falls only as \(1/u^2\), because of \(H\)'s corner at \(\nu = 0\); the window \(w\) cuts it off, and the slowly varying far field it loses is put back exactly from the pattern's mean (see [The equations](#the-equations)). How the photocurrent is built from these edge responses is also there.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(u\) | Distance along the track, edge to spot | — | — |
| \(k(u)\) | The windowed kernel | — | — |
| \(w(u)\) | Window: unchanged to ±10 µm, raised cosine to zero at ±20 µm | — | register S11.kernel_window |
| \(u_w\) | Half-width of the kernel | 20 µm | register S11.kernel_window |
| \(M = E(u_w)\) | The kernel's area | 0.99695 for the reference optics | unit test of the edge-response table |

#### Focus error and tilt in the pupil

The light reaches the pits through the 1.2 mm substrate. A focus error or a tilt of the disc changes the path each ray takes through it, which is the wavefront error \(W(\eta)\) in \(P\). Only the incident path counts: the light diffracted into the same pupil point returns along the same path, so the return path's error cancels from the interference. A ray through pupil point \(\eta\) travels in air in the direction (the sine condition)

\[
s = \Bigl(\mathrm{NA}\,\eta_x,\ \mathrm{NA}\,\eta_y,\ \sqrt{1 - \mathrm{NA}^2\lvert\eta\rvert^2}\Bigr)
\]

A focus error \(\Delta z\), measured inside the substrate, lengthens each ray's path by

\[
W_d(\eta) = \Delta z\,\Bigl(\sqrt{n^2 - \mathrm{NA}^2\lvert\eta\rvert^2} - n\Bigr)
\]

A tilt turns the substrate's normal to \(N\). The optical path through a flat plate for a ray at direction cosine \(\gamma = \cos\psi\) to its normal is \(L(\gamma)\), from Snell's law, and the objective is corrected for the untilted plate, so the tilt's error is the difference:

\[
L(\gamma) = d\,\Bigl(\sqrt{n^2 - 1 + \gamma^2} - \gamma\Bigr),
\qquad
W_t(\eta) = L(s\cdot N) - L(s_z),
\qquad
N = \frac{(t_\text{tan},\ t_\text{rad},\ 1)}{\sqrt{1 + t_\text{tan}^2 + t_\text{rad}^2}}
\]

The model removes the value and the slope of \(W = W_d + W_t\) at the centre of the pupil, \(W \to W - W(0) - \eta\cdot\nabla W(0)\). A constant does nothing, and a slope only moves the spot: along the track that is a constant delay of the whole RF, and across it the tracking servo takes it up.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\Delta z\) | Focus error, in the substrate; positive with the information plane behind the focus | 0 (`playback_mechanics.focus_error_um`) | [Playback mechanics](playback-mechanics.md#focus-error-and-tilt); limit IEC 60857 §11.3.2 |
| \(t_\text{rad}\), \(t_\text{tan}\) | Tilt across and along the track, in radians | 0 | [Playback mechanics](playback-mechanics.md#focus-error-and-tilt); limit IEC 60857 §11.3.1 |
| \(n\) | Substrate refractive index | 1.525 | IEC 60857 §5.1, Figure 1a design point (register S9.substrate_index) |
| \(d\) | Substrate thickness | 1.225 mm | IEC 60857 §4.1.1, Figure 1a design point (register S9.substrate_thickness) |
| \(N\) | Tilted disc normal, with \(\tan t \approx t\) | — | the small-angle form differs by 3·10⁻⁵ at 10 mrad, which only rescales the tilt |
| \(L(\gamma)\) | Optical path through the plate, \(d\,(n\cos\psi' - \cos\psi)\) with \(\sin\psi = n\sin\psi'\) | — | Snell's law |

The checks the [stage note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s11-optical-readout.md#aberrations-focus-error-and-tilt){target="_blank"} derives:

| Result | Value |
|--------|-------|
| Defocus near the axis | \(W_d \to -\Delta z\,\mathrm{NA}^2\lvert\eta\rvert^2/(2n)\), the paraxial form |
| Coma of a tilt \(t\) | \(W_{31} = \tfrac{d}{2}\,\tfrac{n^2 - 1}{n^3}\,t\,\mathrm{NA}^3\) = 0.2315 λ at 10 mrad; the exact \(W_t\) gives 0.2297 λ |
| Spot shift removed at 10 mrad | \(d\,t\,(1 - 1/n)\) = 4.2 µm |
| Small aberrations | \(H_\text{ab} \approx H - \tfrac12\langle\Delta^2\rangle + i\langle\Delta\rangle\), \(\Delta = 2\pi\,(W(\eta) - W(\eta - \bar\nu))/\lambda\), averaged over the overlap weighted by \(\lvert P(\eta)\rvert\,\lvert P(\eta - \bar\nu)\rvert\) and divided by \(\int\lvert P\rvert^2\) |
| Symmetry | Focus error and radial tilt leave \(H\) real; only a tangential tilt makes it complex, which delays the RF's high frequencies against its low ones |

### Phase pits

A pit reflects as much light as the land; its floor only delays the light by half a wavelength there and back. The signal is the interference of the two: where pit and land light cancel, light is diffracted out of the lens. The phase-pit model computes that by scalar diffraction, for pits of the width set by `disc_replicator.pit_width_um`. A pit as wide as every track would leave nothing to interfere with, so this model needs the pit width.

![The photocurrent of a 50 % pit train against pit frequency, for phase pits of 0.4 and 0.8 µm and for the linear model](images/phase-pits.svg)

- **Depth of modulation.** The modulation that IEC 60857 §12.3 measures (HFMI) comes out at 0.27–0.30 for pits 0.4–0.8 µm wide at the optimum depth, near the middle of the Figure 18 band, as a real disc's must. The linear model, which keeps only the term proportional to the pit pattern, gives 0.10–0.19 for the same pits.
- **What changes in the RF.** Denser pits send more light outside the lens, so the photocurrent's average falls as the pit frequency rises. The FM carrier sweeps its frequency with the video, so the RF carries a replica of the video below the carrier. It is stronger for wider pits: in the round-trip RF at 55 mm it is about 24 dB below the carrier's band with 0.4 µm pits and 15 dB with 0.8 µm pits. At the outer radius a 50 % pit pattern also gives a second harmonic, and the pits read slightly longer than they are.
- **What it does to a decode.** The replica's chroma lies under the carrier's lower sidebands. ld-decode recovers chroma within 1 % on 0.4 µm pits, 5 % low on 0.6 µm pits and 37 % low on 0.8 µm pits at 55 mm.

The linear model stays available with `model: linear`; the two agree for pits much narrower than the spot, where the linear model's contrast is taken four times larger.

#### The pit's cross-section

Light reflected from a pit floor at depth \(D\) travels \(2D\) further through the substrate, so it returns with the phase delay \(\varphi\). Against the land, the floor's reflectance changes by the complex contrast \(c\):

\[
\varphi = \frac{4\pi n D}{\lambda}, \qquad c = e^{i\varphi} - 1, \qquad m = \frac{1 - \cos\varphi}{2}
\]

At the default depth \(D = \lambda/(4n)\) the floor is in antiphase, \(\varphi = \pi\), so \(c = -2\) and \(m = 1\). The linear model uses only the real contrast \(m\). On a sloping wall the depth falls from \(D\) to 0 over the wall run \(s\); at the fraction \(f\) of full depth the wall's contrast, relative to the floor's, is

\[
r(f) = \frac{e^{i\varphi f} - 1}{e^{i\varphi} - 1} \quad\text{(phase-pit model)}, \qquad
r_\text{lin}(f) = \frac{1 - \cos\varphi f}{1 - \cos\varphi} \quad\text{(linear model)}
\]

and at \(\varphi = \pi\) the real part of \(r\) is \(r_\text{lin}\). Across the track the pit's profile \(q(y)\) is 1 on the floor, of half-width \(a\), and \(r\) on the walls. The readout needs its spectrum:

\[
Q(\nu_y) = 2\int_0^{a}\cos(2\pi\nu_y y)\,\mathrm{d}y + 2s\int_0^1 r(f)\,\cos\bigl(2\pi\nu_y\,(a + s(1 - f))\bigr)\,\mathrm{d}f,
\qquad a = \frac{w - s}{2},\quad s = D\tan\alpha
\]

Along the track every pit start and end has the same wall. Its effect on the signed part of the pattern is a transfer function. With \(e_a\) the odd part of the wall's departure from a vertical step,

\[
S(\nu) = 1 + 4\pi\nu\int_0^{s/2} e_a(u)\,\sin(2\pi\nu u)\,\mathrm{d}u,
\qquad
e_a(u) = \tfrac12\Bigl[r\bigl(\tfrac{u}{s} + \tfrac12\bigr) - 1 - r\bigl(\tfrac12 - \tfrac{u}{s}\bigr)\Bigr]
\]

\[
S_\text{lin}(\nu) = \int_{-s/2}^{s/2} \frac{\mathrm{d}r_\text{lin}}{\mathrm{d}u}\bigl(\tfrac{u}{s} + \tfrac12\bigr)\cos(2\pi\nu u)\,\mathrm{d}u
\]

\(S\) is real at any depth, equals \(S_\text{lin}\) at \(\varphi = \pi\), and is 1 for vertical walls. The wall's even part, the same at every edge, is left out (register S11.phase_pit_walls): a brute-force simulation of the exact pit shows it raises the mean photocurrent by 0.005–0.013 of land, and leaves the modulation within the simulation's own accuracy.

The linear model reads such a pit, centred \(y_0\) across the track from the spot, through

\[
H(\nu; y_0) = S_\text{lin}(\nu)\int H(\bar\nu, \bar\nu_y)\,Q_\text{lin}(\nu_y)\,e^{2\pi i\nu_y y_0}\,\mathrm{d}\nu_y
\]

(with \(Q_\text{lin}\) built from \(r_\text{lin}\)), in place of the stripes' \(H(\nu)\). Its value at \(\nu = 0\), \(G_0 = H(0; y_0)\), is the share of the spot's light that falls on a long pit: below 1, where stripes give exactly 1.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(D\) | Pressed pit depth: master depth × `depth_transfer` | master depth \(\lambda/(4n)\) = 103.74 nm by default; transfer 1 | [Replication](replication.md#pit-geometry) (registers S9.pit_depth_optimum, S9.depth_transfer) |
| \(w\) | Pit width at half depth | no default (`pit_width_um`) | [Replication](replication.md#pit-geometry) |
| \(\alpha\) | Wall angle from the disc normal | 0° (vertical) | [Replication](replication.md#pit-geometry) |
| \(n\), \(\lambda\) | Substrate index, wavelength | 1.525, 632.8 nm | IEC 60857 §5.1, §11.1.1 |
| \(c\) | Complex contrast of the floor | −2 at the optimum depth | the phase delay |
| \(m\) | Linear model's pit contrast | 1 at the optimum depth | the real part of \(-c/2\) |
| \(y_0\) | The pit track's centre, from the spot, positive outward | \(-\delta\) for the followed track | [Crosstalk](#crosstalk) |

#### The phase-pit model

The disc multiplies the focused light by its reflectance. For pit tracks \(k\) with patterns \(a_k(x)\) (1 on a pit, 0 on land) centred at \(y_k\),

\[
R(x, y) = 1 + c\sum_k a_k(x)\,q(y - y_k)
\]

The light returning into the pupil is the incident pupil plus the light the pits diffract. With frequencies \(f\) along and \(g\) across the track in units of \(\mathrm{NA}/\lambda\), \(\hat a_k\) the spectrum of \(a_k\) and the spot at position \(x\) along the track:

\[
F(\xi; x) = P(\xi) + c\sum_k\int \hat a_k(f)\,S(f)\,G_k(\xi, f)\,e^{2\pi i f x}\,\mathrm{d}f,
\qquad
G_k(\xi, f) = \int P\bigl(\xi - (f, g)\bigr)\,Q(g)\,e^{-2\pi i g y_k}\,\mathrm{d}g
\]

The photodiode measures the power in the pupil, normalised so that land reads 1:

\[
i(x) = \frac{\displaystyle\int_{\lvert\xi\rvert\le 1}\lvert F(\xi; x)\rvert^2\,\mathrm{d}^2\xi}{\displaystyle\int\lvert P\rvert^2\,\mathrm{d}^2\xi}
= 1 + 2\operatorname{Re}\Bigl[c\sum_k\int \hat a_k\,H_k\,e^{2\pi i f x}\,\mathrm{d}f\Bigr]
+ \lvert c\rvert^2\,\frac{\displaystyle\int\Bigl\lvert\sum_k\int \hat a_k\,S\,G_k\,e^{2\pi i f x}\,\mathrm{d}f\Bigr\rvert^2\mathrm{d}^2\xi}{\displaystyle\int\lvert P\rvert^2\,\mathrm{d}^2\xi}
\]

\[
H_k(f) = S(f)\,\frac{\displaystyle\int P^{*}(\xi)\,G_k(\xi, f)\,\mathrm{d}^2\xi}{\displaystyle\int\lvert P\rvert^2\,\mathrm{d}^2\xi}
\]

The middle term is linear in the pits. For vertical walls, where \(Q\) is real, \(H_k\) is the conjugate of the linear model's \(H(\nu; y_k)\) (within 10⁻⁶ in the unit tests, for any focus, tilt and offset); sloping walls add the small imaginary part of \(r\). Its coefficient is \(2\operatorname{Re}c = -4m\). The last term is bilinear: the diffracted light interfering with itself. Its coefficient \(\lvert c\rvert^2 = 4m\) is of the same size, which is why the phase-pit model's HFMI is larger, its mean falls with the pit frequency and it has even harmonics. For pits much narrower than the spot the bilinear term fades in proportion to the width, and what is left is the linear model with contrast \(4m\). This is the detector signal of Braat, Dirksen & Janssen §6.2 (eqs 17–21).

**The sum of coherent systems.** The bilinear term would need a double integral for every sample. ld-creator puts the frequencies on a grid \(f_m\) and collects the diffracted fields' overlaps, for every pair of (track, frequency), into one matrix:

\[
B_{(k,m),(k',m')} = \frac{\displaystyle\int S(f_m)\,G_k(\xi, f_m)\,\bigl[S(f_{m'})\,G_{k'}(\xi, f_{m'})\bigr]^{*}\,\mathrm{d}^2\xi}{\displaystyle\int\lvert P\rvert^2\,\mathrm{d}^2\xi}
\approx \sum_j L_j L_j^{\mathsf H},
\qquad \mu_j = \lVert L_j\rVert^2
\]

\(B\) is Hermitian and never negative, so it splits into modes \(L_j\), its eigenvectors scaled by the square roots of its eigenvalues \(\mu_j\). Each mode behaves like a separate imaging system: its part \(L_{jk}\) on track \(k\) is a transfer function, the pits drive it through its own kernel, and the detector adds the modes' powers. A few modes carry almost all of \(B\) (13 for 0.6 µm pits with 45° walls on one track, 37 over three tracks), so the model keeps those with \(\mu_j \ge 10^{-4}\mu_1\). Each transfer function, \(H_k\) and every \(L_{jk}\), becomes an edge response \(E_q\) of its kernel \(\ell_q(u) = \Delta f\sum_m L_{q,m}\,e^{2\pi i f_m u}\), windowed and tabulated as for the linear model. Each sample then reads, for every kernel \(q\) of every track \(k\), the edge sum

\[
u_{k,q}(x_s) = \tfrac12\,\hat\ell_q(0) + M_q\,d_{\text{left},k} + \sum_i \Delta_i\,E_q\bigl(X_k(x_s) - x_i\bigr)
\]

and combines them:

\[
i = 1 + 2\operatorname{Re}\Bigl[c\sum_k u_{k,0}\Bigr] + \lvert c\rvert^2\sum_j\Bigl\lvert\sum_k u_{k,j}\Bigr\rvert^2 + n(x_s)
\]

(\(q = 0\) is the linear kernel; \(n\) is the [surface noise](#surface-noise); \(d_\text{left}\), \(\Delta_i\) and \(x_i\) are as in [The equations](#the-equations).)

**A pit train.** For a 50 % train of spatial frequency \(\bar\nu\) on every track, the harmonics follow directly from the field, without modes:

\[
A_m(\xi) = \delta_{m0}\,P(\xi) + c\,\hat p_m\,S(m\bar\nu)\sum_k G_k(\xi, m\bar\nu),
\qquad
\hat p_0 = \tfrac12,\quad \hat p_m = \frac{-i}{\pi m}\ (m\text{ odd}),\quad 0\ (m\text{ even})
\]

\[
I_n = \frac{\displaystyle\sum_m\int A_m\,A_{m-n}^{*}\,\mathrm{d}^2\xi}{\displaystyle\int\lvert P\rvert^2\,\mathrm{d}^2\xi},
\qquad i(x) = \sum_n I_n\,e^{2\pi i n\bar\nu x}
\]

over the harmonics below the cut-off, \(m\bar\nu < 2\). ld-creator uses it for the predicted HFMI ([Depth of modulation](#depth-of-modulation)), for the mean level handed to the capture (the 802 cycles/mm train's \(I_0\)) and for the signal-to-noise prediction of [Surface noise](#surface-noise).

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\xi\) | Pupil coordinate of the returning light, rim at 1 | — | — |
| \(f\), \(g\) | Spatial frequency along and across the track, in units of \(\mathrm{NA}/\lambda\) | — | — |
| \(y_k\) | Track \(k\)'s centre from the spot, positive outward | \(-\delta\); neighbours \(\mp p - \delta\) | [Crosstalk](#crosstalk) |
| \(f_m\) | Frequency grid | \(m/40\) of \(\mathrm{NA}/\lambda\), \(\lvert m\rvert \le 80\) (15.80 cycles/mm apart, up to the cut-off) | register S11.phase_pit_grid |
| \(\Delta f\) | Grid spacing in cycles per metre | \(\mathrm{NA}/(40\lambda)\) | register S11.phase_pit_grid |
| \(\mu_1\) | Largest eigenvalue of \(B\) | — | — |
| \(\hat\ell_q(0)\) | Kernel \(q\)'s transfer at zero frequency | — | the pattern's mean, ½, read through the whole kernel |
| \(M_q\) | Area of the windowed kernel \(q\) | — | — |

### Crosstalk

The spot's tails reach the neighbouring tracks, one track pitch either side, and their pits add a weak copy of the neighbours' signal. With `adjacent_tracks: recorded`, ld-creator reads the run's own neighbouring revolutions: the spiral one turn in and one turn out, beside the spot at the same disc angle.

![Each neighbour's crosstalk against track pitch, at the inner and outer radius](images/crosstalk.svg)

- **What changes in the RF.** Each neighbour adds its signal, at most −46 dB at 55 mm and −50 dB at 145 mm across the IEC 60857 §4.15 pitch range (0.8 µm pits), and −57 and −52 dB at the common 1.67 µm pitch. The level does not fall steadily with pitch: the spot's side-lobes make it rise and fall, as published measurements show. A [tracking offset](playback-mechanics.md#tracking-offset) moves the spot nearer one neighbour, which changes the level the same way.
- **CAV and CLV.** On a CAV disc one revolution is one frame, so the neighbours beside any line are the same line of the previous and next frames: the crosstalk is a faint copy of their picture in place. On a CLV disc the revolution time changes with radius, so the neighbours' lines slide past.
- **The run's ends.** The first revolution has no inner neighbour, and the last no outer one.

Crosstalk needs [pit geometry](replication.md#pit-geometry): pits read as stripes span every track, so there is no separate neighbour to read. IEC 60857 sets no crosstalk limit. Published measurements on similar optical discs give about −40 to −55 dB. The figures above are the linear model's. The phase-pit model reads the three tracks together, so their light interferes: an unrelated neighbour leaks in at about −39 to −72 dB, but neighbours carrying the same pattern at the same angle, as on a CAV still frame, act as a grating across the tracks and change the carrier by far more (about −26 dB).

#### The equations of crosstalk

The tracks read are the followed one and, with `adjacent_tracks: recorded`, the revolutions one turn in and out. Each is centred across the track, from the spot, at

\[
y_k = k\,p - \delta, \qquad k \in \{-1, 0, +1\}
\]

and is read at the arc length \(X_k(x_s)\) of the point beside the spot on it, at the same disc angle: on a CAV disc the cutting position \(k\) revolutions later, \(x(t + k/f_r)\); on a CLV disc the position where the radius is \(r + k p\) ([Disc cutting](disc-cutting.md#the-equations) gives both). Over the kernel's ±20 µm the tracks are taken as straight and parallel: their curvature moves a track by at most 3.6 nm, and its arc length differs from the followed track's by \(p/r \approx 3\cdot 10^{-5}\) (register S11.neighbour_geometry).

The linear model reads each track through its own transfer \(H(\nu; y_k)\) ([The pit's cross-section](#the-pits-cross-section)), with its own windowed edge response \(E_k\), kernel area \(M_k\) and gain \(G_k = H(0; y_k)\):

\[
i(\tau) = 1 - m\Bigl[\tfrac12\sum_k G_k + \sum_k\Bigl(M_k\,d_{\text{left},k} + \sum_j \Delta_j\,E_k\bigl(X_k(x_s) - x_j\bigr)\Bigr)\Bigr] + n(x_s)
\]

Each neighbour's crosstalk at spatial frequency \(\nu\) is \(\lvert H(\nu; \pm p - \delta)/H(\nu; -\delta)\rvert\), the quantity the figure above plots. The spot's side-lobes make \(H(\nu; y_0)\) rise and fall with \(y_0\), and even change sign, so the level is not monotonic in the pitch. A radial tilt throws the spot's coma to one side, so the two neighbours then differ.

The phase-pit model reads the three tracks as one phase object: the \(y_k\) enter \(G_k\), and the matrix \(B\) of [The phase-pit model](#the-phase-pit-model) spans every (track, frequency) pair, so the neighbours' light interferes with the followed track's. An unrelated neighbour leaks in through \(c\,\bigl[H_k(f) + c^{*}\sum_j\bigl(\tfrac12\sum_t L_{jt}(0)\bigr)^{*}L_{jk}(f)\bigr]\): its linear term, plus its interference with the light the three tracks' mean pits diffract.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(p\) | Track pitch (`disc_cutter.track_pitch_um`) | required; 1.4–2.0 µm in tolerance, 1.6667 µm in the figures | [Disc cutting](disc-cutting.md#the-equations); IEC 60857 §4.15 |
| \(\delta\) | Tracking offset, positive outward | 0 (`playback_mechanics.tracking_offset_um`) | [Playback mechanics](playback-mechanics.md#tracking-offset) |
| \(f_r\) | CAV revolution rate, one per frame | 30000/1001 Hz | [Disc cutting](disc-cutting.md#the-equations); IEC 60857 §4.7.1 |
| \(X_k\) | Arc length beside the spot on track \(k\) | \(X_0 = x_s\) | the cutting trajectory |
| \(m\) | Pit contrast | \((1 - \cos\varphi)/2\) | [The pit's cross-section](#the-pits-cross-section) |

At the run's ends the record is padded with the pattern's mean, so the first revolution's inner neighbour and the last one's outer neighbour add only \(\tfrac12 m G_k\), about 3.8·10⁻³ each at 1.67 µm.

### Surface noise

The disc's [surface noise](replication.md#surface-noise) is read here, through the same spot, so it is shaped by the readout response and depends on the focus and tilt. With either model it is added to the signal through the linear response.

#### The equations of surface noise

The roughness is taken as white in both directions on the disc. Read through the spot, its power spectrum along the track is the spot's two-dimensional response, squared and added up across the track:

\[
R(\nu) = \int \bigl\lvert H(\bar\nu, \bar\nu_y)\bigr\rvert^2\,\mathrm{d}\nu_y,
\qquad
\text{spectrum of the noise} = \rho\,R(\nu)
\]

\(H\) here is the run's own optics, with its numerical aperture, rim intensity, focus error and tilt. Roughness is read as it is, whatever the pits' shape, so the pit cross-section and the tracking offset do not enter. The scale \(\rho\) is set by the key `noise_cnr_db`: the carrier-to-noise ratio, in 30 kHz, of a fixed reference carrier, the ideal disc's 802 cycles/mm carrier read at 10.1 m/s through the IEC 60857 §11.1 optics:

\[
\rho = \frac{A_\text{ref}^2/2\cdot v_\text{ref}}{2\,R_\text{ref}(802\text{ cycles/mm})\,B\,10^{\mathrm{CNR}/10}},
\qquad
A_\text{ref} = \frac{2}{\pi}\,H_\text{ref}(802\text{ cycles/mm}) = 0.13571
\]

The carrier's power is \(A_\text{ref}^2/2\). A two-sided spatial spectrum \(\rho R\) read at speed \(v\) is the one-sided temporal density \(2\rho R(f/v)/v\), and \(B\) times that density at the carrier is the noise power the CNR compares it with.

The noise is generated on a grid fixed to the disc, every \(\delta_n\) along the track, from independent standard normal values \(g_j\) filtered by a kernel whose transform is \(\sqrt R\):

\[
n(x) = \sqrt{\rho\,\delta_n}\,\sum_j g_j\,k_n(x - j\delta_n),
\qquad
k_n(u) = w_n(u)\cdot 2\int_0^{f_c}\sqrt{R(\nu)}\cos(2\pi\nu u)\,\mathrm{d}\nu
\]

A sum of \(g_j k_n(x - j\delta_n)\) has the average spectrum \(\lvert K_n(\nu)\rvert^2/\delta_n\), so \(n\) has the spectrum \(\rho R\). It is stationary because \(K_n\) is zero above \(1/(2\delta_n)\) = 2000 cycles/mm, beyond the optical cut-off. The value at the spot's position is added to the photocurrent. Each \(g_j\) depends only on the seed and on \(j\), so the noise belongs to its place on the disc and does not depend on the block size, the thread count or the host.

**The video signal-to-noise ratio.** When a project sets `noise_cnr_db`, ld-creator predicts the de-emphasised video signal-to-noise ratio at blanking that the noise gives on the IEC reference player (in focus, on track, flat electronics), at the slower end of the run, and checks it against the 30 dB minimum of IEC 60857 §12.2.2:

\[
\sigma_f^2 = \int_0^{B_v} f^2\,\bigl\lvert D(f)\bigr\rvert^2\,\frac{S_n(f_c' + f) + S_n(f_c' - f)}{A_c^2}\,\mathrm{d}f,
\qquad
\mathrm{SNR} = 20\log_{10}\frac{\Delta_{100}}{\sigma_f}
\]

\[
S_n(f) = \frac{2\rho\,R(f/v)}{v}, \qquad
\lvert D(f)\rvert^2 = \frac{1 + (2\pi f t_2)^2}{1 + (2\pi f t_1)^2}, \qquad
\Delta_{100} = \frac{100}{140}\,f_\text{dev}
\]

\(A_c\) is the blanking carrier's amplitude: \(m\,(2/\pi)\,\lvert H(f_c'/v; 0)\rvert\) in the linear model, and the fundamental of the 50 % pit train at \(f_c'/v\) in the phase-pit model ([A pit train](#the-phase-pit-model)).

**Detector noise.** The [player front end](player-front-end.md) adds white detector noise set the same way, by a CNR on the same reference carrier. Per 80 MHz sample its standard deviation is

\[
\sigma = \sqrt{S\,F_r/2}, \qquad S = \frac{A_\text{ref}^2/2}{B\,10^{\mathrm{CNR}/10}}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\rho\) | Scale of the noise spectrum, land = 1 | from `disc_replicator.noise_cnr_db`; none by default | [Replication](replication.md#surface-noise) (register S9.noise_cnr) |
| \(A_\text{ref}\) | Reference carrier's amplitude: pit contrast 1, stripes, IEC optics | 0.13571 | register S9.noise_reference; IEC 60857 §11.1, §12.3.1 |
| \(H_\text{ref}\), \(R_\text{ref}\) | \(H\) and \(R\) of the IEC reference optics, NA 0.40, rim 0.23, in focus | — | IEC 60857 §11.1.2, §11.1.3 |
| \(v_\text{ref}\) | Reference speed: the CLV minimum, so the carrier is at 8.1 MHz | 10.1 m/s | IEC 60857 §4.7.2 |
| \(B\) | Noise bandwidth | 30 kHz | IEC 60857 Amendment 2 §13.1.5, Figure 25 (resolution bandwidth) |
| \(\delta_n\) | Noise grid spacing | 0.25 µm | register S11.noise_rendering |
| \(w_n\) | Window: unchanged to ±5 µm, raised cosine to zero at ±10 µm | — | register S11.noise_rendering |
| \(g_j\) | Standard normal values: SplitMix64 at stream positions \(2j + 1\), \(2j + 2\) of the mixed seed, then Box–Muller | `disc_replicator.seed`, 0 by default | register S11.noise_generator; Steele, Lea & Flood 2014 |
| \(B_v\) | Video band | 4.2 MHz, unweighted | SMPTE 170M (register S9.video_snr_band) |
| \(t_1\), \(t_2\) | Pre-emphasis time constants, so \(D\) is the de-emphasis | 320 ns, 120 ns | [Pre-emphasis](pre-emphasis.md) |
| \(f_c'\) | Blanking carrier frequency | 8.1 MHz | [FM modulation](fm-modulation.md) |
| \(f_\text{dev}\) | Deviation from sync tip (−40 IRE) to white (+100 IRE) | 1.7 MHz | [FM modulation](fm-modulation.md) |
| \(\Delta_{100}\) | Deviation of 100 IRE | \(100/140\) of \(f_\text{dev}\), from the −40 to +100 IRE span | [FM modulation](fm-modulation.md) |
| \(S_n\), \(A_c\), \(\sigma_f\) | One-sided noise density at the run's speed \(v\), blanking carrier amplitude, rms frequency noise after de-emphasis | — | — |
| \(S\) | One-sided detector-noise density | from `player_front_end.noise_cnr_db` | [Player front end](player-front-end.md) (register S12.noise_cnr) |
| \(F_r\) | Readout rate | 80 MHz | [Numerical settings](#numerical-settings) |

### Depth of modulation

For pits read as stripes, `hfmi` sets how strongly the pits modulate the light, as the high-frequency modulation index of IEC 60857 §12.3. The default, 0.271, is the most the linear model can give, and it lies inside the Figure 18 band. With [pit geometry](replication.md#pit-geometry) the index follows from the pit's cross-section and the readout model instead.

#### The equations of the depth of modulation

IEC 60857 §12.3.1 and Figure 17 define the index on a 50 % pit train of 802 pits/mm as

\[
\mathrm{HFMI} = \frac{V_2 - V_3}{V_1}
\]

with \(V_1\) the reading on unpitted land (1 here), \(V_2\) the maximum between pits and \(V_3\) the minimum on them. At 802 cycles/mm the train's third harmonic, 2406 cycles/mm, is above the cut-off, so only the fundamental of the square wave passes, with peak-to-peak \((4/\pi)\,m\,H\). For stripes the key `hfmi` therefore sets the pit contrast:

\[
m = \frac{\mathrm{HFMI}}{(4/\pi)\,H(802\text{ cycles/mm})},
\qquad
\mathrm{HFMI}_\text{max} = \frac{4}{\pi}\times 0.21317 = 0.27142
\]

\(H\) is that of the configured numerical aperture and rim intensity; 0.27142 is its value for the reference optics. The default is \(\mathrm{HFMI}_\text{max}\), \(m = 1\). The linear model's photocurrent lies between \(1 - m\) and 1, because the line-spread function is never negative, so a value with \(m > 1\) would make the light negative and is refused.

With pit geometry \(m = (1 - \cos\varphi)/2\) comes from the depth ([The pit's cross-section](#the-pits-cross-section)), and ld-creator predicts the index and checks it against the Figure 18 band at the configured pitch. The linear model gives \(m\,(4/\pi)\,\lvert H(802\text{ cycles/mm}; 0)\rvert\). The phase-pit model gives \(\max i - \min i\) over one period of its 802 cycles/mm pit train ([A pit train](#the-phase-pit-model)), in focus, on one track.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| HFMI | High-frequency modulation index | 0.27142 by default for stripes; predicted with pit geometry | IEC 60857 §12.3.1, Figure 17 |
| — | Reference frequency of the HFMI | 802 pits/mm (±26) | IEC 60857 Figure 18 (Amendment 2; register S11.hfmi_reference_frequency) |
| — | HFMI band | about 0.17–0.41 at 1.67 µm, from 0.16–0.40 at 1.4 µm to 0.18–0.42 at 2.0 µm | IEC 60857 Figure 18 (register S11.hfmi_limits) |
| \(H(802)\) | Readout response at 802 cycles/mm, reference optics | 0.21317 | [The spot and its response](#the-spot-and-its-response) |

### The equations

Each effect's equations are in its own subsection:

- the spot, its response \(H\) and the cut-off: [The spot and its response](#the-spot-and-its-response);
- the linear model's kernel: [The edge response](#the-edge-response);
- focus error and tilt: [Focus error and tilt in the pupil](#focus-error-and-tilt-in-the-pupil);
- the pit's depth, walls and cross-section: [The pit's cross-section](#the-pits-cross-section);
- the phase-pit model and its modes: [The phase-pit model](#the-phase-pit-model);
- the neighbouring tracks: [The equations of crosstalk](#the-equations-of-crosstalk);
- the disc's noise: [The equations of surface noise](#the-equations-of-surface-noise);
- the HFMI and the pit contrast: [The equations of the depth of modulation](#the-equations-of-the-depth-of-modulation).

Both models build the photocurrent from the same pit edges, as follows.

**Samples.** Sample \(\ell\) is taken at \(\tau = \ell/F_r\) from the start of the run, with the spot at arc length \(x_s(\tau)\) along the spiral, from the [playback mechanics](playback-mechanics.md).

**The pattern as steps.** The pit pattern is \(p(x) = \tfrac12 + d(x)\), with \(d = +\tfrac12\) on a pit and \(-\tfrac12\) on land. At each pit edge \(x_j\) from the [disc cutting](disc-cutting.md), \(d\) steps by \(\Delta_j = +1\) at a pit start and \(-1\) at a pit end. Inside the record \(d\) is the limited FM carrier, which has no content at low frequencies, so the kernel's far tails see only the mean \(\tfrac12\), which reaches the photocurrent with the readout's gain at zero frequency, \(G_0\). Only \(d\) needs the kernel:

\[
i(\tau) = 1 - m\Bigl[\tfrac12\,G_0 + M\,d_\text{left} + \sum_{x_s - u_w < x_j < x_s + u_w}\Delta_j\,E\bigl(x_s(\tau) - x_j\bigr)\Bigr]
\]

This is the single-track form; [Crosstalk](#the-equations-of-crosstalk) adds the neighbours, and [surface noise](#the-equations-of-surface-noise) adds \(n(x_s)\). Steps more than \(u_w\) behind the spot are folded into \(d_\text{left}\), the value of \(d\) just before the window, which the kernel's whole area \(M\) reads. The transfer this gives is exact at zero frequency and equal to the kernel's transform elsewhere. For a pit pattern without content below 110 cycles/mm, as an FM carrier is, the difference from \(H\) is below 1.1·10⁻⁴ (register S11.kernel_window). The subcarriers and EFM do put content below 110 cycles/mm, through the slice level; there the difference is at most the kernel's missing area, \(1 - M\) = 3.05·10⁻³ (−0.026 dB), at zero frequency, and under 1.2·10⁻³ from 5 cycles/mm. Over the EFM band that is at most 0.035 dB from end to end, and at the subcarriers at most 0.0014 dB, each under a tenth of its tolerance. At the inner radius about 64 edges lie inside the window.

**The record's ends.** Outside the record nothing is known about the track, so the pattern there is taken as its mean, \(d = 0\) (register S11.record_boundary). The record starts at arc length 0 with a step \(p_0 - \tfrac12\), where \(p_0\) is the state the first edge leaves, and ends at the last frame's cutting position with a step \(\tfrac12 - p_\text{end}\). Only samples within 20 µm of either end see these steps.

**The mean level.** The capture centres the RF on the photocurrent's mean: \(1 - m\,\sum_k G_k/2\) in the linear model, and the mean \(I_0\) of the 802 cycles/mm pit train in the phase-pit model (register S13.capture_mean).

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_r\) | Readout rate | 80 MHz | [Numerical settings](#numerical-settings) (register S11.readout_rate) |
| \(x_s(\tau)\) | The spot's arc length | — | [Playback mechanics](playback-mechanics.md) |
| \(x_j\), \(\Delta_j\) | Edge positions and steps | — | [Disc cutting](disc-cutting.md) |
| \(m\) | Pit contrast | 1 by default | [Depth of modulation](#depth-of-modulation) |
| \(G_0\) | DC gain | exactly 1 for stripes; \(H(0; -\delta)\) with pit geometry | [The pit's cross-section](#the-pits-cross-section) (register S11.dc_gain) |
| \(E\), \(M\), \(u_w\) | Edge response, its kernel's area and half-width | 0.99695 and 20 µm for the reference optics | [The edge response](#the-edge-response) |

### Numerical settings

**The response and the linear kernel.**

| Setting | Value | Why |
|---------|-------|-----|
| Readout rate \(F_r\) | 80 MHz | \(H\) is zero above \(f_c\), so the photocurrent is band-limited to \(f_c v\), at most 35.7 MHz (CAV at the 150 mm edge, 28.25 m/s); the 40 MHz Nyquist frequency is above it, so sampling adds no aliasing. It is twice the 40 MHz capture rate, so the [capture](rf-capture.md) decimates exactly |
| \(H\) in focus | Across the track in closed form (an error function); along it 64-point Gauss–Legendre after \(x = \cos\theta\) | Matches the uniform pupil's closed form within 10⁻¹² and gives 0.21317 at 802 cycles/mm (register S11.mtf_at_reference) |
| Line-spread function | \(\nu = f_c(1 - t^2)\), 32 panels of 16-point Gauss–Legendre (512 values of \(H\)) | The substitution makes \(H\)'s \((f_c - \nu)^{3/2}\) edge smooth in \(t\) (register S11.line_spread_quadrature); the kernel's transform matches \(H\) within 1.1·10⁻⁴ |
| Kernel window | Unchanged to ±10 µm, raised cosine to zero at ±20 µm | Transfer within 1.1·10⁻⁴ of \(H\) from 110 cycles/mm, which is 3 MHz at the outer CAV speed, below the FM spectrum; within 3.05·10⁻³ below it, where the EFM and subcarriers lie (−0.026 dB at most). The error peaks near the cut-off and falls only slowly with a wider window (6·10⁻⁵ at ±25 µm, 2.5·10⁻⁵ at ±40 µm), so ±20 µm is used (register S11.kernel_window) |
| Edge-response table | 5 nm spacing, 5-point Gauss–Legendre per interval (exact to degree 9), read by cubic Hermite interpolation | Below 10⁻¹⁰ per edge, so below 10⁻⁸ for the 64 edges in a window (register S11.kernel_table_spacing) |
| Arc length | Double precision from the start of the run | 7 pm resolution after an hour (40 km), 0.6 ps of track time, within the 4 ps edge-time budget of the [disc cutting](disc-cutting.md) |
| Render margin | A sample waits until every edge within \(u_w\) of it is known, less 1 nm | Covers rounding in converting time to arc length; it only delays rendering |

**Focus error, tilt and the pit cross-section.**

| Setting | Value | Why |
|---------|-------|-----|
| Aberrated \(H\) | The lens of overlap in the frame of the shift: 40 Gauss–Legendre points along (\(x = \cos\theta\)) per half, 32 across | Equals the unaberrated \(H\) within 10⁻¹²; against an independent 200 × 200 Cartesian integration within 2·10⁻⁷ for focus errors of 1.3 and −2.5 µm, tilts of 10 mrad and their combinations (register S11.aberration_quadrature) |
| Slope of \(W\) at the centre | Central difference, step 10⁻⁴ of the pupil radius | \(W\) is smooth there; the \(O(h^2)\) error moves the spot by far less than a nanometre |
| Cross-track integral of \(H(\nu; y_0)\) and \(R(\nu)\) | \(\nu_y = Y(1 - t^2)\), \(Y = \sqrt{f_c^2 - \nu^2}\), 32 Gauss–Legendre points per half | Makes the edge of \(H\)'s support smooth; within 2·10⁻⁶ of the finite-width integral (register S11.cross_track_quadrature), and \(R\) within 10⁻⁶ of direct integration |
| Neighbour kernels | As the followed track's: same nodes, window and table | Transfer within 1.6·10⁻⁵ of \(H(\nu; y_0)\) from 110 cycles/mm for pitches 1.4–2.0 µm (register S11.neighbour_kernel); the offset transfer equals an independent Simpson integration within 10⁻¹² |
| Pit profile \(Q\) | Floor in closed form (linear) or by 32-point Gauss–Legendre (phase-pit); each wall by 16 points | The phase-pit \(Q\) reduces to the linear one for vertical walls, and its tabulated slope matches a central difference (unit tests) |
| Wall transfer \(S\) | 16-point Gauss–Legendre over the wall | The phase-pit and linear forms agree within 10⁻¹² at \(\varphi = \pi\) |

**The phase-pit model.**

| Setting | Value | Why |
|---------|-------|-----|
| Frequency grid | \(f_m = m/40\) of \(\mathrm{NA}/\lambda\), \(\lvert m\rvert \le 80\): 161 frequencies, 15.80 cycles/mm apart | Represents exactly a pattern periodic in 40 λ/NA = 63.3 µm, much longer than the kernels, so the grid's aliasing stays below the window's error (register S11.phase_pit_grid) |
| Pupil quadrature for \(B\) | Pupil cut along the track at every grid frequency (80 panels), each with 6 points in \(\theta\) (\(\xi = a + (b - a)(1 - \cos\theta)/2\)) and 24 across: 11 520 points | \(G_k\) has a square-root edge at \(\lvert\xi_x - f\rvert = 1\); every such edge lies on a cut and the substitution makes it smooth. Converged to 10⁻¹⁰ against 10 × 32 points per panel and 48 on the chord (register S11.phase_pit_quadrature) |
| Chord integral of \(G_k\) | 32-point Gauss–Legendre | As above |
| Table of \(Q\) | Every 1/512 of \(\mathrm{NA}/\lambda\) (1.23 cycles/mm) on \(\lvert g\rvert \le 2\), cubic Hermite with the exact slope | The chord never reaches beyond \(\lvert g\rvert = 2\); interpolation below 10⁻¹⁰ |
| Pivoted Cholesky factor of \(B\) | Stops when the largest remaining diagonal is 10⁻¹² of the largest | Far below the modes kept; the factor rebuilds \(B\) within 10⁻¹³ (unit test) |
| Eigenpairs | Cyclic Jacobi on the factor's small Gram matrix, until the off-diagonal norm is 10⁻¹⁵ of the matrix's (at most 60 sweeps; about ten are needed) | Rebuilds the matrix within 10⁻¹³; deterministic, the same on every host |
| Mode floor | Keep \(\mu_j \ge 10^{-4}\,\mu_1\) | The modes left out act mainly on the slowly varying level: in-band error at most 9·10⁻⁵ of the peak-to-peak above 110 cycles/mm, level within 2·10⁻⁴ (one track) and 4·10⁻⁴ (three) (register S11.phase_pit_modes) |
| Track floor | Drop a track's part of a mode below 10⁻¹⁰ \(\mu_1\) | Saves work on parts that cannot be seen (register S11.phase_pit_modes) |
| Kernels | One inverse FFT of 32 768 points per transfer function (8192 intervals × 4 sub-steps over 63.3 µm) | Exact for the grid's period |
| Window | Unchanged for 648 table intervals (5.0 µm), raised cosine to zero over the next 648 (10.0 µm) | The far field is read from the pattern's mean, so the window only holds the pattern's variation; the output changes by at most 1.5·10⁻⁵ of land (register S11.phase_pit_rendering). The kernels fall as about \(u^{-3}\) |
| Edge-response tables | Spacing 63.3 µm/8192 = 7.7 nm; Boole's rule \(\tfrac{2h}{45}(7, 32, 12, 32, 7)\) over the four sub-steps, \(h\) = 1.9 nm; cubic Hermite | The tables' slope matches the kernel within 7·10⁻⁸ of its peak (unit test bound 10⁻⁶) |
| Overall accuracy | Rendered pit trains at 350, 600 and 802 pits/mm, with walls, a shallow pit, focus error and tilt, against the pit-train integral | First two harmonics within 10⁻⁴ of land (worst 7.5·10⁻⁵), mean within 2·10⁻⁴ (worst 1.7·10⁻⁴); with both neighbours, their change to the fundamental within 1.4 % and the mean within 3·10⁻⁴ |
| Pit-train integral | Pupil cut at ±1 and at every \(m\bar\nu \pm 1\), 16 points in \(\theta\) and 64 across per panel; cuts closer than 10⁻¹² merged | The reference the renderer is tested against; an independent script reproduces it to the digits of the stage note's tables |
| HFMI extremes | 4096 points of one period | At 802 cycles/mm only the fundamental passes, so the peak-to-peak is low by at most \(1 - \cos(\pi/4096) = 3\cdot 10^{-7}\) of itself |
| Threads | Pupil points shared out 512 at a time; samples shared over `--threads` once at least 4096 are ready | Memory and speed only: the RF is the same, bit for bit, for any thread count and block size (unit test) |

**Surface noise.**

| Setting | Value | Why |
|---------|-------|-----|
| Noise grid \(\delta_n\) | 0.25 µm | Its Nyquist frequency, 2000 cycles/mm, is above every frequency the windowed kernel passes, so the noise is stationary (register S11.noise_rendering); 80 grid points per sample |
| Noise kernel | The readout kernel's 512 frequency nodes; unchanged to ±5 µm, raised cosine to zero at ±10 µm; tabulated at 5 nm | \(\sqrt R\) behaves as \((f_c - \nu)^{1.75}\) at the cut-off, smooth in \(t\); \(R\) has a weaker corner at 0 than \(H\), so a shorter window suffices. Transform within 1.2·10⁻⁴ of \(\sqrt{R(0)}\) from 110 cycles/mm (unit test bound 2·10⁻³), under 0.01 dB wherever the FM signal has content |
| Video SNR integral | 64-point Gauss–Legendre over 0–4.2 MHz | The integrand is smooth over the band |

**Shared tools.**

| Setting | Value | Why |
|---------|-------|-----|
| Gauss–Legendre rules | Nodes by Newton's method from \(\cos\bigl(\pi(i + 0.75)/(n + 0.5)\bigr)\), until the step is below 10⁻¹⁵ (at most 100 iterations) | Nodes and weights to rounding |
| Elementary functions | The portable exp, log, erf, arccos, sine and cosine of ld-creator, and correctly rounded square roots | The tables, and so the RF, are the same on every host |
| Unit conversions | µm, nm, mrad, degrees and \(\ln 10\) | Exact, or to double precision |

## Settings

| Block | Keys |
|-------|------|
| [`optical_readout`](../reference/project-file.md#optical_readout) | `numerical_aperture` (0.39–0.41 in tolerance), `rim_intensity` (0.22–0.24), `hfmi`, `adjacent_tracks` (`blank` or `recorded`), `model` (`linear` or `phase_pit`) |

The readout and the capture filter take most of a run's time: about a second per frame with eight threads. With the linear model, crosstalk makes a run about 2.6 times as long, and surface noise about twice as long. The phase-pit model shares its work over the worker threads: on 32 threads a 100-frame run takes about as long as a linear one, and crosstalk about three times as long again.

## Checking it

The `optical_readout` [diagnostic tap](../reference/diagnostic-taps.md) writes the photodiode signal at 80 MHz, land = 1, with any crosstalk and surface noise. Subtracting the tap of the same project without `adjacent_tracks: recorded` gives the crosstalk alone.

## Technical detail

[S11 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s11-optical-readout.md){target="_blank"}: the pupil, the transfer function, the aberrations, the rendering, the neighbouring tracks, the noise rendering and the phase-pit model.
