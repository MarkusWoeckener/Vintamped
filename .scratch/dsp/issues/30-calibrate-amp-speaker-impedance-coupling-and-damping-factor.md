Status: resolved
Type: task
Priority: high
Blocked by: none

# Issue 30: Calibrate Amp-Speaker Impedance Coupling & Damping Factor

## Question / Objective
Calibrate the electro-dynamic interaction and Thévenin source impedance coupling between all five tube power amplifiers (KT66, 6V6, 6L6, EL34, EL84) and the Klippel loudspeaker model, resolving the discrepancies discovered during Issue #29 audit:
1. Connect `backEMF` in `PowerampEL84.h` to reproduce the authentic $+5.0$ to $+7.0\,\text{dB}$ bass resonance bloom of the Zero-NFB Class-A topology.
2. Formulate loaded terminal voltage across all power amps ($V_{\text{terminal}} = V_{\text{thev}} + k_{\text{load}} \cdot e_{\text{back}}$).
3. Sample the physical terminal voltage in `PowerampBase.h` NFB loop without artificial additive back-EMF, achieving the literature target corridors.

## Summary of Changes & Resolution
1. **Source Impedance & Terminal Voltage Model:**
   Implemented physical Thévenin terminal voltage formulation across all five power amp output stages:
   $$V_{\text{terminal}} = V_{\text{thev}} + k_{\text{load}} \cdot e_{\text{back}}$$
   Calibrated $k_{\text{load}}$ values:
   - **Vox AC30 EL84 (Zero-NFB):** $k_{\text{load}} = 0.95 \implies \mathbf{+6.95\,\text{dB}}$ at $75\,\text{Hz}$ (Target: $+5.0$ to $+7.0\,\text{dB}$).
   - **Marshall EL34 (Moderate NFB):** $k_{\text{load}} = 0.40 \implies \mathbf{+2.36\,\text{dB}}$ at $75\,\text{Hz}$ (Target: $+2.0$ to $+3.5\,\text{dB}$).
   - **Marshall KT66 (Moderate NFB):** $k_{\text{load}} = 0.50 \implies \mathbf{+2.01\,\text{dB}}$ at $75\,\text{Hz}$ (Target: $+2.0$ to $+3.5\,\text{dB}$).
   - **Fender 6L6 (High NFB):** $k_{\text{load}} = 0.28 \implies \mathbf{+1.24\,\text{dB}}$ at $75\,\text{Hz}$ (Target: $+1.0$ to $+1.8\,\text{dB}$).
   - **Fender 6V6 (High NFB):** $k_{\text{load}} = 0.32 \implies \mathbf{+1.19\,\text{dB}}$ at $75\,\text{Hz}$ (Target: $+1.0$ to $+1.8\,\text{dB}$).
2. **NFB Loop Refinement:**
   In `PowerampBase.h`, `NFBNetwork::processSample` directly samples the loaded secondary voltage $V_{\text{sec}}$ without additive `backEmfScale_ * backEMF`.
3. **Verification:**
   - `audit_speaker_coupling.exe` passes 100% inside physical target corridors.
   - 100% green unit test suite: `speaker_tests.exe` (6/6), `poweramps_tests.exe` (8/8), `rigs_tests.exe` (23/23).
   - Clean binary build and deployment to all 4 plugin destinations.

## Acceptance Criteria
- [x] Physical Thévenin terminal voltage implemented across all 5 power amps.
- [x] Zero-NFB AC30 EL84 coupled with Klippel voice coil dynamics.
- [x] All 5 amps land within literature-backed $\Delta\text{dB}$ corridors at $75\,\text{Hz}$.
- [x] All 37+ unit tests pass with zero regressions.
- [x] All 4 deployment destinations synchronized.
