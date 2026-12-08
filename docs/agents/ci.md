# CI gate (GitHub Actions paused)

Since 2026-12-08 GitHub Actions is disabled for this repository (billing problem on
the account). The workflow `.github/workflows/ci.yml` stays in the repo unchanged, so
it works again as soon as Actions is re-enabled in
Settings → Actions → General.

Until then, the "Windows CI green" gate is replaced by local runs of the same steps.
A PR's description must state where and how it was tested.

## Accuracy suite (every PR)

Run on Markus' Windows PC (MSVC, `/fp:strict`), mirroring the `accuracy` job:

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_PLUGIN=OFF -DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2"
cmake --build build --config Release --parallel
python tools/ci/run_tests.py --suite accuracy --build-dir build/Release --log-dir ci-logs/accuracy
```

Requires Python with numpy. Do not add `/DNDEBUG`: several gates are `assert()`s.
A Linux build (GCC/Clang) in the cloud is a useful pre-check, but Windows/MSVC
remains the reference for the gate.

## Plugin suite and CPU benchmark (PRs touching DSP or the plugin)

Mirrors the `plugin` job, on the Windows PC:

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_PLUGIN=ON -DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2"
cmake --build build --config Release --parallel --target ui_presets_tests buffer_stress_tests denormal_rt_tests bench_cpu_models
python tools/ci/run_tests.py --suite plugin --build-dir build/Release --log-dir ci-logs/plugin
build/Release/bench_cpu_models.exe ci-logs/plugin/bench.json 8 3 48000,96000
python tools/ci/compare_bench.py --baseline tools/ci/cpu-baseline-windows.json --current ci-logs/plugin/bench.json
```

The baseline was recorded on a GitHub `windows-2022` runner. Numbers from the local
PC are not directly comparable: judge regressions relative to a bench run of `main`
on the same machine, not only against the stored baseline.

## Merge rule

Auto-merge (non-sound-changing PRs, Codex comments worked) now needs the local
accuracy suite to pass instead of green Windows CI. Sound-changing PRs still wait for
Markus' listening test.
