# Issue 50: Physical Analog Pedal Circuit Simulation Accuracy

## Status: ready-for-agent
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: \src/dsp/circuits/pedals/FuzzFace.h\, \src/dsp/circuits/pedals/SuperOverdriveSD1.h\, \src/dsp/circuits/pedals/MarshallBluesbreaker.h\, \src/dsp/circuits/pedals/TrebleBooster.h\, \src/dsp/circuits/pedals/TubeScreamerTS9.h\

## Problem Description
Adversarial audit revealed non-physical models and component bugs:
1. **Fuzz Face:** Not a physical circuit simulation! Uses linear gain formulas and ad-hoc polynomial fitting. Modeled as +9V NPN instead of authentic -9V PNP Germanium Positive Ground circuit.
2. **Boss SD-1:** Pre-tone lowpass filter ( = 10\text{k}\Omega, C_5 = 18\text{nF}$,  = 884\text{ Hz}$) was completely omitted from \processSample()\. Tone cap was 27 nF instead of 18 nF. Drive pot was linear instead of 1M C-Taper.
3. **Marshall Bluesbreaker:** Stage 1 bass capacitor $ was 10 nF instead of authentic 100 nF (.1\,\mu\text{F}$), destroying low-end warmth. Invented series resistor {10} = 6.8\text{k}\Omega$ placed before diodes (real BB-1 has diodes directly in feedback loop).
4. **Dallas Rangemaster:** Modeled with 2 knobs (boost + level) when real Rangemaster has only 1 knob: the 10k collector potentiometer.
5. **Tube Screamer TS9:** Missing Q1 input buffer, sign bug in Miller cap companion model ( = 51\text{pF}$), linear drive pot instead of 500k C-Taper, ad-hoc \+8.5 dB\ level boost.

## Acceptance Criteria
- [ ] Fuzz Face: True coupled 2-transistor PNP Germanium KCL circuit simulation.
- [ ] Boss SD-1: Include missing 884 Hz pre-tone lowpass; correct C5 to 18 nF and 1M C-Taper.
- [ ] Marshall Bluesbreaker: C3 = 100 nF; remove invented R10 series diode resistor.
- [ ] Rangemaster: Single 10k collector potentiometer control.
- [ ] TS9: Fix Miller cap companion sign, Q1 buffer, C-Taper drive.
- [ ] Pedals test suite compiles and passes with zero regressions.
