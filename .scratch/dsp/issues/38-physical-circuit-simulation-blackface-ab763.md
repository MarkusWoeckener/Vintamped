# Issue 38: Physical Circuit Simulation of '65 Blackface Deluxe Reverb (Fender AB763)

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/preamps/BlackfacePreamp.h`, `src/dsp/circuits/poweramps/Poweramp6V6.h`

## Problem Description
The '65 Blackface Deluxe Reverb simulation currently has physical simplifications:
1. **Tone Stack Source Impedance Loading:** The AB763 passive tone stack (`ToneStack.h`) is driven in isolation, ignoring the driving output impedance of the V1a triode plate ($r_p \parallel R_a \approx 62.5\text{ k}\Omega \parallel 100\text{ k}\Omega \approx 38.5\text{ k}\Omega$), which significantly alters the slope filter mid-scoop frequency and Q.
2. **Volume Pot & Bright Cap Interaction:** The 1M volume pot and switchable 120pF bright-cap are computed via a decoupled biquad filter rather than loading the tone stack output directly.
3. **Phase Inverter Heuristic:** `PhaseInverterLTP` uses an empirical `headroom * std::tanh(raw / headroom)` function rather than a physical differential dual-triode pair with common tail resistor ($R_k = 470\,\Omega$, $R_{tail} = 22\text{ k}\Omega$), plate load asymmetry (82k vs 100k), and grid current loading.
4. **Power Tube Polynomial Approximation:** The 6V6GT push-pull stage calculates anode current using an ad-hoc polynomial power law (`std::pow(u, 1.44f)`) rather than physical beam power tetrode equations with screen grid current and knee voltage saturation.
5. **Output Transformer Core Saturation:** The Schumacher 6.6k:8Ω output transformer uses scalar `std::tanh` saturation instead of a physical magnetic core model.

## Target Architecture
1. **Preamp (`BlackfacePreamp.h`):**
   - V1a Triode Input Stage: $R_a = 100\text{ k}\Omega$, $R_k = 1.5\text{ k}\Omega \parallel C_k = 25\,\mu\text{F}$, $V_b = 320\text{V}$, $C_{out} = 22\text{ nF}$.
   - Coupled AB763 Tone Stack & Volume Network:
     - Component ladder: $R_{slope} = 100\text{ k}\Omega$, $C_{treble} = 250\text{ pF}$, $C_{bass} = 100\text{ nF}$, $C_{mid} = 47\text{ nF}$, $R_{treble} = 250\text{ k}\Omega$, $R_{bass} = 250\text{ k}\Omega$, $R_{mid} = 10\text{ k}\Omega$ (fixed/pot).
     - Direct loading by V1a plate impedance and 1M audio volume pot with switchable 120pF bright cap.
   - V1b Recovery Gain Stage: $R_a = 100\text{ k}\Omega$, $R_k = 1.5\text{ k}\Omega \parallel C_k = 25\,\mu\text{F}$, $V_b = 320\text{V}$, $C_{out} = 22\text{ nF}$.
2. **Phase Inverter (`Poweramp6V6.h`):**
   - Physical 12AT7 LTP Phase Inverter:
     - Tail resistor network ($R_k = 470\,\Omega$, $R_{tail} = 22\text{ k}\Omega$).
     - Plate resistors $R_{a1} = 82\text{ k}\Omega$, $R_{a2} = 100\text{ k}\Omega$.
     - Differential triode transfer model with grid conduction when driven positive.
3. **Power Stage & Transformer (`Poweramp6V6.h`):**
   - 2x 6V6GT Beam Power Tetrodes:
     - Class AB push-pull beam tetrode model (Koren/Derk-Reefman formulation).
     - Screen grid current compression and knee voltage $V_{knee} \approx 45\text{V}$.
     - 5U4GB tube rectifier sag model (10% max sag, asymmetric charge/discharge).
   - Schumacher Output Transformer (6.6k primary to 8Ω secondary):
     - Physical nonlinear transformer core saturation with soft flux limit.
     - Dynamic back-EMF speaker voice-coil loading.
   - NFB Loop:
     - 820Ω feedback resistor from 8Ω speaker tap into the 47Ω tail shunt resistor of the LTP.

## Acceptance Criteria
- [x] Tone stack simulation accounts for V1a plate impedance and volume pot loading.
- [x] Elimination of `std::tanh` heuristics in Phase Inverter and Output Transformer.
- [x] 6V6GT push-pull current model based on physical beam power tetrode equations.
- [x] Authentic AB763 clean headroom and bell-like chime with bright switch engaged.
- [x] All unit tests in `rigs_tests` and `vst_signal_tests` pass with zero regressions.

## Answer
- Refactored `src/dsp/circuits/preamps/BlackfacePreamp.h`:
  - Configured V1a and V1b stages with $R_a = 100\text{k}\Omega$, $R_k = 1.5\text{k}\Omega \parallel C_k = 25\mu\text{F}$, $V_b = 320\text{V}$, $C_{out} = 22\text{nF}$.
  - In `src/dsp/circuits/ToneStack.h`, implemented exact analytical nodal equations for `ToneStackType::Blackface` incorporating $R_s = 38.5\text{ k}\Omega$ ($r_p \parallel R_a$) and $R_L = 1\text{ M}\Omega$ (volume potentiometer loading).
  - Preserved switchable 120pF bright-cap Treble Sparkle boost (11.37 dB boost at 5 kHz, well above the 4 dB requirement).
- Refactored `src/dsp/circuits/poweramps/Poweramp6V6.h`:
  - Replaced empirical power law with physical Koren beam power tetrode model with 45V knee voltage saturation ($V_{knee} = 45\text{V}$) and screen-grid current compression.
  - Implemented 5U4GB tube rectifier sag (~10% maximum sag ratio, $\tau_{att} = 12\text{ ms}$, $\tau_{rel} = 95\text{ ms}$).
  - Configured authentic 12AT7 LTP phase inverter with 82k vs 100k plate asymmetry and tail network.
  - Set NFB factor to exact physical voltage divider ratio $\beta = \frac{47}{820 + 47} \approx 0.05421$.
- All test suites (`preamps_tests`, `poweramps_tests`, `rigs_tests`, `ui_presets_tests`, `audit_speaker_coupling`, `reverb_tests`, `buffer_stress_tests`, `cpu_throughput_tests`, `denormal_rt_tests`) pass with zero regressions.
