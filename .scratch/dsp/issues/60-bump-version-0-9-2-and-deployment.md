# Issue 60: Bump Version to v0.9.2 & System Deployment

## Status
- State: resolved
- Assignee: Antigravity
- Date: 2026-09-20
- Priority: High
- Blocked by: #56, #57, #58, #59
- Branch: `chore/bump-version-0-9-2-and-deployment`

## Context & Objectives
Following the implementation of all audit fixes (#56 to #59):
1. Bump project version to 0.9.2 in `CMakeLists.txt` and `PluginEditor.cpp`.
2. Execute full build of `WDFGuitarRig_All` in Release mode.
3. Run all unit tests and Codex test suites (`pedal-review-check`, `preamp-review-check`, `power-wdf-review-check`).
4. Deploy VST3 and Standalone binaries to all 4 mandatory system destinations:
   - `D:\Audio\VST-Plugins\` (`WDF.vst3`)
   - `D:\Audio\VST-Plugins\VST3\` (`WDF.vst3`)
   - `C:\Program Files\Common Files\VST3\` (`WDF.vst3`)
   - `D:\Audio\VST-Plugins\WDF.exe` (Standalone)

## Acceptance Criteria
- [x] Version 0.9.2 configured across build files.
- [x] Build succeeds with 0 errors.
- [x] All unit tests pass cleanly.
- [x] Binaries synchronized to all 4 system paths.
