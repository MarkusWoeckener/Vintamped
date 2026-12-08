# Bassman full-circuit candidate, 2026-11-01

> Historisch. Der hier beschriebene Kandidat ist seit 0.9.20 (Freigabe 2026-11-23)
> der Produktpfad des Bassman. Aktueller Stand: `implementation-status.md`,
> `releases/0.9.20.md`.

## Delivered

Installed version: **0.9.18**, released **01.11.2026 14:58:18 MEZ**.
Commit: `2e38853be1d889ab5c149bca0c4029fb4360debf`, separate delivery branch
`codex/bassman-input-cab-0.9.18`. Original input network and P10Q cabinet response
are delivered. Four actual Focusrite ASIO tests at 48 kHz / 128 frames / 4x passed;
maximum callback 1942.4 us of 2666.7 us, zero overruns in the measured runs.

## Development candidate — not deployed

The candidate adds the coupled 5881 pair, plate/screen/grid capacitances,
GZ34 supply, choke/filter/bias network, Power/Standby/Ground, and the output
transformer loaded by four parallel speakers. All 85 printed schematic positions
are accounted for. This is a connectivity inventory, not an accuracy percentage.

The primary schematic is unchanged. Nominal 5881 curves come from Tung-Sol.
The capacitance reduction uses explicitly documented 6L6G data; the missing
screen-capacitance partition is an approximation. Hammond 1750K transformer
DCR/Lm/leakage and modern Jensen P10Q data are identified parameter proxies,
not measurements of a particular vintage amplifier. Heater operation is a
healthy warm boundary. No invented warm-up time or undocumented magnetic
saturation/loss curve is claimed.

The dynamic model has 15 physical unknowns. Exact block elimination and cached
speaker coefficients reduce its cost without changing the circuit equations.
Independent KCL/Jacobian, charge, energy and state-history checks passed.
42/43 held-out 5881 points meet their numerical gate; the remaining point is
0.273 mA beyond the 10% gate, with 0.412 mA/pixel source resolution and conflicting
manufacturer panels. It remains recorded as a failed gate with source uncertainty.

## Current convergence and delivery blocker

Bounded adaptive trapezoidal integration is now integrated in the development
checkout and builds as actual VST3/Standalone. It retries only failed complete
intervals with 4, 16 or at most 64 substeps. Each attempt restores the complete
before-state; input endpoints are interpolated and control settings held.
Acceptance still uses the original physical residual gates.

All five real PluginProcessor ten-second cases now complete with **zero failed
accepted stages, zero fatal intervals and zero NaN**. There were 662 recovered
intervals in total, with no more than 85 internal step calls per original interval.
Independent fault injection at three rates verifies complete rollback after
partial commits, exact agreement with manual accepted subdivisions, and fatal
containment without advancing any physical state. Phase error <=4.23e-16 rad.

Earlier TR-only, Hybrid, direct-curve and BDF2 experiments remain frozen. They did
not individually eliminate all native failures; none was substituted for a
passing complete path. Every original part, curve and tolerance remains intact.

**Remaining blocker: actual realtime cost.** Focusrite ASIO at 48 kHz / 128 frames
still fails all five cases. Baseline p99 callbacks are 3.91–4.82 ms against the 2.667 ms deadline.
The early-return candidate is also still over budget: p99 4.01–4.70 ms;
worst measured switch callback 14.63 ms, versus 42.79 ms in the earlier run.
Event frame timings differ slightly between driver runs; these are bounded
measurements, not a general guaranteed speedup. The early native comparison
keeps all five cases free of fatal steps; three outputs are bit-identical,
Normal relative RMS difference -85.4 dB and Y -100.7 dB from different accepted
subdivisions. These small differences are recorded, not called bit-identical. The candidate is not
installed. Current work profiles the actual native path and compares an early
return from an already failed inner nonlinear solve, avoiding redundant outer
attempts before the same complete-interval retry. No new model simplification.

## Completion and delivery

Codex owns the work. No new assignment or availability dependency on Antigravity.
The next release requires zero failed internal steps in the full product path,
acceptable audio-band error against the temporal reference, and actual ASIO
callback deadlines. Preserve the verified parameter IDs/legacy restore behavior,
set a new visible version and release timestamp, deploy to all four established
targets, and verify their hashes. Existing 0.9.18 stays installed until then.

Current evidence under the task folder `work/bassman-20261101/`:
- `delivery-0.9.18/deployment.json`, `full/delivery-asio.json`
- `input/dynamic-5881/actual-asio.json`, `lto-rejected.md`
- `input/native-convergence/README.md`, `first-stage/README.md`
- `input/dynamic-substep/first-step.txt`, `fine-step.txt`
- `input/dynamic-adaptive/results.txt`, `results-rest.txt`, `actual-asio.json`
- `input/dynamic-adaptive-review/README.md`, `rollback.log`
- `transformer/capacitance/review/README.md`, `speaker-cache/README.md`

