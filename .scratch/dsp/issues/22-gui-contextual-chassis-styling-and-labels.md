Status: ready-for-agent
Type: task
Priority: normal
Blocked by: none

# Issue 22: GUI Overhaul: Dynamic Chassis Styling, Authentic Colors, Materials & Contextual Potentiometer Labels

## Problem
Currently, the user interface uses a uniform, static color scheme and fixed potentiometer labels across all models:
- Section 1 always displays "DRIVE / TONE / LEVEL", even though the Marshall Bluesbreaker was labeled "GAIN / TONE / VOLUME", the Treble Booster has only "BOOST", and the Fuzz Face has "FUZZ / VOLUME".
- Section 2 always displays "GAIN / BASS / MIDDLE / TREBLE", even though:
- The Vox AC30 Top Boost had no Middle control, but featured a passive "CUT" high-frequency control.
- The Fender 5F6-A Tweed Bassman and JTM45 had interactive Presence, Normal/Bright volumes.
- The Fender AB763 Blackface had a bright-switch and distinct silver faceplate styling.
- The visual chassis does not reflect the iconic physical hardware (brushed gold plexi, lacquered tweed, blackface silver sparkle, Vox maroon diamond cloth, seafoam green TS9, boss yellow SD-1).

## Proposed Solution*1. **Contextual Potentiometer Labeling:**
- **Stompbox Section:**
- TS9: "DRIVE", "TONE", "LEVEL".
- SD-1: "DRIVE", "TONE", "LEVEL".
- Bluesbreaker: "GAIN", "TONE", "VOLUME".
- Fuzz Face: "FUZZ", "VOLUME" (Middle pot hidden or dimmed).
- Treble Booster: "BOOST", "LEVEL" (Tone pot hidden or dimmed).
- **Tube Preamp Section:**
- JTM45: "GAIN", "BASS", "MIDDLE", "TREBLE".
- 5F6+A Tweed: "VOLUME", "BASS", "MIDDLE", "TREBLE".
- AB763 Blackface: "VOLUME", "BASS", "TREBLE", with active Bright switch toggle.
- JCM800 2203: "PRE-AMP", "BASS", "MIDDLE", "TREBLE".
- AC30 Top Boost: "TOP BOOST: BASS", "TREBLE", and "CUT" mapped contextually.
*2. **Contextual Chassis Materials & Color Themes (Pure Vector Graphics):**
- **Card Accent & Background Styling:**- Marshall JTM45 / Bluesbreaker: Brushed Plexi Gold accent (0xffd4af37), black grain tolex background, gold piping.
- Fender 5F6+A: Warm Tweed cloth texture/gradient (0xffc99b53), chrome mirror chassis header.
- Fender AB763: Brushed Silver/Aluminum faceplate (0xffe8dce2), cyan/turquoise lettering, black witch-hat skirted knobs.
- Marshall JCM800: Anodized gold plate, high-contrast industrial white lettering.
- Vox AC30: Deep maroon / dark oxblood cloth accents (0xff5e1914), classic white pointer knobs.
- **Pedal Faceplate Styling:**
- TS9: Vintage Ibanez Seafoam/Olive Green chassis accent (0xff4a7c59).
- SD-1: Boss Classic Warm Yellow chassis accent (0xffe5a912).
- Bluesbreaker: Textured Marshall Black wrinkle with gold block letters.
- Fuzz Face: Vintage Arbiter circular Hammerite grey/blue chassis.
- Treble Booster: 1965 Stamped sheet-metal silver plate.
*3. **Pure Vector Rendering:**- Maintain 100% zero-bitmap JUCE vector graphics (juce::Path, juce::ColourGradient, juce::Font).
- Crisp scaling and DPI-independence on all displays (Full HD to 4K Retina).

## Tasks
1. Implement dynamic label getters in PluginEditor.h based on current preamp_type and pedal_type.
2. Update Section Card accent colors and headers dynamically upon rig/component switching.
3. Implement knob hide/dim logic for models with fewer controls (e.g. Fuzz Face 2-knob, Treble Booster).
4. Update knob pointer styles or center caps to match amplifier family (Marshall gold cap, Fender witch-hat, Tweed chicken-head, Vox pointer).
5. Verify in Standalone and DAW that UI updates instantaneously without latency or redraw glitches.

3# Acceptance Criteria
- [ ] Selecting TS9, SD-1, Bluesbreaker, Fuzz Face, or Treble Booster dynamically updates the pedal card color and knob labels.
- [ ] Selecting different amplifier preamps updates the EQ card labels to authentic names (e.g. AC30 Cut, Blackface Volume/Bass/Treble).
- [ ] Inactive knobs on 2-knob pedals are smoothly hidden or dimmed with disabled interaction.
- [ ] Vector rendering remains fast, smooth, and free of external bitmap image files.