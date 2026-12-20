# AGENTS.md

Instructions for coding agents working on Vintamped.

## Machine-specific instructions

If a file `AGENTS.local.md` exists next to this one, read it first and follow it. It is
not committed (see `.gitignore`) and holds what only applies to one machine, such as
deploy folders, tool paths and the shell to use.

## Agent skills

### Issue tracker
Issues are tracked as GitHub Issues. See `docs/agents/issue-tracker.md`.

### Triage labels
Canonical triage vocabulary (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### CI
The CI gate is run locally. See `docs/agents/ci.md`.

### Domain docs
`CONTEXT.md`, `docs/architecture.md`, `docs/models.md`. See `docs/agents/domain.md`.

## Rules for every change

- Simulate the original circuit with its original controls only. No controls the original
  does not have (for example no master volume on an amp that has none). The one agreed
  exception is the CLEAN MOD switch of the Green OD 9 (`docs/models.md`).
- Use the neutral model names (Tweed, Brit KT66, Blackface, Class-A 30, Brit Lead, Green OD 9,
  ...). Manufacturer and model trademarks may appear only as source citations in comments
  and docs. `tools/check_trademarks.py` enforces this and runs first in the accuracy suite.
- Never loosen an accuracy limit to make a test pass. Known-red tests are listed with a
  reason in `tools/ci/test_suites.json`.
- Docs are written in English and describe only the current state of the plugin: no
  development or bug history, no lists of what is missing, no status scores. Open work
  goes into GitHub issues.

## Deployment after a plugin build

Building `Vintamped_All` builds the three plugins (Vintamped, Vintamped Pedals, Vintamped Amp)
and copies their `.vst3` bundles and standalone `.exe` files to the configured deploy folders
(Windows only). Nothing is deployed unless folders are configured:

- `VINTAMPED_DEPLOY_VST3_DIRS`: list of folders that receive `Vintamped.vst3`,
  `Vintamped Pedals.vst3` and `Vintamped Amp.vst3`
- `VINTAMPED_DEPLOY_STANDALONE_DIR`: folder that receives the three standalone `.exe` files

Set them with `-D...` on the CMake command line, as environment variables of the same
names, or in the untracked file `cmake/local-deploy.cmake`, for example:

```cmake
set(VINTAMPED_DEPLOY_VST3_DIRS "C:/Program Files/Common Files/VST3")
set(VINTAMPED_DEPLOY_STANDALONE_DIR "C:/Audio/Standalone")
```

A fresh git worktree does not contain `cmake/local-deploy.cmake`; copy it there or pass the
values with `-D`. `acceptance_tests` checks that the deployed binaries match the build.

When copying a bundle by hand in PowerShell, give the parent folder as destination
(`Copy-Item -Path '.../Vintamped.vst3' -Destination '<folder>' -Recurse -Force`), never
the bundle name itself, or Windows creates `Vintamped.vst3\Vintamped.vst3`.

## Shell use on Windows

- Run CMake configure and build commands from PowerShell: Git Bash rewrites `/O2` into a path.
- Prefer Git Bash for complex file manipulation and git scripts.
- Use CMake built-ins (`cmake -E copy_directory`, `cmake -E make_directory`) for file
  operations in build scripts.
