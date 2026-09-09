# Issue 32: Physical TS9 Tube Screamer Circuit Simulation

## Status: resolved
- Date: 2026-09-09
- Branch: `fix/32-physical-ts9-circuit-simulation`
- Severity: High (Model accuracy & circuit authenticity)

## Problem Description
The previous TS9 implementation (`TubeScreamerTS9.h`) was a heuristic Virtual Analog hybrid rather than a physical simulation:
1. **Missing Component:** The 51 pF capacitor ($C_c$) across the feedback loop was mentioned in comments but absent from the code.
2. **Decoupled Feedback Loop:** The 720 Hz ground network ($R_2 = 4.7\text{ k}\Omega, C_z = 47\text{ nF}$) was computed as an isolated IIR high-pass filter driving an isolated scalar diode solver, ignoring the bidirectional feedback interaction and reactive charge storage of $C_c$.
3. **Generic Tone Biquad:** The tone control was a generic Audio EQ Cookbook peaking/shelving filter with an empirical fudge factor (`compGain = 1.6`), rather than the actual active TS9 op-amp tone network.
4. **Empirical Level Curve:** The volume/level control was a polynomial curve.
5. **No Op-Amp Saturation / Headroom:** Power supply rails ($\pm 4.0\text{V}$) were missing.

## Resolution
1. **Physical Clipping Stage Simulation:**
   - Ground leg ($R_2 = 4.7\text{ k}\Omega, C_z = 47\text{ nF}$) discretized via trapezoidal companion model tracking state $s_{Cz}$.
   - Feedback network: Parallel combination of $R_{fb} = R_3 + \alpha_{drive} \cdot 500\text{ k}\Omega$, $C_c = 51\text{ pF}$ ($R_{Cc} = \frac{1}{2 C_c f_s}$ companion resistance), and 1N4148 antiparallel diode pair ($I_s = 2.52\text{ nA}, \eta = 1.752, V_t = 25.85\text{ mV}$).
   - Nodal KCL solved at the inverting input $v_-$ with Norton companion model $v_d + R_p \cdot I_{diode}(v_d) = R_p \cdot (i_z + I_{eq\_Cc})$ using Newton-Raphson.
   - Op-amp supply rail saturation ($\pm 4.0\text{V}$) with capacitor charge tracking.
2. **Pre-Tone & Active Tone Network:**
   - Physical pre-tone passive lowpass ($R_5 = 1\text{ k}\Omega, C_4 = 220\text{ nF}$).
   - Exact mathematical transfer function derived directly from TS9 schematic (IC1B, 20k W-taper pot, 220 Ohm + 220 nF ground network, 1k feedback/input resistors):
     $H(s) = \frac{1 + s \cdot \tau_z}{1 + s \cdot \tau_p}$ discretized via bilinear transform to Direct Form II Transposed.
3. **Output Stage:**
   - 100k log volume pot with authentic unity level at 12 o'clock (~0.37V) and 1.15V peak ceiling at max level.
   - 100 Ohm emitter-follower output impedance.
4. **Verification:**
   - 20/20 unit tests green in `pedals_tests` (including mid-hump profile, diode breakup, clean mod, active tone sweep, and multi-sample-rate stability).
   - Clean compilation of `WDFGuitarRig_All` and automated deployment to all 4 standard destinations.
