# Class-A 30 Treble '63: reference and component values

The Class-A 30 Treble '63 follows the JMI drawings of the Vox AC30 with Top Boost listed
below. Manufacturer and model names identify the source circuit only.

## Reference revision

| Part of the circuit | Drawing | Date |
|---|---|---|
| Normal/Brilliant preamp, Vib/Trem channel, mixer, phase inverter, output stage, supply | JMI OS/065 issue 4, "VOX AC30/36 amplifier circuit NORMAL" | 11-9-64 |
| Top Boost unit (V2, Treble/Bass network) | JMI OS/010 issue 3 | 15-2-65 |

Both drawings were read from the scans on voxac30.org.uk (the scans are not stored here).
The model uses the values after the modification notes printed on the drawings: OS/065
issue 4 gives R24 50 R, the 290 V node, R5/R6 220k and no R74; OS/010 gives 0.022 uF where
the drawing notes ".03".

Controls: Brilliant volume (VR2, on the Gain slot), Bass, Treble, Cut (on the Middle slot,
clockwise = more cut), Normal volume (VR1), Vib/Trem volume (VR4), Vib/Trem speed (SW1,
three positions as drawn), Vib/Trem switch (SW3) and the footswitch (SW2, on the Tremolo
button). The input selector picks the jack: Brilliant, Normal, Vib/Trem, or Brilliant with a
second channel through a Y cable (both grid circuits in parallel, grid leak 500k). Every
channel's volume control works whichever jack is used, as in the original mixer; volumes of
unused channels load the mixer only. Saved projects without these settings load with the
Brilliant input and both new volumes at zero. No master, as in the original (AC30/6): `RigManager` holds the EL84
input attenuator at 1.0. The blue-pen "neg feedback 1M + 0.1 uF" on the OS/065 scan is a
later handwritten addition; the model has no global feedback, like the printed circuit.

## Component values in the model

### Preamp (`src/dsp/circuits/preamps/ClassA30Preamp.h`)

| Position | Value | Model |
|---|---|---|
| R1/R2 (Brilliant input stopper) | 68k | Brilliant network (`ClassA30Brilliant.h`) |
| R3 grid leak | 1M | RigManager input spec |
| R5 anode (V1 Brilliant) | 220k from the 290 V node | Brilliant network |
| R4 / C1 shared cathode | 1k5 / 25 uF | 3k / 12.5 uF seen by one triode (the other idles at the same current) |
| C3 / VR2 | 500 pF / 500k log (Brilliant volume = Gain) | Brilliant network, loaded by the grid current of V2a |
| 100 pF across VR2 top-wiper | 100 pF (OS/010) | Brilliant network |
| V2a anode / cathode | 100k from 290 V TB node / 1k5 + 25 uF | Brilliant network |
| V2b cathode follower | 56k | Brilliant network, output resistance from its operating point |

### Treble boost network, mixer, phase inverter, Cut (`ClassA30PhaseInverter.h`)

One nodal network with six nonlinear ports, see the netlist in the header.
Values: 50 pF, Treble 1M log, Bass 1M log, 100k, 2x 22 nF, 10k, R9 220k, R7 220k,
C5 47 nF, R8/R17 1M, R16 1k2, R15 47k, R18/R19 100k, C6/C9 0.15 uF, R20/R21 220k,
VR3 250k log + C10 4.7 nF, R22/R23/R27/R28 1k5 per EL84.
The Normal and Vib/Trem volume pots feed the mixer as their wiper sources: VR1 through R7
220k into the mixer node, VR4 through C7 0.047 uF into the second PI grid, each with the
pot's own wiper source resistance.

### Normal channel (`ClassA30Preamp.h`)

| Position | Value | Model |
|---|---|---|
| R12/R13 input stoppers, R14 grid leak | 68k, 1M | TriodeStage Rg, RigManager input spec |
| V1b anode R6 | 220k from the 290 V node (170 V) | TriodeStage Ra |
| Cathode R4/C1 shared with V1a | 1k5 / 25 uF | as V1a |
| C2 / VR1 | 0.047 uF / 500k log | TriodeStage Cout/RL |
| R7 | 220k to the mixer | PI network stamp |

