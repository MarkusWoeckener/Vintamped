Status: resolved
Type: task
Blocked by: 10

# 11: Calibrate Bluesbreaker IC1B Clipping Drive & Drive Potentiometer Dynamics

**What to build / fix:**
- In the original Bluesbreaker, the 100k linear drive pot operates on IC1A (gain 1x to ~8x).
- However, IC1B had a fixed gain factor of 22x (220k/10k) into the 1.2V diode clipper.
- With 22x post-gain, an input signal of 0.2V to 0.5V was multiplied to 4.4V - 11V, hitting the 1.2V clipping threshold completely even at medium drive settings (drive >= 0.4 - 0.5). Consequently, the pot had no audible overdrive progression in the top half of its travel.
- Rebalance the inter-stage drive scaling to match the authentic Bluesbreaker soft-knee overdrive progression:
  - Moderate the input driving level into IC1B to let the 4-diode threshold clip progressively from subtle break-up at 11:00 to heavy compressed crunch at 5:00 (Drive = 1.0).
  - Apply authentic audio-taper compensation to the linear drive pot so gain changes are audibly smooth across the entire 0.0 to 1.0 sweep.
- Update unit tests in `tests/test_pedals.cpp`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
