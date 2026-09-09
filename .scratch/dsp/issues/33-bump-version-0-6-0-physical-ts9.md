# Issue 33: Bump Version to v0.6.0 (Physical TS9 & Speaker Dynamics)

## Status: resolved
- Date: 2026-09-09
- Branch: `chore/33-bump-version-0-6-0-physical-ts9`
- Priority: Normal

## Description
Bumped plugin and project version from `0.5.9` to `0.6.0` to reflect major circuit and acoustic physics additions:
1. Physical component-level TS9 circuit simulation (Issue #32)
2. Continuous poweramp-speaker impedance coupling & elimination of block-rate parasitic spikes (Issues #30, #31)
3. TS9 Clean Mod switch (Issues #19, #28)

## Changes Applied
1. `CMakeLists.txt`: Bumped project version to `0.6.0` and JUCE plugin version to `0.6.0`.
2. `src/plugin/PluginEditor.cpp`: Updated UI header version string to:
   `v0.6.0 (Physical TS9 & Speaker Dynamics) | Pure-Vector WDF`
3. Built `WDFGuitarRig_All` and deployed binaries to all 4 standard destinations:
   - `D:\Audio\VST-Plugins\WDF.vst3` (10,584,262 bytes)
   - `D:\Audio\VST-Plugins\VST3\WDF.vst3` (10,584,262 bytes)
   - `C:\Program Files\Common Files\VST3\WDF.vst3` (10,584,262 bytes)
   - `D:\Audio\VST-Plugins\WDF.exe` (12,104,954 bytes)
