# CI

`.github/workflows/ci.yml` runs on every push and on pull requests to `main`,
on a GitHub-hosted Windows runner with MSVC (`/arch:AVX2 /fp:strict`, Release
optimisation **without** `/DNDEBUG`, because several tests enforce their gates
with `assert()`).

- **accuracy**: DSP-only test executables (`-DBUILD_PLUGIN=OFF`, no JUCE).
- **plugin**: JUCE-linked tests `ui_presets_tests`, `buffer_stress_tests`,
  `denormal_rt_tests` (no ASIO SDK on the runner), then the per-model CPU
  benchmark below.

Not run in CI: `acceptance_tests` (checks the four local deploy destinations and
live callback deadlines), `benchmarks_tests` / `cpu_throughput_tests` (absolute
timing gates that depend on the machine).

## Known-red tests

`test_suites.json` → `known_red` lists tests that already fail at the 0.9.20
baseline, with the exit codes of that recorded failure. They are shown in the
job summary but do not fail CI. Every other failure, a different exit code
(e.g. a crash), a timeout or a missing executable does. When a known-red test starts passing, the
summary says so; remove it from the list then.

The tests' own accuracy limits are never loosened to make CI green.

Run locally (after building):

```
python tools/ci/run_tests.py --suite accuracy --build-dir build/Release
```

## CPU benchmark per model

`tests/bench_cpu_models.cpp` runs each factory rig through the real plugin
processor at 48 kHz / 128 samples, mono in / stereo out, 4x oversampling, with a
deterministic strummed-chord signal (normal level, hard attack, silence). It
writes mean / p99 / max block time per model. The mean is divided by a fixed
scalar calibration workload measured in the same process to reduce the effect
of runner speed; the fastest of 3 runs is kept.

`compare_bench.py` fails CI when a model's normalised mean is more than 25 %
above `cpu-baseline-windows.json`. p99/max are shown but not gated.

Limits: GitHub runners have no ASIO driver, share CPUs and run at unknown
clocks. This catches relative slowdowns of the DSP code; it is **not** a
realtime qualification. The Focusrite ASIO 48k/128 gate on the real machine
stays the release criterion.

Update the baseline only for intended changes: download `bench.json` from the
`plugin-logs` artifact of a run on `main` and copy it to
`tools/ci/cpu-baseline-windows.json`.
