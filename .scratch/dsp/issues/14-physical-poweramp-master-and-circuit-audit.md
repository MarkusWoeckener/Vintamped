Status: resolved
Type: task
Blocked by: 13

# 14: Wire Physical Poweramp Master Volume and Audit All Pedal and Amp Schematics

**What to build / fix:**
- Wire UI Master knob to physical poweramp master potentiometer:
  - In PluginProcessor.cpp: master parameter range 0.0f .. 1.0f (display 0.0 .. 10.0, default 0.8f).
  - Feed master parameter directly to rig.setTargetPowerampMaster(master) (smoothed parameter).
  - In RigManager.h:
    - Remove masterGain_ digital volume scaling after cabinet IR convolution in process().
    - Post-cabinet acoustic digital gain is strictly calibrated to neutral 0 dB (1.0f).
    - applyPowerampMaster(float val) forwards to all active poweramp models (powerampKT66_, poweramp6V6_, poweramp6L6_, powerampEL34_, powerampEL84_).
- In PluginEditor.cpp:
  - Update Master knob display text (0.0 .. 10.0 scale, no dB).
  - Bump version to v0.5.6.
- Comprehensive circuit schematic audit:
  - Verify every pedal circuit (TS9, SD1, Fuzz Face, Rangemaster, Bluesbreaker) against authentic schematics (component values, tapers, diode thresholds).
  - Verify every preamp circuit (Blackface AB763, Bassman 5F6-A, JTM45, JCM800 2203, AC30 Top Boost) against authentic schematics.
  - Verify every poweramp model (6V6, 6L6, KT66, EL34, EL84) against authentic phase inverter and power tube topology.
- Update automated tests and verify all passing.
- Rebuild & deploy VST3 and Standalone binaries.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
