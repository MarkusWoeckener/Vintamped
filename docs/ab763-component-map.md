# Blackface '65 Reverb (AB763): schematic position -> model

State: 2026-12-10. Issues #13 (coupled network in the product path), #14 (power supply),
#15 (this table), #30 (Normal channel), #31 (tremolo), #32 (original spring reverb),
work package 8 (6V6GT, output transformer, bias network, reference comparison), #48
(C1-continuous triode law). The model follows the Fender AB763 Deluxe Reverb schematic.
That schematic carries no component reference numbers, so positions are given as tube
stage plus function and printed value.

## References

- **[S]** AB763 Deluxe Reverb schematic with voltage annotations
  (annotated by R. Robinette, robrobinette.com, "Fender Deluxe Reverb AB763").
  Reference voltages there: A ~420 V, B 415 V, C 325 V, D 280 V, bias -35 V.
  The original voltage charts have a +-20 % tolerance.
- **[H]** Hoffman Amps, AB763 Deluxe Reverb layout / parts list
  (filter capacitors 2x16 uF at A, 16 uF at B/C/D, 10k dropping resistors).
- **[L]** sluckey.com AB763 layout (second source for PI and supply values).
- **[D]** Hammond 194A (replacement for the original 125C3A choke): 4 H, 167 ohm, 60 mA DC.
- **[R]** RCA 6V6GT typical-operation table (class A1 180/250/315 V, class AB1 push-pull
  250 V/10k and 285 V/8k), tabulated in TubePad (qsl.net/wd4nka/TOOLS/Manual/6v6gt.html).
  Fit, data and residuals: `reference-data/6v6gt-rca/`.
- **[HM]** Hammond 1750H, drop-in replacement for the original 125A1A / 022640 output
  transformer (Hammond 1750 series list; drawing hammfg.com/files/parts/pdf/1750H.pdf):
  6600 ohm CT : 8 ohm, 20 W, primary DCR 428 ohm, secondary DCR 0.410 ohm, primary inductance
  21.4 H (1 kHz, 1 V), leakage inductance 13.54 mH, 70 Hz - 15 kHz, distortion < 1 % at 70 Hz.
- **[PT]** Hammond 290BX, replacement for the original power transformer (125P23B / 022749):
  660 V CT, 138 mA, 50 V bias tap (at 120 VAC mains).
