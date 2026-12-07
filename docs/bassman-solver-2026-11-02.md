# Bassman solver: direct full-matrix assembly, 02 November 2026

Implemented in the main development source: the eight-node stage now stamps
its residual/Jacobian directly into the existing fifteen-node workspace.
The intermediate eight-node matrix/residual and their copy are gone. The whole
15x15 Jacobian is still cleared; every residual entry is assigned. Old 8x8
callers retain the original matrix assignment through compile-time selection.
No equations, component laws, summation order, Newton seed, stopping limits,
line searches, callback side effects or adaptive commit/rollback rules change.
Only `src/dsp/circuits/preamps/BassmanV2PI.h` changes in production.

## Measured result

Current main source frozen before experiments; baseline and candidate Processor
and native harness translation units separately rebuilt with identical compiler
options (-O3, AVX2/FMA available, fno-fast-math, ffp-contract=off). Existing actual
PluginProcessor::processBlock harness, clean DI, mono input/stereo output,
48kHz/128frames/4x, ten seconds per scenario, frozen observed event frames.
No audio device was opened. CPU timing excludes construction and file writing;
it includes processBlock. A stale inherited log preamble says timing is not
measured; the explicit TIMING records are the actual chrono measurements.

Alternating baseline/candidate/candidate/baseline runs, 3750 callbacks each:

| Scenario | Baseline mean total | Candidate mean total | Saving | Baseline p99 | Candidate p99 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Bright input, original control events | 7.239410 s | 6.977274 s | 3.621% | 2.89260 ms | 2.82365 ms |
| Power/Standby/Ground events | 7.357447 s | 7.110636 s | 3.355% | 3.06345 ms | 3.04310 ms |

Both candidate total times are below both corresponding baseline times.
Tail times remain variable. The 2.667ms callback deadline is still exceeded;
this is not a real-time qualification and not a new ASIO result.

All five existing ten-second scenarios (three input choices, rig change,
power/standby/ground) finish with zero failed stages, failed blocks and
nonfinite outputs. Captured left-channel output is bitidentical in every pair
(2.4 million samples across the five distinct schedules); event frames and
adaptive statistics also match. The difficult amp-only trajectory comparison
adds8192 steps at220Hz and5760 at6137Hz, each with40 observed state values:
all13952 snapshots are bitidentical, including410 recovered HF intervals.

Independent existing18-case physical KCL/Jacobian/long-double dense checks:
max relative solve error1.18941e-12; relative finite-difference Jacobian
error1.12921e-5 under the unchanged5e-5 gate; residual-reference error1.77636e-15A.
The316 off-mask perturbation and45 nonfinite-result checks also pass. An
independent Codex subagent reviewed initialization, aliasing and all call sites
and found no defect. The former eight-node entry points remain covered.

## Decisions on other probes

- Sparse zero-product removal: bitidentical, but only~0.13% in the normal
  schedule/~2.26% in switching; not adopted in this change.
- Alternating accepted Jacobian buffers: bitidentical but~0.3-0.7% average gain
  within run variation; not adopted.
- Linear accepted-state Newton predictor: normal220Hz is within the frozen
  accuracy budget, but6137Hz differs by66.7V secondary and changes adaptive
  subdivisions. Rejected, never integrated. The test did not loosen any gate.

## Evidence and reproduction

The complete artifact directory is
C:/Users/MW-Guitars/Documents/Codex/2026-09-18/s/work/bassman-20261102/sparse-evaluation.

- `assembly/src` is the integrated candidate; `baseline/src` is the frozen
  unmodified main source. `variant-hashes.json` records headers and executables.
- `prepare_assembly.py`, variant `compile-*.json` and `build-*.log` preserve
  construction. These scripts generate isolated copies, not deployed plugins.
- `assembly-review15.log`, `assembly-support-test.log`: independent checks,
  exit0. Earlier `checks.py` targets the separate sparse-residual experiment.
- `measure_assembly.py`, `assembly-timing.json`, `assembly-summary.json`:
  actual paired timings and exact SHA comparisons; mismatches raise errors.
- `verify_remaining.py`, `assembly-remaining.json`: the other three schedules.
- `trajectory.cpp`, baseline/assembly trajectory data and
  `assembly-trajectory.json`: full observed state equality; both binaries exit0.
- Non-selected variants and their red results remain separate and reproducible.

Installed0.9.19 is unchanged. This full-model solver is not used by that older
release's simplified power path; it would be misleading to create a release
for a CPU change that does not benefit that path. The full Bassman still needs
accurate5881 integration, further time reduction and live qualification before
replacing the currently playable plugin.
