# 03: Embedded Reference IRs & Stereo Partitioned Convolution

**What to build:** Embedded compiled binary memory storage for all 5 factory cabinet impulse responses (Greenback 4x12, Tweed 4x10, Deluxe 1x12, Vintage 30 4x12, Blue Alnico 2x12) combined with Mono-in to Stereo-out zero-latency partitioned FFT convolution providing realistic spatial depth without external file dependencies.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] All 5 factory cabinet IRs load and process out-of-the-box without requiring external disk paths.
- [ ] Mono poweramp output is processed into a stereo spatial soundstage via partitioned FFT convolution.
- [ ] Cabinet bypass toggle passes raw amplifier output cleanly to stereo channels.
