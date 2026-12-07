# 5881 representation: resumed 02 November 2026

Status: IN_ARBEIT. Isolated candidate work; installed 0.9.19 is unchanged.
Continuation of the existing `../.../bassman-20261101/input/same-state-5881`
reproducer at frozen DSP revision 187eb25. The one-day development pause expired.

## Result and decision

Replacing only grid-family interpolation is insufficient. With plate-C1 it
passes the original 64-step comparison (25.692 microvolt secondary, 0.583900 mV
internal), but fails the extended 2048-step comparison (250.063 microvolt,
11.8440 mV). No promotion based on the short pass.

The isolated exact-device candidate keeps all original family, zero-grid and
screen-current functions and analytic derivatives, sharing normalized electrode
coordinates and applying the same chain rule explicitly. It agrees with Direct
over all 2048 common states: max secondary 6.43130e-12 V, max internal
5.55502e-10 V, identical accepted subdivision, zero convergence failures.
This is numerical equivalence to the existing device law, not new manufacturer
fidelity or a hearing result. Existing source-model limitations still apply.

Runtime is the remaining cost of this route: a 192000-step/one-second clean
220-Hz, 0.1-V amp-only run takes 1.083-1.086 CPU seconds, compared with
0.810-0.813 for BaselineFast and 1.322-1.343 for Direct. Two alternating passes,
375 groups of 512 internal samples each, no audio device. Candidate p99 is
3.903-3.917 ms versus 2.931-3.177 ms baseline; a 48k/128 live interval is
2.667 ms. Neither is a qualified whole-plugin callback measurement. Both passes
have zero convergence failures, fatal intervals or recovery subdivisions.
The shared exact-coordinate implementation is faster than unoptimized Direct,
but about 34% slower than Fast in this amp fixture. Device microbenchmark alone
is about 375-379 ns/evaluation versus 84-87 ns Fast; do not infer full-plugin
speed from that ratio.

The next engineering step is to retain this accurate comparison target and
reduce measured coupled-solver work (uProf: condensation, Newton trials and
state evaluation), then measure actual processBlock/ASIO. Blind table-density
increases are not supported by these results. No approximation was accepted,
no error gate was relaxed, and no failed candidate was deployed.

## Causal probes and negative results

Prediction 1: exact original seven-curve grid interpolation will remove the
error. It improves the plate-C1 candidate but fails the longer comparison.
Using it with the original linear plate/zero-grid tables fails even 64 steps.
Prediction 2: remaining zero-grid or screen lookup errors drive the mismatch.
Replacing both with the existing exact laws removes it to floating-point noise.
Replacing only zero-grid leaves a different adaptive mesh at one step.
Prediction 3: smoother/denser tables can retain the speed without this error.
Cubic interpolation across screen voltage, with exact family and screen current,
reduces the error to 85.378 microvolt / 1.94348 mV, still above the 1-mV gate.
Halving screen spacing, double table storage and finer high-plate spacing do
not materially improve the worst case. Analytic plate tangents and finer
low-plate spacing can change adaptive retries and create large one-step state
differences; neither is accepted. This is not proof of a distinct algebraic root
on an identical mesh. Raw comparisons and the unchanged Direct trajectory are
retained for diagnosis.

## Reproduce and inspect

- `probe.cpp` accepts output prefix and candidate mode, 64 original steps.
- `extended.cpp` adds step count, amplitude and frequency; tested with
  `2048 .2 6137`, fixed internal 192kHz and identical prior Direct states.
- Three copied Engine objects per step; only Direct advances the reference.
- `compile*.json` and `build*.log` preserve compiler/options; MinGW DLL path
  must include C:/msys64/mingw64/bin. The first launch without it exited 1
  without generating data; no result is attributed to that failed launch.
- `*-preserved.h` retain each candidate header. Replace only
  `src/dsp/wdf/TungSol5881C1Fast.h` with the desired preserved version before
  rebuilding; `C1-probe-preserved.h` provides exact modes 1/3/4. Mode 4 uses all
  exact functions, mode 5 in cubic variants uses the candidate zero-grid table.
- The test-side name C1 in executable stdout is inherited from the older
  harness. CSV uses Candidate; the selected mode/header identifies the model.
- `*.csv` contain every step, errors, residuals and adaptive statistics.
  `*.jsonl` contain complete before/after physical histories, not just output.
- `check.py FILE Candidate COUNT` returns 0 only if every requested step is
  complete/finite/converged and max secondary <=100 microvolt and internal
  <=1 mV. BaselineFast can be selected instead. `summary.json` retains actual
  check exit codes: baseline and rejected candidates return 1, exact mode 0.
  Harness exit 0 alone never establishes an accuracy pass.
- `amp-bench.cpp`/`amp-bench.csv`: columns pass, model (0 Fast, 1 shared exact,
  2 Direct), total microseconds, p99 microseconds, max microseconds, failures,
  recovered intervals, fatal intervals, output checksum. Each starts from its
  own initialized state; this is a timing comparison, not waveform equality.
- `bench.cpp`/`bench.csv`: device-only three alternating repetitions.
- `source-hashes.json` identifies source/header snapshots and binaries.

The long comparison was deliberately extended after the first short pass.
Physical-data holdouts, final callback timing and live delivery are separate
requirements. Installed 0.9.19 remains available for Markus' listening feedback.
