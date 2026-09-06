Status: resolved
Type: task
Blocked by: 05

# 06: Pedal Level Boost & Realistic Gain Staging Headroom

**What to build / fix:**
- Connect pedalTrebleBooster_.setLevel() in RigManager::applyPedalLevel() so the LEVEL knob functions for the Treble Booster.
- Implement realistic output volume potentiometer boost curves for all overdrive/booster/fuzz pedals (TubeScreamerTS9, SuperOverdriveSD1, MarshallBluesbreaker, FuzzFace, TrebleBooster).
- Allow up to +12 dB to +14 dB output boost at maximum Level setting (linear scale up to ~4.5x - 5.0x), enabling pedals to authentically drive the tube preamp into saturation, compression, and singing sustain.
- Calibrate nominal unity gain around 11 to 12 o'clock (Level 0.40 .. 0.50).

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
