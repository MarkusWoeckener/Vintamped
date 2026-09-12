# Issue 55: Deep Adversarial Schematic & Component Refinement (Amps, Pedals, Core DSP)

## Status
- State: resolved
- Assignee: Core DSP & Analog Circuit Team
- Date: 2026-09-12

## Context
Three independent adversarial circuit auditors reviewed every simulated circuit against authentic historical schematics (Vox OS/065, OS/010; Fender AB763, 5F6-A; Marshall 1962 JTM45, 2203 JCM800; TS9, SD-1, Bluesbreaker, Rangemaster, Fuzz Face):
1. **Fender AB763**: Missing Reverb Mixer attenuation factor (470k / (3.3M + 470k) ~ 0.12467 = -18.1 dB) overdriving Phase Inverter & 6V6.
2. **FMV Tone Stack**: Bass pot in generic FMV fallback (Fender, Bluesbreaker, Marshall) uses linear taper instead of audio log taper (k^3), causing +6 to +9 dB excessive bass at noon.
3. **Fender Bassman 5F6-A**: V1 High input grid stopper has 68k instead of 34k (68k || 68k). 6L6 poweramp uses unphysical tanh heuristic instead of physical space-charge equation.
4. **Marshall JTM45**: Input grid stopper has 68k instead of 34k; V2 supply voltage should be 320V (Node C).
5. **Marshall JCM800 2203**: V1b Cold Clipper has spurious 68k grid stopper (schematic connects gain pot wiper directly to pin 7). EL34 NFB factor should be calibrated for 8-Ohm secondary tap (beta ~ 0.03182).
6. **Core DSP & RigManager**: OutputTransformer saturation uses hardcoded 450V reference; RigManager pickup scaling should map 1.0 FS to 0.35V peak transient.
7. **Boss SD-1**: Spurious 4th filter (10k || 10nF, 1591 Hz lowpass) destroying high-end 'bite'; Tone network R8 = 470 Ohm instead of 4.7k.
8. **Fuzz Face**: PNP Q2 saturation sign error (x3 + 0.12V instead of x3 - 0.12V); Cout 10nF (31.8 Hz) instead of 100nF; remove artificial 15 kHz filter.
9. **Marshall Bluesbreaker Pedal**: Fix default initial member values for Stage 1; rail clamping to +/- 3.0V.
10. **Tube Screamer TS9**: Level pot audio log taper.

## Acceptance Criteria
- All 10 findings implemented with physical fidelity.
- All unit test suites pass.
- Code diff sent to adversarial reviewers and approved.
