# 01: Conservative Output Gain Staging & Headroom Calibration

**What to build / fix:**
- Reduce default acoustic output scaling `kOutputCalibration` from 0.18 to 0.06 (-10 dB) in `RigManager.h`.
- Ensures that even with Preamp Gain at 100%, Fuzz/Drive pedals engaged, and aggressive playing, the DAW track output stays strictly below -6 dBFS without triggering master bus overloads or safety limiter saturation.
- Update UI version string to `v0.4.4 (Studio Calibrated)`.

**Blocked by:** none

**Status:** in-progress
