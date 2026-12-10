# ADR 0001: Global Block Oversampling & Sub-Sampled Parameter Smoothing

* **Status:** Accepted; decision 3 superseded (see note)
* **Date:** 2026-08-28

## Context
Tube and diode nonlinearities in wave digital filters produce strong harmonic content that
aliases audibly at typical sample rates (44.1 kHz / 48 kHz). Changing WDF potentiometer
values on every sample is also expensive, because port resistances ($R_0$) and scattering
matrices have to be recomputed each time.

## Decisions
1. **Global block oversampling (4x):**
   * The whole amp chain (input to power amp) is processed as one block with 4x oversampling.
   * Linear stages and the speaker/convolution stay at the native rate (1x) to save CPU.
2. **Sub-sampled parameter smoothing:**
   * Parameter values are interpolated with `juce::SmoothedValue<float>`.
   * The expensive update of WDF port resistances and adaptor coefficients is sub-sampled
     (every 16 samples).
3. **Embedded reference IRs with a custom loader:**
   * Reference IRs for the rigs are embedded in the plugin as binary data, so the plugin works
     out of the box without external files. A custom IR loader loads the user's own WAV files.

## Consequences
* **Pros:**
  * Much less aliasing at small SIMD/cache overhead.
  * Click-free parameter changes at a constant low CPU load.
  * The plugin is ready to play without missing asset files.
* **Cons:**
  * Small filter latency from the oversampling polyphase filters.

## Notes (current state)
* Since PR #35 the amp core runs with 2x oversampling at 88.2/96 kHz, so it runs at
  176.4/192 kHz at every supported rate. Latency: 3.44 samples at 4x, 2.29 samples at 2x.
* Decision 3 is superseded: the factory cabinets are no longer embedded IRs but proxies
  generated at runtime from published speaker curves (issue #19, PR #33).
