# CI gate (GitHub Actions paused)

Since 2026-12-08 GitHub Actions is disabled for this repository (billing problem on
the account). The workflow `.github/workflows/ci.yml` stays in the repo unchanged, so
it works again as soon as Actions is re-enabled in
Settings → Actions → General.

Until then, the "Windows CI green" gate is replaced by local runs of the same steps.
A PR's description must state where and how it was tested.

## Accuracy suite (every PR)

Run on the maintainer's Windows PC with clang-cl (Visual Studio toolset `ClangCL`, `/fp:strict`),
mirroring the `accuracy` job. Since #66 clang-cl is the Windows compiler for tests,
benchmarks and the deployed plugin: it runs the DSP about 15 % faster than MSVC with the
same strict floating-point semantics (no FP contraction, no fast-math). It needs the Visual
Studio components "C++ Clang Compiler for Windows" and "MSBuild support for LLVM (clang-cl)
toolset". Run the CMake calls from PowerShell: Git Bash rewrites `/O2` into a path. Without
`-T ClangCL` the same commands build with MSVC, which still works.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -T ClangCL -DBUILD_PLUGIN=OFF -DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2"
cmake --build build --config Release --parallel
python tools/ci/run_tests.py --suite accuracy --build-dir build/Release --log-dir ci-logs/accuracy
```

Requires Python with numpy. Do not add `/DNDEBUG`: several gates are `assert()`s.
The suite starts with `trademark_check` (`tools/check_trademarks.py`, issue #80): it fails
when a trademark model or manufacturer name appears in an identifier, a key-like string or
a file name under `src/`, `tests/`, `tools/`, `cmake/` or `CMakeLists.txt`. Comments and
prose strings may still cite the originals. In the documentation (`README.md`, `CONTEXT.md`,
`AGENTS.md`, `THIRD_PARTY_NOTICES.md`, `docs/`) it checks file names, Markdown headings (an
amp or pedal mark only inside "(after the ...)") and local machine paths (issue #81);
`docs/reference-data/` is source data and is not checked. New code uses the neutral names (Tweed 5F6-A,
Brit KT66, Brit Lead, Class-A 30, Green OD 9, ...); `tools/trademarks/rename_rules.py`
holds the full old-to-new list.
A Linux build (GCC/Clang) in the cloud is a useful pre-check, but Windows/clang-cl
remains the reference for the gate.

## Plugin suite and CPU benchmark (PRs touching DSP or the plugin)

Mirrors the `plugin` job, on the Windows PC (`acceptance_tests` additionally checks the
deploy folders configured with `VINTAMPED_DEPLOY_*`, see `AGENTS.md`):

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -T ClangCL -DBUILD_PLUGIN=ON -DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2"
cmake --build build --config Release --parallel --target ui_presets_tests buffer_stress_tests denormal_rt_tests bench_cpu_models
python tools/ci/run_tests.py --suite plugin --build-dir build/Release --log-dir ci-logs/plugin
build/Release/bench_cpu_models.exe ci-logs/plugin/bench.json 8 3 48000,96000
python tools/ci/compare_bench.py --baseline tools/ci/cpu-baseline-windows.json --current ci-logs/plugin/bench.json
```

The baseline was recorded on a GitHub `windows-2022` runner. Numbers from the local
PC are not directly comparable: judge regressions relative to a bench run of `main`
on the same machine, not only against the stored baseline.

## Profile-guided build (PGO, deployed plugin)

Since #66 the plugin for listening tests and releases is built with clang-cl PGO. The
script makes an instrumented build, trains it with `bench_cpu_models` (all amps, pedal
chains, events and full-drive scenarios at 48 and 96 kHz), merges the profile with
`llvm-profdata` and builds the requested targets with it. PGO only changes code layout,
inlining and branch weights; the output is bit-identical to the plain build (checked on
all bench scenarios).

```
powershell -ExecutionPolicy Bypass -File tools/pgo/build_pgo.ps1                 # builds Vintamped_All (deploys if configured)
powershell -ExecutionPolicy Bypass -File tools/pgo/build_pgo.ps1 -Targets bench_cpu_models
```

The CMake switch behind it is `WDF_PGO=OFF|GENERATE|USE` with `WDF_PGO_PROFILE=<.profdata>`
(clang or clang-cl only). Tests and benchmarks for PR gates still use the plain build
above unless a PR is about PGO itself.

## Merge rule

Auto-merge (non-sound-changing PRs, Codex comments worked) now needs the local
accuracy suite to pass instead of green Windows CI. Sound-changing PRs still wait for
the maintainer's listening test.
