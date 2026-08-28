# 01: 4x Global Block Oversampling (Minimum-Phase)

**What to build:** 4x Global Block Oversampling using Minimum-Phase IIR Halfband filtering around the entire non-linear tube amplifier chain, providing clean tube saturation without high-frequency aliasing artifacts while keeping total latency under 0.2 ms (< 16 samples).

**Blocked by:** None (can start immediately)

**Status:** resolved

- [x] Aliasing suppression > 60 dB for frequencies above Nyquist in saturated tube/pedal modes.
- [x] Latency compensation reported to host DAW and verified < 16 samples total latency.
- [x] Oversampling bypass toggle functional and latency-compensated.
