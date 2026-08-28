# 03: Denormal Immunity & Audio Thread Allocation Safety

**What to build:** Test harness ensuring complete immunity against floating-point denormal stalls (`ScopedNoDenormals` validation) during prolonged silence or decaying reverberant convolution tails, and strict zero-allocation assertion verification on the audio callback thread.

**Blocked by:** 02 (Real-Time CPU Load Profiling & Throughput Benchmarking)

**Status:** ready-for-agent

- [ ] Verify zero CPU performance regression when processing prolonged blocks of pure digital silence and decaying sub-threshold noise ($10^{-20}$).
- [ ] Ensure JUCE `juce::ScopedNoDenormals` active throughout `processBlock` and sub-modules.
- [ ] Confirm no dynamic memory allocation occurs in `processBlock` for any rig configuration.
