# EL84 law fit (Mullard EL84 Issue 1)

Source: Mullard "EL84 Output Pentode", Issue 1, sheets 454-1 .. 454-4, scans
published on voxac30.org.uk (`vox_ac30_mullard_el84.html`). The scans are not
stored in this repository; only the numbers read from them are.

Files:

- `el84_data.json`: table values of 454-1 (characteristics, single-valve class A)
  and 454-2 (push-pull quiescent with common 130 R cathode), and manual readings of
  the 454-3 anode family (Vg2 = 250 V; reading uncertainty about 2.5 mA).
- `transfer_points.json`: row scan of the 454-4 transfer curves (Va = Vg2 = 250 V),
  Ia and Ig2 against Vg1. Calibration in screenshot pixels:
  Vg1 = (x - 771.5) / 33.48 V, Ia = (1196.5 - y) / 8.375 mA.
- `fit.py` / `fit_params.json`: weighted least squares (scipy). Table values carry
  the highest weight (Markus' rule for power valves: table values are the
  reference, curve families only shape the knee). `kd` converged to 1.0 and is
  fixed at 1 in `src/dsp/circuits/poweramps/EL84Mullard.h`.

Result (also gated in `tests/test_ac30_output.cpp`):

| Point | Sheet | Model |
|---|---|---|
| Va=Vg2=250, Vg1=-7.3: Ia / Ig2 | 48 / 5.5 mA | 48.4 / 5.44 mA |
| Va=250, Vg2=210, Vg1=-6.4 | 36 / 3.9 mA | 36.6 / 4.12 mA |
| Va=Vg2=250, Vg1=-8.4 | 36 / 4.1 mA | 36.8 / 4.14 mA |
| gm at -7.3 V | 11.3 mA/V | 11.31 mA/V |
| ra | 38 k | 44 k (slope of the fitted family) |
| 454-3 readings | | within 3.5 mA |
| push-pull quiescent (130 R) | 2x31 / 2x36 mA | within 1 mA |

The anode voltage enters the knee through a 0.25 V softplus so that the law stays
smooth through Va = 0 (no anode current below 0 V); above a few volts this changes
nothing measurable.
