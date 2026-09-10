# Issue 37: Physical Circuit Simulation of Dallas-Arbiter Fuzz Face

## Status: closed
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/pedals/FuzzFace.h`
- Branch: `feature/37-physical-fuzz-face-circuit`

## Problem Description
The classic Dallas-Arbiter Fuzz Face (1966) is currently implemented with a simple `std::tanh` saturation function and an ad-hoc leaky integrator:
1. The real circuit is a direct-coupled, two-transistor (Q1 and Q2) negative feedback loop.
2. The interaction between Q1 and Q2 creates unique non-linear characteristics:
   - Extreme touch sensitivity and legendary guitar volume knob "clean-up" (from glassy clean to roaring fuzz).
   - High input loading on guitar pickups (input impedance drops below 10k during conduction).
   - Dynamic DC bias shifts as the 20 $\mu$F capacitor across the Fuzz pot charges and rectifies under heavy drive.
3. The current model uses `std::tanh(x * 1.1)` and `std::tanh(x * 2.2)`, completely missing the multi-transistor feedback physics.

## Target Architecture
1. **Coupled Two-Transistor Feedback Model (Q1 & Q2):**
   - Discretize the complete 2-BJT circuit:
     - Input capacitor: $C_{in} = 2.2\ \mu\text{F}$
     - Feedback resistor: $R_f = 100\text{ k}\Omega$ from Q2 emitter to Q1 base
     - Q1 collector load: $R_{c1} = 33\text{ k}\Omega$ directly feeding Q2 base
     - Q2 collector load: $R_{c2} = 8.2\text{ k}\Omega$ (or adjustable trimpot)
     - Q2 emitter network: $R_{e1} = 330\ \Omega$ in series with $R_{fuzz} = 1\text{ k}\Omega$ potentiometer, bypassed by $C_{fuzz} = 20\ \mu\text{F}$
     - Volume potentiometer: $500\text{ k}\Omega$ log
   - Large-signal Germanium BJT equations (NKK/AC128/NKT275) with temperature leakage and collector-emitter saturation.
2. **Dynamic Emitter Capacitor Integration:**
   - Companion model for $C_{fuzz} = 20\ \mu\text{F}$ tracking true rectification, duty-cycle bias modulation, and octave-like intermodulation fuzz.
3. **Guitar Volume Clean-Up & Loading:**
   - Authentic dynamic input impedance variation allowing complete clean-up when the guitar signal is backed off.

## Acceptance Criteria
- [x] Replace `std::tanh` heuristic with physical 2-BJT coupled nodal/state-space model.
- [x] Dynamic emitter capacitor companion model correctly produces vintage fuzz decay and duty-cycle gate effects.
- [x] Dynamic volume clean-up: THD drops to clean levels (< 5%) with reduced input levels (measured 0.29% at 10 mV).
- [x] All unit tests in `pedals_tests` pass.
