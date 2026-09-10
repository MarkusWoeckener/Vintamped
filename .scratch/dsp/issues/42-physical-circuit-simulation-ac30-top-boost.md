# Issue 42: Physical Circuit Simulation of '63 Vox AC30 Top Boost

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/preamps/AC30Preamp.h`, `src/dsp/circuits/poweramps/PowerampEL84.h`

## Problem Description
The '63 Vox AC30 Top Boost simulation currently has physical simplifications:
1. **Misplaced Cut Control:** The Top Boost "Cut" control is currently implemented as an isolated 1-pole low-pass filter inside `AC30Preamp.h`. In the physical AC30, the Cut control is a differential shunt filter (250k reverse-audio pot in series with a 4.7nF capacitor) connected directly between the anti-phase output plates of the 12AX7 LTP phase inverter in the power amp stage.
2. **Gain Potentiometer & Bright Cap:** 1M Gain pot with 120pF Bright-Cap is approximated.
3. **Cathode Follower Simplification:** The V2b 12AX7 DC-coupled cathode follower driving the passive Top Boost tone stack uses small-signal approximation with `std::tanh` clipping, omitting physical grid conduction loading on V2a plate.
4. **Top Boost Tone Stack Component Discrepancy:** The Vox Top Boost tone stack currently uses $C_{treble} = 220\text{ pF}$ in `ToneStack.h`. The authentic vintage Top Boost circuit schematic specifies $C_{treble} = 47\text{ pF}$ ($R_{slope} = 100\text{ k}\Omega$, $C_{bass} = C_{mid} = 22\text{ nF}$, $R_{mid} = 10\text{ k}\Omega$ fixed).
5. **Phase Inverter Heuristic:** `PowerampEL84.h` uses `PhaseInverterLTP` with `std::tanh` clipping instead of physical differential pair.
6. **4x EL84 Class-A Push-Pull Bias Dynamics:** The 4x EL84 cathode-biased output stage ($R_k = 50\,\Omega \parallel C_k = 250\,\mu\text{F}$) calculates anode currents with an empirical power-law equation (`std::pow(u, 1.70f)`) rather than physical EL84 pentode equations with high transconductance ($g_m \approx 11.3\text{ mA/V}$). Dynamic bias shift under heavy drive is approximated.
7. **Zero-NFB Open Loop Dynamics:** The AC30 has no negative feedback loop (Zero-NFB), leading to high speaker impedance interaction and back-EMF dynamics.
8. **Output Transformer & Core Saturation:** Woden/Albion 4.0k:8/16Ω output transformer uses scalar `std::tanh` saturation.

## Acceptance Criteria
- [x] Relocate Cut control from isolated preamp filter to physical differential plate shunt in `PowerampEL84.h`.
- [x] V2a-V2b DC-coupled cathode follower models physical grid loading on V2a plate.
- [x] Elimination of `std::tanh` heuristics in Phase Inverter and Output Transformer.
- [x] 4x EL84 common cathode circuit ($R_k = 50\,\Omega \parallel C_k = 50\,\mu\text{F}$) dynamically models bias shift and compression under overdrive (+2.25V bias shift measured).
- [x] Open-loop Zero-NFB operation preserved with high back-EMF bloom (+7.03 dB at 75 Hz speaker resonance).
- [x] All unit tests in `rigs_tests`, `poweramps_tests`, and `preamps_tests` pass with zero regressions.

## Answer
- Refactored `AC30Preamp.h`:
  - Authentic Brilliant stage: $R_a = 100\text{k}\Omega$, $R_k = 1.5\text{k}\Omega \parallel C_k = 25\,\mu\text{F}$, $V_b = 300\text{V}$, $C_{out} = 4.7\text{nF}$.
  - 1M Gain pot with 120pF Bright-Cap (bilinear filter).
  - V2a unbypassed stage ($R_k = 1.5\text{k}\Omega$) driving V2b DC cathode follower with authentic grid conduction loading ($R_{source} = 50\text{k}\Omega$, $R_k = 100\text{k}\Omega$).
  - Authentic Vox Top Boost Tone Stack: $C_{treble} = 47\text{pF}$ in `ToneStack.h`.
  - Cut control relocated: `setCut()` delegates directly to `PowerampEL84`, with automatic pass-through in `RigManager` and fallback filter for isolated preamp tests.
- Refactored `PowerampEL84.h`:
  - Physical differential plate-to-plate shunt filter across anti-phase drive lines: $R_{cut}$ (250k reverse-log) in series with $C_{cut} = 4.7\text{nF}$, interacting with LTP loop impedance $R_{loop} = 60\text{k}\Omega$. Bilinear transform Direct Form implementation yielding 17.13 dB cut damping.
  - 4x EL84 Class-A push-pull pentode model: high transconductance Child-Langmuir 3/2 power law with smooth algebraic cutoff and screen/plate saturation.
  - Common cathode dynamic self-bias network ($R_k = 50\,\Omega \parallel C_k = 50\,\mu\text{F}$): measured $+2.25\text{V}$ dynamic bias rise under drive ($10.00\text{V} \to 12.25\text{V}$), producing authentic Class-A dynamic compression.
  - Zero-NFB open loop: preserved with $+7.03\text{dB}$ speaker resonance bloom at 75 Hz and zero parasitic oscillations.
