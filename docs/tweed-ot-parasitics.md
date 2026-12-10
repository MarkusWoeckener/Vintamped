# Tweed 4x10 output transformer: primary winding capacitance and core loss (#66)

Decided by the maintainer on 2026-12-09: the 45249 / Hammond 1750K transformer proxy gets the two
parasitic elements every real output transformer has, with **estimated** values, because no
measured data exist for them.

## Why

`TweedOutputStage` modelled the transformer with copper resistance, magnetizing inductance
and leakage only (Hammond 1750K sheet, see `reference-data/bassman-transformer/README.md`).
When both 5881s are cut off, the magnetizing and leakage current then has no path except the
9.5 pF tube output capacitance and the (inductive) speaker. Under full drive behind a pedal the
plates flew back far beyond anything a real amplifier survives:

| Tweed 4x10, gain/volume/treble max, 48 kHz, 4x | plate range | V2PI solves not converged in 8 s | substep retries | samples with no solution (dropout) |
|---|---|---|---|---|
| no pedal | -1.2 .. 2.0 kV | 5 | 3 | 0 |
| Green OD 9 drive/level max | -2.7 .. 3.6 kV | 670 | 601 | 0 |
| Round Fuzz Ge max | -9.6 .. 10.4 kV | 6654 | 3358 | 507 |

The solver crawls towards such states (step bounds), fails, and the adaptive retry with 4/16/64
substeps then costs up to 85 ms for one block. The 507 unresolved samples hold the previous
output value: audible dropouts. The note in the reference README ("R/Lm/leakage alone do not
remove high-frequency flyback") already pointed at this.

## Model

- **Winding capacitance** `windingCapacitance = 500 pF` per primary half, from the plate to
  the grounded core/frame, in parallel with the tube output capacitance (same trapezoidal
  companion, so it shares the existing capacitor history).
- **Core loss** `coreLossResistance = 100 kOhm` plate to plate across the full primary, i.e. in
  parallel with the magnetizing inductance. Referred to the secondary: 100k / 2000 = 50 Ohm, a
  conductance on the winding EMF `E` in the core balance:
  `I + Im + E/Rc' = n (Ia1 - Ia2)`.

Both are estimates. Output transformers of this size typically have a primary self-capacitance
of a few hundred pF to about 1 nF, and core loss of a few percent of rated power at full output
(50 Ohm on a 2 Ohm secondary: about 4 % at the same voltage). Neither value is on the 1750K
sheet or known for the original 45249.

## Effect

Values chosen from a sweep (Cw 200 pF..1 nF, Rc 22.5k..100k). With 500 pF / 100 kOhm:

| | plate range | not converged | retries | dropouts |
|---|---|---|---|---|
| Green OD 9 max | -1.6 .. 2.4 kV | 41 | 38 | 0 |
| Round Fuzz Ge max | -2.0 .. 2.8 kV | 109 | 92 | 0 |

Spectrum of the output against the old model (Tweed 4x10 preset and full drive, no pedal, guitar
test signal): within 0.2 dB in every band from 20 Hz to 20 kHz. A pure capacitance without the
core loss raised 5-10 kHz by up to 0.9 dB (undamped resonance); a lower Rc (22.5k) cut
10-20 kHz by 2-3 dB.

The transformer bookkeeping test (`tweed_transformer_tests`) includes the core loss in its
power identity; its limits are unchanged.
