Status: done
Type: bug
Priority: high
Blocked by: none

# Issue 25: Wire Spring Reverb into Signal Chain & Add GUI Controls

## Problem
1. `springReverb_.processSample()` is never called in `RigManager::processAmpSample()`. The reverb module was prepared and parameterized, but omitted from the audio loop.
2. `PluginEditor` lacks all UI controls for Spring Reverb (Mix, Dwell, Tank Type), making it impossible for the user to see or adjust reverb settings from the plugin window.
3. Parameter smoothing for `smoothedReverbMix_` and `smoothedReverbDwell_` is never advanced in `RigManager::advanceAndApplySmoothing()`.

## Acceptance Criteria
- [x] `springReverb_.processSample()` active in `RigManager::processAmpSample()`.
- [x] Parameter smoothing wired in `RigManager::advanceAndApplySmoothing()` and `isAnySmoothingActive()`.
- [x] `PluginEditor` renders dedicated Reverb section with Reverb Mix, Dwell, and Tank Type controls.
- [x] All unit tests (`reverb_tests`, `rigs_tests`, `cpu_throughput_tests`, `ui_presets_tests`) pass.
- [x] Plugin rebuilt and deployed.
