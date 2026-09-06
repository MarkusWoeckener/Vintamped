Status: done
Type: task
Priority: normal
Blocked by: none

# Issue 24: Bump Version to v0.5.9 (Physical Spring Reverb)

## Problem
After implementing physical spring reverb (Issue #23), the plugin metadata and GUI header text still display `v0.5.8 (Pedal-to-Amp Coupling)`, causing DAWs like Reaper to report version 0.5.8.

## Proposed Changes
1. Update `CMakeLists.txt` project and JUCE plugin version to `0.5.9`.
2. Update `src/plugin/PluginEditor.cpp` header string to `v0.5.9 (Physical Spring Reverb) | Pure-Vector WDF`.
3. Update `AUDIT_REPORT.md` version tag.
4. Rebuild plugin (`WDFGuitarRig_All`) and redeploy binaries to VST3 and Standalone paths.

## Acceptance Criteria
- [x] `CMakeLists.txt` specifies VERSION 0.5.9.
- [x] GUI header displays v0.5.9.
- [x] Freshly compiled binaries deployed to all 4 target paths.
