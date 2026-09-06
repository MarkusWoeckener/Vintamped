Status: needs-info
Type: research
Priority: low
Blocked by: none

# Issue 21: Research: Physical Spring Reverb Modeling for Tube Amplifiers

## Question
How should an authentic physical spring reverb (such as the classic 2-spring / 3-spring Accutronics Type 4 / Type 9 tanks found in the Fender AB763 Blackface Deluxe Reverb and Twin Reverb) be modeled and integrated into WDF Guitar Rig?

## Background & Physical Context
1. **The Circuit in Vintage Tube Amps (Fender AB763):**
   - The reverb circuit taps off after the first preamp gain stage and tone stack (V1b / V2a).
   - Driven by a parallel 12AT7 dual-triode tube through a small step-down reverb transformer.
   - The transformer drives the magnetic input transducer of a spring tank (Accutronics 4AB3C1B: 8 Ohm input impedance, 2250 Ohm output impedance, ~2.75 to 4.0s decay).
   - The mechanical springs exhibit distinct dispersive wave propagation: high frequencies travel slower through the helical coils than low frequencies, creating the unmistakable chirp / boing drip on transient pick attacks.
   - The output transducer coil feeds into a 12AX7 recovery stage, mixed back into the dry signal before the phase inverter via a passive 3.3M Ohm / 10pF summing network.
2. **DSP Modeling Approaches:**
   - **Physical Waveguide / Dispersive Delay Network (Physical WDF/FDN):**
     - Feedback Delay Network (FDN) combined with allpass chirp filters to simulate the mechanical dispersion of helical springs.
     - Advantage: Dynamic interaction, non-linear spring rattle, zero latency, parameterizable decay time.
     - Challenge: Tuning allpass dispersion filters to match the exact physical spring geometry without metallic ring.
   - **Hybrid Convolver + Non-Linear Tube Driver:**
     - High-resolution impulse response of authentic Accutronics tanks (Deluxe Reverb / Twin Reverb).
     - Driven by our existing non-linear 12AT7/transformer WDF model to capture drive saturation and recovery compression.
     - Advantage: 100% photo-realistic acoustic spatial reflection and decay envelope.
     - Challenge: Additional convolution partition in DSP path.

## Investigation Areas
1. Signal chain placement:
   - Fixed to specific amplifiers (e.g. AB763 Blackface default) vs. optional modular block toggleable on any amp.
2. Real-time CPU budget:
   - Spring reverb should consume < 0.8% CPU at 48 kHz.
3. Control set:
   - Classic single-knob REVERB (Dwell + Mix) vs. separate DWELL and MIX controls.

## Acceptance Criteria
- [ ] Technical research memo comparing physical waveguide vs. partitioned IR convolution for spring reverb.
- [ ] Schematic verification of the AB763 12AT7 drive and recovery circuit.
- [ ] Architectural proposal for signal chain insertion and parameter layout.
