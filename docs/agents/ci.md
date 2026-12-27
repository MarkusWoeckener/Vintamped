# CI gate (local runs)

GitHub Actions is disabled for this repository. The workflow `.github/workflows/ci.yml`
stays in the repo and runs again when Actions is enabled in Settings → Actions → General.
The gate is a local run of the same steps. A PR's description states where and how it was
tested.

## Accuracy suite (every PR)

Run on the maintainer's Windows PC with clang-cl (Visual Studio toolset `ClangCL`, `/fp:precise` without contraction),
mirroring the `accuracy` job. clang-cl is the Windows compiler for tests, benchmarks and
the deployed plugin: it runs the DSP about 15 % faster than MSVC with the
same strict floating-point semantics (no FP contraction, no fast-math). It needs the Visual
Studio components "C++ Clang Compiler for Windows" and "MSBuild support for LLVM (clang-cl)
toolset". Run the CMake calls from PowerShell: Git Bash rewrites `/O2` into a path. Without
`-T ClangCL` the same commands build with MSVC.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -T ClangCL -DBUILD_PLUGIN=OFF -DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2"
cmake --build build --config Release --parallel
python tools/ci/run_tests.py --suite accuracy --build-dir build/Release --log-dir ci-logs/accuracy
```

Requires Python with numpy and clang 20 or newer for `realtime_check`; without such a clang on
the `PATH`, `pip install ziglang` provides one. Do not add `/DNDEBUG`: several gates are `assert()`s.
The suite starts with `trademark_check` (`tools/check_trademarks.py`): it fails
when a trademark model or manufacturer name appears in an identifier, a key-like string or
a file name under `src/`, `tests/`, `tools/`, `cmake/` or `CMakeLists.txt`. Comments and
prose strings may still cite the originals. In the documentation (`README.md`, `CONTEXT.md`,
`AGENTS.md`, `THIRD_PARTY_NOTICES.md`, `docs/`) it checks file names, Markdown headings (an
amp or pedal mark only inside "(after the ...)") and local machine paths;
`docs/reference-data/` is source data and is not checked. New code uses the neutral names (Tweed 5F6-A,
Brit KT66, Brit Lead, Class-A 30, Green OD 9, ...); `tools/trademarks/rename_rules.py`
holds the full old-to-new list.

`realtime_check` (`tools/realtime_check/check.py`) finds code in `src/dsp` that may allocate
memory, lock, do I/O or initialise a static variable on the audio thread. It needs no build:
it marks the `noexcept` functions of a temporary copy as `[[clang::nonblocking]]` and compiles
every amp and pedal with `-Wfunction-effects`. `noexcept` functions named `prepare` and
constructors are not checked, and neither is the plugin code in `src/plugin`. Fix a
finding in the code. When it is safe, add it to `tools/realtime_check/allowed.json` with
the reason. A planted fault in `probe.cpp` makes the check fail if the analysis does not run.

A Linux build (GCC/Clang) in the cloud is a useful pre-check, but Windows/clang-cl
remains the reference for the gate.

## Plugin suite and CPU benchmark (PRs touching DSP or the plugin)

Mirrors the `plugin` job, on the Windows PC (`acceptance_tests` additionally checks the
deploy folders configured with `VINTAMPED_DEPLOY_*`, see `AGENTS.md`):

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -T ClangCL -DBUILD_PLUGIN=ON -DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2"
cmake --build build --config Release --parallel --target ui_presets_tests buffer_stress_tests denormal_rt_tests split_plugins_tests split_plugins_matrix_tests bench_cpu_models
python tools/ci/run_tests.py --suite plugin --build-dir build/Release --log-dir ci-logs/plugin
build/Release/bench_cpu_models.exe ci-logs/plugin/bench.json 8 3 48000,96000
python tools/ci/compare_bench.py --baseline tools/ci/cpu-baseline-windows.json --current ci-logs/plugin/bench.json
```

The separate pedal and amp plugins are benchmarked with the optional kind `split` (pedal
plugin alone per pedal, amp plugin alone per amp); compare their sum with the `chain` runs:

```
build/Release/bench_cpu_models.exe ci-logs/plugin/bench-split.json 8 3 48000,96000 chain,split
```

The baseline was recorded on a GitHub `windows-2022` runner. Numbers from the local
PC are not directly comparable: judge regressions relative to a bench run of `main`
on the same machine, not only against the stored baseline.

## Profile-guided build (PGO, deployed plugin)

The plugin for listening tests and releases is built with clang-cl PGO. The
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

PRs that do not change the sound are merged once the Codex review comments are handled
and the local accuracy suite passes. Sound-changing PRs wait for the maintainer's
listening test.
