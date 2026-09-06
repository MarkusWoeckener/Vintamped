Status: closed
Type: refactor
Priority: high
Blocked by: none

# Issue 28: Realistic Poweramp Sag & Removal of Artificial Sag GUI Knob

## Problem
1. The GUI currently features a "SAG" knob (sag_amount) in the Poweramp section. Real vintage amplifiers (JTM45, Bassman, Deluxe Reverb, JCM800, AC30) do not have a front-panel "Sag" potentiometer.
2. The user explicitly mandates: Every circuit must behave strictly according to the physical original component-by-component, without artificial user tweak knobs for internal circuit parameters.
3. Power supply sag must be authentic and hardwired per poweramp circuit model (tube rectifiers GZ34, 5AR4, 5U4GB, silicon diode bridge, filter capacitors, choke, cathode vs fixed bias).

## Scope of Changes
1. Poweramp Circuits (src/dsp/circuits/poweramps/):
   - Verify and ensure each poweramp class (PowerampKT66, Poweramp6L6, Poweramp6V6, PowerampEL34, PowerampEL84) operates at 100% authentic component sag (sagAmount_ = 1.0f nominal).
   - Ensure specific power supply parameters match authentic schematics:
     - KT66 (JTM45): GZ34 tube rectifier (~15% max sag, 15ms attack, 100ms release, 400V B+).
     - 6L6 (5F6-A): 5AR4 tube rectifier (~8% max sag, 8ms attack, 80ms release, 470V B+).
     - 6V6 (AB763): 5U4GB tube rectifier (~10% max sag, 10ms attack, 90ms release, 410V B+).
     - EL34 (2203): Silicon bridge diode (~4% max sag, 5ms attack, 50ms release, 460V B+).
     - EL84 (AC30): GZ34 tube rectifier + cathode-bias sag (~15% max sag, 15ms attack, 100ms release, 320V B+).
2. DSP Routing (RigManager.h, RigEnums.h):
   - Remove sag_amount from PresetConfig and parameter smoothing.
   - Remove smoothedSagAmount_, setSagAmount(), applySagAmount().
3. Plugin Layer (PluginProcessor.cpp, PluginProcessor.h, PluginEditor.cpp, PluginEditor.h):
   - Remove sag_amount APVTS parameter.
   - Remove sagKnob_ and sagAttachment_ from GUI.
   - Update Section 4 (Poweramp & Master) layout in PluginEditor.cpp to center/space the remaining 2 knobs: Presence and Master.
4. Tests & Docs (CONTEXT.md, test_ui_and_presets.cpp, etc.):
   - Update CONTEXT.md parameter schema.
   - Update tests to verify APVTS layout and preset loading without sag_amount.
   - Ensure all automated unit tests pass.

## Acceptance Criteria
- [x] No "SAG" knob or parameter in GUI or APVTS.
- [x] Section 4 renders cleanly with Presence and Master.
- [x] All 5 poweramps exhibit authentic component-level sag behavior.
- [x] All automated tests pass without regressions.

## Comments
- Implemented and verified on branch `refactor/realistic-poweramp-sag-remove-knob`.
- All 7 test suites pass (100%). Binaries deployed to all 4 destination directories.
