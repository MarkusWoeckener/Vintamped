# Issue 52: Gain Staging, Tone Stack Insertion Loss, and Vox AC30 Chime Restoration

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: None
- Component: \src/dsp/circuits/ToneStack.h\, \src/dsp/circuits/preamps/BlackfacePreamp.h\, \src/dsp/circuits/RigManager.h\, \src/dsp/circuits/poweramps/PowerampEL84.h\, \src/dsp/circuits/poweramps/Poweramp6V6.h\, \src/dsp/circuits/poweramps/Poweramp6L6.h\

## Problem Description
Adversarial audits following v0.9.0 identified the exact root causes for why amps are excessively loud, crunching at default 12 o'clock settings, and why Vox AC30 lost its chime:
1. **Vox AC30 ToneStack Treble Taper:** \ToneStack.h:211\ used cubic log taper \l^3\ (giving 0.125 at 12 o'clock) instead of linear (Lin B) as in original OS/010 Vox Top Boost & Duncan TSC. Result: -22.5 dB at 5 kHz, destroying chime.
2. **Missing Tone Stack Insertion Loss:** Fallback FMV tone stack in \ToneStack.h\ hardcoded \B0 = 1.0; A0 = 1.0;\ (0 dB attenuation). Real passive FMV tone stacks have -15 dB to -20 dB insertion loss. Preamps drove LTP phase inverters with 15V-80V peak instead of ~1.5V peak, causing rail-to-rail square wave distortion.
3. **Fender Blackface Reverb Mixer Divider:** Missing 3.3M / 470k divider (-18 dB, 0.125x) after V1b in \BlackfacePreamp.h\.
4. **Input Voltage Scaling:** \RigManager.h\ scaled 1.0 FS directly to 1.0V at grid instead of realistic guitar pickup level (0.35V peak transient).
5. **Output Calibration:** \kOutputCalibration = 0.15f\ pushed output into safety limiter knee (0.70) continuously.
6. **Poweramp Component Corrections:**
   - \PowerampEL84.h\: Cut control damping high frequencies even when cut == 0.0f.
   - \Poweramp6V6.h\: Primary load Za = 3300 Ohm instead of 1650 Ohm (Raa/4).
   - \Poweramp6L6.h\: NFB divider beta0 = 0.357 too stiff; authentic 5F6-A Presence network yields beta0 ~ 0.148.

## Acceptance Criteria
- [ ] \ToneStack.h\: Vox treble pot is linear (\RotTreble = std::clamp(l, 0.001, 0.999)\), restoring +11 dB chime at 12 o'clock.
- [ ] \ToneStack.h\: Realistic passive tone stack insertion loss (~ -18 dB at 12 o'clock) across all tone stacks.
- [ ] \BlackfacePreamp.h\: Authentic -18 dB Reverb Mixer divider applied after V1b.
- [ ] \RigManager.h\: Pickup input scaling \In = in * 0.35f\ and output calibration adjusted for clean headroom below limiter knee.
- [ ] \PowerampEL84.h\: Cut filter cleanly bypassed when cut == 0.0f.
- [ ] \Poweramp6V6.h\: Za set to 1650.0f.
- [ ] \Poweramp6L6.h\: NFB divider set to authentic Presence tail network (~0.148).
- [ ] All unit tests pass cleanly.
- [ ] Independent adversarial review approval from at least 2 adversarial auditors.
