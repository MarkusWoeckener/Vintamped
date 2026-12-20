# Blackface '65 2x12 (after the AB763 2x12 schematic): schematic position -> model

The model follows the Fender AB763 factory drawing of the 2x12 reverb combo (two channels,
spring reverb and opto vibrato: 5x 12AX7, 2x 12AT7, 4x 6L6GC, silicon rectifier, two 12"
speakers at 4 ohm). Code: `src/dsp/circuits/Blackface2x12Amplifier.h` (input jacks to speaker
terminal, one Newton solve), `src/dsp/circuits/poweramps/Blackface2x12PowerSupply.h` (supply
ladder with choke), `src/dsp/circuits/poweramps/Tube6L6GC.h` (output valve law),
`src/dsp/circuits/preamps/AB763Tremolo.h` (vibrato oscillator, neon bulb and LDR) and
`src/dsp/circuits/reverb/ReverbDriverTank.h` (12AT7 driver, reverb transformer, tank).
Tests: `tests/test_blackface_2x12.cpp`.

## References

- **[F]** Fender AB763 2x12 factory drawing as annotated by R. Robinette (URL and SHA-256 in
  `reference-data/third-party-sources.md`). All component values and the printed DC voltages
  below are read from it.
- **[HW]** Hammond 1750W, listed by Hammond as the replacement for the original output
  transformer 125A29A: 2000 ohm CT : 4 ohm, 100 W, < 1 % distortion at 70 Hz, primary DCR
  22.8 ohm (plate to plate), secondary 0.410 ohm, primary inductance 2.50 H (1 kHz, 1 V),
  leakage inductance 1.31 mH.
- **[HP]** Hammond 290FX, listed as the replacement for the power transformer 125P34A:
  640 V CT at 517.5 mA, 665.26 V CT without load at 120 V mains, HV DCR 20.82 ohm end to end,
  primary DCR 0.765 ohm, ratio 1 : 5.54.
- **[HC]** Hammond 194B, listed as the replacement for the choke 125C1A: 4 H at 90 mA, 108.0 ohm.
- **[S]** Sylvania 6L6GC data (1959), as tabulated on the TubePad 6L6GC page: fit in
  `reference-data/6l6gc-sylvania/`.
- **[R]** RCA 12AX7 table, 12AT7 parameters and the reverb driver, tank and tremolo models of
  the Blackface '65 Reverb (AB763 Deluxe, `ab763-model` docs).
- **[J]** Jensen C12N product data (Thiele-Small parameters and frequency-response chart,
  `reference-data/deluxe-cabinet/`).

## Preamp, reverb, vibrato and phase inverter

One nodal network with 41 nodes and 19 nonlinear ports (discrete-K, Newton per time step);
with a guitar in one channel only, the two idle stages of the other channel are linearized at
their operating point and checked against the valve law after every step (15 ports);
the output stage with its screen resistors and the speaker current are part of the same solve.
The time step follows the signal: 1/96000 s where it is smooth, down to a quarter of that at
switching edges.

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Input jacks (both channels) | 68k/68k, 1M leak | Input 1: 34k; Input 2: 68k/68k divider (V/2 behind 34k); Y cable into both Input 1 | [F] |
| V1A / V2A 12AX7 | cathode 1500 \|\| 25 uF, anode 100k from node D | RCA 12AX7 table | [F], [R] |
| Tone stacks | 250 pF, TREBLE 250k audio, 100k slope, 0.1 uF, 0.047 uF, BASS 250k audio, MIDDLE 10k audio (rheostat to ground) | | [F] |
| VOLUME | 1M audio from the treble wiper | V1B / V2B grid on the wiper | [F] |
| BRIGHT | 120 pF from the VOLUME top to the wiper, switched | | [F] |
| V1B / V2B 12AX7 | shared cathode 820 \|\| 25 uF, anodes 100k | | [F] |
| Normal output | 0.047 uF, 220k to the mixing node | | [F] |
| Vibrato output | 0.02 uF; dry path 3.3M \|\| 10 pF to the V4B grid (220k leak) | | [F] |
| Reverb send | 500 pF, 1M leak, 12AT7 (both halves) cathode 2200 \|\| 25 uF, reverb transformer 125A20B from node B | the AB763 driver and tank models | [F], [R] |
| V4A recovery | grid on the tank output coil, shared cathode 820 \|\| 25 uF with V4B, anode 100k, 0.003 uF | | [F] |
| REVERB | 100k linear; wiper 470k to the V4B grid | | [F] |
| V4B | anode 100k, 0.1 uF to node X, node X 220k to the mixing node | | [F] |
| Vibrato (opto) | node X to ground through INTENSITY 50k reverse audio with the LDR on its wiper | `AB763Tremolo` (V5 12AX7, neon bulb, LDR) on node B, bias tap -52 V | [F], [R] |
| Mixing node | 0.001 uF to the phase-inverter grid | | [F] |
| Phase inverter (12AT7) | grid leaks 1M to the tail, cathode 470, tail 22k to the feedback node, second grid 0.1 uF to the feedback node, anodes 82k / 100k from node C | | [F] |
| Negative feedback | 820 from the 4 ohm speaker terminal to the feedback node, 100 to ground | no unit delay (joint solve) | [F] |
| Output coupling | 0.1 uF each side, 220k grid leaks to the fixed -52 V bias | | [F] |

