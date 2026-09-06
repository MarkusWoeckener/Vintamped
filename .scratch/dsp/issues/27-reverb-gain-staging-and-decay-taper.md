Status: closed
Type: bug
Priority: high
Blocked by: none

# Issue 27: Reverb Gain Staging, Audio Taper and Decay Tail Calibration

## Problem
1. Reverb level is excessively hot: values above 0.12 completely drown out the dry guitar signal because the wet path lacked proper gain staging and audio pot tapering.
2. The reverb tail has a noticeable premature cutoff because the IR length (1.36s) ends while energy is still at -25 dB, creating an audible brickwall truncation instead of a smooth physical fade into silence.

## Proposed Changes
1. **Audio Taper & Gain Staging:**
   - Calibrate wet recovery gain so that at mix = 1.0 (maximum) it produces a rich surf-rock cavern without drowning out the dry signal, while 0.10 - 0.50 provides a smooth, musical sweet spot.
   - Implement an audio/logarithmic potentiometer taper (mix^2) matching the physical 100k-A potentiometer in Fender AB763.
2. **Natural Decay Tail & Extended IR:**
   - Extend kIrLength to 81,920 samples (~1.706s @ 48 kHz).
   - Calibrate bounce attenuation and diffuse field decay rates so the tail naturally decays below -60 dB before reaching buffer end.
   - Apply a generous Hann taper window across the final 6,144 samples (~128 ms) so the tail transitions seamlessly into zero without any audible cutoff or click.
3. **Verification:**
   - Run reverb_tests, rigs_tests, cpu_throughput_tests, ui_presets_tests.
   - Rebuild full plugin targets and deploy to all 4 destinations.

## Acceptance Criteria
- [x] Reverb mix control has usable travel across 0.0 to 1.0 without overpowering at low settings.
- [x] Reverb tail decays smoothly into silence with zero audible truncation/cutoff.
- [x] All unit tests pass.
- [x] Binaries deployed cleanly.
