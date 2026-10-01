# Issue 01: TS9 Circuit and Load Integration

Status: closed
Type: task

## Description
1. Clean up SD-1 test in `tests/test_pedals.cpp`:
   - Removed the SD-1 "Mutation Rejection" block comparing constants.
   - Updated 5 amp specs in SD-1 load test to exact values from `RigManager::getPreampInputSpec()`:
     Bassman (1M, 34k, 160pF), JTM45 (1M, 34k, 200pF), Blackface (1M, 34k, 200pF), JCM800 (1M, 68k, 210pF), AC30 (1M, 0, 200pF).
2. TS9 circuit in `src/dsp/circuits/pedals/TubeScreamerTS9.h`:
   - Reference: Jack A. Orman circuit tracing 1995-1999 (Sheet 2 of Ibanez TS-9 Distortion Schematic).
   - Input stage: $R_1 = 1\,\text{k}\Omega$ series, $C_1 = 22\,\text{nF}$, $R_2 = 510\,\text{k}\Omega$ pull-down (divider $510/511$), Q1 unity buffer, $C_2 = 1.0\,\mu\text{F} / 10\,\text{k}\Omega$ into non-inverting input IC1A.
   - Clipping stage: 2 antiparallel 1N4148 diodes, $R_4 = 51\,\text{k}\Omega$ (Stock) / $4.7\,\text{k}\Omega$ (Clean Mod), Drive $500\,\text{k}\Omega$ reverse-log, $C_4 = 51\,\text{pF}$, ground leg $R_3 = 4.7\,\text{k}\Omega / C_3 = 47\,\text{nF}$ (720.5 Hz mid-hump).
   - Tone stage: active 2nd-order biquad ($R_5=1\text{k}, C_4=220\text{n}, \text{VR}_2=20\text{k}, R_8=220, C_6=220\text{n}, R_9=1\text{k}$) with $R_{\text{bias}} = 10\,\text{k}\Omega$ bias resistor ($k_{\text{in}} = 1.10$).
   - Level network: 2nd-order DF2T biquad for $C_8 = 1.0\,\mu\text{F}$, $R_{11} = 1.0\,\text{k}\Omega$, $\text{VR}_3 = 100\,\text{k}\Omega$ audio log ($w = \text{level}(0.2 + 0.8\text{level})$), $C_7 = 100\,\text{nF}$, $R_{13} = 510\,\text{k}\Omega$ bias into Q2 base. Clean mute with zero-return on `level_ <= 1.0e-6f`.
   - Output stage: Q2 emitter buffer driving $R_{14} = 470\,\Omega$, $C_9 = 10\,\mu\text{F}$, pull-down $R_{15} = 100\,\text{k}\Omega$, loaded into grid impedance ($r_{\text{stopper}}, c_{\text{in}}, r_{\text{leak}}$) modeled via 2nd-order DF2T biquad. $Z_{\text{out}} = 470.0\,\Omega$.
3. Grid load integration in `RigManager.h`:
   - `pedalTS9_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn)` passed on prep and preset change.
   - Coupling set to pass-through when TS9 is active (modeled exactly once).
4. Tests:
   - 288-point small-signal discrete transfer matrix (Stock & Clean Mod, 30-4k Hz): max complex error 0.00027% (< 2.0%).
   - Codex `network.cpp` verification: 288/288 full match, 0 failures, max error 0.012% (Exit 0).
   - Targeted mutation verification: Level network bypass rejected with 216/288 failures (Exit 1).
   - 40-point 5-preset grid load match: max complex error 0.00017% (< 2.0%).
   - TS9 physical mutation rejection test: missing C2 rejected (53.1%), bypassed level net rejected (16.9%), missing tone bias rejected (5.7%), bypassed grid load rejected (37.0%).
   - Clean mute: 0V during mute, 0.0081 mV reopen delta.
   - Acceptance tests: 0 deadline overruns, 0 heap allocations in audio callback across all 5 test configurations.
5. Deployment:
   - All 4 target destinations verified bit-exact.
