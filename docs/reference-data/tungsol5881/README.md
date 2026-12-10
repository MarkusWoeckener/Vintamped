# Tung-Sol 5881 nominal device

Power tube law of the Tweed 4x10 (`src/dsp/wdf/Tube5881.h`, `Tube5881Fast.h`), built from the
Tung-Sol 5881 data sheet. One of the 43 held-out manufacturer points lies outside its limit;
`tetrode_5881_tests` and `tetrode_5881_fast_tests` report this (see "Held-out points").

## API

`dsp::wdf::Tube5881::evaluate(vg, vp, vs)` returns `{ia, is, dIa_dVg, dIa_dVp, dIa_dVs,
dIs_dVg, dIs_dVp, dIs_dVs}` in A and A/V; voltages are electrode-to-cathode. The device has no
built-in bias, load line, current floor or screen resistor; those belong to the circuit
(`TweedOutputStage`, 470 ohm screen feeds).

`Tube5881Fast` has the same API. `Tube5881Fast::prepare()` (outside the audio callback)
precomputes about 4 MB of shared tables in about 0.1 s; before that the direct evaluation is
used. Prepared evaluation is a bounded lookup without allocation (about 64 ns against 370 ns
direct). Regions at the table limits blend smoothly into the direct evaluation; positive grid
above the last measured +15 V curve uses the direct continuation.

The direct model uses local shape-preserving cubic interpolation of the manufacturer curves
with analytic derivatives. The fast model samples the same surfaces bilinearly with exact
within-cell derivatives (values continuous, derivatives one-sided at cell edges). Over
100,000 points in Vg [-100, 20], Vp [0, 1000], Vs [1, 600] it stays within max(1 %, 0.2 mA)
of the direct model (largest Ia error 0.85 mA, Is error 0.22 mA); all six derivatives pass
finite-difference checks (`knee-fast-equivalence.txt`, `fast-equivalence.cpp`).

## Manufacturer data

Tung-Sol 5881, 1 June 1962, https://frank.pocnet.net/sheets/127/5/5881.pdf (not stored here,
see `../third-party-sources.md`; SHA-256
`b9fdc643bb11b52ccc2fae074f36eec73a0ce7f7e5ecc22d666ec170bfda7e3c`).

- Page 4 upper: plate families at 250 V screen and the Vg = 0 screen-current trace.
- Page 4 lower: zero-grid plate curves at 50/100/150/200/250/300 V screen.
- Page 6: ultralinear plate family, Vs = 228 + 0.43 Vp (device operating points only; the
  circuit is not ultralinear).

`digitized.json` holds 217 manually traced points with source pixels, axes and the
train/hold-out split: 43 held out (39 plate, 4 screen). The printed nominal Ia, gm, rp and Is
values (`manufacturer-nominals.json`) are calibration anchors: three single-tube points and
two pair idle points. Local C2 corrections keep the printed Ia/gm/rp anchors, screen-current
factors keep the printed Is anchors (`local-model-calibration.json`).

## Held-out points

Limits: Ia max(10 %, 2 mA), Is max(20 %, 2 mA). Held out: the whole -5 V and -15 V
fixed-screen curves, the 200 V zero-grid curve, the -40 V ultralinear curve and alternate
screen-trace points. All four Is points and 38 of 39 Ia points are within limits
(`knee-runtime-validation.txt`, `knee-fast-validation.txt`). Outside:

| Vg / Vp / Vs | Source Ia | Model Ia | Allowed error |
|---|---:|---:|---:|
| 0 / 20.576 / 200 V | 86.073 mA | 77.193 mA | 8.607 mA |

At this plate voltage the two 250 V curves of page 4 disagree: the upper panel gives
77.303 mA, the lower 90.188 mA. The model follows the upper fixed-screen family, which defines
the knee; a screen-monotone interpolation bounded by it cannot reach the 200 V point's lower
limit of 77.466 mA.

## Approximations

- The knee follows the page 4 fixed-screen family. At Vg 0, Vp ~40 V it gives ~145 mA at
  Vs 250 V, the page 6 ultralinear trace ~69 mA at Vs ~245 V.
- The screen knee uses the 3/2 space-charge scaling of the lower measured curve, bounded
  smoothly (1 mA width) by the upper measured collection curve; a quartic blend
  16u^2(1-u)^2 keeps values and first derivatives on every measured screen-voltage curve.
- Far-negative grid: empirical continuation fitted to the non-held-out ultralinear points
  above 150 V plate, cutoff -44.99 V, exponent 2.526; current goes continuously to zero.
- The +15 V trace folds near 61 V plate (about 253 / 288 mA at the same voltage); the
  memoryless model averages the duplicates. Positive grid beyond the plotted family is
  extrapolated.
- Negative-grid Is uses the printed anchors and the measured Vg 0 screen trace; high-screen
  Is is a similarity extrapolation.
- Zero-grid curves interpolate the measured 50-300 V screen values; beyond that a continuation
  matched to the boundary derivative. Zero or negative screen voltage gives zero currents;
  negative plate voltage gives zero Ia while the screen still collects.
- Nominal tube: no specimen spread, ageing, parasitic capacitance or thermal dynamics.

## Reproduction

`build_model.py` regenerates `Tube5881.h` from the training points, the nominal anchors and
`model_body.inc` (Python 3, NumPy, SciPy). The fast header samples the direct model in
`prepare()` and has no fit of its own.

```text
python docs/reference-data/tungsol5881/build_model.py
g++ -std=c++20 -O3 -I src tests/test_5881_curves.cpp -o test5881
g++ -std=c++20 -O3 -DUSE_FAST_5881 -I src tests/test_5881_curves.cpp -o test5881fast
./test5881 --numerical
./test5881fast --numerical
```

`--numerical` runs the finite/Jacobian/calibration checks; without it the full held-out
comparison runs and exits 1 for the point above.
