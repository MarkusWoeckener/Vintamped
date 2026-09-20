# Issue 57: FMV ToneStack MNA Exact Transfer & Preamp Coupling Networks

## Status
- State: resolved
- Assignee: Antigravity
- Date: 2026-09-20
- Priority: High
- Blocked by: #56
- Branch: `fix/tonestack-yeh-smith-and-preamp-coupling`
- Commit: `b24b678`

## Context & Audit Findings
Codex & Antigravity audit revealed severe transfer function errors in the passive tonestack and preamp coupling networks:
1. **FMV ToneStack (`src/dsp/circuits/ToneStack.h`)**: Generic Marshall/Fender/Bluesbreaker polynomial formulas are heuristic simplifications (A0=1.0), causing up to -26.3 dB frequency response error compared to full Yeh & Smith (DAFx-06) MNA matrix.
2. **JCM800 Preamp (`src/dsp/circuits/preamps/JCM800Preamp.h`)**: 470k || 470pF treble peaker and 1M gain pot with 1nF bright cap are cascaded without mutual loading, yielding +7 to +9 dB error at low gain.
3. **Bassman 5F6-A & Bluesbreaker JTM45 (`src/dsp/circuits/preamps/BassmanPreamp.h`, `BluesbreakerPreamp.h`)**: Missing 270k channel mixing resistors and secondary channel loading (~6 dB loss).

## Acceptance Criteria
- [x] `ToneStack.h`: Full Yeh & Smith MNA analytical transfer function implemented for Marshall, Fender, and Bluesbreaker presets; error vs nodal analysis < 0.2 dB across 100 Hz - 8 kHz (measured: 0.000000 dB error).
- [x] `JCM800Preamp.h`: Coupled joint 2-port transfer function for treble peaker + gain/bright pot network.
- [x] `BassmanPreamp.h` & `BluesbreakerPreamp.h`: 270k channel summing divider and secondary channel load impedance included.
- [x] Reproducer check passes: `preamp-review-check.cpp` (Exit code 0).
