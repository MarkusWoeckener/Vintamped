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

`tests/bench_cpu_models.cpp` runs the real plugin processor, mono in / stereo
out, 128-sample blocks, oversampling on (4x at 48 kHz, 2x at 96 kHz, so the
amp core runs at 192 kHz in both cases), at **48 kHz and 96 kHz**, with a
deterministic strummed-chord signal (normal level, hard attack, silence). Per
sample rate it measures:

- **amp**: each of the five factory rig presets, no pedal.
- **chain**: each of the five pedals (Bluesbreaker, TS9, SD-1, Fuzz Face,
  Treble Booster), active with default knobs, in front of the most expensive
  amp, the Tweed Bassman 5F6-A.
- **events**: each factory rig with a deterministic event every 250 ms: hard
  jumps to the end stops of gain, tone stack (bass/middle/treble/presence),
  master and sag; a pedal switched in and out (cycling through all five);
  and a switch to the next factory preset and back. The worst block in the
  50 ms after each event (covers the 20 ms parameter ramps) is reported per
  event type, separately from the steady-state runs. Event runs last at least
  five full cycles (10.25 s, input looped), so every pedal is switched in once.

Steady scenarios report mean / p99 / max block time. The mean is divided by a
fixed scalar calibration workload measured in the same process to reduce the
effect of runner speed. Of 3 runs, the fastest mean and the smallest per-type
event peak are kept (noise from other tenants only ever adds time).

Block deadlines: 2,667 us at 48k/128, 1,333 us at 96k/128.

`compare_bench.py` writes all of it to the job summary: steady tables with
max/deadline, the worst chain per rate, and event peaks per model and type with
margin to the deadline. It **fails** CI when a steady scenario's normalised mean
is more than 25 % above `cpu-baseline-windows.json`, or on non-finite output.
p99, max and event peaks are compared and flagged (`::warning`) when over the
deadline, but not gated: on shared runners they are mostly scheduling noise.

Limits: GitHub runners have no ASIO driver, share CPUs and run at unknown
clocks. This catches relative slowdowns of the DSP code; it is **not** a
realtime qualification. The Focusrite ASIO 48k/128 gate on the real machine
stays the release criterion.

Update the baseline only for intended changes: take `bench.json` from the
`plugin-logs` artifact of a run on `main`, or from the job log (the bench step
prints it after `----- bench.json -----`), and copy it to
`tools/ci/cpu-baseline-windows.json`.

Run locally (after building `bench_cpu_models`):

```
build/Release/bench_cpu_models.exe bench.json 8 3 48000,96000
python tools/ci/compare_bench.py --baseline tools/ci/cpu-baseline-windows.json --current bench.json
```
