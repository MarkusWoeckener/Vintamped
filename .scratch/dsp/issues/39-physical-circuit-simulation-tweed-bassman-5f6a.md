# Issue 39: Physical Circuit Simulation of '59 Tweed Bassman (Fender 5F6-A)

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/preamps/BassmanPreamp.h`, `src/dsp/circuits/preamps/CathodeFollower.h`, `src/dsp/circuits/poweramps/Poweramp6L6.h`

## Problem Description
The '59 Tweed Bassman simulation currently has physical simplifications:
1. **Cathode Follower Approximation:** The V2b 12AX7 DC-coupled cathode follower (`CathodeFollower.h`) uses a static small-signal transconductance approximation ($g_{m0}$) and an empirical negative rail `std::tanh` clamp. It does not physically simulate the large-signal DC grid-to-cathode conduction ($I_g(V_{gk})$ when $V_g > V_k \approx 200\text{V}$) that directly loads down the V2a plate, producing the famous Tweed dynamic compression and asymmetrical waveform flattening.
2. **Phase Inverter Heuristic:** The 12AX7 LTP phase inverter in `Poweramp6L6.h` relies on `PhaseInverterLTP` using `std::tanh` clipping instead of a coupled dual-triode physical stage with shared cathode tail ($R_k = 470\,\Omega$, $R_{tail} = 10\text{ k}\Omega$).
3. **Power Tube Polynomial Approximation:** The 2x 6L6GC push-pull stage calculates tube current using an empirical power-law formula (`std::pow(u, 1.48f)`) rather than physical beam power tetrode equations with screen grid current and knee voltage saturation.
4. **Presence & NFB Network:** The 5F6-A presence control is implemented as an isolated digital shelving filter rather than the authentic physical variable AC-ground shunt ($5\text{ k}\Omega$ pot in parallel with $0.1\,\mu\text{F}$ cap) inside the LTP tail feedback loop.

## Target Architecture
1. **Preamp (`BassmanPreamp.h` & `CathodeFollower.h`):**
   - V1 Input Stage: Authentic 12AY7 / 12AX7 stage ($R_a = 100\text{ k}\Omega$, $R_k = 820\,\Omega \parallel C_k = 250\,\mu\text{F}$, $V_b = 325\text{V}$, $C_{out} = 20\text{ nF}$).
   - 1M Audio Volume pot with switchable/bright 100pF cap.
   - V2a Gain Stage ($R_a = 100\text{ k}\Omega$, unbypassed $R_k = 820\,\Omega$, $V_b = 325\text{V}$) direct-coupled to V2b cathode follower.
   - Physical DC-Coupled Cathode Follower:
     - Direct DC connection: $V_{g2b} = V_{a2a} \approx 200\text{V}$ quiescent.
     - Physical grid conduction current $I_g(V_{gk})$ loading the V2a plate on positive grid excursions.
     - Cathode resistor $R_k = 100\text{ k}\Omega$ driving the 5F6-A tone stack with low output impedance ($Z_{out} \approx 600\,\Omega$).
   - 5F6-A FMV Tone Stack: $R_{slope} = 56\text{ k}\Omega$, $C_{treble} = 250\text{ pF}$, $C_{bass} = 20\text{ nF}$, $C_{mid} = 20\text{ nF}$, $R_{mid} = 25\text{ k}\Omega$ pot.
2. **Phase Inverter & NFB (`Poweramp6L6.h`):**
   - Physical 12AX7 LTP Phase Inverter:
     - Tail network: $R_k = 470\,\Omega$, $R_{tail} = 10\text{ k}\Omega$.
     - Plate resistors: $R_{a1} = 82\text{ k}\Omega$, $R_{a2} = 100\text{ k}\Omega$.
     - Physical NFB injection: $27\text{ k}\Omega$ feedback resistor from 2Ω speaker tap into presence shunt network ($5\text{ k}\Omega \parallel 0.1\,\mu\text{F}$ to ground).
3. **Power Stage & Transformer (`Poweramp6L6.h`):**
   - 2x 6L6GC / 5881 Beam Power Tetrodes:
     - Class AB push-pull beam tetrode model with screen grid current and knee voltage $V_{knee} \approx 50\text{V}$.
     - GZ34 tube rectifier sag model (~8% sag, dynamic sag recovery).
   - Output Transformer (4.0k primary to 2Ω secondary):
     - Physical core saturation model and dynamic voice-coil back-EMF loading.

## Acceptance Criteria
- [x] V2a-V2b direct-coupled cathode follower accurately models grid conduction loading on V2a plate.
- [x] Elimination of `std::tanh` heuristics in Phase Inverter and Output Transformer.
- [x] 6L6GC push-pull current model based on physical beam power tetrode equations.
- [x] Presence control physically modulates LTP tail feedback attenuation without isolated digital EQ.
- [x] All unit tests in `rigs_tests` and `vst_signal_tests` pass with zero regressions.

## Comments
- `BassmanPreamp.h`:
  - Authentic 5F6-A component values: V1 $R_a=100\text{k}\Omega, R_k=820\,\Omega \parallel C_k=250\,\mu\text{F}, V_b=325\text{V}, C_{out}=20\text{nF}$.
  - 1M Volume pot with 100pF Bright-Cap using discrete bilinear filter.
  - V2a ($R_a=100\text{k}\Omega$, unbypassed $R_k=820\,\Omega$) direct-coupled to V2b cathode follower ($R_k=100\text{k}\Omega$) via 3x3 coupled Newton-Raphson solver (reduced to 2x2 block + back-substitution, max 4 iters, bounded update steps, zero heap).
  - Authentic grid current loading $I_{g,2b}(V_{gk})$ pulling through $R_a=100\text{k}\Omega$ producing genuine Tweed dynamic compression (3.87x compression ratio measured).
- `Poweramp6L6.h`:
  - 2x 6L6GC beam power tetrodes modeled with Child-Langmuir $3/2$ space-charge law $I \propto E\sqrt{E}$ ($G = 0.00075\text{ A/V}^{3/2}$), $V_{knee} = 50\text{V}$, and screen current diversion.
  - 4.0k:2.0 Ohm OT impedance ratio ($N = \sqrt{2000} \approx 44.72$) and Fröhlich core saturation.
  - 27k NFB loop from 2 Ohm secondary tap into Presence-Tail network ($5\text{k}\Omega \parallel 0.1\,\mu\text{F}$) using discrete bilinear filter (+4.82 dB presence boost at 5 kHz).
  - GZ34 dynamic rectifier sag (~8% sag, 8ms attack / 80ms release).
- Test Verification:
  - `preamps_tests`: 10 PASSED, 0 FAILED.
  - `poweramps_tests`: 11 PASSED, 0 FAILED.
  - `rigs_tests`: 23 PASSED, 0 FAILED.
  - `vst_signal_tests`: 5 PASSED, 0 FAILED.