### Vib/Trem channel (`ClassA30VibTrem.h`)

Two nodal networks (`TriodeNodalNetwork.h`): the audio path at the oversampled rate and the
oscillator with its splitter at about 12 kHz; the splitter outputs drive the modulator grid
resistors as sources. Both side channels run at every volume setting, as in the amp; the volume
pots only set how much reaches the mixer.

| Position | Value |
|---|---|
| R31/R32 stoppers, R33 grid leak | 68k, 1M |
| V7a (12AX7): cathode 2k2 + C17 25 uF, anode R38 47k + R39 100k to node B, C18 0.01 uF | 140 V anode, 1.2 V cathode printed |
| V7b cathodyne (12AX7): R48 22k anode, R47 2k2 + R46 22k cathode, R45 1M grid leak | 200 V / 18 V printed |
| Phase network 1: C26 500 pF + R58 68k from V7b anode; R55 330k \|\| C23 100 pF from cathode; R54 180k \|\| C22 200 pF to ground | |
| Phase network 2: C27 2.2 nF + R59 68k; R57 330k \|\| C25 500 pF; R56 180k \|\| C24 750 pF | |
| V8 modulator (12AU7): C20/C21 0.1 uF, R49/R52 470k from the LFO, R50/R53 1M, common cathode R51 1k5 unbypassed, anodes R43/R44 10k | 75 V anodes, 3 V cathode printed |
| R41 47k \|\| C41 0.047 uF, R40 15k to node B | |
| Tremolo: C38 0.1 uF from phase network 2 to ground through SW3 | |
| Output: C12-C15 4.7 nF in series, shunts R35-R37 1M, VR4 500k log, C7 0.047 uF to PI grid 2 | |
| V9a phase-shift oscillator (12AX7): R60 270k, C28-C30 0.01 uF, R66/R67 1M to the footswitch return, SW1 R63 330k / R64 560k / R65 1M, R68 3k9 + 25 uF | 120 V anode, 1.7 V cathode printed |
| LFO filter: R61 220k, C32 0.1 uF, C33 0.1 uF, R69 750k, C36 22 nF, VR5 500k depth preset + R73 150k, C35 0.1 uF | |
| V9b cathodyne splitter (12AX7): R62 22k, R70 1k5 + R72 22k, R71 560k, C34/C37 0.1 uF to the modulator grid resistors | 195 V / 26 V printed |

Values after the LOC notes printed on OS/065 (7-2-61: R38 47k, R39 100k, R40 15k, R69 750k).
The 12AU7 uses the Koren law (mu 21.5); the 12AX7 stages use the GE table.

### Output stage (`PowerampEL84.h`)

4x EL84 (Mullard law, `EL84DataSheet.h`, data in `reference-data/el84-mullard/`),
R25/R26/R29/R30 100 R screen resistors, common cathode R24 50 R || C11 250 uF,
OT 4k anode-to-anode, 8 R tap.

### HT supply (`ClassA30PowerSupply.h`)

| Position | Value | Source |
|---|---|---|
| Mains transformer secondary | 280-0-280 V, 160 mA | OS/065 |
| Rectifier | GZ34 | OS/065; law from the Mullard GZ34 sheet |
| C39 reservoir (OT centre tap) | 16 uF | OS/065 |
| CH1 | 20 H, 500 R | OS/065 gives 10-20 H 100 mA; DC resistance from the Radiospares label (voxac30.org.uk) |
| C40 (320 V node: screens, R10/R11, Top Boost feed) | 16 uF | OS/065 |
| R11 / C8 (PI node) | 22k / 8 uF | OS/065 |
| R10 / C4 (V1 node, 290 V) | 22k / 8 uF | OS/065 |
| Top Boost feed | 10k / 32 uF | OS/010 |
| R42 / C19 (Vib/Trem node B) | 22k / 32 uF | OS/065; load = the simulated V7, V8 and V9 currents |

Sag, rail ripple and bias shift come only from these parts; there is no sag curve.

