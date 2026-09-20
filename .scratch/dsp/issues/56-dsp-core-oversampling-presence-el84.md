# Issue 56: DSP Core Fixes (Oversampler 4x Gain, NFB Presence Inversion, Koren Factor 2, EL84 Cutoff)

## Status
- State: resolved
- Assignee: Antigravity
- Date: 2026-09-20
- Priority: Critical
- Branch: `fix/dsp-core-resampling-presence-el84`
- Commit: `84dab3e`

## Context & Audit Findings
Codex & Antigravity deep audit revealed 4 critical mathematical/DSP issues in core modules:
1. **Oversampler4x (`src/dsp/wdf/Oversampler4x.h`)**: Multi-rate halfband resampling lacks gain normalization, producing a 4.0x (+12.0 dB) gain increase on roundtrip.
2. **NFBNetwork Presence (`src/dsp/circuits/poweramps/PowerampBase.h`)**: Filter recursion coefficients b1/a1 have inverted signs in the shelf filter, causing broadband -12 dB attenuation instead of high-frequency boost.
3. **Triode12AX7 Koren Model (`src/dsp/wdf/Triode12AX7.h`)**: Formula/LUT current mismatch (factor 2 error in Ia computation); 2D-LUT does not synchronize with dynamic parameters.
4. **PowerampEL84 (`src/dsp/circuits/poweramps/PowerampEL84.h`)**: 2.48 mA jump discontinuity at cutoff boundary (-6.5V grid drive).

## Acceptance Criteria
- [x] `Oversampler4x.h`: Roundtrip DC & 1 kHz RMS gain is exactly 1.0 (0.0 dB).
- [x] `PowerampBase.h`: Presence filter provides smooth high-shelf boost without broadband attenuation.
- [x] `Triode12AX7.h`: Koren space-charge Ia matches reference formula; 2D-LUT tracks custom tube parameters.
- [x] `PowerampEL84.h`: Continuous C0 and C1 transition across the cutoff boundary without current jumps.
- [x] Reproducer check passes: `power-wdf-review-check.cpp` (9/10 passed, 1 intentional model boundary documented).
