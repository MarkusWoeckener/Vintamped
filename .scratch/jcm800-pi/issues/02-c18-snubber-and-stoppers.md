# Issue 02: Authentic JCM800 2203 C18 Snubber Node Placement & Separated Stopper/Grid Nodes

## Context & Objectives
Based on Codex Review #2386 (Comment #2386 on Issue #2), resolve the two remaining schematic discrepancies in `PhaseInverterJCM800`:

1. **C18 Snubber Node Placement (Drawing 2, 2203 STD Output Stage & PSU, 19-5-88 / 24-4-81 CPV/SG):**
   - Connect $C_{18} = 47\,\text{pF}$ across the post-coupling-cap nodes $u_1, u_2$ (between the $220\,\text{k}\Omega$ bias/grid-leak nodes, behind $C_{14}/C_{16}$ and before the $5.6\,\text{k}\Omega$ stoppers).
   - Remove the direct plate-to-plate connection ($v_{p1} - v_{p2}$).
   - Ensure $C_{18}$ displacement current acts back on the PI plates consistently through $C_{14}$ and $C_{16}$.
   - Include cross-derivatives in the coupled solver.
   - Provide nominal PASS and targeted mutation FAIL for incorrect C18 wiring.

2. **Separated Stopper and Tube Grid Nodes ($u$ and $v_g$):**
   - Separate node $u$ (bias/leak/snubber node) from $v_g$ (EL34 tube grid pin).
   - Model the series resistor branch explicitly: $u - v_g = R_{\text{stop}} \cdot I_{g,\text{total}}(v_g)$ with $R_{\text{stop}} = 2.8\,\text{k}\Omega$ ($5.6\,\text{k}\Omega \parallel 5.6\,\text{k}\Omega$).
   - Tube grid current law: $I_{g,\text{total}}(v_g) = 2 \times I_{g,\text{single}}(v_g) = \frac{\max(v_g, 0)^2}{500\,\Omega}$.
   - Exact closed-form solution: $v_g = \frac{-1 + \sqrt{1 + 22.4 u}}{11.2}$ for $u > 0$; $v_g = u$ for $u \le 0$.
   - Forward solved $v_g$ exactly once to `computeEL34Current`.
   - Ensure Ohm's law and KCL are satisfied across both nodes without negative $v_g$ during positive conduction.

3. **Verification & Fresh Deployment:**
   - Correct Test 4 (signed NFB probe comparison vs open-loop `ampNoNfb`) and Test 6 Counter-Test C (actual product mutation).
   - Separate time constants: $R_g C_c = 220\,\text{k}\Omega \times 22\,\text{nF} = 4.84\,\text{ms}$ isolated cutoff vs coupled network recovery.
   - Clean rebuild of acceptance test objects (`PluginProcessor.cpp`, `PluginEditor.cpp`) to avoid stale object hashes.
   - Synchronize Release binaries bit-exact across all 4 destinations.
