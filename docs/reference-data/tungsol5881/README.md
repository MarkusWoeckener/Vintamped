# Tung-Sol 5881 nominal device

The device implementation is numerically usable and has separate anode/screen currents and all six voltage derivatives. **The independent manufacturer-curve fidelity gate remains RED at one of 43 points.** Those errors are retained below; a complete circuit integration is not evidence of perfect tube accuracy.

## API and runtime

`src/dsp/wdf/TungSol5881.h`: static `dsp::wdf::TungSol5881::evaluate(vg,vp,vs)` returns `{ia,is,dIa_dVg,dIa_dVp,dIa_dVs,dIs_dVg,dIs_dVp,dIs_dVs}` in amperes and A/V. Voltages are electrode-to-cathode. No embedded bias, load line, current floor or screen resistor. Each 470-ohm screen feed, transformer and supply belong to circuit integration.

`TungSol5881Fast.h` has the same static API and Result. Call `TungSol5881Fast::prepare()` outside the audio callback. It precomputes approximately 4 MB of shared tables in approximately 0.09 seconds here. Until prepared, evaluation uses the allocation-free direct reference. Once prepared, evaluation performs bounded lookups and allocates nothing. Lookup-limit regions blend smoothly to the direct reference; positive normalized grid above the last measured +15V uses the direct continuation.

Measured normal-path cost: approximately 64 ns fast versus 370 ns direct per evaluation. This microbenchmark is not full-plugin real-time evidence. Root owns the host benchmark.

The direct model uses local shape-preserving cubic manufacturer curves and analytical forward differentiation. The fast model samples the same surfaces with bilinear interpolation and its exact within-cell derivatives. Its values are continuous; derivatives at table cell edges are one-sided. A 100,000-point deterministic comparison over Vg[-100,20],Vp[0,1000],Vs[1,600] passed max(1%,0.2mA): maximum Ia error 0.850mA, Is error 0.215mA, maximum fraction of the permitted error 0.854. All six derivatives passed finite-difference checks at 5,000 additional interior points. See knee-fast-equivalence.txt; earlier fast-equivalence.txt retains the preceding model results.

## Manufacturer evidence

Original: Tung-Sol 5881, 1 June 1962, https://frank.pocnet.net/sheets/127/5/5881.pdf.
Source PDF SHA256 (file not in the repo, see `../third-party-sources.md`) b9fdc643bb11b52ccc2fae074f36eec73a0ce7f7e5ecc22d666ec170bfda7e3c.

Page4 upper: plate families at screen250V and Vg=0 screen-current trace. Page4 lower: zero-grid plate curves at screen50/100/150/200/250/300V. Page6: UL plate family, Vs=228+0.43*Vp. UL operating points constrain the device; the Bassman circuit is not converted to ultralinear.

`digitized.json` retains 217 manually traced points, source pixels, axes and original splits. 43 are held out: 39 plate,4 screen. `REJECTED-automatic-trace.json` is explicitly rejected because line removal sometimes selected chart ruling/labels. Do not use it. The 1950 manufacturer article adds no richer 5881 screen-current family.

## Calibration and independent results

`acceptance-frozen.md` and `first-fit-red.txt` preserve the original failed source-only similarity method. Parent subsequently authorized the printed nominal Ia/gm/rp/Is values as explicit CALIBRATION anchors. They are not independent validation. Three single-tube nominal points and two pair idle points are calibrated; all nominal current/derivative criteria pass through both runtime APIs. Local compact C2 corrections preserve the printed Ia/gm/rp anchors; screen-current factors preserve the printed Is anchors.

Independent graphical limits stay unchanged: Ia max(10%,2mA), Is max(20%,2mA). Whole -5/-15V fixed-screen curves, Vs200V zero-grid curve, -40V UL curve and alternating screen-trace points remain held out. All four Is points and 38 of39 Ia points pass. The remaining numerical source-fidelity failure is retained:

|Vg/Vp/Vs V|Source Ia mA|Direct model mA|Allowed error mA|
|---|---:|---:|---:|
|0 /20.576 /200|86.073|77.193|8.607|

The original -15V/117V point was digitized at raster y714, which is white. Independent pixel inspection by both agents found the black curve core y711..713, center712; corrected current is55.878mA. `ink-review-20261101.json` retains old/current coordinates, exact pixel evidence and source hash; `digitized-before-20261101-ink-review.json` preserves the original complete dataset. The split remains held out. No coordinate was selected from the model prediction, and no other point was changed.

