Status: resolved
Type: task
Blocked by: 08

# 09: Calibrate Authentic Pedal Gain Potentiometers and Circuit Topologies

**What to build / fix:**
- Investigate and calibrate Gain / Drive pot curves and gains across simulated pedals against original schematics:
  - Marshall Bluesbreaker: The original 1991/1992 circuit uses two op-amp stages (IC1A non-inverting gain stage with R15 100k linear pot in feedback, followed by IC1B inverting soft-clipper stage with 4 antiparallel 1N4148 diodes). In the previous single-stage simplification, max feedback gain was Av ≈ 11x, which provided insufficient drive for guitar signals. Model both stages / full gain structure so Drive provides authentic Marshall breakup up to saturated crunch.
  - Tube Screamer TS9: Verify 51k + 500k reverse-audio pot taper.
  - Boss SD-1: Verify 33k + 1M drive pot taper.
  - Fuzz Face: Verify reverse-log fuzz pot taper (1k pot + 20uF emitter cap).
  - Rangemaster Treble Booster: Verify 10k linear boost potentiometer range.
- Update unit tests in `tests/test_pedals.cpp`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
