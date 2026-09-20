# Issue 58: Analog Pedals Physical Circuit & Schematic Alignment

## Status
- State: resolved
- Assignee: Antigravity
- Date: 2026-09-20
- Priority: High
- Blocked by: #56
- Branch: `fix/analog-pedals-schematic-accuracy`

## Context & Audit Findings
Codex & Antigravity audit identified circuit mismatches across all 5 analog overdrive/fuzz pedals:
1. **Tube Screamer TS9 (`src/dsp/circuits/pedals/TubeScreamerTS9.h`)**: Pre-tone lowpass (R5=1k, C4=220nF) and active tone stage (IC1B) cascaded unbuffered (+12.5 dB error at 8 kHz); must be solved jointly via KCL.
2. **Boss SD-1 (`src/dsp/circuits/pedals/SuperOverdriveSD1.h`)**: Tone network has 470R + 27nF (Roland 1981 schematic), R10=4.7k placed after tone stage; add missing C6=10nF || R9=10k; remove unauthentic 100pF clipping cap; linear VR1 1M and VR2 10k.
3. **Marshall Bluesbreaker BB-1 (`src/dsp/circuits/pedals/MarshallBluesbreaker.h`)**: Missing 6.8k series resistor in diode clipping loop; move 100pF cap to IC1A; ground capacitor is 10nF (not 100nF); add 1k resistor before tone pot.
4. **Dallas Arbiter Fuzz Face (`src/dsp/circuits/pedals/FuzzFace.h`)**: Move 330R/470R resistor from emitter to collector branch; restore authentic collector divider output tap; fix DC transient pop during prepare/reset.
5. **Dallas Rangemaster (`src/dsp/circuits/pedals/TrebleBooster.h`)**: `getOutputImpedance()` returns 0 Ohm at max boost instead of transistor collector impedance (~10k).

## Acceptance Criteria
- [x] TS9 joint 2nd-order transfer function implemented and verified against `ts9-tone-check.cpp`.
- [x] SD-1, Bluesbreaker BB-1, Fuzz Face, and Rangemaster corrected according to factory schematics.
- [x] Reproducer check passes: `pedal-review-check.cpp`.
