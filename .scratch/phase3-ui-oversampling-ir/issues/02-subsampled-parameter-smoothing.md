# 02: Sub-Sampled Parameter Smoothing (16-Sample Interval)

**What to build:** Smooth parameter automation across all continuous gain, tone stack, presence, sag, and master controls with WDF component impedances and scattering matrices updated on a sub-sampled schedule of once every 16 samples (~0.33 ms @ 48 kHz), eliminating zipper noise while maintaining low CPU usage.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] Rapid continuous knob movements and DAW automation curves produce smooth audio transitions with zero zipper noise or clicking artifacts.
- [ ] WDF node port resistances and matrix calculations execute strictly once every 16 samples.
- [ ] Automated regression tests verify zero audio dropouts, denormals, or NaN spikes during fast modulation.
