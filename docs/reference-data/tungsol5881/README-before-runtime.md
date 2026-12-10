# Tung-Sol 5881: candidate, not integrated

**Independent curve validation is RED. No runtime header or production integration was delivered.** Parent delivered 0.9.17 separately. This is the next-circuit checkpoint.

## Sources and data

Original: Tung-Sol 5881, 1 June 1962, https://frank.pocnet.net/sheets/127/5/5881.pdf.
Source PDF SHA256 (file not in the repo, see `../third-party-sources.md`) b9fdc643bb11b52ccc2fae074f36eec73a0ce7f7e5ecc22d666ec170bfda7e3c.

Page 4 upper: fixed 250V screen plate families and Vg=0 screen-current trace.
Page 4 lower: Vg=0, screen50/100/150/200/250/300V.
Page 6: UL plate family with Vs=228+0.43*Vp. These are device voltages, not an instruction to adopt the UL circuit topology.

`digitized.json` retains 217 manually traced points, axes, source pixels and train/holdout identities. 43 points are graphical holdouts:39 plate,4 screen. Manual UL coordinate corrections retain original pixels. `REJECTED-automatic-trace.json` is NOT accepted data: automated line removal sometimes follows chart rulings or labels.

The 1950 manufacturer article is retained in task evidence; its appended characteristic sheets repeat 1962 data and add no richer screen-current family.

## Calibration and validation

`acceptance-frozen.md` preserves original criteria. `first-fit-red.txt` preserves the failed source-only similarity fit. Parent then explicitly authorized printed nominal Ia/gm/rp/Is as calibration anchors because sparse graphs cannot independently constrain every nominal derivative and the knee sources disagree. Nominal values are consequently NOT independent accuracy evidence.

Three nominal Ia/gm/rp points and two pair idle Ia values are now anchors in the experimental plate interpolant. Is has not yet been modeled.

Reserved -5/-15V fixed-screen curves, Vs=200V zero-grid curve, -40V UL curve and alternate screen-trace points retain their split and limits: plate max(10%,2mA), screen max(20%,2mA). Genuine interpolation failures remain failures.

## Source conflicts and extrapolation

At Vg=0,Vp about40V, page4 Vs=250V gives about145mA; page6 UL Vs about245V gives about69mA. Parent independently checked the axes and conflict. Page4 fixed-screen family defines the knee. The prototype excludes UL TRAINING observations below150V plate to avoid forcing differing low-plate families into one similarity surface. Every observation remains in digitized.json and all reserved UL holdouts are still evaluated. This exclusion does not prove every excluded point individually contradictory.

The +15V trace folds near61V plate and contains multiple currents at the same plate voltage (about253/288mA). The current experiment averages duplicate transformed coordinates. That is an unresolved static-branch ambiguity, not measured hysteresis or a validated physical solution.

Only the Vg=0 screen-current trace is graphically clear. Negative-grid Is may use explicitly authorized printed nominal anchors; high-screen Is and uncharted knee behavior remain extrapolation. No 6L6GC substitution is used.

## Reproduction

Requires Python3,NumPy,SciPy (observed:3.11.9/2.1.3/1.17.1). Run:

```text
python D:/DevProjects/WDFGuitarRig/docs/reference-data/tungsol5881/probe_interpolation.py
```

This reads train points and calibration anchors, evaluates unchanged holdouts, and writes `candidate-3d-results.json` containing every result. It creates no runtime code. Normalized grid/plate coordinates plus independent log(screen/250), radial kernels, explicit zero-plate/cutoff continuation anchors and logarithmic current interpolation are used. Runtime fitting is not proposed; an accepted candidate would be precomputed to a compact table with consistent derivatives.

## Current measured result

- thin_plate_spline: 8/39 graphical plate holdouts FAIL; all training points meet graphical bounds. Nominal Ia/gm/rp anchors reproduce closely.
- cubic: 7/39 graphical plate holdouts FAIL; all training points meet graphical bounds. Nominal Ia/gm/rp anchors reproduce closely.
- linear: 8/39 graphical plate holdouts FAIL; all training points meet graphical bounds. Nominal Ia/gm/rp anchors reproduce closely.

Cubic candidate failures (actual failures, unchanged thresholds):

|Family|Vg/Vp/Vs V|Source mA|Predicted mA|Allowed error mA|
|---|---|---:|---:|---:|
|fixed250|-15.000/18.137/250.000|36.3505|29.5914|3.6351|
|fixed250|-15.000/34.625/250.000|39.7425|44.6411|3.9742|
|fixed250|-15.000/55.235/250.000|44.8061|50.4824|4.4806|
|fixed250|-15.000/75.845/250.000|47.3985|57.9874|4.7399|
|fixed250|-15.000/117.065/250.000|54.2309|64.7166|5.4231|
|fixed250|-15.000/158.285/250.000|58.5920|65.8053|5.8592|
|zero_grid|0.000/20.576/200.000|86.0733|65.4161|8.6073|

## Smallest next action

Inspect retained low-plate source pixels and curve identities once more, especially -15V fixed-screen and Vs=200V knee. Then replace overly broad global radial interpolation around the knee with a LOCAL curve/collection representation using training data only. First focused check: unchanged39-point plate holdout set. No further rigid2D similarity fitting. Preserve printed differential anchors explicitly. Only after the plate candidate passes, calibrate separate Is to its training trace and printed anchors, retaining alternate screen points as holdouts.

Before declaring a runtime candidate ready: generate compact bounded table; evaluate criteria through actual interpolation; verify finite nonnegative currents and consistent grid/plate/screen partial derivatives including continuations; implement tests/test_5881_curves.cpp. No load line/current floor belongs in the device. Root owns original470R screen resistors, supply/transformer coupling, host tests and deployment.
