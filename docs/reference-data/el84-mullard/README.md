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

## Large-signal check against Philips (issue #44)

The Philips EL84 sheet (3.3.1955, sheet 4) prints push-pull operating data with
drive. `tests/test_ac30_output.cpp` (`testEL84PushPullPhilips`) solves two valves
with this law and an ideal 8k a-a transformer. Class AB: Va/Vg2 from ground and
the bypassed 130 R cathode resistor solved for its mean (same convention as the
quiescent push-pull points in `fit.py`). Class B: cathode at 0 V, grid at the
printed fixed bias. Vi is per grid and below the bias, so no grid current.

| Case | Ia per valve sheet / model | Ig2 per valve sheet / model | Wo sheet / model |
|---|---|---|---|
| AB 250 V, Rk 130, Vi 0 | 31 / 30.0 mA | 3.5 / 3.42 mA | - |
| AB 250 V, Rk 130, Vi 8 V | 37.5 / 35.3 mA | 7.5 / 9.52 mA | 11 / 11.5 W |
| AB 300 V, Rk 130, Vi 0 | 36 / 36.5 mA | 4 / 3.90 mA | - |
| AB 300 V, Rk 130, Vi 10 V | 46 / 43.2 mA | 11 / 12.77 mA | 17 / 18.1 W |
| B 250 V, -11.6 V, Vi 0 | 10 / 13.2 mA | 1.1 / 1.49 mA | - |
| B 250 V, -11.6 V, Vi 8 V | 37.5 / 38.9 mA | 7.5 / 10.83 mA | 11 / 13.5 W |
| B 300 V, -14.7 V, Vi 0 | 7.5 / 10.8 mA | 0.8 / 1.14 mA | - |
| B 300 V, -14.7 V, Vi 10 V | 46 / 46.9 mA | 11 / 13.92 mA | 17 / 20.8 W |

Class AB (the AC30's mode) is within 6 % for Ia and 6.7 % for power; under full
drive the screen current is up to 27 % high. Class B shows that the fit carries
too much current near cutoff (quiescent Ia 32-44 % high): issue #46. The Philips
tables were not part of the fit. Control-grid current: no EL84 sheet has
positive-grid curves (see `../ac30-spice/README.md`).
