# 01: Analysis and Voicing Audit for Excessive Low-End & String Rumble

**What to build / investigate:** Systematic analysis and physical voicing calibration across all amplifier circuits, input stages, and speaker/cabinet responses to eliminate unnatural sub-bass accumulation and excessive string handling rumble when Bass control is at minimum.

**Blocked by:** none

**Status:** needs-info

**Triage Note:** Requires further user acoustic testing followed by an interactive design alignment session (`/grill-me`).

### Problem Description
- All amplifier models exhibit strong low-frequency energy / sub-rumble even when the Tone Stack Bass potentiometer is at 0.0 (`min`).
- Mechanical string touches, palm muting, and pick attack generate excessive low-end boominess.

### Potential Root Causes to Investigate
- [ ] **Input Stage Sub-Bass High-Pass:** Verify if a dedicated guitar input high-pass filter (e.g. 2nd order HPF @ 25-45 Hz or authentic input grid coupling) is needed.
- [ ] **Cathode Bypass Pole Locations:** Inspect $R_k \parallel C_k$ low-frequency corner poles across V1/V2 stages ($25\,\mu\text{F}$ on 1.5k $\to$ 4.2 Hz corner).
- [ ] **Tone Stack Bass Attenuation Range:** Verify insertion loss and minimum bass shelf cut of the 3-knob FMV/Vox tone stack topologies.
- [ ] **Speaker Klippel Nonlinear Resonance:** Verify if voice coil compliance $K_{ms}(x)$ and back-EMF feedback overly amplify resonant frequencies around $f_0 \approx 75-100\text{ Hz}$.
- [ ] **Cabinet IR Sub-Frequencies:** Audit embedded cabinet impulse responses for sub-100 Hz resonance buildup.

### Next Steps
- User finishes listening tests and provides specific feedback per rig.
- Run `/grill-me` session to align on filter curve topologies, cutoff frequencies, and historical circuit fidelity vs. modern DAW usability.
