# Issue 51: Bump Version to v0.9.0 (Component-True Physical Circuits & Amps Overhaul)

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: #46, #47, #48, #49, #50
- Component: \CMakeLists.txt\, \src/plugin/PluginEditor.cpp\

## Problem Description
Following the adversarial audit and implementation of Tickets #46 to #50 (Core DSP gain staging, Vox AC30 Top Boost, Fender Blackface AB763, Tweed Bassman 5F6-A, Marshall JCM800 2203, JTM45 Bluesbreaker, and all 5 analog pedals), the codebase has reached full component-true physical modeling. The version must be bumped to 0.9.0 across project configurations, UI headers, and binaries.

## Acceptance Criteria
- [x] Update \CMakeLists.txt\ to VERSION 0.9.0.
- [x] Update UI header version string in \src/plugin/PluginEditor.cpp\ to v0.9.0.
- [x] Build \WDFGuitarRig_All\ in Release configuration.
- [x] Deploy binaries to all 4 required system destinations.
