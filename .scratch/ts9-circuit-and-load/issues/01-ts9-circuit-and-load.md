# Issue 01: TS9 Circuit and Load Integration

Status: closed
Type: task

## Description
1. Clean up SD-1 test in `tests/test_pedals.cpp`:
   - Removed the SD-1 "Mutation Rejection" block comparing constants.
   - Updated 5 amp specs in SD-1 load test to exact values from `RigManager::getPreampInputSpec()`:
     Bassman (1M, 34k, 160pF), JTM45 (1M, 34k, 200pF), Blackface (1M, 34k, 200pF), JCM800 (1M, 68k, 210pF), AC30 (1M, 0, 200pF).
2. TS9 circuit in `src/dsp/circuits/pedals/TubeScreamerTS9.h`:
   - Input stage: $C_1 = 22\,\text{nF} / 510\,\text{k}\Omega$, $C_2 = 1.0\,\mu\text{F} / 10\,\text{k}\Omega$ into non-inverting input IC1A. No passive resistive loss (Teiler 1.000).
   - Clipping stage: 2 antiparallel 1N4148 diodes, $R_4 = 51\,\text{k}\Omega$ (Stock) / $4.7\,\text{k}\Omega$ (Clean Mod), Drive $500\,\text{k}\Omega$ reverse-log, $C_4 = 51\,\text{pF}$, ground leg $R_3 = 4.7\,\text{k}\Omega / C_3 = 47\,\text{nF}$ (720.5 Hz mid-hump).
   - Tone stage: active 2nd-order biquad ($R_5=1\text{k}, C_4=220\text{n}, \text{VR}_2=20\text{k}, R_8=220, C_6=220\text{n}, R_9=1\text{k}$) upgraded to double filter states.
   - Level pot: 100k log taper with clean mute (`level_ <= 1.0e-6f`).
   - Output stage: Q2 emitter buffer driving $R_{14} = 470\,\Omega$, $C_9 = 10\,\mu\text{F}$, pull-down $R_{15} = 100\,\text{k}\Omega$, loaded into grid impedance ($r_{\text{stopper}}, c_{\text{in}}, r_{\text{leak}}$) modeled via 2nd-order DF2T biquad.
3. Grid load integration in `RigManager.h`:
   - `pedalTS9_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn)` passed on prep and preset change.
   - Coupling set to pass-through when TS9 is active (modeled exactly once).
4. Tests:
   - 144-point small-signal discrete transfer matrix: max complex error 0.00027% (< 2.0%).
   - 40-point 5-preset grid load match: max complex error 0.00017% (< 2.0%).
   - TS9 physical mutation rejection test: missing C2 rejected (53.13% error), bypassed grid load rejected (37.00% error).
   - Clean mute: 0V during mute, 0.0013 mV reopen delta.
   - Acceptance tests: 0 deadline overruns, 0 heap allocations in audio callback across 48k/64, 48k/127, 48k/128, 44.1k/128, 96k/128.
5. Deployment:
   - All 4 target destinations verified bit-exact.
