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
- Created `tests/test_jtm45_pi.cpp` with independent physical reference calculator, formal acceptance tolerances, and negative counter-tests (Gegenprobe):
  - Check 1 (DC Operating Points): $V_K = 31.55\,\text{V}$, $V_T = 30.14\,\text{V}$, $V_{p1} = 258.11\,\text{V}$, $V_{p2} = 249.47\,\text{V}$, $I_{\text{tot}} = 3.01\,\text{mA}$ -> PASS.
  - Check 2 (Small-Signal AC Gain & Symmetry): $|A_2| = 28.91$, $|A_1| = 27.96$, $|A_2/A_1| = 1.0339$, residual rejection $> 29\,\text{dB}$ -> PASS.
  - Check 3 (AC Coupling Frequency Response): Cutoff $7.234\,\text{Hz}$, 100 Hz attenuation $-0.022\,\text{dB}$, 20 Hz attenuation $-0.534\,\text{dB}$ -> PASS.
  - Check 4 (Overdrive Saturation & Large Signal): Peak $> 97\,\text{V}$, asymmetric wave difference $0.98\,\text{V}$, extreme burst stability -> PASS.
  - Check 5 (Gegenprobe): Old heuristic 38V tanh model rejected; uncompensated 100k/100k symmetry error rejected -> PASS.
- Test regressions:
  - `jtm45_pi_tests`: PASS (exit code 0).
  - `mixer_coupling_tests`: PASS (exit code 0).
  - `poweramps_tests`: 11/11 PASS (exit code 0).
  - `rigs_tests`: 24/24 PASS (exit code 0).
  - `acceptance_tests`: 5/5 PASS (exit code 0, 0 overruns, 0 heap allocs).
- Full build and bit-exact deployment to all 4 destinations verified (`BUILD_EXIT_CODE=0`).
