# Issue 54: Bump Version to 0.9.1 (Schematic Accuracy Verified) and GUI Version Display

## Status: resolved
- Date: 2026-09-12
- Priority: High
- Blocked by: None
- Components: CMakeLists.txt, src/plugin/PluginEditor.cpp

## Problem Description
The previous release was already tagged as v0.9.0. After the comprehensive adversarial audit fixes in Issue #53, the version remained at v0.9.0, preventing users and DAWs from distinguishing the updated build from the older version.

## Acceptance Criteria
- [ ] CMakeLists.txt: Bump project and JUCE plugin version to 0.9.1.
- [ ] src/plugin/PluginEditor.cpp: Update top-right header version display to 0.9.1 (Schematic Accuracy Verified) | Pure-Vector WDF.
- [ ] Build WDFGuitarRig_All.
- [ ] Deploy to the 4 standard target paths.
- [ ] Report active version name clearly to the user.