The screen-knee representation now uses the lower measured curve's 3/2 space-charge emission scaling bounded smoothly by the upper measured collection curve. The smooth limit width is1mA (below the frozen2mA source precision). A quartic blending weight16u²(1-u)² preserves the original cubic interpolation's values and first derivatives at every measured screen-voltage curve. This changes neither the source endpoint traces nor the visible positive-grid valleys. Printed calibration anchors are regenerated; independent heldouts remain excluded. The unchanged200V/32.922V holdout improves from89.708 to99.628mA against102.573mA source. All other previously passing holds remain passing.

At the remaining point's plate voltage20.576V, page4 upper250V curve predicts77.303mA while page4 lower250V curve predicts90.188mA. The heldout lower-panel200V point is86.073mA. Thus its10% lower acceptance edge77.466mA already exceeds the selected upper-panel250V collection curve by0.163mA. A screen-monotone interpolation bounded by the selected source cannot satisfy all three statements. Upper fixed250 family remains the defining knee; the inter-panel difference is explicit source uncertainty, and the actual numerical failure is not reclassified as a passing result. The smooth collection candidate predicts77.193mA (10.32% error). No invented negative screen-transconductance branch is fitted to consume that heldout.

Neither the direct nor fast source-fidelity test reports green. Running the test normally exits1 for this remaining failure; `--numerical` separates the passing finite/Jacobian/calibration gate, without suppressing printed fidelity failures.

## Source gaps and physical approximations

- Fixed-screen page4 defines the knee. At Vg0,Vp approximately40V it shows about145mA with Vs250V, whereas the page6 UL trace gives about69mA at Vs approximately245V. Parent independently confirmed the axes/conflict. These differing low-plate families are retained, not forced into one fit. The page4 lower/upper zero-grid curves also differ around the knee. This is material to strong-overdrive behavior.
- The fitted far-negative-grid continuation uses only non-held-out UL points above150V plate. Normalized cutoff is -44.9913V with exponent2.52628; this is an empirical continuation of manufacturer data, not a measured hard tube cutoff. Current tends continuously to zero, with no standing current floor.
- The +15V plotted trace folds near61V plate and has approximately253/288mA at the same voltage. The memoryless representation averages duplicate coordinates. Visible current valleys remain; actual multistability/hysteresis is not established or represented. Positive-grid continuation beyond the plotted family is explicitly extrapolated.
- Negative-grid Is uses the printed calibration anchors and the measured Vg0 screen trace. High-screen Is is a similarity extrapolation; there is no independent full430V screen-current family. The far-negative Is tail shares the source-fitted cutoff continuation. This is not a constant Is/Ia fraction.
- Zero-grid plate screen-voltage curves interpolate measured50..300V values with the source-bounded collection rule above. Beyond this range, homogeneous continuation is matched to the boundary derivative over a bounded transition. Anode/screen supplies at zero or negative screen voltage yield zero currents; negative plate voltage yields zero Ia while powered screen collection remains.
- Tube-to-tube spread, aging, parasitic capacitances and thermal dynamics are not established by average static curves. No generic6L6GC replacement or hardware-equivalence claim is made.

## Reproduction and ownership

`build_model.py` regenerates only `TungSol5881.h` from the retained training points, explicitly authorized nominal anchors, and `model_body.inc`. Requires Python3,NumPy,SciPy (observed3.11.9/2.1.3/1.17.1). The fast header samples that reference during prepare; it has no independent fit.

```text
python D:/DevProjects/WDFGuitarRig/docs/reference-data/tungsol5881/build_model.py
g++ -std=c++20 -O3 -I D:/DevProjects/WDFGuitarRig/src D:/DevProjects/WDFGuitarRig/tests/test_5881_curves.cpp -o test5881.exe
g++ -std=c++20 -O3 -DUSE_FAST_5881 -I D:/DevProjects/WDFGuitarRig/src D:/DevProjects/WDFGuitarRig/tests/test_5881_curves.cpp -o test5881fast.exe
test5881.exe --numerical
test5881fast.exe --numerical
```

Remove `--numerical` for the full source-fidelity gate, which intentionally remains red. `fast-equivalence.cpp` reproduces the optimization comparison. Earlier global fitting and its failed results remain historical evidence; `probe_interpolation.py` does not generate the delivered runtime implementation. The attempted Ia^(2/3) coordinate worsened the fixed-screen holdout result from one to two failures; direct-current local interpolation was retained.

Latest direct/fast results: `knee-runtime-validation.txt`, `knee-fast-validation.txt`, `knee-fast-equivalence.txt`. Both numerical modes pass; both full fidelity modes intentionally exit1 for the one recorded source-inconsistent point. The earlier three-failure logs remain unmodified.

Root owns original screen470R, supply/transformer coupling, complete output-stage convergence, plugin host validation and deployment. This directory establishes the nominal device implementation and its bounded evidence, not final Bassman delivery by itself.
