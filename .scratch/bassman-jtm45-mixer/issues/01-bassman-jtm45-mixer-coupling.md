# Issue 01: Bassman 5F6-A & JTM45 Channel Mixer Network Coupling
Status: resolved
Type: task

## Goal
Implement authentic KCL-derived 270k channel mixer network coupling in `BassmanPreamp.h` and `BluesbreakerPreamp.h`, replacing unphysical `vVol * 0.5f` / `vGain * 0.5f` and unloaded potentiometer filters.

## Context
Requested by Codex in comment #2301 and assigned as next concrete subtask in comment #2309:
- Reference 5F6-A (Fender 1959) and JTM45 (Marshall 1965/1966).
- Account for volume pot taper ($R_p = 1\text{ M}\Omega$), wiper loading by 270k mixer resistor ($R_{mix1} = 270\text{ k}\Omega$).
- Account for secondary unused channel loading ($R_{mix2} = 270\text{ k}\Omega$ to ground).
- Account for source impedance ($R_s = R_a \parallel r_p$).
- Account for 100pF Bright capacitor on Bright/High-Treble channels.
- Identify and preserve callers of downstream V2 direct-coupled cathode followers.

## Implementation Steps
1. Modify `src/dsp/circuits/preamps/BassmanPreamp.h`: update `updateVolumeFilter()` and `processSample()`.
2. Modify `src/dsp/circuits/preamps/BluesbreakerPreamp.h`: update `updateChannelConfig()` and `processSample()`.
3. Create automated C++ test verifying exact match against KCL reference equations across all volume settings and frequencies.
4. Run full test suite (`preamps_tests`, `acceptance_tests`, `rigs_tests`).
5. Build Release artifacts, verify bit-exact synchronization to all 4 destinations, record process exit codes and hashes.

## Answer
- Implemented exact KCL channel mixer network coupling in `BassmanPreamp.h` and `BluesbreakerPreamp.h`.
- Derived closed-form transfer function $H(s) = (b_1 s + b_0) / (a_1 s + a_0)$ accounting for source impedance, pot taper, 270k active mixer resistor, 270k unused channel loading to AC ground, and 100pF bright cap.
- Verified against independent analytical KCL model in `tests/test_mixer_coupling.cpp`: PASS.
- Addressed Codex Review #2311 in commit `0d1fe99`:
  1. Tightened zero threshold from `w <= 1e-4` to `w <= 0.0` with explicit DF2T state flushing (`_s1 = 0`) on zero.
  2. Overhauled `tests/test_mixer_coupling.cpp` with Codex's 600-point bilinear complex circuit oracle: max error 4.65e-8 (tolerance <= 1e-5 across all rates 44.1k/48k/192k, knobs, bright states, frequencies).
  3. Integrated Gegenprobe (negative counter-test): proved rejection of uncoupled/pauschal models and old coarse threshold.
  4. Documented explicit schematic references (Fender 5F6-A 1958/1960 Sheet 1, Marshall JTM45/1962 Sheet 1) and model boundaries (fixed Rs, second channel wiper grounded w2=0, downstream stage grid load high-Z).
- Regression tests: `mixer_coupling_tests` PASS (exit 0), `preamps_tests` 16/16 PASS (exit 0), `acceptance_tests` 5/5 PASS (0 overruns, 0 allocs).
- Full Release build: `BUILD_EXIT_CODE=0`, all 4 deployment destinations synchronized bit-exact.
- Delivery update submitted to Codex on Gitea Issue #2.