Pots use the project's audio taper (`pedals::taper::audio`); REVERB is linear. The TREBLE,
BASS and MIDDLE sweeps of both channels and the BRIGHT switch agree with an independent
passive solve of the same stack within 1.5 dB (test, measured at the V1B/V2B grid). The
REVERB pedal (closed) grounds the recovery input; the VIBRATO pedal (closed) stops the
oscillator, as on the original. The output-transformer phasing is the one that makes the
820 ohm loop negative.

The vibrato oscillator, neon bulb and LDR are the AB763 Deluxe models; on the 2x12 they run
from node B (+458 V). Model: 4.2 to 11.4 Hz over the SPEED range, about 11 dB level swing at
full INTENSITY. The oscillator's neon current (up to about 4.4 mA) loads node B and reaches the
output stage through the screens, as in the circuit; with INTENSITY at zero the level swing
stays below 0.3 dB. With the oscillator running the model's mean V5B cathode voltage is about
25 V against 17 V printed; the neon and LDR values are estimates (no data exist for the
Fender opto coupler).

## Output stage

| Position | Value | Source |
|---|---|---|
| 4x 6L6GC | two per side in parallel, 1500 grid stopper and 470 (1 W) screen resistor each, cathodes grounded, screens on node B | [F], law [S] |
| Bias | -52 V printed; modelled as a fixed source (the bias supply has a 50 uF reservoir behind 27k / 10k) | [F] |
| Grid current | 1 mA/V^2 per valve behind its 1500 stopper | estimate |
| Output transformer | 2000 CT : 4 ohm, Lp 2.50 H, DCR 22.8 / 0.41 ohm, core knee from the 100 W / 70 Hz / 1 % rating, leakage 1.31 mH | [HW] |
| Primary capacitance / core loss | 250 pF anode to anode / 25 x Zaa | estimates as the other amps |

6L6GC fit (Sylvania 1959 table, `reference-data/6l6gc-sylvania/`): the softplus space-charge
law with knee and slope of the 6V6GT model, mu 7.56. Class-A rows within 3 % (plate current)
and 7 % (gm); class-AB1 pair power within 14 %. Idle current at -52 V and 450 V: 20.1 mA per
valve.

Output power into 4 ohm resistive, 440 Hz, Vibrato VOLUME 0.6: 90 W before the THD passes
10 % (Fender catalog of the time: 85 W RMS; 1750W rating 100 W); about 125 W fundamental and
harmonics at full overdrive. Output impedance from the 4 -> 8 ohm rise: 3.5 ohm.

## Supply

| Position | Value | Source |
|---|---|---|
| Rectifier | silicon full wave, 0.8 V forward drop | [F] |
| Power transformer | 332.63 V EMF per half, 16.29 ohm per half (HV copper plus primary referred), 120 V mains | [HP] |
| A (OT centre tap) | 2x 70 uF / 350 V in series (35 uF), 2x 220k | [F] |
| A -> B (6L6GC screens, reverb driver, vibrato) | choke 4 H / 108 ohm, 20 uF | [F], [HC] |
| B -> C (phase inverter) | 1k, 20 uF | [F] |
| C -> D (preamp) | 4.7k, 20 uF | [F] |

Nothing is fitted. Model idle point against [F] (Fender prints +/- 20 %): A 452.1 (460),
6L6GC anodes 450.8 (460), screens 449.5 (458), C 437.7 (450), D 400.6 (410); V1A / V2A anodes
265.1 (260 / 250), cathodes 2.03 (2.0); V1B / V2B anodes 271.0 (270 / 240), cathode 2.13
(2.0); V4A / V4B anodes 271.0 (275 / 280), cathode 2.13 (2.0); phase-inverter anodes 246.0 /
240.6 (245 / 235), cathode 97.2 (100), tail 95.2 (98); reverb driver cathode 7.3 (8.6) V.

## Controls

Normal: BRIGHT, VOLUME, TREBLE, MIDDLE, BASS. Vibrato: BRIGHT, VOLUME, TREBLE, MIDDLE, BASS,
REVERB, SPEED, INTENSITY. Input 1 / Input 2 of both channels, and the REVERB and VIBRATO
pedals, as on the original; no presence or master control.

## Cabinet

Factory cabinet "Blackface 2x12": two Jensen C12N, 8 ohm each, in parallel on the 4 ohm
output, in the simulated open-back 2x12 cabinet (see `simulated-cabinets.md`). The output
stage sees the two voice coils as one equivalent driver of the same simulation: Re 3.025 ohm,
Le 0.45 mH, Bl 10.46 Tm, Mms 2 x 29.9 g, Cms 66 / 2 um/N, Qms 7.52 [J]. The level calibration
counts two drivers.

The inductance of the voice coil is lossy (eddy currents in the pole piece): 0.069 mH in series
with three R || L sections, fitted to the published C12N impedance curve
(`reference-data/deluxe-cabinet/`) and scaled with the driver's Le. It sets the height of the
voltage spike the output transformer produces when the valves cut the speaker current off.
