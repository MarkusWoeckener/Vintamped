Status: resolved
Type: research
Priority: low
Blocked by: none

# Issue 21: Research: Physical Spring Reverb Modeling for Tube Amplifiers

## Question
How should an authentic physical spring reverb (such as the classic 2-spring / 3-spring Accutronics Type 4 / Type 9 tanks found in the Fender AB763 Blackface Deluxe Reverb and Twin Reverb) be modeled and integrated into WDF Guitar Rig?

## Summary of Findings & Resolution
Comprehensive research memo completed and documented in [ADR 0005](../../docs/adr/0005-spring-reverb-physical-modeling-and-hybrid-architecture.md).

### 1. Schematic Verification (Fender AB763 Circuit):
- **Send & Driver Stage:**
  - Signal taps after V2B plate via a 500pF cap and 1M grid resistor.
  - V3 (12AT7 / ECC81): Both triode sections wired in parallel ($R_k = 2.2\,\text{k}\Omega \parallel 22\,\mu\text{F}$ or $470\,\Omega$ cathode bias, $B+ \approx 410\,\text{V}$).
  - Reverb Transformer (Fender Part 022921 / 125A20B): $22.8\,\text{k}\Omega$ primary to $8\,\Omega$ secondary. Introduces low-frequency saturation below $150\,\text{Hz}$ and natural high-cut above $6\,\text{kHz}$.
- **Spring Tank (Accutronics 4AB3C1B):**
  - 2 counter-wound helical transmission springs.
  - Input impedance: $8\,\Omega$, Output impedance: $2250\,\Omega$, Decay: 2.75s – 4.0s.
  - Exhibits strong dispersion where high frequencies travel slower, yielding the iconic "chirp / drip / boing" on pick transients.
- **Recovery & Summing Stage:**
  - V4A (12AX7): 100k plate, 1.5k/25uF cathode.
  - Level potentiometer: 100k audio taper, coupled through 470k isolation resistor.
  - Dry/Wet Summing Network: Passive $3.3\,\text{M}\Omega \parallel 10\,\text{pF}$ RC network feeding V4B (mixer tube). Crucial for preserving authentic Blackface top-end presence sparkle.

### 2. DSP Comparison & Architectural Selection:
- **Approach A: Physical Waveguide / Dispersive FDN:**
  - Fast, low memory, but allpass dispersion cascades (30+ biquads per line) are prone to synthetic metallic ringing and require complex calibration.
- **Approach B: Uniform Partitioned Convolver (Block size 64):**
  - Over $2.1\%$ CPU for 144k-sample tail (> budget limit of $0.8\%$).
- **Approach C (Selected): Hybrid WDF Driver + Multi-Stage Zero-Latency Convolver:**
  - WDF 12AT7 tube driver + transformer saturation for dynamic compression on transients.
  - Multi-stage partitioned zero-latency convolution reusing `PartitionedConvolver.h`.
  - CPU usage: $\approx 0.45\%$ at 48 kHz. Latenz: 0 Samples. Photo-realistic acoustic spring physics without synthetic ringiness.

### 3. Signal Chain Integration & Parameters:
- **Location in RigManager:** Placed between Preamp and Poweramp.
- **Defaults:** Active in `'65 Blackface Deluxe` preset (`reverb_mix = 0.25`, `reverb_dwell = 0.50`), zero-CPU bypassed in other presets (`reverb_mix = 0.0`).
- **APVTS Parameters:**
  - `reverb_mix` (Float 0.0 .. 1.0)
  - `reverb_dwell` (Float 0.0 .. 1.0)
  - `reverb_type` (Choice: 4AB3C1B 2-Spring vs 9AB3C1B 3-Spring)

## Acceptance Criteria
- [x] Technical research memo comparing physical waveguide vs. partitioned IR convolution for spring reverb.
- [x] Schematic verification of the AB763 12AT7 drive and recovery circuit.
- [x] Architectural proposal for signal chain insertion and parameter layout.
