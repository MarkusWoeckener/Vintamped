# Issue 04: JCM800 Authentic NFB & Presence Network Simulation

## Context
Following Codex Review #2399 on Gitea Issue #2:
- Anode/load KCL convergence and measurement-driven mutation tests are confirmed and closed.
- Next block: Component-accurate JCM800 NFB and Presence network per Schematic Drawing 2 (2203 STD Output Stage & PSU).
- Replaced generic 4.5 kHz / -12 dB shelving filter with dedicated component-accurate `NFBNetworkJCM800`:
  - $R_{22} = 100\,\text{k}\Omega$ ($+ R_{\text{source}} = 0.2\,\Omega \implies R_{22,\text{eff}} = 100000.2\,\Omega$) from 4-Ohm OT secondary tap to node $F$.
  - $R_{23} = 4.7\,\text{k}\Omega$ from node $F$ to ground.
  - Series branch: $C_{17} = 100\,\text{nF}$ and $VR_6 = 22\,\text{k}\Omega$ LIN potentiometer in parallel with $R_{23}$ to ground. Wiper connected to ground bus Z ($R_p(p) = (1 - p) \cdot 22000\,\Omega$).
  - Node $F$ connects to PI long tail resistor $R_{20} = 10\,\text{k}\Omega$ and AC coupling capacitor $C_{15} = 0.1\,\mu\text{F}$ (to V3B grid).
  - Secondary tap scaling: $k_{\text{tap}} = \sqrt{4/8} = 1 / \sqrt{2} \approx 0.70710678$.
  - LTP Phase Inverter loading admittance: $Y_{\text{PI}} = 4.69327 \times 10^{-5}\,\text{S}$ ($Z_{\text{PI}} \approx 21.3\,\text{k}\Omega$).
  - Total node F conductance: $G_0 = G_{22} + G_{23} + Y_{\text{PI}} \approx 2.69699 \times 10^{-4}\,\text{S}$.
  - Nominal DC gain: $H_{\text{sec}}(0) = k_{\text{tap}} \frac{G_{22}}{G_0} \approx 0.026218$ (-31.63 dB).

## Status: COMPLETED

### Verification Results
1. Analytical Reference Comparison:
   - Maximum Deviation from Discrete Reference: Mag = 0.00 dB ($\le 0.01$ dB bound), Phase = 0.00 deg ($\le 0.05$ deg bound).
   - Maximum Deviation from Continuous Reference: Mag = 0.08 dB ($\le 0.10$ dB bound), Phase = 0.02 deg ($\le 1.00$ deg bound).
   - Tested at 20, 100, 1000, 5000, 10000 Hz at 192 kHz and 384 kHz across Presence = 0.0, 0.5, 1.0.
2. Counter-Tests (Gegenproben):
   - Mutated $C_{17} = 10\,\text{nF}$: Discrepancy at 1 kHz / Pres 1.0 = 7.85 dB (> 0.1 dB bound) -> Exit 1.
   - Mutated Potentiometer Wiring (Inverted): Discrepancy at 10 kHz / Pres 1.0 = 26.00 dB (> 0.1 dB bound) -> Exit 1.
   - Nominal run -> Exit 0.
3. Closed-Loop Negative Feedback Phase Sign:
   - NFB signed differential gain into PI: -55.93.
   - Closed-loop attenuation: -4.61 dB (Output RMS drops from 1.844V to 1.084V). Confirmed negative feedback phase.
4. Regression Suites:
   - `poweramps_tests.exe`: 13/13 PASSED (Exit 0).
   - `rigs_tests.exe`: 24/24 PASSED (Exit 0).
   - `oversampling_tests.exe`: 100% PASSED (Exit 0).
   - `acceptance_tests.exe`: Preset 4 callback 5/5 configurations, 0 deadline overruns, 0 heap allocations.
5. Bit-Exact Deployment:
   - All 4 delivery destinations synchronized bit-exact.
