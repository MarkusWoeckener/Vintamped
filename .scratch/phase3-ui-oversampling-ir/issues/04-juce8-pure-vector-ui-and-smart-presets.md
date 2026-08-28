# 04: JUCE 8 Pure-Vector UI & Smart Preset Synchronization

**What to build:** Single-view rack-style user interface built entirely with vector graphics (JUCE `Graphics`) providing crisp scalable rendering across high-DPI displays, real-time APVTS parameter binding, and automated sweet-spot preset loading upon selecting an amplifier rig.

**Blocked by:** 01 (4x Global Block Oversampling), 02 (Sub-Sampled Parameter Smoothing), 03 (Embedded Reference IRs & Stereo Convolution)

**Status:** ready-for-agent

- [ ] Complete single-view rack frontpanel with vector knobs, combo boxes, and switches rendered with zero bitmap dependencies.
- [ ] Switching between factory rigs (Bluesbreaker, Tweed, Blackface, JCM800, AC30) automatically updates gain, tone stack, and speaker cabinet defaults.
- [ ] Custom rig mode enables independent routing and selection of pedals, preamps, poweramps, and cabs.
- [ ] Full DAW session save/restore verified through APVTS XML state chunks.
