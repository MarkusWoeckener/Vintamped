Status: closed
Type: chore
Priority: high
Blocked by: none

# Issue 30: Integrate Automatic Post-Build Deployment into CMake Build System

## Problem
Manual copy commands in PowerShell repeatedly caused friction and path-nesting bugs (WDF.vst3\WDF.vst3) on Windows when copying directory bundles.

## Solution
Integrated automatic deployment into CMakeLists.txt using ${CMAKE_COMMAND} -E copy_directory and ${CMAKE_COMMAND} -E copy_if_different on TARGET WDFGuitarRig_All and target deploy_binaries. Verified that WDFGuitarRig_All automatically synchronizes all 4 destinations upon completion.
