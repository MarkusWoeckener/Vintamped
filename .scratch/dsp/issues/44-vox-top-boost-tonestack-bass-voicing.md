# Issue 44: Vox AC30 Top Boost ToneStack Bass Voicing Calibration

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/ToneStack.h`

## Problem Description
The '63 Vox AC30 Top Boost simulation displayed an unnatural +20 to +25 dB bass hump below 100 Hz relative to 1 kHz:
1. `ToneStack.h` processed `ToneStackType::Vox` through the generic Fender/Marshall 3-pot ladder equation where $B_0 = 1.0$ (enforcing 0 dB gain at DC).
2. With authentic Vox Top Boost values ($C_{treble} = 47\text{ pF}$, $R_{slope} = 100\text{ k}\Omega$, $R_{mid} = 10\text{ k}\Omega$ fixed), the 3-pot formula caused extreme midrange insertion loss (-45.6 dB at 1 kHz).
3. Because $B_0 = 1.0$ held DC at 0 dB while 1 kHz dropped to -45.6 dB, the bass under 100 Hz was boosted by +25 to +30 dB relative to 1 kHz.
4. Combined with the Zero-NFB speaker resonance bloom (+7 dB at 75 Hz in `PowerampEL84`), this generated excessive boominess (+38 dB rel 1 kHz).

## Target Architecture
Implemented the authentic 2-knob Vox Top Boost matrix transfer function $H(s)$ (Duncan TSC Maxima solution) in `ToneStack.h`:
- $N(s) = B_3 s^3 + B_2 s^2 + B_1 s$ ($B_0 = 0 \to$ natural DC roll-off).
- $D(s) = A_3 s^3 + A_2 s^2 + A_1 s + A_0$ driven by cathode follower source impedance ($R_{IN} = 736\,\Omega$) and loaded by grid leak resistance ($R_L = 1\text{ M}\Omega$).
- Restores 1 kHz insertion loss from -45.6 dB to authentic -20.3 dB, removing the artificial +25 dB bass hump and restoring the authentic bright Vox "Chime".

## Acceptance Criteria
- [x] `ToneStackType::Vox` uses dedicated analytical continuous polynomials $N(s)$ and $D(s)$ with $B_0 = 0$.
- [x] ToneStack 1 kHz insertion loss is ~20 dB (gain ~0.095 to 0.10).
- [x] Rig 5 (AC30) end-to-end bass response at 100 Hz is reduced by >15 dB relative to previous boomy state (measured -18.8 dB reduction).
- [x] All unit test suites (`preamps_tests`, `poweramps_tests`, `rigs_tests`, `pedals_tests`) pass with zero regressions.
