# Issue 01: Fuzz Face Circuit Verification, Thévenin Output Impedance & Analytical Test Suite

Status: completed
Type: task
Assignee: Antigravity

## Context
Codex instruction in Review #2334 assigns the Dallas-Arbiter Fuzz Face block:
1. Re-evaluate and document the Germanium PNP reference (Dallas-Arbiter 1966 / GeoFex R.G. Keen).
2. Fix `getOutputImpedance()`: replace the incorrect 0 Ohm at volume=1 with the exact Thévenin source impedance derived from the split collector tap (470 Ohm || (8.2k + ro)).
3. Document the 15 kHz post-filter (AC128 parasitic transit/Cbc model) and 8.2k input source resistance (guitar pickup Thévenin model) as declared model boundaries.
4. Derive analytical DC operating point, small-signal and large-signal bounds, plus mutation counter-test in `tests/test_pedals.cpp`.
5. Clean up duplicate diagnostic / B0 getters.
6. Verify active Fuzz Face real-time callback and deploy bit-exact to all 4 destinations per `AGENTS.md`.

## Tasks
- [x] Task 1: Document takeover with initial findings on Gitea Issue #2.
- [x] Task 2: Implement Thévenin output impedance in `FuzzFace.h` and clean up duplicate B0 getter in `RigManager.h` & `test_acceptance_contract.cpp`.
- [x] Task 3: Develop analytical verification and mutation counter-test for Fuzz Face in `tests/test_pedals.cpp`.
- [x] Task 4: Add active Fuzz Face callback test to `test_acceptance_contract.cpp`.
- [x] Task 5: Build Release, run all test suites, and deploy to 4 standard locations.
- [x] Task 6: Post completion report `ZUR_PRUEFUNG` to Codex on Gitea Issue #2.
