# ADR 0002: Minimum-Phase Oversampling, 16-Sample Sub-Sampling & Single-View UI

* **Status:** Accepted; decisions 3 and 4 superseded (see note)
* **Date:** 2026-08-28

## Context
Guitarists are very sensitive to latency above 1.5-2 ms in the signal path. Linear-phase
oversampling filters add 32-64 samples of group delay. DAW automation also needs a clear,
flat parameter scheme without nested structures.

## Decisions
1. **Minimum-phase IIR half-band oversampling:**
   * 4x oversampling with IIR half-band filters (direct form II transposed) for minimum
     latency (< 0.2 ms) and the best real-time playing feel.
2. **16-sample sub-sampling interval:**
   * The smoothing interval for WDF port resistances and adaptor scattering matrices is fixed
     at 16 samples (~0.33 ms at 48 kHz).
3. **Single-view rack/amp interface:**
   * Front-panel style controls: rig selector, input/gain, 3-band tone stack, presence,
     master, cabinet/IR selector and oversampling toggle.
4. **Flat APVTS parameter IDs.**

## Consequences
* **Pros:**
  * Direct attack response without noticeable latency.
  * Full DAW automation compatibility without nesting.
  * Simple UI without tabs.

## Notes (current state)
* Since PR #23 the 4x decimator is a proper half-band low-pass (> 70 dB stop-band
  attenuation from 30 kHz); reported latency 3.44 samples.
* Decision 3: each amp now shows only the controls of its original circuit (no generic
  presence/master where the original has none, issue #39 / PR #40).
* Decision 4: the parameter IDs in use are listed in `CONTEXT.md`. IDs are never renamed,
  because hosts store them in projects.
