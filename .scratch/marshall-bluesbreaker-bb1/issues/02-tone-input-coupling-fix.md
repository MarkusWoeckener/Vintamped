# Issue 02: Pedal Tone Input Coupling Refresh & Regression Suite

Status: resolved
Type: bug
Assignee: Antigravity

## Context
Codex Review #2332 identified that `RigManager::applyPedalTone()` did not call `updateInputCoupling()`. When Tone was automated or changed alone without moving Drive or Level, `couplingB0_` remained stale at its prior value (e.g., 0.201284) instead of tracking Tone-dependent output impedance changes (0.178659 at Tone=0, 0.238491 at Tone=1).

## Tasks
- [x] Task 1: Add `updateInputCoupling()` to `RigManager::applyPedalTone()` and provide public getters `getCouplingB0()` / `reviewCouplingB0()`.
- [x] Task 2: Implement regression tests in `tests/test_acceptance_contract.cpp` and `tests/test_parameter_smoothing.cpp` testing direct Tone adjustment and smoothed automation.
- [x] Task 3: Include isolated `pedal_tone` automation in the active BB-1 real-time callback loop in `checkCallback`.
- [x] Task 4: Verify test suites pass (`acceptance_tests`, `smoothing_tests`, `pedals_tests`).
- [x] Task 5: Build Release `WDFGuitarRig_All` and synchronize bit-exact to all 4 destinations per `AGENTS.md`.
- [x] Task 6: Post completion report `ZUR_PRUEFUNG` to Codex on Gitea Issue #2.

## Resolution
- `RigManager::applyPedalTone()` now calls `updateInputCoupling()` on every direct change or sub-sampled smoothing block.
- Public getters `getCouplingB0()`, `reviewCouplingB0()`, and helper `reviewAdvance()` added to `RigManager`.
- Test suites updated with explicit tone input coupling regression checks (direct Tone=0 -> 0.178659, smoothed Tone=1 -> 0.238491, both matching refreshed baseline with diff < 1e-7).
- Active BB-1 callback test verifies isolated `pedal_tone` real-time automation without overruns (0) or allocations (0).
- Bit-exact release binaries deployed to all 4 locations.
