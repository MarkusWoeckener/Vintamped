# Independent Hammond1750K / Bassman output-transformer review

Result: host's proposed equivalent is correctly referred and preserves the CT copper losses. The 150V secondary peak alone is not proof of impossible output power; the retained high-frequency waveform contains flyback-like peaks and about29W estimated load dissipation. It nevertheless drives tube plate voltages into several-kV extrapolation, where the manufacturer curves do not establish accuracy. Adding measured transformer parameters is justified; arbitrary clipping or damping is not.

## Source and CT mapping

Primary: `1750K.pdf`, Hammond Manufacturing (not in the repo, see `../third-party-sources.md`), visually inspected both pages; SHA2562336197d5a936ca3eb22a94481a1136c012600e42810c402352e4222202e84ae. This is a modern replacement specification, not a measured original45249. Page1 specifies full Brown–Blue primary4000ohm CT, secondary2ohm; full-primary DCR89.43ohm, secondary0.180ohm; open-secondary primary inductance12.5H and short-secondary leakage3.34mH, both measured1kHz/1V. Page2 frequency response uses source resistance4kohm and a2ohm resistive load. Its near-flat curve is not a license to add an arbitrary speaker-loaded HF pole.

|Quantity|Mapping|Value|
|---|---|---:|
|Full-primary turns ratio Np/Ns|sqrt(4000/2)|44.72136|
|Half-primary ratio n|Np/(2Ns)|22.36068|
|Symmetric half copper resistance|89.43/2|44.715ohm|
|Magnetizing L referred secondary|12.5/(Np/Ns)^2|6.25mH|
|Aggregate leakage referred secondary|3.34mH/(Np/Ns)^2|1.67uH|
|Primary differential copper referred secondary|89.43/(Np/Ns)^2|0.044715ohm|
|Total differential referred copper|0.044715+0.180|0.224715ohm|

The half-winding magnetizing inductance is one-quarter of the full-winding value under ideal mutual coupling (3.125H), not one-half. Leakage allocation is different: the single whole-primary measurement does not identify separate half self/mutual leakage terms. Keeping aggregate leakage in one referred series branch is a valid declared equivalent; assigning arbitrary independent quarter/half leakage branches is not supported by this datasheet. Symmetric half DCR is also an assumption; separate CT lead resistances are unpublished.

Host's proposed equations agree, with E the internal secondary EMF, Vs terminal voltage, I total terminal current and Im magnetizing current:

```
Vp1 = B - Rh*Ia1 - n*E
Vp2 = B - Rh*Ia2 + n*E
n*(Ia1-Ia2) = I + Im
E = Vs + Rs*I + Lsigma*dI/dt
E = Lm*dIm/dt
```

Rh44.715ohm, Rs0.180ohm, Lsigma1.67uH, Lm6.25mH. I includes all four parallel speakers and the original feedback branch exactly once. Existing BassmanSpeakerLoad::solveTrial already returns the four-driver total. The primary resistance must not be added again as0.044715ohm when the two Rh terms are present. These terms already produce that differential-port resistance, while retaining idle/common-mode copper loss.

A useful conservation identity is:

```
B*(Ia1+Ia2) = Vp1*Ia1 + Vp2*Ia2
            + Rh*(Ia1^2+Ia2^2) + Vs*I + Rs*I^2
            + d(0.5*Lm*Im^2 + 0.5*Lsigma*I^2)/dt
```

This is the transformer/plate port balance; screen and grid supply powers are separate. Trapezoidal histories must stay frozen during trial solves and advance once at acceptance. The inductor's initial stored current must be consistent with the chosen warm DC reset to avoid manufacturing a startup transient.

## What the150V peak means

The previously retained nested4x render is192kHz,6137Hz input0.2Vpeak, physical6500ohm/160pF source, BrightHigh, volumes0.5/0.3, EQ and presence0.5. Final1second has34.760Vrms,138.196Vpeak and-2.025Vmean; whole2second peak150.770V. It is not a150V sine. Using the published P10Q linear impedance and the actual trapezoidal frequency mapping gives29.370W estimated load dissipation and4.593Arms. This estimate comes from retained terminal voltage, not a new circuit power-meter trace; no tube/supply instantaneous power was recorded.

At6137Hz the analog small-signal four-driver load is about1.393+j5.001ohm. Magnetizing reactance isj241ohm; referred leakage reactance isj0.0644ohm, and total differential copper is0.2247ohm. Hence the measured transformer losses do not suggest a huge new6kHz attenuation. They may alter feedback/transients, but their effect must be measured, not presumed to cure every peak.

