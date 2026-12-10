# Class-A 30 Treble '63: reference (issues #16, #17, #18)

The Class-A 30 Treble '63 follows the JMI drawings of the Vox AC30 with Top Boost listed
below. Manufacturer and model names identify the source circuit only.

## Reference revision

| Part of the circuit | Drawing | Date |
|---|---|---|
| Normal/Brilliant preamp, mixer, phase inverter, output stage, supply | JMI OS/065 issue 4, "VOX AC30/36 amplifier circuit NORMAL" | 11-9-64 |
| Top Boost unit (V2, Treble/Bass network) | JMI OS/010 issue 3 | 15-2-65 |

Both drawings were read from the scans on voxac30.org.uk (opened in a browser and
read off screenshots; the scans are not stored here). Modification notes printed
on OS/065 issue 4 and applied: R24 was 80 R, now 50 R; the 290 V node was 265 V;
R5/R6 were 100k, now 220k; R74 deleted. On OS/010: "0.022 cap was .03".

Not original and marked as such in the code:

- **No master**: the original (AC30/6) has none, so the plugin has none for this amp
  (knob hidden, `RigManager` holds the EL84 input attenuator at 1.0). Original
  controls: Top Boost = Brilliant volume (VR2), Bass, Treble, Cut (on the Middle
  slot, clockwise = more cut). `PowerampEL84::setMaster()` only remains for hybrid
  rigs with a foreign preamp.
- The blue-pen "neg feedback 1M + 0.1 uF" on the OS/065 scan is a later
  handwritten addition and is not modelled (the original has no global feedback).

## Component values in the model

### Preamp (`src/dsp/circuits/preamps/ClassA30Preamp.h`)

| Position | Value | Model |
|---|---|---|
| R1/R2 (Brilliant input stopper) | 68k | TriodeStage Rg |
| R3 grid leak | 1M | RigManager input spec |
| R5 anode (V1 Brilliant) | 220k from the 290 V node | TriodeStage Ra, Vb 290 |
| R4 / C1 shared cathode | 1k5 / 25 uF | 3k / 12.5 uF seen by one triode (the other idles at the same current) |
| C3 / VR2 | 500 pF / 500k log (Brilliant volume = Gain) | TriodeStage Cout/RL |
| 100 pF across VR2 top-wiper | 100 pF (OS/010) | bright-cap filter |
| V2a anode / cathode | 100k from 290 V TB node / 1k5 + 25 uF | V2 pair solve |
| V2b cathode follower | 56k | V2 pair solve, output resistance from its operating point |

### Treble boost network, mixer, phase inverter, Cut (`ClassA30PhaseInverter.h`)

One nodal network with six nonlinear ports, see the netlist in the header.
Values: 50 pF, Treble 1M log, Bass 1M log, 100k, 2x 22 nF, 10k, R9 220k, R7 220k,
C5 47 nF, R8/R17 1M, R16 1k2, R15 47k, R18/R19 100k, C6/C9 0.15 uF, R20/R21 220k,
VR3 250k log + C10 4.7 nF, R22/R23/R27/R28 1k5 per EL84.
Normal volume and Vib/Trem volume sit at zero (Normal and Vib channels are not
modelled).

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
| Vib/Trem section (V7, V8, V9) on C40 via R42 22k | 4.6 mA DC | OS/065: decoupled node 218 V from V7a (140 V + 147k x 1.2 V / 2.2k) and V7b (200 V + 22k x 18 V / 24.2k), (320 - 218) V / 22k |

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
| EL84 cathode at 30 W | 12.5 V | 11.6 V at 30 W |
| V1 cathode / anode | 1.6 / 170 V | 1.50 / 180.0 V |
| V2a anode, V2b cathode | 180 / 180 V | 185.8 / 185.4 V |
| Rated output | 30 W | 30 W at 5.5 % THD; 39.2 W at full drive (11 % THD) |

