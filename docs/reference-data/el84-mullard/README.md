# EL84 law fit (Mullard EL84 Issue 1)

Source: Mullard "EL84 Output Pentode", Issue 1, sheets 454-1 .. 454-4, scans
published on voxac30.org.uk (`vox_ac30_mullard_el84.html`). The scans are not
stored in this repository; only the numbers read from them are.

Second source (issue #46): Philips EL84 sheet 4 (3.3.1955), push-pull operating
characteristics (two valves, 8k a-a, class AB with Rk 130 R and class B with fixed
bias, quiescent and driven), stored in `el84_data.json` under
`philips_pushpull_sheet4_1955`.

Files:

- `el84_data.json`: table values of 454-1 (characteristics, single-valve class A)
  and 454-2 (push-pull quiescent with common 130 R cathode), manual readings of
  the 454-3 anode family (Vg2 = 250 V; reading uncertainty about 2.5 mA), and the
  Philips push-pull table.
- `transfer_points.json`: row scan of the 454-4 transfer curves (Va = Vg2 = 250 V),
  Ia and Ig2 against Vg1. Calibration in screenshot pixels:
  Vg1 = (x - 771.5) / 33.48 V, Ia = (1196.5 - y) / 8.375 mA. Two Ia points at
  Vg1 = -5.3 V are the Ig2 trace picked up by the scan; `fit.py` drops them.
- `fit.py` / `fit_params.json`: weighted least squares (scipy, `python3 fit.py`,
  about a minute). Table values carry the highest weight (the maintainer's rule for power
  valves: table values are the reference, curve families only shape the knee).
  The Philips rows are solved like `el84PushPull()` in `tests/test_class_a30_output.cpp`
  (two valves, ideal 8k a-a transformer). The accuracy gates of that test enter
  as penalties with margin, so the near-cutoff fit does not trade them away. Two
  starts, the lower cost wins (the problem has local minima).

Law: `E = Vg1 + Vg2/mu + c`, `Es = s*ln(1+exp(E/s))`, `Ik = G*Es^ex`,
`kn = (2/pi)*atan(Va/kvb)`, `Ia = Ik*(1-r0)*kn*(1+Va/Vl)`,
`Ig2 = Ik*(r0 + kd*(1-r0)*(1-kn))`. Issue #46 added `c` (cutoff offset) and `kd`
(screen share of the knee current; fitted 1.009, so Ia+Ig2 = Ik within 1 %).
Without `c`, the softplus width `s` was the only handle on the tail below cutoff,
and the fit kept a fat tail.

Result (gated in `tests/test_class_a30_output.cpp`):

| Point | Sheet | Before #46 | Now |
|---|---|---|---|
| Va=Vg2=250, Vg1=-7.3: Ia / Ig2 | 48 / 5.5 mA | 48.4 / 5.44 mA | 48.1 / 5.38 mA |
| Va=250, Vg2=210, Vg1=-6.4 | 36 / 3.9 mA | 36.6 / 4.12 mA | 36.6 / 4.09 mA |
| Va=Vg2=250, Vg1=-8.4 | 36 / 4.1 mA | 36.8 / 4.14 mA | 36.0 / 4.02 mA |
| gm at -7.3 V | 11.3 mA/V | 11.31 mA/V | 11.75 mA/V |
| ra | 38 k | 44 k | 31 k (slope of the fitted family) |
| 454-3 readings, worst | | 4.6 mA | 5.3 mA |
| 454-2 push-pull quiescent (130 R) | 2x31 / 2x36 mA | within 1 mA | within 1.3 mA |

The anode voltage enters the knee through a 0.25 V softplus so that the law stays
smooth through Va = 0 (no anode current below 0 V); above a few volts this changes
nothing measurable.

## Large-signal check against Philips (issues #44, #46)

`tests/test_class_a30_output.cpp` (`testEL84PushPullPhilips`) solves two valves with
this law and an ideal 8k a-a transformer. Class AB: Va/Vg2 from ground and the
bypassed 130 R cathode resistor solved for its mean (same convention as the
quiescent push-pull points in `fit.py`). Class B: cathode at 0 V, grid at the
printed fixed bias. Vi is per grid and below the bias, so no grid current.

| Case | Ia per valve sheet / before / now | Ig2 per valve sheet / before / now | Wo sheet / before / now |
|---|---|---|---|
| AB 250 V, Rk 130, Vi 0 | 31 / 30.0 / 29.7 mA | 3.5 / 3.42 / 3.36 mA | - |
| AB 250 V, Rk 130, Vi 8 V | 37.5 / 35.3 / 35.1 mA | 7.5 / 9.52 / 9.08 mA | 11 / 11.5 / 11.7 W |
| AB 300 V, Rk 130, Vi 0 | 36 / 36.5 / 36.1 mA | 4 / 3.90 / 3.83 mA | - |
| AB 300 V, Rk 130, Vi 10 V | 46 / 43.2 / 43.1 mA | 11 / 12.77 / 11.98 mA | 17 / 18.1 / 18.2 W |
| B 250 V, -11.6 V, Vi 0 | 10 / 13.2 / 10.7 mA | 1.1 / 1.49 / 1.20 mA | - |
| B 250 V, -11.6 V, Vi 8 V | 37.5 / 38.9 / 37.8 mA | 7.5 / 10.83 / 9.70 mA | 11 / 13.5 / 13.2 W |
| B 300 V, -14.7 V, Vi 0 | 7.5 / 10.8 / 7.8 mA | 0.8 / 1.14 / 0.82 mA | - |
| B 300 V, -14.7 V, Vi 10 V | 46 / 46.9 / 45.5 mA | 11 / 13.92 / 12.08 mA | 17 / 20.8 / 20.1 W |

Near cutoff (class B quiescent) the law is now within 7 % instead of 32-44 % high.
The two manufacturers disagree there: the Mullard 454-4 transfer curve reads about
12 mA at Vg1 = -11.6 V where Philips prints 10 mA, and Mullard's 454-3 family
implies about 12.5 W at 250 V / 8k where Philips prints 11 W. That is why class B
power stays about 20 % high. Control-grid current: no EL84 sheet has positive-grid
curves (see `../ac30-spice/README.md`).
