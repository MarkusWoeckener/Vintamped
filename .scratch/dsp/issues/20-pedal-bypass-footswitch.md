Status: ready-for-agent
Type: task
Priority: normal
Blocked by: none

# Issue 20: Stompbox Pedal Bypass / On-Off Footswitch with Status LED

## Problem
Currently, the user interface and DSP lack a dedicated Bypass / On-Off switch for stompbox pedals. To bypass an active pedal, the user must change pedal_type in the dropdown to None. This has two major drawbacks:
1. It discards the currently selected pedal and its dialed-in control settings.
2. In real-world guitar rigs, pedals are toggled on and off instantaneously via a footswitch during performance.

## Proposed Solution
1. **APVTS Parameter & State:**
   - Introduce pedal_bypass boolean parameter (id: pedal_bypass, default: alse, automatable, saved in session state).
2. **DSP Routing (RigManager.h):**
   - In processAmpSample(float in, float backEMF):
     - When pedal_bypass is alse: Signal flows through the active pedal model (pedalBluesbreaker_, pedalTS9_, etc.).
     - When pedal_bypass is 	rue: Signal bypasses the pedal DSP core (Pedal = vIn).
   - **Impedance Coupling Handling:**
     - In bypassed mode, the pedal acts as True Bypass: effective output impedance reverts to passive guitar direct impedance (6500.0f Ohm).
     - Preamp input coupling filter automatically shifts pole to direct guitar matching without audio clicks.
3. **UI Implementation (PluginEditor.h / PluginEditor.cpp):**
   - Add an authentic physical metal stompbox footswitch (3PDT style) with bezel in Section 1 (1. STOMPBOX PEDAL).
   - Add a high-visibility jewel LED indicator:
     - Glowing Bright Amber/Red when pedal is ACTIVE (pedal_bypass == false).
     - Dark / Extinguished when pedal is BYPASSED (pedal_bypass == true).
   - Clicking the footswitch toggles state cleanly.
   - Visually dim the three pedal knobs (Drive, Tone, Level) when bypassed to clearly signal inactive state.

## Tasks
1. Add pedal_bypass parameter to APVTS layout in PluginProcessor.cpp.
2. Add pedalBypass_ member and setPedalBypass(bool) / isPedalBypassed() in RigManager.h.
3. Update RigManager::getCurrentPedalOutputImpedance() to return direct guitar impedance when bypassed.
4. Render metal footswitch and jewel LED in PluginEditor.cpp.
5. Attach footswitch button to pedal_bypass APVTS parameter.
6. Add unit test verifying click-free bypass switching in 	est_rigs.cpp and 	est_ui_and_presets.cpp.

## Acceptance Criteria
- [ ] Toggling pedal_bypass on/off preserves all knob settings (Drive, Tone, Level) of the selected pedal.
- [ ] Bypassed state passes raw guitar signal into the amplifier with zero pedal distortion.
- [ ] UI footswitch and LED accurately reflect bypass state.
- [ ] Session save/restore retains the bypass state across DAW sessions.
- [ ] All automated unit test suites pass.
