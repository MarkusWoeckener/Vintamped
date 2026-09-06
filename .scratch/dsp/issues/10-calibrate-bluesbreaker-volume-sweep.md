Status: resolved
Type: task
Blocked by: 09

# 10: Calibrate Bluesbreaker Volume Potentiometer Taper and Unity Gain

**What to build / fix:**
- In the original Bluesbreaker, the Volume pot is a 100k logarithmic potentiometer following the passive tone recovery circuit.
- The previous volume formula was `volumeScale = volume_ * (0.40f + 0.75f * volume_)`.
- At low settings (0.1 to 0.4), this gave excessive linear gain, while at high settings it reached unity too early and lacked the authentic log audio sweep of an A100k pot.
- Recalibrate `volumeScale` using an authentic logarithmic audio taper $A(v) = v^2 \cdot (0.25 + 0.75 \cdot v)$, ensuring:
  - Complete silence at 0.0 (`volumeScale = 0.0`).
  - Unity gain at ~1:00 to 2:00 rotation (~0.7).
  - Maximum output boost matches authentic passive 100k log divider with diode ceiling (~1.15V to 1.35V peak).
- Update unit tests in `tests/test_pedals.cpp`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
