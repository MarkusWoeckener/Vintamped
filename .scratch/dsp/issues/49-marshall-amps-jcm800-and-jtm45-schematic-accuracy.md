# Issue 49: Marshall Amps (JCM800 2203 & JTM45 Bluesbreaker) Schematic Accuracy

## Status: ready-for-agent
- Date: 2026-09-10
- Priority: High
- Blocked by: #46
- Component: \src/dsp/circuits/preamps/JCM800Preamp.h\, \src/dsp/circuits/poweramps/PowerampEL34.h\, \src/dsp/circuits/preamps/BluesbreakerPreamp.h\, \src/dsp/circuits/poweramps/PowerampKT66.h\

## Problem Description
Adversarial audit revealed:
1. **JCM800 2203:**
   - 470k || 470pF treble-peaker network before 1M Gain pot was missing.
   - V2a to V2b cathode follower used AC coupling with arbitrary -15V clamping heuristic instead of true DC coupling (~180-200V).
   - EL34 poweramp modeled 50W (2x EL34, 3.4k) instead of authentic 100W Model 2203 (4x EL34, 1.7k) with inaccurate cutoff (-39.2V vs -36V bias = 3.2V headroom).
2. **Bluesbreaker / JTM45:**
   - V2a to V2b DC-coupled cathode follower accurately modeled with grid current loading.

## Acceptance Criteria
- [ ] JCM800: Add 470k || 470pF treble peaker before gain pot.
- [ ] JCM800: Galvanic DC-coupling for V2a/V2b cathode follower.
- [ ] JCM800: 100W 4x EL34 load impedance and proper EL34 grid bias/headroom.
- [ ] JTM45: DC-coupled cathode follower with grid loading.
- [ ] Regression tests pass.
