# Issue 59: AC30 Top Boost & Spring Reverb Driver Specialization

## Status
- State: resolved
- Assignee: Antigravity
- Date: 2026-09-20
- Priority: Medium
- Blocked by: #56, #57
- Branch: `fix/ac30-and-reverb-driver-specialization`

## Context & Audit Findings
1. **Vox AC30 Top Boost (`src/dsp/circuits/preamps/AC30Preamp.h`)**:
   - JMI OS/010 Issue 3: Add 100pF bright cap over volume pot.
   - Add 25uF cathode bypass capacitor across 1.5k resistor on V2a gain stage.
   - Treble pot is 1M Log (audio taper).
   - Supply voltage calibrated to +290V (OS/010).
2. **Spring Reverb Driver (`src/dsp/circuits/reverb/SpringReverbDriver.h`)**:
   - Fender AB763: 12AT7 twin-triode specialization (mu=60, rp=10.9k).
   - AC transformer plate loading (22.8k reflected impedance) separated from DC quiescent state.
   - Utilize `coreFlux_` for low-frequency non-linear saturation.
3. **CathodeFollower (`src/dsp/circuits/preamps/CathodeFollower.h`)**:
   - Numerically stable form `2*x / (sqrt(1 + 4*a*x) + 1)` to prevent float cancellation on microvolt signals.

## Acceptance Criteria
- [x] AC30Preamp reflects authentic JMI OS/010 schematic (100pF bright cap, 25uF Ck on V2a, 1M log treble pot, 290V supply).
- [x] SpringReverbDriver utilizes authentic 12AT7 parameters and active core flux saturation.
- [x] Unit tests in `tests/test_preamps.cpp` pass with stable CathodeFollower evaluation.
