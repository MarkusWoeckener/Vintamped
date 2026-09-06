Status: resolved
Type: task
Blocked by: 06

# 07: Vox AC30 Bright-Cap, Authentic Voicing & EL84 Poweramp Dynamics

**What to build / fix:**
- Add authentic 120pF Bright-Cap on AC30 Gain potentiometer in AC30Preamp.h (restores classic chime and sparkle at medium gain settings).
- Calibrate AC30 V1 coupling capacitance (Cout = 4.7nF) to prevent sub-rumble and low-end mud accumulation into V2.
- Recalibrate Vox Top Boost tone stack treble capacitor (cTreble = 220pF) and fix middle tail resistance (middle = 1.0 / 10k fixed) for authentic upper midrange presence.
- Map plugin Presence control to EL84 Cut filter in RigManager.h (Presence 1.0 = wide open chime, 0.0 = dark roll-off).
- Calibrate EL84 LTP Phase Inverter gain (Av = 12.5, matching authentic 47k/47k Vox plate loads) to tame excessive default distortion and restore touch-sensitive edge-of-breakup dynamics.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
