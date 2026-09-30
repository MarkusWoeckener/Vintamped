# Issue 01: JTM45 Phase Inverter & Coupling to KT66 Grids
Status: resolved
Type: task

## Goal
Implement authentic circuit-resolved Long-Tailed Pair (LTP) phase inverter and coupling to KT66 power amp control grids in `PowerampKT66.h`, replacing the heuristic `PhaseInverterLTP` (38V sigmoid + fixed 10 Hz high-pass) in the active production signal path.

## Context
Delivered as next bounded subtask by Codex in Gitea issue #2 comment #2313 (originating from #2301):
- Active signal path: `RigManager::processAmpSample → PowerampKT66::processSample → PhaseInverterLTP`.
- The current implementation in `src/dsp/circuits/poweramps/PowerampBase.h` uses fixed gain (28.0), asymmetry (1.05), heuristic 38V sigmoid saturation and fixed 10 Hz DC-blocking high-pass.
- Need circuit-accurate representation for JTM45 (Model 1962 / JTM45 schematic):
  - Valve: 12AX7 / ECC83.
  - Plate resistors: $R_{a1} = 82\,\text{k}\Omega$, $R_{a2} = 100\,\text{k}\Omega$ (standard Marshall LTP balance).
  - Common cathode bias: $R_k = 470\,\Omega$.
  - Long tail: $R_{\text{tail}} = 10\,\text{k}\Omega$ (into presence / NFB network, 27k feedback resistor from OT secondary into 5k presence pot + 0.1uF cap).
  - AC coupling to grids: $C_c = 0.1\,\mu\text{F}$ coupling caps into $R_{g} = 220\,\text{k}\Omega$ KT66 grid leak resistors ($f_c = 7.234\,\text{Hz}$).
  - Power supply: $V_b \approx 390\,\text{V}$ (tracks power supply sag dynamically).
