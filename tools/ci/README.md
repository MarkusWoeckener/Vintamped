# CI

`.github/workflows/ci.yml` runs on every push and on pull requests to `main`,
on a GitHub-hosted Windows runner with MSVC (`/arch:AVX2 /fp:strict`, Release
optimisation **without** `/DNDEBUG`, because several tests enforce their gates
with `assert()`).

- **accuracy**: DSP-only test executables (`-DBUILD_PLUGIN=OFF`, no JUCE).
- **plugin**: JUCE-linked tests `ui_presets_tests`, `buffer_stress_tests`,
  `denormal_rt_tests` (no ASIO SDK on the runner).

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
