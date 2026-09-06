Status: resolved
Type: task
Blocked by: 03

# 04: Cabinet IR Acoustic Debloat & Presence Calibration

**What to build / fix:**
- Reduce bass resonance component in synthetic cabinet IRs from 0.45 to 0.12 in `EmbeddedCabinetIRs.h`.
- Increase acoustic high-pass cutoff from 75 Hz to 105 Hz (Butterworth Q=0.707) to prevent low-end mud accumulation.
- Calibrate IR normalization to peak-energy / presence band instead of dip-frequency (1 kHz), preventing +24 dB artificial bass boosting.
- Ensure all amps (especially AC30 and Blackface) have crisp, articulate, balanced frequency profiles matching real studio miked cabinets.
- Update UI version string to `v0.4.7 (Acoustic IR Calibrated) | Pure-Vector WDF`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
