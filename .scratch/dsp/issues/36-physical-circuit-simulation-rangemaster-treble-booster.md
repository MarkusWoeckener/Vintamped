# Issue 36: Physical Circuit Simulation of Dallas Rangemaster Treble Booster

## Status: closed
- Date: 2026-09-09
- Completed: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/pedals/TrebleBooster.h`

## Problem Description
The current `TrebleBooster` implementation is an empirical approximation:
1. It uses an isolated IIR high-pass filter ($C_{in} = 5\text{ nF}$) and an arbitrary `std::tanh` mathematical function with hard-coded clipping thresholds ($1.6\text{V} / 1.1\text{V}$).
2. The real circuit is a discrete Germanium PNP transistor stage (Mullard OC44 or CV7003) operating in common-emitter configuration with fixed DC bias and emitter feedback degeneration.
3. Transistor non-linearity (Ebers-Moll / Shockley base-emitter junction and collector saturation/cutoff) is entirely unmodeled.
4. Input loading of guitar pickups due to the low input impedance (~2.4k to 10k depending on bias) is not dynamically coupled.

## Target Architecture
1. **Discrete Germanium BJT Circuit Model (OC44):**
   - Discretize the Rangemaster circuit using physical component nodal analysis or non-linear state-space / companion model:
     - Input coupling capacitor: $C_{in} = 5\text{ nF}$
     - Base bias network: $R_1 = 470\text{ k}\Omega$ to negative rail (-9V), $R_2 = 68\text{ k}\Omega$ to ground
     - Emitter degeneration network: $R_e = 3.9\text{ k}\Omega$ bypassed by $C_e = 47\ \mu\text{F}$ (tracks dynamic DC bias shift and duty cycle modulation under drive)
     - Collector load: $R_c = 10\text{ k}\Omega$ potentiometer (Boost control)
   - BJT non-linearity: Large-signal Ebers-Moll / transport model for Germanium transistor with low forward voltage ($V_{be} \approx 0.2\text{V} .. 0.3\text{V}$) and temperature-dependent reverse leakage ($I_{cbo}$).
2. **Frequency Selection & Gain:**
   - Natural interaction between the source impedance and $C_{in} = 5\text{ nF}$ creates the signature steep bass rolloff below 1.3 kHz and mid/treble bite (+20 dB to +24 dB).
3. **Output Volume & Output Impedance:**
   - Wiper of the 10k collector potentiometer directly feeds output.

## Acceptance Criteria
- [x] Replace `std::tanh` heuristic with physical Ebers-Moll / companion Germanium transistor model.
- [x] Model dynamic emitter bypass capacitor ($C_e = 47\ \mu\text{F}$) self-biasing / bias sag under heavy pick transients.
- [x] Replicate characteristic Germanium warmth, soft asymmetric clipping, and treble bite.
- [x] All unit tests in `pedals_tests` pass.
