# Issue 34: Physical Circuit Simulation of Boss SD-1 Super Overdrive

## Status: resolved
- Date: 2026-09-09
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/pedals/SuperOverdriveSD1.h`

## Problem Description
The current `SuperOverdriveSD1` implementation uses the same heuristic VA hybrid pattern that the TS9 previously used:
1. An isolated IIR high-pass filter for the ground leg ($4.7\text{ k}\Omega + 47\text{ nF}$).
2. Missing feedback capacitor $C_c$ ($100\text{ pF}$), which physically rolls off high frequencies in the clipping loop and softens switching transients.
3. An isolated scalar asymmetric diode clipper without reactive feedback coupling.
4. A generic Audio EQ Cookbook biquad for the tone stage instead of the authentic Boss SD-1 active op-amp tilt control network.
5. Empirical polynomial volume scaling instead of physical potentiometer voltage divider loading.

## Target Architecture (Same Principle as TS9 Issue #32)
1. **Asymmetric Clipping Stage (IC1A):**
   - Ground branch: Companion model of $R_6 = 4.7\text{ k}\Omega$ and $C_3 = 47\text{ nF}$ ($f_c = 720.5\text{ Hz}$) tracking state $s_{Cz}$.
   - Feedback loop: Parallel network of $R_{fb} = 33\text{ k}\Omega + \alpha_{drive} \cdot 1\text{ M}\Omega$, capacitor $C_c = 100\text{ pF}$ ($R_{Cc} = \frac{1}{2 C_c f_s}$ companion resistance), and asymmetrical diode configuration (2 forward, 1 reverse 1N4148 silicon diodes).
   - Nodal KCL solved at inverting node $v_-$ using coupled Norton companion:
     $$v_d + R_p \cdot I_{diode\_asym}(v_d) = R_p \cdot (i_z + I_{eq\_Cc})$$
     with $R_p = R_{fb} \parallel R_{Cc}$.
   - Authentic 9V op-amp saturation rails ($\pm 4.0\text{V}$).
2. **Active Tone Stage (IC1B):**
   - Exact mathematical derivation of the SD-1 active tilt/shelving network ($20\text{ k}\Omega$ pot VR2, $R_7 = 10\text{ k}\Omega$, $R_8 = 470\ \Omega$, $R_9 = 10\text{ k}\Omega$, $C_5 = 27\text{ nF}$).
   - Closed-form continuous $H(s)$ discretized via bilinear transform to Direct Form II Transposed.
3. **Active Low-Pass Filter (C6 Mod):**
   - Active low-pass filter ($R_9 = 10\text{ k}\Omega \parallel C_6 = 10\text{ nF}$, $f_c = 1591.5\text{ Hz}$).
4. **Output Stage & Buffer:**
   - Authentic 10k log level potentiometer and BJT emitter-follower output impedance ($1000\ \Omega$).

## Acceptance Criteria
- [x] No generic cookbook biquads or decoupled IIR clipping drivers.
- [x] Full companion discretization of $C_c = 100\text{ pF}$ and $C_z = 47\text{ nF}$.
- [x] Asymmetric clipping produces authentic $k_2$ even harmonics (ratio $\sim 1.6:1$ to $1.8:1$ between positive and negative peak).
- [x] Active tone control matches hardware frequency response curves.
- [x] All unit tests in `pedals_tests` pass.