- **[DI]** 1N4007 SPICE model (Is 7.03 nA, N 1.808).
- **[K]** Koren parameters 12AT7 (mu 60, Kp 300, Kvb 300, Kg1 460, Ex 1.35).
- **[A]** Accutronics part-number and coil tables (amplifiedparts.com "Accutronics Products
  and Specifications", "Spring Reverb Tanks Explained and Compared"; sound-au.com "Care and
  Feeding of Spring Reverb Tanks", tables 1, 3, 4): 4AB3C1B = type 4, input A 8 ohm @ 1 kHz
  (0.81 ohm DC, 1.27 mH, 28 mA RMS rated current), output B 2250 ohm (200 ohm DC, 270 mH,
  typ. 6.5 mV RMS), decay code 3 = long 2.75-4.0 s, spring delays 33/37/41 ms, 10 dB headroom
  above rated current.
- **[V]** Valimaki, Parker, Abel, "Parametric spring reverberation effect", JAES 58 (7/8), 2010
  (stretched all-pass cascade as dispersion model).
- **[N]** NE-2 class neon lamps (manufacturer data, e.g. NE-2U: striking 75-135 V, maintaining
  60-105 V at 2 mA); CdS optocouplers Vactrol VTL5C1/C3/C4 (rise/fall times).

## Power supply (`poweramps/AB763PowerSupply.h`)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Power transformer 125P1A, high voltage | 330-0-330 VAC (117 VAC mains) | `highVoltageRms`, `mainsRms` | [S] |
| Power transformer, winding resistance | not printed | `windingResistance` = 75 ohm, **fitted** to node A = 420 V | [S] |
| Rectifier V7 GZ34 | tube | `TweedPowerSupply::gz34Anode` (both anodes) | Tweed 4x10 model |
| Node A, filter capacitor | 2 x 16 uF parallel | 32 uF, trapezoidal | [H] |
| Choke 125C3A | 4 H, 167 ohm | `chokeHenries`, `chokeResistance` | [D] |
| Node B (screens, V3 driver transformer) | 16 uF | ladder node B | [H] |
| Resistor B -> C | 10 k | ladder | [S][H] |
| Node C (PI) | 16 uF | ladder node C | [H] |
| Resistor C -> D | 10 k | ladder | [S][H] |
| Node D (preamp) | 16 uF | ladder node D | [H] |
| Bias network | see section "Bias network" | `AB763BiasSupply` | [S][PT] |

Predicted (not fitted), measured in test `ab763_tests` (since package 8 with the currents of
the RCA 6V6GT and the bias network): A 417.0 V, B 414.4 V, C 330.1 V, D 277.9 V against
~420 / 415 / 325 / 280 V from [S]. The winding resistance (75 ohm) was not refitted.

## Bias network (`poweramps/AB763BiasSupply.h`, package 8)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Bias tap of the power transformer | not printed | 50 VAC at 120 VAC mains (scaled to 117 VAC), winding 11 ohm (**assumption**: 75 ohm x 50/330) | [PT] |
| Series resistor "BIAS 470 1W" | 470 ohm | in series with the diode | [S] |
| Rectifier diode | silicon | 1N4007 Shockley, half-wave, Newton only while conducting | [S][DI] |
| Filter capacitor "FILTER 25/50" | 25 uF | trapezoidal, node F (= -55 V tap for the tremolo) | [S] |
| Bias pot "10K-L" | 10 k, wiper = "FIXED BIAS -35V" | wiper position chosen so that W is at -35 V at idle (service setting) | [S] |
| Resistor "10K BIAS" | 10 k | from the pot end to ground | [S] |
| 6V6 grid leaks | 2 x 220 k at W | current (o1 + o2 - 2W)/220k from the previous sample | [S] |

Result (`ab763_tests`): pot at 0.23 (share below the wiper), node F -57.0 V against the
printed -55 V (prediction), ripple at the wiper 0.93 V peak-to-peak (60 Hz, half-wave). The
tremolo footswitch (2.2 M) now sits at the simulated node F; its load (~25 uA) is neglected
in the bias network.

## Preamp, Vibrato channel (`preamps/BlackfacePreamp.h`, `preamps/AB763CoupledSystem.h`)

| Schematic position | Value | Model |
|---|---|---|
| Input 1, grid resistors | 2 x 68 k (34 k parallel), 1 M grid leak | `AB763TriodeStage` V2a, Rg 34 k |
| V2a 12AX7 plate / cathode | 100 k / 1.5 k \|\| 25 uF | `AB763TriodeStage` (Newton, double) |
| Tone stack | 100 k slope, 250 pF, 0.1 uF, 0.047 uF, treble 250 k, bass 250 k, fixed middle 6.8 k (no middle pot) | `ToneStack` Blackface |
| Volume + bright | 1 M, 47 pF | volume divider with bright capacitor |
| V2b 12AX7 plate | 100 k | `AB763CoupledSystem` |
| V1b / V2b shared cathode | 820 ohm \|\| 25 uF | node A of the coupled network |
| V2b output coupling | 0.02 uF | C20n |
| Reverb send to V3 | 500 pF, 1 M | Csend / Rsend (V3 grid loads the network) |
| Dry path to V4b | 3.3 M \|\| 10 pF | Rdry / Cdry |
| V4a plate, output coupling | 100 k, 0.003 uF | Crev |
| Reverb pot, wet path | 100 k, 470 k | REVERB control, tank into V4a (#32) |
| V4b grid leak | 220 k | in the network |
| V4a / V4b shared cathode | 820 ohm \|\| 25 uF | node E |
| V4b plate, output coupling | 100 k, 0.1 uF | node X |
| Tremolo intensity with LDR | 50k RA, LDR at the wiper | node X to ground (#31) |
| Mixing resistors | 220 k (Vibrato), 220 k (Normal) | node Y |
| Normal channel V1b output coupling | 0.047 uF | C47n, node N1 |
| PI input capacitor | 0.001 uF | Cpi, node Z |
| Plate resistors V1b, V2b, V4a, V4b | 100 k to node D | `getSupplyCurrent()` feeds node D |

In the complete path node Z is no longer terminated with 1 M to ground: the PI solves its
input grid against the Thevenin equivalent of the network (`getVzOpen`,
`getZDrivingPointResistance`) and returns the current through the 1 M return to the tail
plus grid current (`commitOutputNetwork`).

## Normal channel (`preamps/BlackfacePreamp.h`, #30)

| Schematic position | Value | Model |
|---|---|---|
| Input 1 / Input 2 | 2 x 68 k, 1 M | input 1: 34 k, 1 M; input 2: divider V/2, 136 k (`setInputChannel`, RigManager input network) |
| V1a 12AX7 plate / cathode | 100 k / 1.5 k \|\| 25 uF | `AB763TriodeStage` (like V2a), node D |
| Tone stack | 100 k slope, 250 pF, 0.1 uF, 0.047 uF, 6.8 k, treble/bass 250k A | own Blackface `ToneStack` (NORMAL TREBLE/BASS) |
| Volume | 1M A, **no** bright capacitor | divider volume^2 onto the V1b grid |
| V1b, 0.047 uF, 220 k | see Vibrato channel preamp | already part of the coupled network |

Input selection in the plugin: Vibrato 1, Normal 1, both (Y cable), Vibrato 2, Normal 2.
Normal (V1a, V1b) and Vibrato (V2a, V2b, V4b) arrive at the mixing resistors in opposite
phase; with a Y cable they partly cancel (test `ab763_channels_tests`).

## Tremolo V5 12AX7 (`preamps/AB763Tremolo.h`, #31)

| Schematic position | Value | Model |
|---|---|---|
| V5a oscillator plate / cathode | 220 k to node B / 2.7 k \|\| 25 uF | Newton, 9 nodes, ~12 kHz sub-rate |
| Phase-shift chain | 0.02 uF, 0.01 uF, 0.01 uF (plate -> grid) | trapezoidal |
| SPEED | 3M RA + 100 k to ground at the 0.02/0.01 node | reverse audio 10 %/90 % |
| Grid leaks | 2 x 1 M to the footswitch node | |
| Vibrato pedal | closed = on; open: 2.2 M to -55 V | filter node F of the simulated bias network (-57 V, before the bias pot) |
| V5b driver | grid at the 0.02/0.01 node, cathode 100 k \|\| 25 uF, 10 M to B | |
| Neon lamp + 100 k load to B | "roach" | strike 70 V, maintain 55 V + 5 k (assumption, NE-2 class [N]) |
| LDR | "roach" | 10 k at 1 mA neon current, exponent 0.8, 5 M dark, 5 ms / 40 ms (assumption [N]) |
| INTENSITY | 50k RA across node X, LDR from the wiper to ground | rank-1 update of the network matrix per sample |

Result from the circuit: 4.2 Hz (SPEED 0) to 11.5 Hz (SPEED 10), 7.8 Hz at mid position;
modulation depth about 10 dB at INTENSITY 10, about 6 dB at 5. Cross-check of the neon
assumption against Robinette's table (345 V driver plate, 17 V cathode, 0.17 mA):
415 - 17 - 55 = 343 V. There is no data sheet for the original roach; neon and LDR values are
the largest uncertainty.

## Spring reverb (`preamps/AB763CoupledSystem.h`, `reverb/SpringTank4AB3C1B.h`, #32)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| V3 12AT7, both halves in parallel | 2.2 k \|\| 25 uF, 1 M grid, 500 pF | existing driver in the network, plate now at node B | [S] |
| TR4 125A20B | 53.385 : 1, 1.5 k primary DC, 25 H | unchanged (substitute values) | code |
| Tank input coil (secondary load) | 8 ohm @ 1 kHz | 0.81 ohm + 1.27 mH reflected to the primary (R-L branch) | [A] |
| Tank 4AB3C1B | 2 springs, long | one waveguide per spring, 33 ms and 41 ms (assumption: which two of the three delays), 40 stretched all-passes a = 0.6, crossover 4.4 kHz, T60 3.4 s (low) / 1.7 s (4.4 kHz) | [A][V] |
| Transfer | 6.5 mV typ. at 28 mA | 0.232 V/A, RMS mean at 1 kHz | [A] |
| Input transducer saturation | 10 dB headroom | tanh at 125 mA peak (shape assumed) | [A] |
| Output coil -> V4a grid | 2250 ohm, 220 k leak | voltage source (220 k >> coil impedance), 200 Hz high-pass | [A][S] |
| Reverb pot, 470 k | 100k L | the plugin's REVERB control (the generic plate/spring reverb is off for this amp) | [S] |
| Reverb pedal | open = on, closed grounds the V4a grid | `setReverbFootswitch` | [S] |

The tank runs at 48 kHz at most (at 4x: 6 kHz anti-alias low-pass, averaging, linear
interpolation, low-pass). The original driver pushes 100-600 mA into the coil, far above the
rated current, so the wet level depends on the saturation assumption. Even at REVERB 0 the
tank keeps running and couples in weakly through the shared V4a/V4b cathode (as in the
original).

## Phase inverter V6 12AT7 (`poweramps/PhaseInverterAB763.h`)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Plate resistors | 82 k / 100 k to node C | `kR82k`, `kR100k` | [S][L] |
| Shared cathode | 470 ohm | `kRk` | [S][L] |
| Tail | 22 k to the feedback node | `kRtail` | [S][L] |
| Grid leaks of both grids | 1 M to the tail node | `kRgrid` (bootstrap) | [S][L] |
| Grid 2 to feedback node | 0.1 uF | `kCgrid2` | [S][L] |
| Feedback node to ground | 47 ohm | `kRshunt` | [S][L] |
| Feedback from the 8 ohm tap | 820 ohm | `kRfb`, inside the Newton step without unit delay | [S][L] |
| Coupling to the 6V6s | 2 x 0.1 uF | `kCout` | [S][L] |
| 6V6 grid leaks to bias | 2 x 220 k | `kRpower` | [S][L] |
| 6V6 grid stoppers | 2 x 1.5 k | `kRstopper`, quadratic grid current 1 k | [S][L] |
| Tube 12AT7 | both halves | Koren law (`TriodeKorenSmooth`, C1), parameters [K] | [K] |

## Output stage (`AB763Amplifier.h`, `poweramps/Tube6V6GT.h`, `poweramps/OutputTransformerFluxCore.h`)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| V8/V9 6V6GT | node A through the primary winding | `Tube6V6GT`: fitted to the RCA table (plate currents +-3 %, transconductance +-5 %, plate resistance +-5 %, power +-4 %); knee and plate slope scale with screen voltage (Child law), because the amp runs the screens at ~410 V, far above the table (up to 285 V) | [R] |
| Plate voltage | node A - copper - half the plate-to-plate voltage | in the PI Newton: plate = B+ - 214 ohm x Ia -/+ n x secondary / 2 | [HM] |
| 6V6 screens | node B through 470 ohm 1 W | screen current from the tube law, voltage drop with the previous sample's current | [S][R] |
| Output transformer 125A1A | 6.6 k CT : 8 ohm | `OutputTransformerFluxCore`: Lp 21.4 H, core knee from 20 W and < 1 % at 70 Hz, primary DCR 428 ohm (2 x 214), 16 kHz low-pass | [HM] |
| Speaker 1 x 12" | 8 ohm | the plugin's speaker/cabinet chain (C12N proxy, #21) | |
| Reverb driver V3 12AT7 + transformer, tremolo V5 | at node B | current from `getDriverSupplyCurrent()` (V3 and V5) | |

Idle point: 27.4 mA plate, 2.15 mA screen per tube at -35 V, 11.3 W plate dissipation
(rating 12 W). Original AB763 amps are known to run close to the limit.

## Reference comparison (work package 8, `ab763_tests`)

| Quantity | Reference | Model | Note |
|---|---|---|---|
| Node A / B / C / D | ~420 / 415 / 325 / 280 V [S] | 417.0 / 414.4 / 330.1 / 277.9 V | only A fitted (winding resistance) |
| Bias wiper / filter node | -35 / -55 V [S] | -35.0 (set) / -57.0 V | F is a prediction |
| Rated power at 5 % distortion, 8 ohm | 22 W (manufacturer figure, per Robinette) | 25.0 W (1 kHz, power section with supply sag) | gate +-20 % |
| Earlier generic model | | ~6 W | |

Power is measured by `processPowerSection` (PI input from a clean source, all stages from the
PI on including supply and bias). The preamp is excluded so that the measurement only rates
the power section.

Tube law of preamp and PI (issue #48): all AB763 triodes (V1a, V2a, V1b, V2b, V4a, V4b, V5,
PI 12AT7) evaluate the Koren law through `wdf::TriodeKorenSmooth`:
`Ia = c * Vpk^Ex * softplus(x)^Ex`, both factors from cubic Hermite tables with exact node
slopes (C1-continuous, relative error < 1e-7 to the exact law, slopes < 1e-6). The earlier
bilinear 256x256 table was only C0; its kinks on the 1.96 V plate grid made the small-signal
distortion at the PI input vary with the supply (k2 0.1 ... 4.9 % across node D =
270 ... 285 V). Now: k2 0.206 ... 0.215 %, k3 < 0.002 %, gain 0.2007 ... 0.2036 V at
10 mV / 1 kHz, VOLUME 0.3 (gate in `ab763_tests`). Since #51 the reverb driver V3
(`wdf::TriodeStage`, 12AT7 in parallel) also evaluates the C1 law, like all other models
(`Triode2DLUT` forwards Koren tubes to `TriodeKorenSmooth`).

Idle hum (prediction): 34 mV at 60 Hz at the 8 ohm tap (about -55 dB below rated output
voltage). The cause is the half-wave bias supply with a single 25 uF capacitor: the ripple
reaches both 6V6 grids, and the unequal PI plates (82k/100k) turn part of it into a
differential signal. With a ripple-free bias the 120 Hz share from the high-voltage section
stays at 0.2 mV.

## Open (not modelled, or only by substitutes)

- **Tank and roach**: not measured against an original part. Spring delays (which two),
  dispersion, treble decay, saturation shape, neon and LDR values are data-sheet based
  assumptions (see above). TR4 primary DC 1.5 k and 25 H remain substitute values.
- **6V6GT**: no digitized curve family; knee shape from the power and maximum-current
  figures of the table. Control-grid current is generic (1 mA at 1 V).
- **Output transformer**: values of the Hammond 1750H (drop-in), not measured on the
  original; secondary DCR 0.41 ohm and leakage inductance only through the 16 kHz low-pass.
- **Bias tap**: voltage from the replacement transformer (Hammond 290BX), winding resistance
  assumed; tremolo load on the bias network neglected.
- **Speaker**: proxy from manufacturer curves (#21), not a measured original.
- **Power transformer**: winding resistance fitted, no leakage inductance; heater winding
  and mains switch/standby not modelled.
- **Supply coupling**: load currents enter the filter chain with a one-sample delay
  (5.2 us at 192 kHz).
- **Listening acceptance** of package 8: 2026-12-09 (e961dff, PR #49). A comparison against a
  measured original amp is not possible without one; the reference comparison uses the
  original manufacturer's figures (above).
