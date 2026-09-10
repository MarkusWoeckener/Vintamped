# Issue 42: Physical Circuit Simulation of '63 Vox AC30 Top Boost

## Status: ready-for-agent
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/preamps/AC30Preamp.h`, `src/dsp/circuits/poweramps/PowerampEL84.h`

## Problem Description
The '63 Vox AC30 Top Boost simulation currently has physical simplifications:
1. **Mislocated Cut Control:** In `AC30Preamp.h`, the passive Vox Cut Control is modeled as an isolated single-ended output lowpass filter in the preamp. In the authentic Vox AC30 schematic, the Cut control is located in the power amp across the balanced differential plates of the LTP phase inverter ($250\text{ k}\Omega$ reverse-audio pot in series with a $4.7\text{ nF}$ capacitor bridging plate-to-plate). This differentially cancels high frequencies before driving the EL84 grids and directly interacts with the phase inverter source impedance.
2. **Cathode Follower Simplification:** The V2b 12AX7 cathode follower uses the simplified model in `CathodeFollower.h` with `std::tanh` clipping instead of a large-signal model with grid current loading.
3. **Phase Inverter Heuristic:** `PowerampEL84.h` uses `PhaseInverterLTP` with `std::tanh` clipping instead of a physical 12AX7 differential pair with shared tail resistance ($R_k = 470\,\Omega$, $R_{tail} = 10\text{ k}\Omega$ or $18\text{ k}\Omega$).
4. **Class A EL84 Cathode Bias Dynamics:** The 4x EL84 push-pull output stage shares a common cathode bias resistor ($R_k = 50\,\Omega \parallel C_k = 250\,\mu\text{F}$). Under heavy signal drive, the tubes draw more average current, causing significant dynamic cathode bias shift (cathode voltage rises from ~10V to ~12.5V), which introduces organic crossover/bias compression and changes tube operating characteristics. The current model uses a static approximation.
5. **Output Transformer & Open Loop (Zero-NFB):** The AC30 has no global negative feedback (Zero-NFB), making the poweramp open-loop with extreme touch responsiveness and speaker back-EMF bloom (+7 dB at speaker resonance). The transformer saturation currently uses scalar `std::tanh`.

## Target Architecture
1. **Preamp (`AC30Preamp.h`):**
   - V1a Brilliant Channel Input Stage: $R_a = 100\text{ k}\Omega$, $R_k = 1.5\text{ k}\Omega \parallel C_k = 25\,\mu\text{F}$, $V_b = 300\text{V}$, tight coupling cap $C_{out} = 4.7\text{ nF}$.
   - 1M Preamp Gain Potentiometer with 120pF bright cap.
   - V2a Gain Stage ($R_a = 100\text{ k}\Omega$, unbypassed $R_k = 1.5\text{ k}\Omega$, $V_b = 300\text{V}$, $C_{out} = 22\text{ nF}$) DC-coupled to V2b cathode follower.
   - Physical DC-Coupled Cathode Follower:
     - Direct DC connection: $V_{g2b} = V_{a2a} \approx 200\text{V}$.
     - Physical grid conduction loading on V2a plate.
     - $R_k = 100\text{ k}\Omega$ driving Top Boost tone stack.
   - Vox Top Boost FMV Tone Stack:
     - $R_{slope} = 100\text{ k}\Omega$, $C_{treble} = 47\text{ pF}$, $C_{bass} = 22\text{ nF}$, $C_{mid} = 22\text{ nF}$, $R_{treble} = 1\text{ M}\Omega$, $R_{bass} = 1\text{ M}\Omega$, fixed $R_{mid} = 10\text{ k}\Omega$ tail resistor.
2. **Phase Inverter & Cut Control (`PowerampEL84.h`):**
   - Physical 12AX7 LTP Phase Inverter:
     - Tail network: $R_k = 470\,\Omega$, $R_{tail} = 10\text{ k}\Omega$ (or $18\text{ k}\Omega$).
     - Plate resistors: $R_{a1} = 100\text{ k}\Omega$, $R_{a2} = 100\text{ k}\Omega$ (or 82k/100k).
     - Physical Plate-to-Plate Cut Control: $250\text{ k}\Omega$ pot in series with $4.7\text{ nF}$ cap bridging the balanced antiphase drive signals.
   - Zero-NFB open loop: Pure open-loop operation without global negative feedback.
3. **Power Stage & Transformer (`PowerampEL84.h`):**
   - 4x EL84 Power Pentodes in Class A Push-Pull:
     - Physical EL84 pentode transfer characteristics with high transconductance ($g_m \approx 11.3\text{ mA/V}$).
     - Common cathode self-bias companion model ($R_k = 50\,\Omega \parallel C_k = 250\,\mu\text{F}$) simulating dynamic cathode voltage rise (bias sag/compression) under drive.
     - GZ34 tube rectifier sag model (~7% sag).
   - Woden / Albion Output Transformer (4.0k primary to 8Ω/16Ω secondary):
     - Physical core saturation model and direct voice-coil back-EMF interaction.

## Acceptance Criteria
- [ ] Relocate Cut control from isolated preamp filter to physical differential plate shunt in `PowerampEL84.h`.
- [ ] V2a-V2b DC-coupled cathode follower models physical grid loading on V2a plate.
- [ ] Elimination of `std::tanh` heuristics in Phase Inverter and Output Transformer.
- [ ] 4x EL84 common cathode circuit ($R_k = 50\,\Omega \parallel C_k = 250\,\mu\text{F}$) dynamically models bias shift and compression under overdrive.
- [ ] Open-loop Zero-NFB operation preserved with high back-EMF bloom (+6 to +7 dB at speaker resonance).
- [ ] All unit tests in `rigs_tests` and `vst_signal_tests` pass with zero regressions.
