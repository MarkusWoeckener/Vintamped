# 45249 topology with Hammond1750K parameter proxy

The pinned Fender5F6-A schematic remains the sole circuit topology. Hammond1750K is a replacement-part parameter proxy, not measured original45249 data. Primary manufacturer sheet: https://www.hammfg.com/files/parts/pdf/1750K.pdf , local parent directory1750K.pdf. Both rendered pages inspected.

## Mapping

The sheet specifies4000ohm end-to-end center-tapped primary,2ohm secondary; Brown-Blue DCR89.43ohm; secondary DCR0.180ohm; Brown-Blue open-circuit inductance12.5H, short-circuit leakage3.34mH, both at1kHz/1V.

End-to-end turns ratio N=sqrt(4000/2)=44.72136; each half n=N/2=22.36068. Primary copper is modeled as two equal44.715ohm halves (symmetry assumption; individual half DCR not specified). Magnetizing inductance referred secondary12.5/N^2=6.25mH. Aggregate measured leakage referred secondary3.34mH/N^2=1.67uH. Aggregate leakage is assigned to the secondary series equivalent; individual winding leakage cannot be deduced uniquely from the sheet.

At output terminal V, I=the existing FOUR-driver total speaker current plus feedback current. Internal winding EMF E=V+0.180*I+Lleak*dI/dt. Magnetic current dIm/dt=E/Lm. Core balance n*(Ia1-Ia2)=I+Im. Plate equations Vp1=B-44.715*Ia1-n*E and Vp2=B-44.715*Ia2+n*E retain idle/common-mode copper loss; primary reflected0.044715ohm must NOT also be added in series. Screen equations retain original470ohm feeds and existing source-grounded5881 law.

Endpoint trapezoidal stores winding current/leakage voltage and magnetizing current/EMF. All trials hold those four histories frozen. A successful global amplifier step commits each once; repeated OT commit is a no-op. No saturation coefficient is invented. Primary winding capacitance and core loss were added later as documented estimates (#66, docs/bassman-ot-parasitics.md). This is a linear small-signal transformer proxy, not complete magnetic hysteresis physics.

## Bounded independent physical checks

port-test.cpp closes KCL with a2ohm resistor at96/192/384k and evaluates conservation identities. KCL<1e-11A; reactive work minus stored-energy change<2e-21J; copper power identity error<9.1e-13W; copper loss nonnegative; duplicatecommit exact no-op. These checks validate bookkeeping and solver residuals, not vintage-transformer fidelity.

## Integration

Only the scratch include tree is edited. Its amplifier calls output.prepare(rate) and output.commit() once. Production remains untouched. The old solver tolerances and source model remain intact. Exact HF scenario is rate-study/render.cpp1920002,6137Hz0.2Vpeak,2seconds, physical6500ohm/160pF source, BrightHigh/Bright0.5/Normal0.3, tone andPresence0.5.

## Exact high-frequency result

Both ideal and measured-proxy runs have zero unresolved samples with unchanged final1e-7A/1e-5V global gates. Ideal:85290fallbacks,150.770V whole-run peak,24.5768seconds for2seconds audio. Proxy:81912fallbacks,148.322V whole-run peak,23.5931seconds. These separate timings are diagnostic, not an alternating performance claim.

Lastsecond mean ideal-2.02494V versus proxy+0.0000531777V; RMS34.7604 versus33.8596V; lastsecond peak138.196 versus140.805V. The finite magnetizing branch corrects the impossible persistent secondaryDC. Source-derived R/Lm/leakage alone do not remove high-frequency flyback or the runtime failure. This is not a deployable result.

Logs: hf192.json, hf-comparison.json; retained physical signal hf192.f32. Existing corrected ideal reference is../../full/hf-corrected4.f32/log.

## Exact device-evaluation reuse

Final optimized header SHA256 a280de780690879ff4011689bd5bd364eda7e70ae0785d4aa2685643ba84f127. Initial tube value evaluated once; accepted line-search value reused at next Newton iteration and final result. No arithmetic, acceptance or physics changes.3780 independent paired fixed-port fixtures at96/192/384k, including nonpositive screen rails, cutoff/knees and secondary +/-150V: results, residuals, iteration counts and committedenergy bitidentical;0unresolved. Actual first19200HFframes bitidentical to retained20V/32iteration reference,0failedsamples,181fallbacks. cache-check.cpp/log and step-study/cache-waveform-check.txt. Shortwall.307294s for.1saudio is diagnostic only; not a paired timing claim.

## Candidate integration

Integrated in the unreleased full Bassman candidate2026-11-01. All transformer histories commit once; accepted tube evaluations are reused without altering values. Fixed20V Newton search bounds with32 iterations replace4V/eight iterations; the same final1e-7A/1e-5V acceptance is retained. Full2s6137Hz comparison before evaluation reuse: max15.26microvolt /relativeRMS1.23e-8 against the slow bracket reference. Clean guitar384000samples bit-identical. Exact local reuse check3780fixtures and19200HF samples bit-identical. Complete176.4/192/384k circuit/switch/routing test has zero unresolved/nonfinite samples. Actual VST3 Focusrite48k/128 test still misses deadlines inall5cases: p993.37-4.25ms, maximum5.67ms versus2.667ms budget. Not deployed; installedversion0.9.18. Further worktargets a13-unknown jointNewton, not reducedphysical coverage.
