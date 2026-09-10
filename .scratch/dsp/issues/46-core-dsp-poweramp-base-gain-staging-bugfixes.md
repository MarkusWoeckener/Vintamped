# Issue 46: Core DSP and Poweramp Base Gain-Staging & Phase Bugfixes

## Status: resolved
- Date: 2026-09-10
- Priority: Critical
- Blocked by: none
- Component: `src/dsp/circuits/poweramps/PowerampBase.h`, `src/dsp/circuits/RigManager.h`, `src/dsp/wdf/Triode12AX7.h`

## Problem Description
The adversarial audit revealed fundamental systematic errors in the core DSP layer affecting all amplifiers:
1. **OutputTransformer (+6.02 dB bug):** In `PowerampBase.h`, the push-pull transformer calculated $v_{primRaw} = (i_{p1} - i_{p2}) \cdot Z_{primary}$ instead of taking into account that each push-pull branch sees only half the primary windings ($Z_{aa}/4$ or $N_p/2$). The secondary output voltage was double the physical value (+6.02 dB), overdriving the speaker model, back-EMF, and safety limiter.
2. **Double Back-EMF Injection:** Speaker back-EMF was applied inside the poweramp and then injected a second time in `RigManager.h`, causing unnatural low-end intermodulation mud.
3. **Arbitrary 0.5f Input Scaling:** `RigManager.h:609` artificially halved the guitar input level (`in * 0.50f`) as symptom suppression for upstream/downstream level discrepancies.
4. **Triode12AX7 Phase & Gain Loss:** In `Triode12AX7.h:349-353`, `coutAdaptor_` (SeriesAdaptor) inverted the phase a second time and halved the incident wave signal amplitude (-6.02 dB per stage).

## Acceptance Criteria
- [x] Fix push-pull transformer primary voltage calculation in `PowerampBase.h` (factor 0.5f).
- [x] Remove duplicate back-EMF injection in `RigManager.h` (applied consistently once at terminal output).
- [x] Remove artificial 0.5f input scaling in `RigManager.h` (`vIn = in;`).
- [x] Replace `Triode12AX7` `coutAdaptor_` with bilinear DF2T highpass filter preserving authentic triode inverting phase and full signal amplitude.
- [x] Verify all test suites (`preamps_tests`, `poweramps_tests`, `rigs_tests`, `pedals_tests`, `spectral_purity_tests`) pass with zero errors.