## Measured linear-solver optimization

The native profile identifies ordinary Schur condensation as the largest self-time
cost (27.37% of the instrumented run, including initialization). An exact rank-two
representation now replaces nine redundant local right-hand sides by plate and
grid basis responses. All original equations, tolerances and full15 backward
residual checks remain; unexpected structure retains the dense fallback.

Independent18-case KCL/Jacobian/long-double and structural-fallback checks pass.
All five native10s schedules have zero unresolved stages. Cases0-3 differ by at
most1.06e-7 FS; switched operation differs by at most0.000535 FS over a bounded
transient with different accepted adaptive subdivisions. This is not bit identity.
Quiet ABBA total CPU time improves4.97% for BrightHigh and4.35% for switches.
The deadline is still missed; these measurements do not yet qualify the candidate for deployment.
Evidence: task `work/bassman-20261101/input/condensed-rank2/README.md`.
Next: reduce the remaining Schur solve using its verified physical sparsity,
without removing any coupling, then repeat native correctness and callback timing.

The next exact reduction is now integrated: eliminate the sparse V2 chain and
both PI plates, solve the4x4 core, then reconstruct every eliminated variable.
Independent topology derivation and code review agree across original controls,
capacitances and NFB. Exact support masks, fixed-pivot guards and the complete15
backward-residual/dense fallback remain.18 independent matrix cases,7 negative
structure/pivot cases and all five native10s schedules pass without fatal samples.
Quiet ABBA versus the previous rank-two solver saves another6.88% BrightHigh and
8.52% switched-case CPU time. The switch p99.9 still measures10.98ms, so the
candidate still does not qualify for deployment at48kHz/128frames.
Evidence: task `input/condensed-sparse4/README.md`, `timing-summary.json`,
`frozen-hashes.json`; independent `input/sparse-schur-analysis.md`.

The line search now reuses its fully overwritten trial Jacobian instead of
zeroing and copying an extra225-double matrix on every rejected trial. Final
callback-state restoration remains intact. All2.4million captured samples across
the five10s native cases are bit-identical to sparse4; zero fatal/stage/NaN
failures. This removes proven redundant memory operations; no separate speedup
claim is made. Evidence: task `input/dynamic-trial-reuse/README.md`.

A final exact sparse residual pass now checks all15 original rows over their67
permitted entries. Every other matrix entry must be exactly zero or the full
pivoted solver is used; all15 results must be finite.18 physical fixtures,
316 tiny/ordinary off-mask perturbations and45 nonfinite-result cases pass.
All2.4million native samples and recovery statistics remain bit-identical to the
previous candidate. Quiet ABBA saves another4.90% BrightHigh /6.35% switched-case
CPU time. BrightHigh p99 remains3.325ms; switched p99.9 remains9.592ms. Evidence:
task `input/sparse-residual/README.md`, `timing-summary.json`, `frozen-hashes.json`.

The separate local adaptive-TR experiment was NOT integrated. Although rollback
and all five native cases passed, its changed temporal mesh did not materially
reduce switched callback tails. It remains under task `input/adaptive-local/`.
Next: qualify the combined exact optimizations as an actual VST3 via Focusrite
ASIO, then inspect counted nonlinear work specifically in long switch blocks.

## Actual optimized VST3 checkpoint

Commit3b6738a builds as VST3 and Standalone. The muted Focusrite USB ASIO replay
at48kHz/128frames still misses its2666.7us deadline in all five cases. Normal
Bright/Normal/Y/preset p99 values are3141.8/3095.6/3308.9/3057.6us; switched p99
4103.8us and maximum14534.8us. No nonfinite output, unexpected block or driver
error. Over-budget callbacks925/844/1147/682/1251; driver xrun counter unsupported.
This is substantially faster but not a qualified live release. Installed0.9.18
is unchanged. Actual binary hash and retained bundle: task
`input/solver-optimized/source.json`; full measurement `actual-asio.json`.

A compiler-only FMA-contraction experiment also remains unpromoted: five native
cases converge, but BrightHigh is1.81% slower and switches effectively unchanged,
with added rounding/trajectory differences. Production flags remain strict.

The isolated switched-case work trace identifies the concentrated cost: frame
193280 has16992 F/J evaluations,11051 in subsequently failed nonlinear solves,
and92 matrix rebuilds. Ordinary64-iteration-cap failures explain only21.1% of
that block's F/J count. A later successful15-iteration solve disproves a simple
8-iteration/1%-merit stagnation rule. Next: directly time matrix rebuilding in
those blocks and inspect successful-search cost histograms before choosing any
bounded earlier retry. Evidence: task `input/switch-work/README.md`.

