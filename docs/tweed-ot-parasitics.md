# Tweed 4x10 output transformer: winding capacitance and core loss

The output transformer of the Tweed 4x10 (`TweedOutputStage`) uses the Hammond 1750K values
for copper resistance, magnetizing inductance and leakage (replacement for the original 45249,
see `reference-data/bassman-transformer/README.md`). It also has the two parasitic elements
every real output transformer has. No data sheet gives them, so both values are **estimates**.

## Elements

- **Winding capacitance** `windingCapacitance = 500 pF` per primary half, from the plate to the
  grounded core/frame, in parallel with the tube output capacitance (same trapezoidal
  companion and capacitor history).
- **Core loss** `coreLossResistance = 100 kOhm` plate to plate across the full primary, in
  parallel with the magnetizing inductance. Referred to the secondary: 100k / 2000 = 50 Ohm, a
  conductance on the winding EMF `E` in the core balance:
  `I + Im + E/Rc' = n (Ia1 - Ia2)`.

Output transformers of this size typically have a primary self-capacitance of a few hundred pF
to about 1 nF and core loss of a few percent of rated power at full output (50 Ohm on a 2 Ohm
secondary: about 4 % at the same voltage).

## Why they matter

When both 5881s cut off at full drive, the magnetizing and leakage current needs a path. With
copper, inductance and leakage alone the only paths are the 9.5 pF tube output capacitance and
the inductive speaker, and the plates would fly back by several kilovolts (up to ~10 kV behind
the Round Fuzz (germanium) at maximum), far beyond what a real amplifier does, with the solver failing
to converge. With the two elements the plate swing at the same settings stays within about
-2.0 .. 2.8 kV and every sample converges:

| Tweed 4x10, gain/volume/treble max, 48 kHz, 4x, 8 s | plate range | V2PI solves not converged | substep retries |
|---|---|---|---|
| Green OD 9 drive/level max | -1.6 .. 2.4 kV | 41 | 38 |
| Round Fuzz (Ge) max | -2.0 .. 2.8 kV | 109 | 92 |

## Choice of values

The values come from a sweep (Cw 200 pF .. 1 nF, Rc 22.5k .. 100k). With 500 pF / 100 kOhm the
output spectrum (Tweed 4x10 at full drive, no pedal, guitar test signal) stays within 0.2 dB of
the transformer without parasitics in every band from 20 Hz to 20 kHz. A capacitance without
core loss raises 5-10 kHz by up to 0.9 dB (undamped resonance); a lower Rc (22.5k) cuts
10-20 kHz by 2-3 dB.

The transformer bookkeeping test (`tweed_transformer_tests`) includes the core loss in its
power identity.
