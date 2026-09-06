Status: resolved
Type: task
Blocked by: 15

﻿# Issue 16: Physical Pedal-to-Amp Input Impedance & Grid Coupling

## Problem
Currently, the output voltage of a stompbox pedal is passed directly as an ideal unloaded voltage source to the tube preamplifiers without modeling the real electrical loading between the pedal's output impedance ($Z_{out}$) and the amplifier's input stage ($R_{leak} \parallel C_{in}$ and $R_{stopper}$).

## Circuit Topology & Equations
1. **Amp Input Impedance:**
   - Grid leak resistor: $R_{leak} = 1.0\,\text{M}\Omega$ to ground.
   - Grid stopper: $R_{stopper} = 34\,\text{k}\Omega$ (JTM45, 5F6-A, AB763) or $68\,\text{k}\Omega$ (JCM800, AC30).
   - Input capacitance: $C_{in} = C_{m} + C_{cable} \approx 160\,\text{pF} - 210\,\text{pF}$.
2. **Pedal Output Impedance ($R_{out}$):**
   - TS9: $\approx 100\,\Omega$ (active BJT emitter follower)
   - SD-1: $\approx 1000\,\Omega$ (active BJT emitter follower)
   - Bluesbreaker: $100\,\text{k}\Omega$ pot model (max $\approx 25\,\text{k}\Omega$)
   - Fuzz Face: $500\,\text{k}\Omega$ unbuffered passive pot (up to $125\,\text{k}\Omega$)
   - Treble Booster: $10\,\text{k}\Omega$ passive pot (up to $2.5\,\text{k}\Omega$)
   - Direct Guitar (None): $\approx 6.5\,\text{k}\Omega$
3. **Coupling Transfer Function:**
   - Attenuation factor: $H_{div} = \frac{R_{leak}}{R_{out} + R_{leak}}$
   - Cutoff time constant: $\tau = (R_{stopper} + R_{out} \parallel R_{leak}) \cdot C_{in}$
   - $H(s) = H_{div} \cdot \frac{1}{1 + s \tau}$

## Tasks
1. Expose `getOutputImpedance()` in all 5 pedal classes.
2. Implement input impedance parameters and coupling filter in `RigManager`.
3. Add verification unit test in `test_rigs.cpp`.
4. Run all test suites.
5. Deploy VST3 and Standalone, bump version to v0.5.8.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
