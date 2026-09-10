# Issue 45: AC30 Poweramp Cathode Dynamics & Bass Voicing Calibration

## Status: In Progress
**Type:** Fix / DSP Optimization  
**Component:** `src/dsp/circuits/poweramps/PowerampEL84.h`, `src/dsp/circuits/RigEnums.h`

## Problem
In Rig 5 (Vox AC30 Top Boost), low-end chords exhibited harsh, unnatural intermodulation ("unharmonische Obertöne kämpfen gegeneinander") and muddy saturation ("matschig übersteuert, weit entfernt von straffem Bass").
Root-cause analysis identified:
1. **Under-filtered Cathode Bias:** `PowerampEL84` used $C_k = 50\,\mu	ext{F}$ ($	au_k = 2.5\,	ext{ms}$, $f_c pprox 64\,	ext{Hz}$). This caused a massive $5.5\,	ext{V}$ audio-frequency ripple across the EL84 cathode bias under low-end chords, generating severe sub-harmonic intermodulation ($41.1\,	ext{Hz}$ ghost note only $-8.2\,	ext{dB}$ below fundamental) and beat frequencies ($164.5\,	ext{Hz}$ vs $164.8\,	ext{Hz}$). Real vintage 1963 AC30 circuits use $C_k = 250\,\mu	ext{F}$ ($	au_k = 12.5\,	ext{ms}$, $f_c pprox 12.7\,	ext{Hz}$).
2. **Preset Bass Overload:** The Vox Top Boost tone stack possesses a deep intrinsic midrange notch ($-20.3\,	ext{dB}$ at $1\,	ext{kHz}$), which leaves the $100 - 150\,	ext{Hz}$ region $+14.5\,	ext{dB}$ hotter than the mids when Bass is set to 0.50. In vintage practice, AC30 Top Boost bass is kept around 9 o'clock ($0.28 - 0.32$) to prevent flubby poweramp saturation.
3. **Over-resonant Speaker Coupling:** `kLoadImpedance = 0.95` produced excessive acoustic positive feedback at the speaker's $72\,	ext{Hz}$ mechanical resonance.

## Implementation Steps
1. In `PowerampEL84.h`:
   - Increase cathode bypass capacitance from $50\,\mu	ext{F}$ to authentic $250\,\mu	ext{F}$ ($	au_k = 50\,\Omega 	imes 250\,\mu	ext{F} = 12.5\,	ext{ms}$).
   - Calibrate `kLoadImpedance` from 0.95 to 0.70.
2. In `RigEnums.h`:
   - Set `AC30Chime` factory preset default `.bass = 0.32f`.
3. In `CMakeLists.txt` & `PluginEditor.cpp`:
   - Bump version to `0.8.2`.
4. Run tests and verify intermodulation elimination and stability.
