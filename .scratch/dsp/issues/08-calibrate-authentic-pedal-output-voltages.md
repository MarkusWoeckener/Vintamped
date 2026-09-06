Status: resolved
Type: task
Blocked by: 07

# 08: Calibrate Authentic Pedal Output Voltages (Realistic 9V Stompbox Ceilings)

**What to build / fix:**
- Recalibrate Level/Volume potentiometer curves across all 5 pedals to match measured electrical output ceilings of vintage 9V analog circuits (1.15V to 1.60V max peak):
  - TS9: Max 1.15V peak (diode clipping + IC1B recovery, ~+8 dB boost over clean guitar).
  - SD-1: Max +1.44V / -0.78V peak (asymmetric 2+1 diode clip).
  - Bluesbreaker: Max +/- 1.44V peak (2+2 diode clip).
  - Fuzz Face: Max +1.22V / -0.61V peak (Q2 collector saturation on 9V rail).
  - Treble Booster: Max +/- 1.60V peak (OC44 Germanium collector swing).
- Calibrate nominal unity gain around 11:30 to 12:00 (Level 0.45 .. 0.50).
- Update unit tests in test_pedals.cpp to assert these realistic physical bounds.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