- Explicit schematic references:
  - Marshall JTM45 / Model 1962 Bluesbreaker: Marshall Schematic 1962 / JTM45 (1962/1965, Sheet 1, http://www.drtube.com/schematics/marshall/jtm45lead.gif).
  - Fender Tweed Bassman 5F6-A: Schematic 5F6-A (1958/1960, Sheet 1, http://www.thevintagesound.com/ffg/schematics/bassman_5f6-a_schem.gif).
- Verify callers and maintain existing accepted real-time boundaries (AKG BX20 reverb, downstream push-pull KT66 power stage solver).
- Comprehensive independent test suite with counter-test (Gegenprobe), release build, 4-destination deployment, and delivery to Codex.

## Implementation & Results
- Created `src/dsp/circuits/poweramps/PhaseInverterJTM45.h` implementing the non-linear physical differential stage with 12AX7 Koren derivatives, grid conduction loading, 82k/100k plate asymmetry, and authentic 0.1uF/220k AC output coupling ($f_c = 7.234\,\text{Hz}$).
- Rewired `PowerampKT66.h` to use `PhaseInverterJTM45`, passing dynamic B+ supply from the sag model and feeding drive signals to the KT66 beam tetrodes.
- Preserved `PhaseInverterLTP` for other 4 poweramps (6V6, 6L6, EL34, EL84) to eliminate regression risk.

## Review #2316 Resolution & Final Verification
Addressing all 4 defects identified by Codex in comment #2316:
1. **NFB Common-Mode Fix in `PhaseInverterJTM45.h`**:
   - In the authentic physical circuit, $C_{g2} = 0.1\,\mu\text{F}$ connects V3B grid (pin 7) directly to NFB node $F$ (top of presence), referenced to tail tap $T$ via $1\,\text{M}\Omega$.
   - Added stateful RC coupling: $\tau = R_{g2} C_{g2} = 1.0\times 10^6 \times 0.1\times 10^{-6} = 0.1\,\text{s}$ ($f_c = 1.5915\,\text{Hz}$):
     $$v_{g2}[n] = v_{cg2}[n] + v_{\text{nfb}}[n]$$
     $$v_{cg2}[n] = \alpha_{g2} v_{cg2}[n-1] + (1 - \alpha_{g2}) (v_T[n-1] - v_{\text{nfb}}[n-1])$$
   - Measured NFB port transfer:
     - Input port: $A_{\text{diff}}(\text{in}) = +56.78$ ($+28.87$ / $-27.91$).
     - NFB port: $A_{\text{diff}}(\text{nfb}) = -56.78$ ($-28.84$ / $+27.94$).
     - Pure anti-phase differential feedback with identical gain magnitude!
     - In `PowerampKT66` (Sag=0), activating feedback ($\beta = 0.15625$) reduces output RMS from $0.18558\,\text{V}$ to $0.04113\,\text{V}$ ($-13.09\,\text{dB}$ attenuation).
2. **Schematic Reference & Real-Time Coupling Boundaries (ADR 0007)**:
   - Primary Reference: Marshall Amplification Ltd., JTM45 / Model 1962 "Tremolo 50W", Circuit Diagram No. 1962 / JTM45-1965, Sheet 1 (Issue 1).
   - Secondary Reference: Fender Tweed Bassman 5F6-A, Schematic 5F6-A (1958/1960, Sheet 1).
   - Documented in `docs/adr/0007-jtm45-phase-inverter-and-kt66-coupling.md` with complete ASCII circuit diagram.
   - Clarified model boundaries: Positive KT66 grid conduction is clamped/compressed at the KT66 grid stage. Forward loading of the $220\,\text{k}\Omega$ grid leak resistors is integrated into PI effective plate loads ($R_{a1,\text{eff}} = 59.7\,\text{k}\Omega, R_{a2,\text{eff}} = 68.75\,\text{k}\Omega$) with $0.1\,\mu\text{F}/220\,\text{k}\Omega$ coupling highpass ($f_c = 7.234\,\text{Hz}$). Stateful back-reaction of KT66 grid current into PI coupling caps is a documented real-time DSP boundary (ADR 0007) ensuring deterministic real-time execution (< 500 ns/sample) without multi-rate solver divergence.
3. **Rigorous Test Suite with Two-Sided Bounds & Mutations (`tests/test_jtm45_pi.cpp`)**:
   - `JTM45PIReference`: Evaluates independent DC operating point, linearized small-signal parameters, and closed-form small-signal transfer matrix directly from component values.
   - AC Coupling Cutoff: `getHpCutoff()` now dynamically reflects `hpCoeff_` (returns $0\,\text{Hz}$ if bypassed).
   - Two-Sided Attenuation Bounds:
     - 100 Hz: $[-0.05, -0.01]\,\text{dB}$ (measured: $-0.023\,\text{dB}$).
     - 20 Hz: $[-0.65, -0.45]\,\text{dB}$ (measured: $-0.549\,\text{dB}$).
     - $f_c$ (7.23 Hz): $[-3.50, -2.50]\,\text{dB}$ (measured: $-3.216\,\text{dB}$).
   - NFB Port Test: Verifies $A_{\text{diff}}(\text{nfb}) \in [-65.0, -50.0]$ and closed-loop reduction $\in [-16.0, -10.0]\,\text{dB}$.
   - Strict Mutation Tests (Gegenproben):
     - Counter-Test A: Bypassed high-pass (`hpCoeff_ = 1.0f`) yields $f_c = 0\,\text{Hz}$ and atten20 = $-0.02\,\text{dB} > -0.45\,\text{dB}$ -> STRICT REJECTION (PASS).
     - Counter-Test B: Common-mode NFB injection (original bug reproduction, $v_{g2} = v_{t0}$) yields $A_{\text{diff}} = 0.08$ -> STRICT REJECTION (PASS).
     - Counter-Test C: Uncompensated 100k/100k plate loads yield asymmetry $= 0.90$ (error $0.14 > 0.035$) -> STRICT REJECTION (PASS).
     - Counter-Test D: Heuristic 38V tanh model clamped at $36.4\,\text{V} < 45\,\text{V}$ -> STRICT REJECTION (PASS).
4. **PluginProcessor Callback Verification with APVTS Selection**:
   - Updated `tests/test_acceptance_contract.cpp` `checkCallback` to explicitly set `rig_preset` via APVTS `setValueNotifyingHost` and verify active selection (`activeRig`, `activePreamp`, `activePoweramp`).
   - Evaluated both Tweed59 (`1/1/1`) and Bluesbreaker62 (`2/2/2`) across all 5 configurations (48k/64, 48k/127, 48k/128, 44.1k/128, 96k/128):
     - 4x oversampling active (176.4k - 384k internal sample rate).
     - Finite output, 0 deadline overruns, 0 heap allocations.
     - 96 kHz / 128 samples: Tweed Max = 508.7 µs, Bluesbreaker Max = 467.4 µs (Deadline = 1333.3 µs).
   - Acceptance test contract: 6 PASSED, 0 FAILED.

## Verification & Deployment
- `jtm45_pi_tests`: Exit 0 (all 6 test suites passed).
- `poweramps_tests`: 11/11 PASSED.
- `rigs_tests`: 24/24 PASSED.
- `mixer_coupling_tests`: 600/600 comparisons PASSED.
- `acceptance_tests`: 6/6 PASSED.
- Release build `WDFGuitarRig_All` and deployment to all 4 destinations synchronized bit-exact (`BUILD_EXIT_CODE=0`).
