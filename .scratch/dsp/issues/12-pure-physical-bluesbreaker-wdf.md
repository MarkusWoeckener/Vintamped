Status: resolved
Type: task
Blocked by: 11

# 12: Pure Physical WDF Implementation of Marshall Bluesbreaker (Zero Heuristics)

**What to build / fix:**
- Completely remove artificial heuristics (`effDrive`, `stage2Gain_` arbitrary formulas).
- Strictly model the authentic 1991 Marshall Bluesbreaker schematic using pure physical electronics equations:
  - IC1A: Non-inverting op-amp with linear Drive pot R15 (100k) + R8 (10k) and passive dual highpass network:
    $R_{fb1} = 10000 + \text{drive} \cdot 100000$ (linear physical taper).
    Ground network: $R_2 = 33\text{k}\Omega \parallel C_2 = 10\text{nF}$ and $R_3 = 27\text{k}\Omega \parallel C_3 = 10\text{nF}$.
  - AC coupling: $C_6 = 0.1\,\mu\text{F}$, $R_8 = 10\text{k}\Omega$.
  - IC1B: Inverting op-amp stage with feedback network $R_{10} = 220\text{k}\Omega \parallel (R_{11} = 6.8\text{k}\Omega + \text{4 diodes})$.
    Virtual ground current: $i_{in} = v_{ac} / R_8 = v_{ac} / 10000$.
    Equivalent Thévenin port resistance of feedback network: $R_p = R_{10} \parallel R_{11} = 220\text{k} \cdot 6.8\text{k} / (220\text{k} + 6.8\text{k}) = 6596.1\,\Omega$.
    Thévenin driving voltage: $v_{th} = -i_{in} \cdot R_{10} = -22.0 \cdot v_{ac}$.
    Output voltage: $v_{out} = v_{clip} = \text{DiodeClipper}(v_{th}, R_p)$.
  - Passive Tone Stage: Authentic transfer function from R16 (25k), R12 (6.8k), C8 (10nF), C9 (10nF).
  - Output Volume Stage: Authentic logarithmic potentiometer A100k taper $v_{vol} = \text{volume}^2 \cdot (0.35 + 0.65 \cdot \text{volume})$ directly on the signal.
- Verify 100% test passing in `tests/test_pedals.cpp` and `tests/test_rigs.cpp`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