With nominal B432V,150V terminal EMF and the ideal ratio imply approximately432±3354V at the plates before winding drops. Even the analyzed138V peak implies multi-kV excursions. Relative to that nominal rail,13.39% of analyzed samples place one plate above1000V and14.29% below0V. Actual percentages require the real time-varying rail trace; the render did not retain it. The normal997Hz cases do not cross those nominal-domain thresholds.

An inductive load can produce voltage overshoot beyond the DC rail when current is interrupted; imposing a400V datasheet-rating clamp would not be a justified model. Conversely these calculated peaks are not validated real5881 behavior: the present tube continuation has no measured multi-kV breakdown, winding capacitance, interwinding capacitance, insulation discharge or core nonlinear data. The Fast model's fallback to direct evaluation above1000V therefore costs time without adding physical evidence.

The missing magnetizing branch permits the persistent secondary DC mean above. A physical bounded-flux transformer has zero mean internal EMF; terminal DC is then limited to winding drops and small DC current through the original feedback connection, rather than an arbitrary multi-volt DC output. Finite Lm is therefore an important topology correction independently of peak attenuation.

## Minimal verification recommended to host

1. With resistive2ohm load and small signal, verify4k full-primary ratio, separate half copper drops, referred leakage and passive energy balance. Match Hammond's stated source/load when comparing its response graph.
2. Confirm bounded long-run magnetizing current/flux and terminal DC; include warm-reset and input step/release without resetting physical stored energy inside a trial.
3. Re-run the exact retained997Hz and6137Hz cases, logging E, Vs, both Vp/Vg/Vscreen/Ia/Is, B, winding current and stored energies. Report actual out-of-source-domain fractions and real power balance, not only solver residuals.
4. Retain calibrated5881/source uncertainty. Missing capacitance/core/nonlinear tube data are not grounds to invent a notch, current ceiling or high-voltage clamp.

Reproducible read-only waveform calculation: `voltage_review.py`; results: `voltage-review.json`. Production files were not modified by this review.

## Review of host's isolated equivalent

Read `prototype/include/dsp/circuits/poweramps/BassmanOutputStage.h`, `prototype/README.md` and `prototype/port-test.log`. The implementation uses the mapping above, endpoint trapezoidal histories, frozen trial states and one guarded commit. Reported96/192/384k port tests show KCL below1e-11A and reactive energy identity error below2e-21J. I did not independently rerun those host tests.

The host's exact high-frequency rerender supports the physical interpretation: source-derived R/Lm/leakage reduce lastsecond DC from-2.02494V to+53.18uV, while peak remains140.805V(lastsecond) and148.322V(whole2seconds). Solver failures are zero after the separately documented convergence fix. The measured OT parasitics correct topology/DC; they do not justify claiming the extreme plate excursion is calibrated or the realtime bottleneck resolved.

## Remaining5881 heldout: interpretation, without gate/model changes

The final43-point source test has42passes and one explicit failure. AtVg0,Vp20.576V,Vs200V: source86.073345mA; model77.1926mA; absolute error8.8807mA versus fixed10%allowance8.6073mA. The exceedance is0.2734mA. The lower chart scale2.43px/mA means one vertical pixel0.4115mA; a source-value shift0.3038mA(0.74pixel) would change the categorical result. This is an uncertainty calculation, not permission to move the point.

The point is on a steep thick trace near the20V vertical ruling; `remaining-heldout-stroke.png` is the original raster crop(210,1410,245,1500) magnified10x. The selected coordinate remainsunchanged. Independently, the two250V traces give77.303mA(upperfixedfamily) and90.188mA(lowerfamily) atthatplatevoltage:12.885mA panel disagreement, much larger than the final gate exceedance. A monotonically bounded interpolation of the selected upperfamily cannot meet the lower200V point's77.466mA acceptance edge.

This establishes material source/scan ambiguity; the marginal gate failure is not by itself a provable coding defect. It also does not prove the whole8.88mA model error is digitization error. Reporting the point as an explicit source-inconsistent approximation is defensible, while reporting43/43PASS is not. The ambiguity alone need not become an indefinite blocker for a transparently qualified nominal model; complete circuit connectivity, stable numerical behavior, realtime capacity and deployment still require their own evidence. No test limit, heldout split, point or production model was changed by this review.
