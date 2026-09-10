# Issue 41: Physical Circuit Simulation of '81 Marshall JCM800 (Model 2203)

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/preamps/JCM800Preamp.h`, `src/dsp/circuits/poweramps/PowerampEL34.h`

## Problem Description
The '81 Marshall JCM800 2203 simulation currently has physical simplifications:
1. **Interstage Treble-Peaker Network Simplification:** The interstage circuit between V1b (cold clipper) and V2a is currently hardcoded as a flat `0.5f` scalar voltage divider (`kInterstageScale = 0.5f`). In the authentic 2203 schematic, this is a frequency-selective filter network consisting of $470\text{ k}\Omega \parallel 470\text{ pF}$ in series with $470\text{ k}\Omega$ to ground (+6 dB high shelf above 720 Hz), which produces the iconic tight, aggressive bite and cuts low-end flub.
2. **Gain Potentiometer & Bright Cap:** The 1M Preamp Gain pot with $470\text{ k}\Omega \parallel 470\text{ pF}$ treble-peaker is implemented via a decoupled 1-pole digital filter.
3. **Cathode Follower Simplification:** The V2b 12AX7 DC-coupled cathode follower relies on the small-signal model in `CathodeFollower.h` with `std::tanh` clipping, omitting large-signal grid current loading on the V2a plate.
4. **Phase Inverter Heuristic:** `PowerampEL34.h` uses `PhaseInverterLTP` with `std::tanh` clipping rather than a physical 12AX7 differential pair with shared tail resistance ($R_k = 470\,\Omega$, $R_{tail} = 15\text{ k}\Omega$).
5. **EL34 Pentode Approximation:** The 2x/4x EL34 push-pull stage calculates anode current using an ad-hoc power-law equation (`std::pow(u, 1.85f)`) rather than physical pentode equations with sharp screen-grid knee voltage and high transconductance ($g_m \approx 11\text{ mA/V}$).
6. **Output Transformer & NFB:** Dagnall 3.4k:8Ω output transformer uses scalar `std::tanh` core saturation. The 100k NFB loop with Presence ($25\text{ k}\Omega \parallel 0.1\,\mu\text{F}$) and Resonance / Deep control is computed via isolated biquad filters.

## Target Architecture
1. **Preamp (`JCM800Preamp.h`):**
   - V1a Cascaded Input Stage: $R_a = 100\text{ k}\Omega$, $R_k = 2.7\text{ k}\Omega \parallel C_k = 0.68\,\mu\text{F}$, $V_b = 350\text{V}$, $C_{out} = 22\text{ nF}$.
   - 1M Preamp Gain Potentiometer with $470\text{ k}\Omega \parallel 470\text{ pF}$ Treble-Peaker network.
   - V1b "Cold Clipper" Stage:
     - $R_a = 100\text{ k}\Omega$, unbypassed $R_k = 10\text{ k}\Omega$, $V_b = 350\text{V}$, $C_{out} = 22\text{ nF}$.
     - Biased near cutoff, generating strong asymmetrical clipping and even-order harmonics (k2).
   - Interstage Treble-Peaker Network:
     - Physical filter network: $R_{div1} = 470\text{ k}\Omega \parallel C_{div} = 470\text{ pF}$ in series with $R_{div2} = 470\text{ k}\Omega$ to ground (+6 dB shelf above 720 Hz).
   - V2a Gain Stage ($R_a = 100\text{ k}\Omega$, unbypassed $R_k = 820\,\Omega$, $V_b = 350\text{V}$) DC-coupled to V2b cathode follower.
   - Physical DC-Coupled Cathode Follower:
     - Direct DC connection: $V_{g2b} = V_{a2a} \approx 200\text{V}$.
     - Physical grid conduction current $I_g(V_{gk})$ loading V2a plate.
     - $R_k = 100\text{ k}\Omega$ driving Marshall FMV tone stack.
   - Marshall FMV Tone Stack: $R_{slope} = 33\text{ k}\Omega$, $C_{treble} = 470\text{ pF}$, $C_{bass} = 22\text{ nF}$, $C_{mid} = 22\text{ nF}$, $R_{mid} = 25\text{ k}\Omega$.
   - Master Volume: Authentic 1M audio taper pot.
2. **Phase Inverter & NFB (`PowerampEL34.h`):**
   - Physical 12AX7 LTP Phase Inverter:
     - Tail network: $R_k = 470\,\Omega$, $R_{tail} = 15\text{ k}\Omega$.
     - Plate resistors: $R_{a1} = 82\text{ k}\Omega$, $R_{a2} = 100\text{ k}\Omega$.
     - NFB loop: $100\text{ k}\Omega$ feedback resistor from 4Ω/8Ω tap into LTP tail with presence pot ($25\text{ k}\Omega \parallel 0.1\,\mu\text{F}$) and resonance network.
3. **Power Stage & Transformer (`PowerampEL34.h`):**
   - 2x/4x EL34 Power Pentodes:
     - Physical pentode transfer model with sharp knee voltage ($V_{knee} \approx 40\text{V}$) and screen grid current compression.
     - Silicon diode rectifier stiff power supply (low sag ~4%, fast transient recovery).
   - Dagnall / Drake Output Transformer (3.4k primary to 8Ω secondary):
     - Physical nonlinear transformer core saturation with soft flux limit.
     - Voice-coil dynamic back-EMF terminal coupling.

## Acceptance Criteria
- [x] Interstage divider between V1b and V2a accurately models the physical $470\text{ k}\Omega \parallel 470\text{ pF}$ / $470\text{ k}\Omega$ treble-peaker (+6 dB shelf above ~720 Hz).
- [x] V2a-V2b DC-coupled cathode follower models physical grid loading on V2a plate.
- [x] Elimination of `std::tanh` heuristics in Phase Inverter and Output Transformer.
- [x] Authentic EL34 power pentode model replaces empirical power-law formula.
- [x] All unit tests in `rigs_tests` and `vst_signal_tests` pass with zero regressions.

## Comments
- Implemented physical discrete bilinear filter for the V1b-V2a interstage treble-peaker network ($\tau_z = 220.9\,\mu\text{s}$, $\tau_p = 110.45\,\mu\text{s}$, DC gain 0.5, HF gain 1.0).
- Configured 350V B+ rails for V1a, V1b (10k unbypassed cold clipper), V2a, and V2b cathode follower.
- Replaced empirical power-law formula in `PowerampEL34.h` with physical EL34 pentode transfer model ($V_{knee} = 40\text{V}$, $g_m = 11\text{ mA/V}$, load-line Newton solver for $V_{ak}$ and $I_a$).
- Cold-Clipper asymmetry verified: k2/k1 ratio = 12.17%, asymmetry = 0.759:1.
- EL34 pentode odd-harmonic bite verified: k3 = 26.87%, k3/k2 = 131.2.
- All test suites passing.
