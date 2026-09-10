# Issue 48: Fender Amps (Blackface AB763 & Tweed Bassman 5F6-A) Schematic Accuracy

## Status: ready-for-agent
- Date: 2026-09-10
- Priority: High
- Blocked by: #46
- Component: \src/dsp/circuits/preamps/BlackfacePreamp.h\, \src/dsp/circuits/poweramps/Poweramp6V6.h\, \src/dsp/circuits/preamps/BassmanPreamp.h\, \src/dsp/circuits/poweramps/Poweramp6L6.h\

## Problem Description
Adversarial audit revealed critical component and schematic errors:
1. **Blackface Preamp:**
   - Erroneous 22 nF coupling cap before Tone Stack in \BlackfacePreamp.h:146\ is in series with 100 nF bass cap ({eff} \approx 18\text{ nF}$), cutting low end by >15 dB. Real AB763 connects tone stack directly to V1a plate.
   - Switchable 120 pF bright cap is historically incorrect for Deluxe Reverb (real amp has fixed 47 pF on vibrato channel, no bright switch).
   - LTP phase inverter uses 12AX7 model (gain = 25) instead of real 12AT7 / ECC81 (gain = 16), delivering +4 dB excess drive and killing clean headroom.
   - GZ34 rectifier sag instead of 5U4GB.
   - Fixed 6.8k resistor instead of 10k pot in Deluxe Reverb tone stack.
2. **Tweed Bassman 5F6-A:**
   - V1 uses 12AX7 ($\mu=100$) instead of required 12AY7 ($\mu=45$), adding >+8 dB unhistorical gain and destroying clean headroom.
   - V1 cathode resistor 820 Ohm was shared between two triodes ({k,eff} \approx 1.64\text{k}\Omega$ per triode), code modeled single triode on 820 Ohm ( \approx 1.0\text{V}$), clipping prematurely.
   - NFB divider: feedback resistor 27k feeds into 10k tail + 5k presence (\text{k}\Omega$ shunt). Code used only 5k shunt, causing -7.2 dB NFB deficit.
   - 6L6 poweramp uses ad-hoc tanh formulas rather than solved physical beam tetrode equations.

## Acceptance Criteria
- [ ] Remove 22 nF cap before Blackface tone stack; fix 47 pF bright cap and 6.8k fixed mid.
- [ ] Correct 12AT7 LTP gain (16.0) in Poweramp6V6.
- [ ] Tweed Bassman V1 models authentic 12AY7 with shared cathode bias ( \approx 1.8\text{V}$).
- [ ] Correct Bassman NFB network ($\beta_0 \approx 0.357$).
- [ ] Regression tests pass.