The previously accepted initial supply-load predictor has now also been restored
to the dynamic path. It changes only the first rail guess; the actual signed
loads, original closure tolerances and single accepted physical commit remain.
Five native10s cases and twelve variable-rate rollback cases pass without fatal
samples. Quiet ABBA saves8.42% BrightHigh and10.88% switch-case CPU time against
3b6738a. Different accepted subdivisions give bounded output variation (switch
max0.001625FS, RMS6.63e-6FS); no bitidentity claim. Evidence:
task `input/rail-predictor/README.md`, `timing-summary.json`, `frozen-hashes.json`.
The combined candidate still needs its actual VST3/ASIO qualification.

The existing dynamic Newton iteration ceiling is now24 instead of64. No new
per-evaluation counter or branch was added; strict accepted residual gates and
whole-interval adaptive retry remain. This specifically bounds unsuccessful work,
not the definition of a solved circuit. All five native10s outputs (2.4million
samples) and recovery statistics remain bit-identical against3b6738a. Quiet ABBA
means improve2.55% BrightHigh /3.54% switches; switch maxima remain11.54-12.70ms.
This bounded fixture evidence is not universal convergence or realtime proof.
A separately tried128-F/J counter was slower and is NOT in production.
Evidence: task `input/newton-limit24/README.md`; combined rail-predictor plus24
ceiling now requires fresh native and actual VST3/ASIO qualification.

## Combined rail prediction / bounded Newton: actual delivery gate

Candidate a1fcad7 builds as VST3 and Standalone. Five native 10-second cases have
zero fatal/stage failures; all 2.4 million output samples are bit-identical to
the rail-predictor candidate. The actual muted Focusrite USB ASIO test at
48 kHz / 128 frames still fails all five timing gates (budget 2666.7 us):

| Case | p99 us | maximum us | over-budget callbacks |
|---|---:|---:|---:|
| BrightHigh | 3235.7 | 4748.8 | 369 |
| Normal | 3333.2 | 4262.6 | 429 |
| Y inputs | 3352.9 | 4466.1 | 408 |
| Preset route | 2886.3 | 3909.3 | 141 |
| Original switches | 3434.6 | 12406.7 | 396 |

No nonfinite audio, unexpected callback sizes or driver errors. The driver
does not expose an xrun counter. This is progress in computation, not a live-ready
release. Installed 0.9.18 remains unchanged. Frozen actual binary and provenance:
task `input/rail-current/source.json`; ASIO report `actual-asio.json`.
VST3 SHA256: `1f1d84072ffd5132cc0581e21bd973157a15c1023b5322cfa59044cfdf7c7adb`.

The final-device-Jacobian cache in DualInputStage was NOT promoted: 112,383
Bassman/Marshall checks and 2.4 million native samples were bit-identical, but
ABBA saved only 0.48% BrightHigh and made switches 5.10% slower on average.
A strict-FP `-mtune=znver2` compiler-only probe is also isolated for now: small
1.25%/2.93% mean improvement, no qualified worst-case/ASIO result.
Next work is the exact passive reduced-matrix product and targeted Jacobian
diagnosis at real failed switch iterations, not weaker residual tolerances.
Gitea progress: collaboration issue 2, comment 3748.

## Confirmed device-table discontinuity correction

The 5881 physical cutoff lies inside a uniform Fast-table cell. Relocating
that cell's zero-valued endpoint to the actual cutoff removes an artificial
current jump of up to15.8nA in the bounded probe. The corrected jump is below
2e-15A, with4,752 derivative and480 unchanged-outside-cell checks passing.
The source table and physical cutoff are unchanged. Five native10s cases
have zero fatal/stage failures; switched RMS variation is1.267e-6FS with a
changed adaptive mesh. This is a correctness fix, not a realtime claim.
Evidence: task input/cutoff-continuity/README.md and hashes.json.
Independent failed-Newton traces identify other ordinary LUT plate-cell
boundaries at the first ten failures; this cutoff fix does not resolve those.

GE12AX7/GE12AY7 double interpolation now uses the same exact coordinates
inside and outside the table. This removes a second confirmed artificial
current jump (3.952nA to6.94e-18A in boundary probes). Tables and all float/Koren
APIs remain unchanged. Existing manufacturer holdouts, full-grid/DC checks
and five native cases pass. Switched mesh changes (maximum0.002041FS, relative
RMS-62.74dB), so this is again a correctness fix, not bitidentity or a live gate.
Evidence: task input/triode-continuity/README.md.
