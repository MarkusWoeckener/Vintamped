# Issue 53: Comprehensive Schematic Component Accuracy and Circuit Verification

## Status: resolved
- Date: 2026-09-12
- Priority: High
- Blocked by: None
- Components: AC30Preamp.h, PowerampEL84.h, BlackfacePreamp.h, BassmanPreamp.h, Poweramp6L6.h, BluesbreakerPreamp.h, PowerampKT66.h, PowerampEL34.h, ToneStack.h, RigManager.h, TubeScreamerTS9.h, SuperOverdriveSD1.h, MarshallBluesbreaker.h, FuzzFace.h

## Problem Description
Three independent adversarial circuit inspectors reviewed all simulated circuits component-by-component against authentic historical schematics (OS/065, AB763, 5F6-A, JTM45, 2203, TS9, SD-1, BB-1, Rangemaster, Fuzz Face) and identified verified deviations:

1. **Vox AC30 Top Boost (AC30Preamp.h, PowerampEL84.h, RigManager.h):**
   - V1a Brilliant coupling capacitor is 47 nF in code instead of authentic 500 pF (0.5 nF / 470 pF). 47 nF lets all low frequencies through, eliminating the highpass chime and muddying the preamp.
   - V1a Grid Stopper: Code used 0 Ohm; High input has two 68k in parallel = 34k.
   - LTP Phase Inverter: Plate loads in code were 47k/47k; authentic OS/065 ECC83 V3 uses 100k / 100k (R18 & R19).
   - Knob Conflict in RigManager.h: applyMiddle called preampAC30_.setCut while applyPresence called powerampEL84_.setCut, doubling up cut damping.

2. **Fender Blackface AB763 (BlackfacePreamp.h):**
   - V1a plate was coupled through a redundant 22nF capacitor before the tone stack. In AB763, the tone stack connects directly to V1a plate (tone stack capacitors block DC).
   - Bright cap documentation aligned to authentic 47pF Deluxe Reverb vibrato channel.

3. **Tone Stack DC Blocking (ToneStack.h):**
   - FMV fallback branch hardcoded B0 = 1.0, A0 = 1.0, giving 0 dB gain at DC and allowing raw DC/subbass to overload the phase inverter into motorboating. Real passive FMV stacks have B0 = 0.0.

4. **Fender 5F6-A Tweed Bassman (BassmanPreamp.h, Poweramp6L6.h):**
   - Shared cathode V1 effective Ck = 125 uF per triode half (250 uF / 2).
   - Presence pot is 5000 Ohm linear (not 4700 Ohm).

5. **Marshall JTM45 Bluesbreaker (BluesbreakerPreamp.h, PowerampKT66.h):**
   - V1 shared cathode 820 Ohm || 250 uF (code had split cathode 2.7k || 0.68 uF from later JMP/1959 Lead).
   - KT66 NFB divider 27k to 5k Presence pot network.

6. **Marshall JCM800 2203 (PowerampEL34.h):**
   - NFB divider 100k to 4.7k Presence pot.
   - Remove invented Resonance control from 2203.

7. **Analog Pedals (TubeScreamerTS9.h, SuperOverdriveSD1.h, MarshallBluesbreaker.h, FuzzFace.h):**
   - TS9 output buffer resistor R15 = 470 Ohm (100 Ohm was TS808).
   - Op-amp rail clipping headroom: +/- 3.0V for 9V single-supply op-amps (not +/- 4.0V rail-to-rail).
   - Marshall Bluesbreaker IC1A gain resistor R3 = 3.3 kOhm (3k3, not 27 kOhm).
   - Fuzz Face input series resistance: remove artificial Rin = 8.2 kOhm; connect directly.
   - Fuzz Face Q2 saturation: replace rational smoothing heuristic with physical soft exponential/diode saturation.

## Acceptance Criteria
- [ ] AC30 V1a Cout = 500 pF, Rg = 34 kOhm, LTP plates = 100 kOhm.
- [ ] AC30 Cut knob conflict in RigManager.h resolved.
- [ ] AB763 V1a connects directly to Tone Stack without redundant 22nF cap.
- [ ] ToneStack FMV B0 = 0.0.
- [ ] Bassman V1 Ck = 125 uF, Presence pot = 5 kOhm.
- [ ] JTM45 V1 shared cathode 820 Ohm || 250 uF, NFB divider 27 kOhm / 5 kOhm.
- [ ] JCM800 2203 NFB divider 100 kOhm / 4.7 kOhm, unphysical Resonance removed.
- [ ] TS9 R15 = 470 Ohm, Op-Amp rail clip +/- 3.0 V.
- [ ] SD-1 Op-Amp rail clip +/- 3.0 V.
- [ ] Bluesbreaker pedal R3 = 3.3 kOhm.
- [ ] Fuzz Face direct input (Rin = 0) and physical Q2 saturation.
- [ ] All test suites pass.
- [ ] Independent adversarial review approval from inspectors.
