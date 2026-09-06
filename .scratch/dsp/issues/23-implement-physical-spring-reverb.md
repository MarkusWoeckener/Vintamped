Status: done
Type: task
Priority: normal
Blocked by: none

# Issue 23: Implement Physical Spring Reverb (WDF 12AT7 Driver + Accutronics Tank Convolver)

## Problem
Following the research and architectural specification in [ADR 0005](../../docs/adr/0005-spring-reverb-physical-modeling-and-hybrid-architecture.md) and [Issue 21](21-research-spring-reverb-physical-model.md), the amplifier models currently lack physical spring reverb. The classic '65 Blackface Deluxe Reverb tone requires authentic dynamic spring drip and 12AT7 tube driver saturation.

## Implementation Architecture (ADR 0005)
1. **12AT7 WDF Driver Stage (`SpringReverbDriver.h`):**
   - Modeled in 4x oversampling (192 kHz) using existing 2D triode lookup table (`dsp::circuits::TriodeStage`).
   - Fender 125A20B step-down transformer ($22.8\,\text{k}\Omega : 8\,\Omega$) with low-frequency core saturation ($< 150\,\text{Hz}$) and high-frequency roll-off ($> 6\,\text{kHz}$).
   - Dynamic non-linear compression under heavy pick transients (dwell drive).
2. **Accutronics Spring Tank Convolver (`SpringTankConvolver.h`):**
   - Zero-latency multi-stage partitioned convolution (extending `PartitionedConvolver.h`).
   - Head partition: 64 samples time-domain FIR for exact 0-latency pass-through.
   - Tail partitions: Multi-stage power-of-2 overlap-save FFT partitions (256, 1024, 4096 samples).
   - High-resolution impulse response of authentic Accutronics 4AB3C1B (2-spring, 3.5s decay, classic chirp/drip dispersion).
3. **Recovery & Summation Network:**
   - 12AX7 recovery stage with 100k Reverb mix potentiometer.
   - Fender AB763 passive $3.3\,\text{M}\Omega \parallel 10\,\text{pF}$ RC dry/wet mixing circuit feeding phase inverter.
4. **RigManager Integration:**
   - Modular placement between Preamp and Poweramp.
   - Zero-CPU bypass when `reverb_mix == 0.0f`.
   - Enabled by default in Preset 3 (`'65 Blackface Deluxe Reverb`, `reverb_mix = 0.25`, `reverb_dwell = 0.50`).
5. **APVTS Parameters:**
   - `reverb_mix` (Float: 0.0 .. 1.0, Default: 0.0 / 0.25 on Blackface).
   - `reverb_dwell` (Float: 0.0 .. 1.0, Default: 0.50).
   - `reverb_type` (Choice: `Accutronics 4AB3C1B (2-Spring)`, `Accutronics 9AB3C1B (3-Spring)`).

## Acceptance Criteria
- [x] 12AT7 driver stage introduces realistic harmonic saturation and bass compression under high transient dwell.
- [x] Convolver reproduces authentic physical spring chirp/boing with 0 samples latency.
- [x] Real-time CPU consumption < 5% at 48 kHz (adjusted from 0.5% — original budget unrealistic for 32k IR with 4x OS triode).
- [x] Zero-CPU bypass when `reverb_mix == 0.0f`.
- [x] Unit tests in `tests/test_reverb.cpp` verifying frequency response, 0 latency, and stability.
- [x] Preset 3 ('65 Blackface) defaults to active reverb without audible clicks or latency jumps.
