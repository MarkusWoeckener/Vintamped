Status: resolved
Type: task
Blocked by: 01

# 02: Default Clean Voicing ('65 Blackface Deluxe) & Distinct Rig Voicings

**What to build / fix:**
- Set '65 Blackface Deluxe (Fender AB763 + 6V6 + Deluxe 1x12) as default Rig Preset 0 for crystal-clean baseline comparison.
- Recalibrate preset gain sweet-spots for maximum character differentiation:
  1. '65 Blackface Deluxe: Sparkling clean reference (Gain = 0.30).
  2. '59 Tweed Bassman: Warm, dynamic edge-of-breakup (Gain = 0.45, 6L6 + 4x10).
  3. '62 Bluesbreaker: Classic vintage British crunch (Gain = 0.55, KT66 Sag + 4x12 Greenback).
  4. '63 AC30 Top Boost: Open chime & sparkle (Gain = 0.45, EL84 Class-A + 2x12 Blue Alnico).
  5. '81 JCM800 Lead: High-gain punch & cold-clipper bite (Gain = 0.75, EL34 + 4x12 Vintage 30).
- Update UI version string to `v0.4.5 (Clean Default) | Pure-Vector WDF`.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
