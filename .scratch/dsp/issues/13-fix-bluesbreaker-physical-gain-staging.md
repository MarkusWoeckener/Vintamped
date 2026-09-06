Status: resolved
Type: task
Blocked by: 12

﻿# 13: Fix Authentic Marshall Bluesbreaker Physical Gain Staging and Volume Taper

**What to build / fix:**
- IC1A Pre-Gain stage:
  - Remove artificial 10k fixed series resistor offset from R15 potentiometer.
  - $R_{fb1} = \text{drive} \cdot 100000\,\Omega$ (0 at min, 100k at max).
  - Ground network: authentic R2 (27k) || C2 (10nF) and R3 (33k) || C3 (10nF).
- IC1B Soft-Clipper stage:
  - Set feedback port resistance: $R_p = R_{10} \parallel R_{11} = 6596.13\,\Omega$ in both constructor and `updateParameters()`.
  - Pure physical output voltage calculation: $v_{clip} = \text{clipper}.solveVoltage(v_{th})$.
- Stage 4 Volume control:
  - Replace linear-skewed curve with authentic commercial A100k logarithmic taper $v_{vol} = \text{volume}^2 \cdot (0.15 + 0.85 \cdot \text{volume})$:
    - 25% rotation (9 o'clock): ~2.3% (-33 dB) -> bedroom clean level, zero crunch into clean amp.
    - 50% rotation (12 o'clock): ~14.4% (-17 dB) -> vintage low output characteristic.
    - 75% rotation (~2:30 o'clock): ~44% -> authentic unity gain with ~1.4V clipped signal matching 0.5V bypass.
    - 100% rotation (max): 100% -> full boost ceiling (~1.4V - 1.6V).
- Update unit tests in `tests/test_pedals.cpp`.
- Bump plugin version to `v0.5.5` in `PluginEditor.cpp`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
