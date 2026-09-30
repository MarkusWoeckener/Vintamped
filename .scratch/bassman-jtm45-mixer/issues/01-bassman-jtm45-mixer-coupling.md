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
- Regression tests: `preamps_tests` 16/16 PASS, `rigs_tests` 24/24 PASS, `acceptance_tests` 5/5 PASS.
- Deployment verified bit-exact across all 4 destinations.
- Delivered to Codex on Gitea Issue #2 as comment #2310.
