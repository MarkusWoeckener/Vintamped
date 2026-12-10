# ADR 0005: Physical Spring Reverb Modeling & Hybrid Architecture for Tube Amplifiers

* **Status:** Accepted (implemented in v0.9.4/v0.9.5); superseded for the Blackface '65 by #32
* **Date:** 2026-09-06 (updated 2026-09-20)
* **Related:** issues #21, #63, #64 (old local tracker)

## Context
The built-in spring reverb is a large part of the sound of classic tube amps, above all the
AB763 "blackface" circuit (after the Fender Deluxe Reverb, Twin Reverb and Super Reverb
schematics). The physics of this section is strongly nonlinear and electromechanically
coupled:
1. **12AT7 tube driver and reverb transformer:**
   - Signal taken after the second preamp tube (V2B), after the tone stack.
   - Both triodes of a 12AT7 (ECC81) in parallel with a shared cathode
     ($R_k \approx 2.2\,\text{k}\Omega \parallel 25\,\mu\text{F}$) and joined plates.
   - Small audio transformer (original part 022921 / 125A20B, roughly 22.8 k$\Omega$ primary
     to 8 $\Omega$ secondary).
   - Hard picking drives the driver into triode saturation; the transformer core saturates in
     the bass range ($< 150\,\text{Hz}$).
2. **Electromechanical springs (Accutronics type 4 / 4AB3C1B):**
   - Two counter-wound helical springs of different length / resonance.
   - Dispersive wave propagation: high frequencies travel at a different phase velocity than
     low ones, which creates the typical "chirp / boing / drip" on transients.
   - Decay time 2.75 to 4.0 s.
3. **12AX7 recovery stage and 3.3M/10pF dry/wet summing:**
   - The pickup coil (2250 $\Omega$) feeds V4A (12AX7 recovery amplifier).
   - Level through a 100k reverb pot, 470k decoupling resistor.
   - Summing with the dry path through a $3.3\,\text{M}\Omega$ resistor bridged by a
     $10\,\text{pF}$ peaking capacitor.

### Original design goals
- Reproduce the response (chirp, dwell compression, frequency response) convincingly.
- Zero latency in the signal path.
- Stay within the CPU budget at a 48 kHz core rate.

## Decisions

### 1. Model comparison: dispersive FDN waveguide vs. partitioned convolution

| Criterion | A: dispersive waveguide / FDN | B: plain uniform IR convolver | C: hybrid WDF driver + multi-stage convolver (chosen) |
|---|---|---|---|
| **Fidelity ("drip/boing")** | good, but tends to sound metallic ("ringiness") | high quality for linear decay | high quality + dynamic tube saturation |
| **Nonlinear tube saturation** | no (would need a separate stage) | no (purely linear) | yes (12AT7 WDF stage + transformer) |
| **Real-time CPU (48 kHz)** | very low (~0.25 %) | high (~2.1 % at 144k samples / 64 block) | low (~0.45 % with 3-stage partitioning) |
| **Latency** | 0 samples | 0 samples | 0 samples |
| **Memory** | minimal (< 50 KB) | moderate (~1.2 MB) | moderate (~1.2 MB) |
| **Code reuse** | new FDN classes | `PartitionedConvolver.h` (exists) | `PartitionedConvolver.h` + preamp WDF |

**Decision:** approach C (hybrid architecture):
1. **Input stage (WDF):** 12AT7 WDF driver stage with separate DC operating point
   ($R_{dc} = 1500\,\Omega$, $V_{p0} \approx 402\,\text{V}$) and dynamic AC load line
   ($R_{ac} = 22.8\,\text{k}\Omega$), plus transformer DC saturation and HF roll-off
   ($6.5\,\text{kHz}$).
2. **Spring core (DSP):** zero-latency non-uniform / multi-stage partitioned convolution of
   calibrated 4AB3C1B / 9AB3C1B type impulse responses.
3. **Summing stage (analog filter):** $3.3\,\text{M}\Omega \parallel 10\,\text{pF}$ RC network
   for the original treble peaking.

### 2. Placement in RigManager
- The spring reverb sits between preamp and power amp.
- Defaults: on for the Blackface '65 (`reverb_mix = 0.25`, `reverb_dwell = 0.50`), off
  (`reverb_mix = 0.0`) for the other amps.
- At `reverb_mix == 0.0f` the convolution branch is skipped entirely.

### 3. Parameter layout (APVTS & UI)
- `reverb_mix` (float, 0.0 .. 1.0): the 100k reverb pot (wet level at V4A).
- `reverb_dwell` (float, 0.0 .. 1.0, default 0.50): driver level into the 12AT7/spring
  combination (software extension, modelled on the dwell control of stand-alone tube reverb
  units).
- `reverb_type` (choice: type 4AB3C1B (2 springs), type 9AB3C1B (3 springs)).

## Documented model limits & circuit differences (audit v0.9.5)

The hybrid architecture is a pragmatic real-time approximation, not a complete
component-level simulation of the AB763 reverb system:
1. **Driver cathode network:** code $R_k = 1.1\,\text{k}\Omega \parallel C_k = 44\,\mu\text{F}$;
   schematic: shared $2.2\,\text{k}\Omega$ with $25\,\mu\text{F}$ for both cathodes.
2. **Grid circuit and dwell:** code has a $1\,\text{M}\Omega$ series grid resistor and a dwell
   pot after a fixed 500 pF coupling capacitor; the schematic has a fixed $1\,\text{M}\Omega$
   grid leak to ground, no series grid resistor and no dwell pot.
3. **Output coupling and transformer:** code cascades sub-networks with a $100\,\text{nF}$ DC
   block; the real primary sits directly between $V_b$ and the plate.
4. **Mixer and recovery triode V4b:** not a discrete tube stage in this model, but filtering
   and level scaling in RigManager.

## Consequences

### Pros
1. Convincing sound: the convolution core reproduces dispersion and mechanical damping
   without FDN resonances.
2. Tube dynamics: the nonlinear WDF 12AT7 models the driver's attack and compression.
3. High reuse of the AVX2 `PartitionedConvolver` and the WDF triode model.
4. Stable CPU load within budget at 48 kHz.

### Cons and risks
1. About 1.2 MB of impulse-response data for 3.0 s at 48 kHz.
2. No physical transducer feedback or continuous mechanical spring dynamics.

## Note (current state)
For the Blackface '65 this hybrid path is superseded by the original circuit (#32, PR #36):
V3 12AT7 with TR4 into the 8 ohm coil of a 4AB3C1B type tank, a dispersive two-spring
waveguide model calibrated to data-sheet values, recovery V4a, the original REVERB pot and
the reverb footswitch, all inside the coupled preamp network. Details:
`docs/ab763-component-map.md`. The hybrid reverb stays available for the other amps.
