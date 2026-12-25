# Brit Graphic 120 '72: sources, values and assumptions

One-channel 120 W head with Baxandall tone controls, a six-position bass switch (F.A.C.) and a
BOOST control in the feedback stage. Code: `src/dsp/circuits/BritGraphicAmplifier.h` (input jack
to speaker terminal), `poweramps/BritEL34PowerSupply.h` (supply). Tests:
`tests/test_brit_graphic.cpp` (`brit_graphic_tests`).

## Sources

- Factory drawing "Orange Amplifier Graphic MK II", 120 watt, 1972 (the reference):
  `Orange_mkii1972.pdf`. Cross-checks: the 1973 and 1974 drawings of the same amplifier and a
  redraw of the 1972 drawing by B. Hickmott (2004). URLs and hashes:
  `reference-data/third-party-sources.md`.
- Replacement-part data where the drawings print no value: TubeAmpDoctor OR120A output
  transformer, Hammond 194F choke, Hammond 1750U and 291KX (scaled, see below), Hammond 1535B
  (resistance of a 2.5 mH inductor).

## Circuit as drawn

| Part | Value |
| :--- | :--- |
| Input | two equal jacks, 68k each to the grid of V1a, 1M grid leak |
| V1a, V1b | ECC83, 220k anode, 2k2 \|\| 50 uF cathode, .068 uF coupling |
| BASS (1M log) | 100k from the coupling capacitor, 2200 pF to the wiper, .022 uF below it, 22k to ground |
| TREBLE (1M log) | 1500 pF from the coupling capacitor, .01 uF to ground, 100k between the two wipers |
| VOLUME | 1M log with 330 pF, straight after the tone network |
| F.A.C. | six positions: .068 uF alone, then 4700, 4700, 2200, 1000 and 330 pF added in series one after the other |
| Echo jacks | 100k to the send, 100k from the return, 100k through to V2a (jacks open), 220k grid leak |
| V2a | half ECC83, 100k \|\| 1000 pF anode, 15k cathode, 15k feedback from the 16 ohm tap |
| BOOST | 1k linear from the V2a cathode to ground, wiper through 2 mH and .47 uF to ground |
| V2b | cathodyne: 100k anode, 1k5 + 100k cathode, 1M grid leak, .068 uF in and out |
| Output valves | 4x EL34, 220k bias feed per side, 2k4 grid and 1k screen resistor per valve |
| Supply | 190-0-190 V, silicon bridge, centre tap to the middle of 2x 100 uF, choke, 2x 32 uF with 2x 100k, 33k + 16 uF to V2, 33k + 16 uF to V1; anodes before, screens after the choke |
| Bias | 36-0-36 V, two diodes, 22 uF, 1k, 22 uF, 22k; no adjustment |

The panel has five controls: BASS, TREBLE, VOLUME, F.A.C., BOOST. There is no middle, presence
or master. The two input jacks are electrically equal, so the plugin has no input selector. The
echo send and return are not used and count as open jacks.

V2a cathode resistor: the 1972 drawing prints 15K; the 1973 and 1974 drawings and the redraw show
1K5. The model uses the printed 1972 value. The resistor lies in parallel with the 1k BOOST pot.

## Model

The path from the jack to the voice coil is one nonlinear system solved per sample: a nodal
network with 27 nodes, eight triode ports (ECC83 datasheet table and grid current), the grid
currents of the two EL34 pairs and the feedback current. Anodes, screens, output transformer and
voice coil are eliminated from the linearised equations in each Newton step. The feedback loop
has no added delay, so the amplifier behaves the same from 48 to 384 kHz. A step Newton does not
solve directly is reached from the previous sample in smaller parts.

## Assumptions (not printed)

- **Output transformer:** 1850 ohm anode to anode and 120 W (TubeAmpDoctor OR120A replacement);
  9.36 H (Hammond 1750U, 8.85 H at 1750 ohm, scaled with the impedance); core knee from "< 1 %
  at 70 Hz" at the rated power; 13 ohm per primary half, 0.11 ohm secondary (from the core and
  winding size, about 3 % copper loss); 10 mH leakage, 250 pF winding capacitance and a core loss
  of 25 times the primary impedance.
- **Mains transformer:** 380 V open circuit across the whole winding as printed, 50 Hz, source
  resistance 34.6 ohm (Hammond 291-series resistance as used for the Brit EL34 '69, scaled with
  the voltage squared).
- **Choke:** 5 H, 115 ohm (Hammond 194F).
- **BOOST inductor:** 8 ohm winding resistance.
- **EL34:** the law of the Brit Lead output stages (Mullard table values). The bias of -47.6 V
  follows from the drawing's bias supply and is not trimmed to a target dissipation.
- **Valve capacitances:** ECC83 1.6 pF anode to grid and grid to cathode; 77 pF at the grids of
  each EL34 pair.
- **Pot tapers:** log pots with 10 % at mid rotation. BOOST linear as printed.
- **F.A.C.:** the capacitor chain counts as one capacitor, so turning the switch makes no click.

## Verification (brit_graphic_tests)

The 1972 drawing prints no operating voltages. The 1974 drawing has the same supply chain and
prints them:

| Quantity | 1974 drawing | Model |
| :--- | :--- | :--- |
| V2 supply node | 370 V | 377 V |
| V1 supply node | 330 V | 330 V |
| V1a / V1b anode | 170 V | 174 V |
| V1a / V1b cathode | 1.2 V | 1.56 V |
| V2b anode | 275 V | 280 V |
| EL34 anodes | 480 V | 511 V |

The tone network, VOLUME, F.A.C. and the BOOST network agree with an independent complex nodal
solution within 1 %. Output into 8 ohm at 440 Hz: 72 W with less than 5 % distortion, 122 W at
full drive (nominal 120 W). Idle current 18 mA per EL34.

| F.A.C. position | 1 | 2 | 3 | 4 | 5 | 6 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| 100 Hz against 4.8 kHz, tone controls at noon | -11.8 dB | -14.6 dB | -18.2 dB | -23.5 dB | -29.6 dB | -37.0 dB |

## Factory cabinet

Brit 30W 4x12 (simulated, four Celestion G12H 30 W, closed back). A surviving 4x12 of August 1972
still has its original T1217 G12H speakers. Outer size 780 x 740 x 370 mm and 18 mm birch
plywood are those of the current PPC412; driver data and estimates are in
`research/speaker-116/params/`.

The strong motor of the G12H (Bl 16 T*m) damps the resonance more than the G12M or the Vintage 30
do: driven by the same voltage, the close microphone gives 6 to 8 dB less at 63 Hz against
1 kHz than the other two closed 4x12 boxes. This depends on the estimated Bl and moving mass.
