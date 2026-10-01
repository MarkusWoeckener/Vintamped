# Spec: TS9 Circuit, Filter Topologies & Amplifier Grid Load Integration

## Overview
Implement the full physical circuit revision for the Ibanez TS9 Tube Screamer pedal model, matching the authentic Maxon/Ibanez schematic (JRC4558D op-amp, 2x 1N4148 clipping diodes, active tone circuit, loaded level network, and output buffer grid termination).

## Requirements
1. **Test Cleanup for SD-1**:
   - Remove pseudo-mutation test block in `tests/test_pedals.cpp`.
   - Update amp specs in SD-1 load test to actual presets in `RigManager`:
     - Bassman: 1M / 34k / 160pF
     - JTM45: 1M / 34k / 200pF
     - Blackface: 1M / 34k / 200pF
     - JCM800: 1M / 68k / 210pF
     - AC30: 1M / 0 / 200pF
2. **TS9 Component and Network Audit**:
   - Input Stage: Input buffer / coupling network ($C_1 = 0.022\,\mu\text{F}$, input impedance, divider).
   - Clipping Stage: $R_3 = 4.7\,\text{k}\Omega$ (Clean Mod) vs $51\,\text{k}\Omega$ (Stock), $C_3 = 0.047\,\mu\text{F}$, Drive pot $500\,\text{k}\Omega$, parallel capacitor $C_4 = 51\,\text{pF}$.
   - Tone Stage: Verified physical nodal model for active tone control ($R_7, C_5, R_8, C_6, \text{VR}_{\text{tone}}$).
   - Level Stage & Output: Level pot loading, output buffer emitter follower, series resistor $R_{10} = 100\,\Omega$, coupling capacitor $C_{10} = 10\,\mu\text{F}$, pull-down $R_{11} = 10\,\text{k}\Omega$, terminated into amplifier grid load ($r_{\text{stopper}}, c_{\text{in}}, r_{\text{leak}}$).
3. **Verification**:
   - Small-signal transfer matrix across frequencies and pot settings.
   - Large-signal diode clipping ceiling, symmetry, harmonic profile.
   - Real-time zero-heap callback test in `acceptance_tests`.
   - Deployment and bit-exact sync across 4 locations.
