# 01: Multi-Sample-Rate & Low-Latency Buffer Stress Testing

**What to build:** Test harness executing end-to-end DSP streaming across 44.1 kHz, 48 kHz, 88.2 kHz, 96 kHz, and 192 kHz with buffer sizes ranging from 32 to 1024 samples. Ensure filter coefficients, oversampling delay lines, and convolution partitions adapt seamlessly without audio glitches, clicks, or NaN/Inf explosions.

**Blocked by:** none

**Status:** resolved

- [x] All 5 factory rigs process cleanly at 44.1, 48, 88.2, 96, and 192 kHz.
- [x] Low-latency buffer sizes (32, 64, 128) execute with zero sample truncation or buffer underrun errors.
- [x] Dynamic sample-rate change during runtime re-initializes WDF circuit time constants accurately.
- [x] No NaN, Inf, or subnormal values produced during buffer size modulation.