The printed values are valve-voltmeter readings without a stated tolerance; the
tests use +-10 %. The PI cathode/tail sit highest: the nominal GE 12AX7 table
(which matches the GE sheet within its held-out error at this point) draws more
tail current than the valve that was measured in 1964; the printed values would
need about 40 % less triode current at Vgk -1.5 V / Vpk 170 V, i.e. specimen
spread, not a table error. The table is not retuned to the annotation.
Until issue #53 the supply also lacked the DC load of the Vib/Trem section
(V7, V8 MOD, V9 oscillator), which OS/065 feeds from C40 through R42 22k. Its
4.6 mA lower the 320 V node by about 2.7 V and the PI tail from +10.0 % to +9.2 %;
the tail is tested at the common 10 % again.

The sheet prints the rating (30 W) and the EL84 cathode at that output, but no
distortion figure. The test drives the stage to 30 W and checks the cathode there.
The old definition "power at 5 % THD" is not usable: the crossover distortion of
this zero-NFB stage sits at 5-6 % over a wide middle range, so that point jumped
from 33 W to 18 W with the #46 refit while the power at any given drive stayed
the same (full drive 39.8 W before, 39.7 W after).

The phase inverter's small-signal response (Treble/Bass/Cut at 100 Hz, 1 kHz,
5 kHz) matches an independent complex nodal calculation of the same netlist within
0.02 dB / 0.05 deg; a crossed anode coupling (mutation) shows up as 180 deg.

## Model boundaries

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
  Sensitivity (issue #44): with a resistive load 50..800 pF change the output by
  -43 dB or less (null). With the voice-coil inductance it sets the cut-off
  flyback at heavy drive (peaks change by up to 10 %, full-band null down to
  -17 dB at 100 V drive), but below 5 kHz the null stays at -41 dB or lower.
- **Not from the original documents:** 50k anode-to-anode core-loss resistance
  (about 100 R at the 8 R tap). It damps the ringing of that capacitance with the
  voice coil while both sides are cut off (blocking at high volume); without it
  the output showed spikes up to 1.7x the normal peak. With it the source
  impedance at the 8 R tap is about 47 R (valves 88 R || 100 R).
  Sensitivity (issue #44): this is the unsourced value that matters most. 25k
  lowers the output peak by about 4 % (null -29 dB), 100k raises it by about 2 %
  (null -35 dB), and it sets the damping of the speaker.
- Voice-coil load in the output solve: Re/Le of the selected cabinet (backward
  Euler companion), in series with the speaker back-EMF. The source impedance
  at the 8 R tap is about 47 R (valves ~88 R in parallel with the 100 R core
  loss), so 88 % of the back-EMF appears at the terminals.
- EL84 control-grid current uses the project's generic square law. Issue #44
  checked Mullard 454-1..4, Philips EL84 (1955/57) and Tesla EL84 (1959): none
  publishes positive-grid curves, so there is nothing to fit. The only datasheet
  figure is -Vg1 (Ig1 = +0.3 uA) max 1.3 V (Philips limiting values), which the
  law meets. In this amp the source impedance of the phase inverter plus the 1k5
  stoppers limits the grid current, not the law: kGridK x0.25 / x4 changes the
  output by -37 / -42 dB or less (null, resistive and voice-coil load) and the
  cathode bias by 0.2 V or less (`docs/reference-data/ac30-spice/sensitivity.py`).
- The EL84 law is fitted to the Mullard sheets and the Philips push-pull tables
  (2x EL84, 8k a-a, 250 V and 300 V; issue #46) and checked in
  `tests/test_class_a30_output.cpp`. Class AB with Rk 130 R (cathode bias, as in the
  original): anode current per valve within 6.4 %, output power within 7.1 %,
  quiescent screen current within 4.3 %, under full drive the screen current up to
  21 % high. Class B with fixed bias (near cutoff): anode current within 7.3 %
  (before #46: 32-44 % high). Class B output power stays about 20 % high; Mullard's
  own anode family implies the same, so the two sheets disagree there.
- Triodes: GE 12AX7 table in the PI, Koren 12AX7 in the preamp; the V1 coupling
  load is not fed back into the V1 solve.
- Pot taper: the project's audio-log approximation (w^3).
- Normal channel, Vib/Trem channel and the vibrato oscillator are not modelled as
  signal stages. The Vib/Trem section's DC current (4.6 mA, from the printed
  voltages) is a constant load on C40; its vibrato-rate modulation is not modelled.
