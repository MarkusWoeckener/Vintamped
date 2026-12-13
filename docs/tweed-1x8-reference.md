# Tweed '58 1x8 (after the 5F1 schematic): schematic position -> model

The model follows the Fender 5F1 schematic (tweed narrow-panel combo, one 12AX7, one 6V6GT,
5Y3GT rectifier, one 8" speaker). Code: `src/dsp/circuits/Tweed1x8Amplifier.h` (signal path
and output stage) and `src/dsp/circuits/poweramps/Tweed1x8PowerSupply.h` (supply). Tests:
`tests/test_tweed_1x8.cpp`.

## References

- **[F]** Factory drawing "Champ-Amp schematic, Model 5F1" (as reproduced on
  robrobinette.com/How_Amps_Work.htm; URL and SHA-256 in
  `reference-data/third-party-sources.md`). Values printed on it: inputs 68k/68k and 1 MEG,
  12AX7 plate loads 100k (2), cathode resistors 1500 (2, V1a not bypassed), coupling
  capacitors .02-600 (2), 1 MEG volume, 22k feedback from the speaker side of the OT to the
  V1b cathode, 220k 6V6 grid leak, 470 ohm || 25-25 at the 6V6 cathode, supply 16-450 at the
  rectifier, 10k to the 6V6 screen node (8-450), 22k to the 12AX7 plate node (8-450), 5Y3GT,
  .05-600 mains capacitor. All values below that [F] prints are taken from it.
- **[S]** 5F1 schematic with voltage annotations and component designators, as explained by
  R. Robinette, "How Tube Amps Work" (robrobinette.com/How_Amps_Work.htm) and
  "Reading Tube Amp Schematics" (robrobinette.com/Reading_Tube_Amp_Schematics.htm):
  R1 1M grid leak at input 1, R2/R3 68k, R4/R6 1.5k cathode resistors (V1a and V1b, separate
  cathodes), C1 .02/.022 uF, 1M volume, R8 470 ohm and C6 25 uF at the 6V6 cathode, R10 10k
  2 W, R13 feedback resistor from the speaker jack to the V1b cathode (pin 8), a 16 uF 475 V
  filter capacitor, B+1 360 V (OT primary), B+2 325 V (6V6 screen, pin 4), B+3 250 V (V1),
  power transformer 325-0-325 VAC, 6.3 V and 5 V heaters, 5Y3 rectifier. The V1a cathode
  has no bypass capacitor in the original ("adding one is a common modification").
- **[K]** (cross-check only) Parts list of a 5F1 replica kit (StewMac "'57 Mini Tweed 5W amp kit" instructions,
  eyelet board): 100k plate loads (2), 1.5k (2), 68k (2), 1M, 220k (6V6 grid leak), 22k (2:
  speaker feedback and B+2 -> B+3), 10k 2 W, 470 ohm 1 W, 25 uF (1, at the 6V6 cathode),
  .022 uF (2), filter capacitors 16 uF (B+1), 8 uF (B+2), 8 uF (B+3), 1M volume pot, 4 ohm 8"
  speaker. Agrees with [F] except the coupling capacitors (.022 uF in the kit, .02 uF on the
  factory drawing; the model uses .02 uF).
- **[HM]** Hammond 1750C, drop-in replacement for the original single-ended output transformer
  (Hammond 1750 series list: Champ, 5C1/5E1/5F1, AA764/AB764; drawing
  hammfg.com/files/parts/pdf/1750C.pdf): 5000/8000 ohm : 3.2 ohm, 5 W, 50 mA DC,
  70 Hz - 15 kHz (0/-1 dB), distortion < 1 % at 70 Hz. Drawing values used for the 8000 ohm
  winding: primary inductance 20.42 H (1 kHz, 1 V), primary DCR 255.84 ohm, secondary DCR
  0.295 ohm, leakage inductance 74.48 mH. The drawing's table did not come through as text
  with its row labels; the assignment to the 8k winding (the larger inductance, the larger
  DCR and leakage) is an inference.
- **[TAD]** Tube Amp Doctor replacement for the 5F1 output transformer (125A3A type): 8.2k :
  4 ohm, 35 mA, 5 W. Confirms the 8 k tap of the 1750C as the original ratio.
