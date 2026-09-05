# 01: Analysis and Voicing Audit for Excessive Low-End & String Rumble

**What to build / investigate:** Systematic analysis and physical voicing calibration across all amplifier circuits, input stages, and speaker/cabinet responses to eliminate unnatural sub-bass accumulation and excessive string handling rumble when Bass control is at minimum.

**Blocked by:** none

**Status:** done

### Resolution
- Implemented in Issue 05 (`fix/rumble-and-subbass-filters`):
  - 18 dB/oct elliptical sub-rumble high-pass filter at 35 Hz in `RigManager`.
  - Tightened V1 coupling capacitors across Fender AB763 (0.047 uF -> 0.022 uF) and Vox Top Boost (0.047 uF -> 0.0047 uF).
  - Tamed Marshall JTM45 V1 cathode bypass (330 uF -> 100 uF).
  - High-pass filtered Klippel speaker displacement back-EMF state at 25 Hz.
- Tested and confirmed by user ("Ja zu allen Punkten", sub-rumble completely resolved).