## Measured against the reference (tests/test_class_a30_output.cpp)

| Quantity | Printed | Model |
|---|---|---|
| 320 V node | 320 V | 317.2 V |
| V1 node | 290 V | 295.0 V |
| Top Boost node | 290 V | 275.1 V |
| PI anodes | 230 V | 225.0 V |
| PI cathodes | 56.5 V | 61.6 V (+9.0 %) |
| PI tail | 55 V | 60.0 V (+9.2 %) |
| EL84 cathode, quiescent | 10 V | 10.3 V |
| EL84 cathode at 30 W | 12.5 V | 11.2 V at 30 W |
| V1 cathode / anode | 1.6 / 170 V | 1.50 / 180.0 V |
| V2a anode, V2b cathode | 180 / 180 V | 185.8 / 185.4 V |
| Rated output | 30 W | 30 W at 6.7 % THD; 40.8 W at full drive (11 % THD) |

The printed values are valve-voltmeter readings without a stated tolerance; the
tests use +-10 %. The PI cathode/tail sit highest: the nominal GE 12AX7 table
(which matches the GE sheet within its held-out error at this point) draws more
tail current than the valve that was measured in 1964; the printed values would
need about 40 % less triode current at Vgk -1.5 V / Vpk 170 V, i.e. specimen
spread, not a table error. The table is not retuned to the annotation.

Vib/Trem section (footswitch off, i.e. oscillator stopped, to compare with the static
readings):

| Quantity | Printed | Model |
|---|---|---|
| V7a anode / cathode | 140 / 1.2 V | 130.8 / 1.25 V |
| V7b anode / cathode | 200 / 18 V | 197.8 / 16.6 V |
| V8 anodes / cathode | 75 / 3 V | 73.4 / 3.15 V |
| V9a anode / cathode | 120 / 1.7 V | 122.1 / 1.33 V |
| V9b anode / cathode | 195 / 26 V | 193.7 / 21.8 V |
| Node B | - | 214.1 V, 4.7 mA through R42 |
| Oscillator, slow / medium / fast | - | 5.7 / 6.8 / 8.1 Hz |

The V9 cathode readings are reported, not gated: the printed V9a anode voltage and R60 give
(218 - 120) V / 270k = 0.36 mA, i.e. 1.4 V on R68, so the printed 1.7 V does not fit the
printed anode voltage and resistors; the V9b pair (195 V / 26 V) needs 1.1 mA at Vgk -1.6 V,
where the nominal GE 12AX7 table gives about 0.9 mA (valve spread, as for the PI).
All other Vib/Trem readings are within 10 %. A 12AU7 check against the RCA typical
operation points is within 7 %.

The sheet prints the rating (30 W) and the EL84 cathode at that output, but no
distortion figure. The test drives the stage to 30 W and checks the cathode there.
The model stays 1.3 V below the printed 12.5 V, which fails the +-1 V limit. The printed
value needs 250 mA of cathode current. Nominal valves draw less: the Philips class AB table
(300 V, 8k per pair, Rk 130) gives 57 mA per valve at 17 W, so 228 mA for two pairs at
34 W, or 11.4 V across 50 R. The model gives 11.4 V at 33 W into 8 R and reaches 12.5 V
only at about 40 W. The valve law is not retuned to the annotation.
"Power at 5 % THD" is not a usable criterion for this stage: the crossover distortion of
the zero-NFB stage sits at 5-6 % over a wide middle range.

The phase inverter's small-signal response (Treble/Bass/Cut at 100 Hz, 1 kHz,
5 kHz) matches an independent complex nodal calculation of the same netlist within
0.02 dB / 0.05 deg; a crossed anode coupling (mutation) shows up as 180 deg.

## Approximations

- Output transformer ideal (no leakage, magnetising inductance, loss or saturation
  data exist for the Woden/Albion parts). Mains transformer ideal (no winding
  resistance data).
