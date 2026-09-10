# Issue 40: Physical Circuit Simulation of '62 Marshall Bluesbreaker (JTM45)

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/preamps/BluesbreakerPreamp.h`, `src/dsp/circuits/poweramps/PowerampKT66.h`

## Problem Description
The '62 Marshall Bluesbreaker / JTM45 simulation currently has physical simplifications:
1. **Cathode Follower Simplification:** The V2b 12AX7 DC-coupled cathode follower uses the simplified small-signal model in `CathodeFollower.h` with `std::tanh` clipping, omitting large-signal grid current conduction into the cathode follower that dynamically compresses the V2a plate signal.
2. **Channel Interaction & Gain Pot Bright Cap:** The Bright channel's 100pF bright cap is modeled as an isolated 1-pole filter rather than an interacting impedance divider across the 1M Loudness pot.
3. **Phase Inverter Heuristic:** `PowerampKT66.h` relies on `PhaseInverterLTP` using `std::tanh` saturation rather than a physical 12AX7 differential pair with shared tail resistance ($R_k = 470\,\Omega$, $R_{tail} = 10\text{ k}\Omega$).
4. **KT66 Power Tube Approximation:** Anode currents are computed with an empirical power-law equation rather than physical KT66 beam tetrode equations capturing its distinct "kinkless" tetrode plate curves, wide dynamic range, and rich mid harmonics.
5. **Output Transformer & Sag:** Drake 784-103 output transformer (8k/6.6k:8Ω) uses scalar `std::tanh` saturation. GZ34 tube rectifier sag is approximate.

## Target Architecture
1. **Preamp (`BluesbreakerPreamp.h`):**
   - V1 Input Stage:
     - Bright Channel: $R_k = 2.7\text{ k}\Omega \parallel C_k = 0.68\,\mu\text{F}$, 1M Loudness pot with 100pF bright cap.
     - Normal Channel: $R_k = 820\,\Omega \parallel C_k = 250\,\mu\text{F}$ (full bandwidth).
     - $R_a = 100\text{ k}\Omega$, $V_b = 320\text{V}$, $C_{out} = 22\text{ nF}$.
   - V2a Gain Stage ($R_a = 100\text{ k}\Omega$, unbypassed $R_k = 820\,\Omega$, $V_b = 300\text{V}$) DC-coupled to V2b cathode follower.
   - Physical DC-Coupled Cathode Follower:
     - Accurate grid-cathode diode conduction loading V2a plate under overdrive.
     - $R_k = 100\text{ k}\Omega$ driving passive tone stack.
   - JTM45 FMV Tone Stack: $R_{slope} = 56\text{ k}\Omega$, $C_{treble} = 250\text{ pF}$, $C_{bass} = 22\text{ nF}$, $C_{mid} = 22\text{ nF}$, $R_{mid} = 25\text{ k}\Omega$.
2. **Phase Inverter & NFB (`PowerampKT66.h`):**
   - Physical 12AX7 LTP Phase Inverter:
     - Tail network: $R_k = 470\,\Omega$, $R_{tail} = 10\text{ k}\Omega$.
     - Plate resistors: $R_{a1} = 82\text{ k}\Omega$, $R_{a2} = 100\text{ k}\Omega$.
     - NFB loop: $27\text{ k}\Omega$ feedback resistor from 8Ω speaker tap into LTP presence network ($5\text{ k}\Omega \parallel 0.1\,\mu\text{F}$).
3. **Power Stage & Transformer (`PowerampKT66.h`):**
   - 2x Genalex KT66 Beam Tetrodes:
     - Physical KT66 beam tetrode transfer equations with screen grid current and knee voltage $V_{knee} \approx 60\text{V}$.
     - GZ34 tube rectifier sag model (~8% sag, vintage sag recovery time constants).
   - Drake 784-103 Output Transformer (8.0k primary to 8Ω secondary):
     - Physical nonlinear transformer core saturation with soft flux limit.
     - Voice-coil dynamic back-EMF terminal coupling.

## Acceptance Criteria
- [x] V2a-V2b DC-coupled cathode follower models physical grid loading on V2a plate.
- [x] Elimination of `std::tanh` heuristics in Phase Inverter and Output Transformer.
- [x] Authentic KT66 beam tetrode equations replace polynomial approximations.
- [x] Presence control physically attenuates NFB in LTP tail circuit.
- [x] All unit tests in `rigs_tests` and `vst_signal_tests` pass with zero regressions.

## Comments
- Refactored `BluesbreakerPreamp.h`:
  - 3x3 block Newton-Raphson nonlinear solver (`processV2Pair`) simultaneously solves $v_{k2a}, v_{p2a}, v_{k2b}$ with exact 12AX7 2D-LUT plate/grid currents and conductances ($I_{g2b} > 0$ organic plate loading).
  - V1 bright channel ($2.7\text{k}\Omega \parallel 0.68\mu\text{F}$ + 100pF bright cap across 1M pot) vs normal channel ($820\Omega \parallel 250\mu\text{F}$). Bright emphasis delta measured at 9.36 dB.
  - JTM45 Tone Stack: 56k slope, 250pF treble, 22nF bass, 22nF mid.
- Refactored `PowerampKT66.h`:
  - Physical Genalex KT66 kinkless beam tetrode model: Child-Langmuir 3/2 space charge ($I_k = G \cdot E_1 \sqrt{E_1}$), Boltzmann thermal cutoff tail, 8% screen grid partition.
  - Drake 784-103 load line solver ($8.0\text{k}\Omega : 8\Omega$, $R'_L = 2000\Omega$) with $V_{knee} = 60\text{V}$ plate knee saturation.
  - Total cathode current monitoring into GZ34 rectifier sag model ($\tau_{att} = 15\text{ms}, \tau_{rel} = 100\text{ms}$, measured 13.3% sag under overdrive burst).
  - All test suites passing (`preamps_tests`: 10/10, `poweramps_tests`: 11/11, `rigs_tests`: 23/23). Auto-deployed to all 4 system VST3/Standalone destinations.
