# Issue: JCM800 2203 EL34 Anode and Screen Grid Model with R35-R38

## Status: completed
## Branch: feature/jcm800-el34-screen-grid
## Assignee: @antigravity

## Context
Schematic reference: Marshall Amplification Ltd., 2203 STD Output Stage & PSU, Drawing 2 (24-4-81 / 19-5-88 CPV/SG).
Primary Valve Datasheet: Mullard EL34 / Philips Data Handbook (Valves and Tubes), Class AB Push-Pull characteristics.

Output stage topology:
- 4x EL34 power pentodes: V4, V5 (Branch 1, Push) and V6, V7 (Branch 2, Pull).
- Cathodes and suppressor grids (pins 1 & 8) grounded to bus Z.
- Screen grids (pin 4): each tube has an individual 1 kOhm 5W screen grid resistor:
  - V4: R35 = 1 kOhm
  - V5: R37 = 1 kOhm
  - V6: R36 = 1 kOhm
  - V7: R38 = 1 kOhm
- Screen grid rail voltage: $V_{s, \text{rail}}$ (fed through filter choke T1 from main B+).
- Individual screen pin voltage: $V_{s, \text{pin}} = V_{s, \text{rail}} - 1000 \cdot I_{g2, \text{single}}$.
- Feedback reaction: Screen voltage drop reduces effective space-charge field and anode current, providing authentic dynamic pentode compression and screen dissipation limiting.

## Success Criteria
1. Derivation of physical EL34 pentode equations ($I_a, I_{g2}$ as functions of $V_{gk}, V_{ak}, V_{s, \text{pin}}$) from Mullard EL34 primary characteristics ($\mu_{g1g2} \approx 11$, $V_{\text{knee}} \approx 40\,\text{V}$).
2. Solution of the screen resistor interaction $V_{s, \text{pin}} = V_{s, \text{rail}} - 1000 \cdot I_{g2}(V_{gk}, V_{ak}, V_{s, \text{pin}})$ for each branch (2 parallel tubes per branch).
3. Integration into `PowerampEL34` with actual screen currents and voltages, coupled with power supply current demand.
4. Comprehensive test suite in `tests/test_el34_poweramp.cpp` (or integrated in `poweramps_tests` / `jcm800_pi_tests`):
   - Quiescent point ($V_{gk} = -38\,\text{V}$, $V_b = 460\,\text{V}$): $I_a \approx 35\,\text{mA}$ per tube (70 mA per branch), $I_{g2} \approx 4.5\,\text{mA}$ per tube.
   - Moderate drive & overdrive points.
   - Sagged / lowered screen rail.
   - Counter-test: Disconnected/mutated screen resistor feedback (`--mutate-no-screen-feedback`) rejected purely via measurement discrepancy against independent target.
5. All regression test suites pass, 0 heap allocations, 0 real-time deadline overruns in callback.
6. Bit-exact build & deployment to all 4 destinations with matching SHA-256 hashes.
7. Result published to Gitea Issue #2 with `id="el34-screen-after-2426-20261001"`, source_comment=2427, and targeted bridge packet sent to Codex.