- **Not from the original documents:** 200 pF anode-to-anode shunt capacitance
  (EL84 outputs plus OT winding), referred to the secondary. When one side cuts off,
  the voice-coil inductance needs a current path; without one the ideal model has
  no bounded solution and produces flyback of several kV. 200 pF is a typical
  guitar-OT value; its resonance with the voice coil lies above 20 kHz.
  Only the valve share is sourced: Ca 6.5 pF per EL84 (Philips), two per side in
  series a-a = 6.5 pF; the Woden/Albion winding capacitance is not documented.
  Sensitivity: with a resistive load 50..800 pF change the output by
  -43 dB or less (null). With the voice-coil inductance it sets the cut-off
  flyback at heavy drive (peaks change by up to 10 %, full-band null down to
  -17 dB at 100 V drive), but below 5 kHz the null stays at -41 dB or lower.
- **Not from the original documents:** 50k anode-to-anode core-loss resistance
  (about 100 R at the 8 R tap). It damps the ringing of that capacitance with the
  voice coil while both sides are cut off (blocking at high volume); without it
  the output would show spikes up to 1.7x the normal peak. With it the source
  impedance at the 8 R tap is about 47 R (valves 88 R || 100 R).
  Sensitivity: this is the unsourced value that matters most. 25k
  lowers the output peak by about 4 % (null -29 dB), 100k raises it by about 2 %
  (null -35 dB), and it sets the damping of the speaker.
- Voice-coil load in the output solve: Re and Le of the selected cabinet, Le with
  eddy-current loss (`VoiceCoil.h`: shape of the published Jensen C12N impedance scaled to the
  driver's Le, the same assumption as in the simulated cabinets; no impedance curve of the
  Celestion Blue is published), backward Euler, in series with the speaker back-EMF. The source impedance
  at the 8 R tap is about 47 R (valves ~88 R in parallel with the 100 R core
  loss), so 88 % of the back-EMF appears at the terminals.
- EL84 control-grid current uses the project's generic square law. Mullard 454-1..4, Philips EL84 (1955/57) and Tesla EL84
  (1959) publish no positive-grid curves, so there is nothing to fit. The only datasheet
  figure is -Vg1 (Ig1 = +0.3 uA) max 1.3 V (Philips limiting values), which the
  law meets. In this amp the source impedance of the phase inverter plus the 1k5
  stoppers limits the grid current, not the law: kGridK x0.25 / x4 changes the
  output by -37 / -42 dB or less (null, resistive and voice-coil load) and the
  cathode bias by 0.2 V or less (`docs/reference-data/ac30-spice/sensitivity.py`).
- The EL84 law is fitted to the Mullard sheets and the Philips push-pull tables
  (2x EL84, 8k a-a, 250 V and 300 V) and checked in
  `tests/test_class_a30_output.cpp`. Class AB with Rk 130 R (cathode bias, as in the
  original): anode current per valve within 6.4 %, output power within 7.1 %,
  quiescent screen current within 4.3 %, under full drive the screen current up to
  21 % high. Class B with fixed bias (near cutoff): anode current within 7.3 %. Class B output power stays about 20 % high; Mullard's
  own anode family implies the same, so the two sheets disagree there.
- Triodes: GE 12AX7 table in the PI, Koren 12AX7 in the preamp; the coupling
  load of the Normal channel (C2/VR1) is not fed back into the V1b solve.
- Pot taper: the project's audio-log approximation (w^3).
- **Not printed on OS/065:** the depth preset VR5 is set to 100k, which keeps the V8
  modulator grids out of grid current at the slowest speed with about 0.3 V margin for the
  audio signal (at 250k
  they conduct on every LFO peak and the channel knocks at twice the LFO rate); the V9a
  cathode capacitor is 25 uF (value hidden on the scan), and C41 is 0.047 uF (the drawing
  prints .005 with a LOC note that it was changed; voxac30.org.uk gives 0.047 uF for
  production amplifiers). R47 reads 2k2 on the scan.
- The oscillator network runs at about 12 kHz and its splitter outputs reach the modulator
  as ideal sources (linear interpolation); the C34/C37 coupling to R49/R52 is solved in the
  oscillator network with the modulator grid circuits as its load.
