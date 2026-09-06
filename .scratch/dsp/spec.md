Status: ready-for-agent

# Specification: DSP Engine - Authentic Component Modeling, Dynamic Drive Staging, Master Volume & Physical Impedance Coupling

## Problem Statement
The initial DSP implementation used heuristic approximations in several analog circuits:
1. The Marshall Bluesbreaker (BB-1) overdrive was modeled as a simple single-stage op-amp clipper with heuristic gain multipliers, causing harsh premature distortion at low drive settings and deviating from the authentic dual-stage pot wiring (IC1A pre-gain + IC1B inverting clipper).
2. The amplifier power sections lacked a dedicated, authentic physical Master Volume potentiometer situated after the tone stack and phase inverter, causing ambiguity regarding poweramp headroom and dynamic tube sag.
3. Stompbox pedal outputs were fed into the tube preamps as ideal zero-impedance voltage sources, neglecting real electrical loading between pedal output impedance (R_out) and the amplifier input network (grid leak resistor R_leak, series grid stopper R_stopper, and Miller + cable capacitance C_in).

## Solution
1. **Dual-Stage Physical BB-1 Model:** Model the authentic 1991 Marshall BB-1 dual-stage drive potentiometer where pin 2 connects to IC1A output, pin 1 sets IC1A feedback (0 to 100k), and pin 3 sets IC1B series input resistance (100k down to 0k), yielding true 100% clean operation at minimum drive and progressive Marshall crunch at high drive.
2. **Authentic Master Volume & Voicing Calibration:** Implement physical master volume attenuation with log taper across all five poweramp models, preserving authentic phase-inverter clipping and dynamic power-supply sag.
3. **Physical Pedal-to-Amp Impedance Coupling:** Expose authentic physical output impedance (R_out) on all five pedals (TS9: 100 Ohm, SD-1: 1k Ohm, BB-1: ~25k Ohm max, Fuzz Face: ~125k Ohm max, Treble Booster: ~2.5k Ohm max, Direct: 6.5k Ohm). Implement a real-time bilinear coupling filter at the preamp input executing voltage division (H_div = R_leak / (R_out + R_leak)) and lowpass pole shifting (tau = (R_stopper + R_out || R_leak) * C_in).

## User Stories
1. As a guitarist playing the Bluesbreaker pedal at minimum drive, I want the output to remain 100% clean and transparent (< 0.05% THD), so that I can use it as a clean boost.
2. As a musician turning up the Drive knob on the Bluesbreaker, I want the distortion to bloom smoothly and progressively across the sweep rather than clipping abruptly at 9 o'clock.
3. As a player adjusting the Master volume on a vintage Marshall JTM45 or Tweed Bassman, I want the master control to accurately represent power tube and phase-inverter headroom, so that setting master to 100% yields authentic cranked-amp behavior without artificial digital boosts.
4. As a player switching between buffered pedals (TS9, SD-1) and unbuffered vintage circuits (Fuzz Face), I want the interaction with the amplifier input impedance to physically shape the frequency response and level without manual intervention.

## Implementation Decisions
- **Strict Component Physics:** Every nonlinear and linear filter stage must reflect primary schematics (service manuals, factory schematics) with exact resistance and capacitance values.
- **Direct Form II Transposed Structures:** All continuous filters run as unconditionally stable DF-I/DF-II structures with zero heap allocation in the audio path.
- **Coupling Filter Integration:** Placed inside RigManager::processAmpSample() between the pedal output and the tube preamp input, operating at the 4x oversampled rate (192 kHz).

## Testing Decisions
- **Harmonic Distortion Benchmarks:** Verified via Fourier integration over integer signal periods (k1 fundamental, k2 second harmonic, k3 third harmonic, THD).
- **Small-Signal Frequency Response:** Sweeps at 100 Hz, 1 kHz, 4 kHz, and 10 kHz verifying tone stack insertion loss and highpass/lowpass corner frequencies.
- **End-to-End Rig Suite:** Verified via 	ests/test_rigs.cpp (18 automated tests passing).

## Out of Scope
- Dynamic user modification of component values on the fly (all circuit parameters reflect authentic factory component topologies).
