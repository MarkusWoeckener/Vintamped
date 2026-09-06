Status: resolved
Type: task
Blocked by: 04

# 05: Triode 2D-LUT Range Expansion & Realistic Guitar Input Headroom

**What to build / fix:**
- Expand `Triode2DLUT` range from `[-10V .. +2V]` to `[-30V .. +6V]` with smooth analytical Koren tail evaluation outside the table, preventing hard boundary clipping on heavy bass pick attack (E and A strings).
- Calibrate nominal guitar input scaling from `in * 2.0f` to `in * 0.50f` (250 mV nominal pickup voltage at 0 dBFS input) in `RigManager.h`, giving realistic physical headroom to the V1 input triode.
- Smooth power tube cutoff transitions across all 5 power amps (KT66, 6L6, 6V6, EL34, EL84) to eliminate sharp piecewise derivative jumps.
- Update UI version string to `v0.4.8 (Analog Tube Dynamics) | Pure-Vector WDF`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
