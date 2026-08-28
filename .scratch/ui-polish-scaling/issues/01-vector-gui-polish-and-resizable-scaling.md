# 01: Pure-Vector GUI Polish, Layout Optimization & Resizable Scaling

**What to build:** Polish the JUCE 8 Pure-Vector user interface: enable window resizability with smooth proportional scaling across high-DPI displays, eliminate text truncations (`4x OVERSAMPLING`), fix top section label overlaps, remove awkward empty bottom space, and add vintage visual aesthetics (jewel power lamp, corner screws, metallic faceplate textures).

**Blocked by:** none

**Status:** resolved

- [x] Window resizability enabled (`setResizable(true, true)` with aspect-ratio limits).
- [x] Proportional vector layout in `resized()` and `paint()` scaling smoothly from 800x440 to 4K.
- [x] Fix text truncation on `4x OVERSAMPLING` and `CAB BYPASS` toggle switches.
- [x] Fix label collision between "RIG PRESET & CIRCUIT TOPOLOGY" header and combo box labels.
- [x] Optimize vertical space and visual balance of the 3 lower signal chain cards.
- [x] Add vintage visual details (glowing jewel indicator, brushed faceplate trim, realistic metallic knob markings).
