# Blackface '65 1x10 (after the AA1164 schematic): schematic position -> model

The model follows the Fender AA1164 factory drawing (blackface single-channel combo with
spring reverb and tremolo: 4x 12AX7, 12AT7, 2x 6V6GT, 5U4GB, one 10" speaker). Code:
`src/dsp/circuits/Blackface1x10Amplifier.h` (input jack to speaker terminal, one Newton
solve), `src/dsp/circuits/poweramps/Blackface1x10PowerSupply.h` (5U4GB supply ladder),
`src/dsp/circuits/preamps/Blackface1x10Tremolo.h` (V4A oscillator) and
`src/dsp/circuits/reverb/ReverbDriverTank.h` (12AT7 driver, reverb transformer, tank).
Tests: `tests/test_blackface_1x10.cpp`.

## References

- **[F]** Fender AA1164 factory drawing as annotated by R. Robinette (URL and SHA-256 in
  `reference-data/third-party-sources.md`). All component values and the printed DC voltages
  below are read from it.
- **[HE]** Hammond 1750E, listed by Hammond as the replacement for the original output
  transformer 125A10B: 8500 ohm CT : 8 ohm, 15 W, < 1 % distortion at 70 Hz, primary DCR
  150 + 150 ohm, secondary 0.45 ohm, primary inductance 24.0 H (the same data as the
  Tweed '57 1x12, see `tweed-5e3-reference.md` for the leakage value).
- **[RC]** RCA receiving tube manual RC-30: 5U4GB drop 44 V per plate at 225 mA.
- **[R]** RCA 6V6GT fit (`reference-data/6v6gt-rca/`), RCA 12AX7 table, 12AT7 parallel
  parameters and the reverb driver/tank models of the Blackface '65 Reverb (AB763).
- **[J]** Jensen C10R product data (Thiele-Small parameters and frequency-response chart,
  `reference-data/blackface-1x10-cabinet/`).

## Preamp, reverb and phase inverter

One nodal network with 31 nodes and twelve nonlinear ports (discrete-K, Newton per sample);
the output stage and the speaker current are part of the same solve.

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Input jacks | 68k/68k, 1M leak | Input 1: 34k; Input 2: 68k/68k divider (V/2 behind 34k) | [F] |
| V1A 12AX7 | cathode 1500 \|\| 25 uF, anode 100k from node D | RCA 12AX7 table | [F], [R] |
| Tone stack | 250 pF, TREBLE 250k audio, 100k slope, 0.1 uF, 0.047 uF, BASS 250k audio, 6.8k fixed mid | | [F] |
| VOLUME | 1M audio from the treble wiper | V1B grid on the wiper | [F] |
| V1B 12AX7 | cathode 1500 \|\| 25 uF, anode 100k, 0.02 uF out | | [F] |
| Dry path | 3.3M \|\| 10 pF to the V3B grid | | [F] |
| Reverb send | 500 pF, 1M leak, 12AT7 (both halves) cathode 2.2k \|\| 25 uF, reverb transformer 125A20B | 25 H primary, 1.5k copper, reflected tank input coil | [F], [R] |
| Tank | type 4AB3C1B | the project's tank model (AB763) | [F] |
| V3A recovery | grid on the tank output coil, cathode 1500 \|\| 25 uF, anode 100k, 0.003 uF | | [F] |
| REVERB | 100k linear; wiper 470k to the V3B grid | | [F] |
| V3B | cathode 1500 \|\| 25 uF to the feedback node, 47 ohm to ground, anode 100k, 0.02 uF | | [F] |
| Negative feedback | 2.7k from the 8 ohm speaker terminal to the 47 ohm | no unit delay (joint solve) | [F] |
| V4B cathodyne | grid leak 1M to the 1k/56k junction, anode 56k, cathode 1k + 56k tail | | [F] |
| Output coupling | 0.1 uF each side, 220k grid leaks to the bias/tremolo node, no grid stoppers | 6V6 grid current law 1 mA at 1 V | [F] |

Pots use the project's audio taper (`pedals::taper::audio`); REVERB and INTENSITY are linear.
The TREBLE and BASS sweeps agree with an independent passive solve of the same stack within
0.5 dB (test). The REVERB pedal (closed) grounds the recovery input, as on the original.

## Tremolo (V4A)

12AX7 phase-shift oscillator: anode 220k from node B, cathode 3300 \|\| 25 uF, ladder 0.02 /
0.01 / 0.01 uF with SPEED (3M reverse audio + 100k) and 1M / 2.2M, output through 1M to the
0.02 uF / 0.1 uF filter into the INTENSITY pot (250k linear), which feeds the bias line under
the 220k grid leaks [F]. The VIBRATO pedal (closed) stops the oscillator. Frequency range of
the model: 2.8 to 7.8 Hz. The level swing at full INTENSITY is about 7 dB, matching the 6V6
transconductance change implied by the plate current swing (3.7 to 63 mA); a bias-vary
tremolo is shallower than the optical tremolo of the Blackface '65 Reverb.

## Output stage

| Position | Value | Source |
|---|---|---|
| 2x 6V6GT | fixed bias, cathodes grounded, screens on node B without resistors | [F], law [R] |
| Bias | bias rectifier from the HV winding through 100k, 22k \|\| 25 uF, -34 V printed | [F] |
| Output transformer | 8500 CT : 8 ohm, Lp 24.0 H, DCR 150 + 150 / 0.45 ohm, core knee from the 15 W / 70 Hz / 1 % rating, leakage 46.92 mH | [HE] |
| Primary capacitance / core loss | 250 pF anode to anode / 25 x Zaa | estimates as the Tweed '57 1x12 |

Output power into 8 ohm resistive, 440 Hz, VOLUME full: 20.8 W at 5 % THD. The Fender
catalog of the time rates the amp at 12 W and the 1750E at 15 W. The same 6V6 model gives the
Blackface '65 Reverb about 25 W against its 22 W rating; with about 410 V on the 6V6 anodes,
20 W at clipping is what the circuit as drawn delivers, so the catalog figure is taken as a
conservative rating, not as a fit target.

## Supply

| Position | Value | Source |
|---|---|---|
| Rectifier | 5U4GB, I = k V^1.5 anchored at 44 V / 225 mA | [F], [RC] |
| Power transformer | 340-0-340 VAC printed; model: no-load EMF 380 V per half, 250 ohm per half (fitted, see below), mains 117 V | [F] |
| A (OT centre tap) | 20 uF | [F] |
| A -> B (6V6 screens, reverb driver, tremolo) | 1k, 20 uF | [F] |
| B -> E (+320 V node) | 18k, 20 uF | [F] |
| E -> D (preamp, phase inverter) | 18k, 20 uF | [F] |

Winding resistance and no-load voltage of the original 125P1B are not published. With 340 V
as EMF the A node reaches only about 404 V and the bias line about -30 V. Two values are
fitted: the EMF to the printed bias -34 V (the bias rectifier uses the same winding) and the
winding resistance to the printed A node 420 V. Everything else is a prediction. Model idle
point against [F] (Fender prints +/- 20 %): A 417.9 (420), 6V6 anodes 412.6 (410), screens
405.0 (400), E 326.1 (320), D 246.7 (240), bias -33.8 (-34); V1A/V1B/V3A anodes 159.9 (160),
cathodes 1.30 (1.3); V3B anode 161.1 (160), cathode 1.32 (1.2); phase inverter anode 191.5
(200), cathode 56.2 (50); tremolo anode 250.5 (260), cathode 2.33 (2.4); reverb driver cathode
6.5 (8.0) V. 6V6 idle current 29.8 mA per valve.

## Controls

VOLUME, TREBLE, BASS, REVERB, SPEED, INTENSITY, Input 1 / Input 2 and the two footswitch
functions (REVERB, VIBRATO), as on the original; no middle, presence or master control.

## Cabinet

Factory cabinet "Blackface 1x10": one Jensen C10R, 8 ohm, in the simulated open-back 1x10
cabinet (see `simulated-cabinets.md`). Driver inputs: Jensen data sheet [J] (Re 6.7 ohm,
Le 0.53 mH, Bl 6.42 Tm, Mms 17.6 g, Cms 154 um/N, Qms 9); the output stage sees the linear
T/S equivalent of the same simulation. Reference curve: `reference-data/blackface-1x10-cabinet/`.
