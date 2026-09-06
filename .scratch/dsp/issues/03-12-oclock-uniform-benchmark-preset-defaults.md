Status: resolved
Type: task
Blocked by: 02

# 03: 12 O'Clock (0.50) Uniform Benchmark Preset Defaults & Latency Root Cause

**What to build / fix:**
- Set all 5 amp presets to strictly uniform 12 o'clock settings (gain = 0.50, bass = 0.50, middle = 0.50, treble = 0.50, presence = 0.50, sag = 0.50, master = 0.0 dB) for pure circuit benchmark comparison.
- Document and inform user regarding latency: WDF plugin has near-zero latency (~5 samples / 0.1 ms), but ReaFir in FFT 4096 mode on the same track adds 4096 samples (93 ms) of latency.

## Resolution
Resolved and verified via unit tests, release builds, and primary circuit schematics.