- **[R]** RCA 6V6GT typical-operation table, fitted in `reference-data/6v6gt-rca/` (shared
  with the Blackface '65 Reverb).
- **[Y]** 5Y3GT ratings and typical operation (TubePad 5Y3GT chart, qsl.net/wd4nka): tube
  drop 50 V at 125 mA per plate; capacitor input 350 VAC per plate, 20 uF, 50 ohm per plate:
  390 V at 62.5 mA, 360 V at 125 mA.
- **[GE]** GE 12AX7 average plate characteristics (`reference-data/ge12ax7/`), interelectrode
  capacitances Cgk 1.6 pF, Cgp 1.7 pF per section (RCA 12AX7).
- **[J]** Jensen P8R product page (jensentone.com/vintage-alnico/p8r): 4 ohm Thiele-Small
  table Re 3 ohm, Le 0.21 mH, Fs 129 Hz, Qms 8.67, Qes 3.09, Mms 9.3 g, Cms 164 um/N,
  Bl 3.72 Tm, Sd 213.8 cm2, Xmax 1 mm, 94.1 dB 1 W/1 m, 25 W.

## Signal path (`Tweed1x8Amplifier.h`)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| INPUT 1 / INPUT 2, R2/R3 | 68k each, R1 1M | input 1: 1M leak, 34k series (both 68k in parallel); input 2: 68k/68k divider (V/2 at the grid, 136k load, 34k Thevenin) | [F] |
| V1a 12AX7 | GE table, C1 bicubic | node network | [GE] |
| V1a plate load | 100k from B+3 | | [F] |
| V1a cathode R4 | 1.5k, not bypassed | | [F] |
| C1 | .02 uF | trapezoidal | [F] |
| VOLUME | 1M, audio taper, CCW to ground, wiper to V1b grid | `pedals::taper::audio` | [F] |
| V1b Miller capacitances | Cgk 1.6 pF, Cgp 1.7 pF | inside the network | [GE] |
| V1b plate load | 100k from B+3 | | [F] |
| V1b cathode R6 | 1.5k | | [F] |
| R13 speaker feedback | 22k from the speaker jack to the V1b cathode | | [F] |
| C2 | .02 uF | | [F] |
| 6V6 grid leak R9 | 220k | | [F] |
| 6V6GT | RCA table fit (`Tube6V6GT`) | anode behind the OT copper, screen on B+2 | [R][S] |
| 6V6 cathode R8 / C6 | 470 ohm / 25 uF | | [F] |
| Output transformer | 8000 : 3.2 ohm, 20.42 H, 255.84 / 0.295 ohm DCR, 74.48 mH leakage | single-ended, DC pre-magnetised core | [HM] |
| Primary winding capacitance | not published | 500 pF (estimate as for the Tweed 4x10 transformer, `tweed-ot-parasitics.md`) | - |
| Speaker | P8R 4 ohm: Re 3 ohm, Le 0.21 mH | voice coil inside the solve, motional EMF from the speaker model | [J] |

Grid current of all three valves uses the project's generic square law (1 mA at 1 V).

### Single-ended output transformer

The whole plate current flows through the primary, so the idle current pre-magnetises the
core. The magnetising branch is `OutputTransformerFluxCore`'s law
iM(lambda) = lambda / Lp * (1 + (lambda / lambdaKnee)^8) around the DC flux. The knee is not
published; `kneeFromRatingWithDC` places it so that the core alone gives 1 % THD at the
1750C rating (5 W, 70 Hz) with the rated 50 mA DC flowing (current-source drive into the
8 k reflected load). Result: knee 2.76 V*s; idle flux 0.78 V*s. Saturation is asymmetric and
starts on the half-wave with more plate current.

Without a resistive or capacitive path across the primary, a pentode at cut-off (a current
source) would feed only inductive branches (magnetising and leakage/voice-coil inductance)
and the flyback voltage would be unbounded; the estimated winding capacitance bounds it.

## Power supply (`poweramps/Tweed1x8PowerSupply.h`)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Power transformer, high voltage | 325-0-325 VAC (117 VAC mains) | `highVoltageRms`, `mainsRms` | [S] |
| Power transformer, winding resistance | not printed | 245 ohm per half, **fitted** to B+1 = 360 V | [S] |
| V3 5Y3GT | full wave | I = k V^1.5, k from 50 V at 125 mA | [Y] |
| B+1 filter (OT primary) | 16 uF | trapezoidal | [F] |
| R10 B+1 -> B+2 | 10k 2 W | | [F][S] |
| B+2 filter (6V6 screen) | 8 uF | | [F] |
| R11 B+2 -> B+3 | 22k | | [F] |
| B+3 filter (V1 plate loads) | 8 uF | | [F] |

The 5Y3 law reproduces the data sheet's capacitor-input operation within 2.5 % (399.7 V at
62.5 mA, 357.8 V at 125 mA).

## Results against the schematic (`tweed_1x8_tests`)

| Quantity | Schematic | Model |
|---|---|---|
| B+1 | 360 V | 360.0 V (fitted) |
| B+2 | 325 V | 312 V |
| B+3 | 250 V | 270 V |
| V1 plates | ~170 V | 176 / 173 V |
| 6V6 cathode | ~19-20 V | 19.2 V (38 mA plate current, 12.6 W plate dissipation) |

Clean output reaches about 4 W into the 4 ohm load before the 6V6 clips; at 1 W the 2nd
harmonic is the strongest distortion product (-39 dB, 3rd -47 dB).

## Numerics

One Newton solve per sample at the oversampled rate with 11 unknowns (V1a grid, cathode and
plate; volume pot top and wiper; V1b cathode and plate; 6V6 grid and cathode; primary
voltage; speaker current). The 6V6 plate equation (plate behind the primary copper) is
solved inside each evaluation, so the outer Newton sees the smooth loaded characteristic.
Node-voltage steps are limited to 20 V per iteration. Capacitors, the primary capacitance
and the core flux use the trapezoidal rule, the series inductances of the secondary loop
backward Euler. The supply runs at the same rate with the stage currents of the previous
sample. `reset()` solves the DC operating point and settles the supply.
