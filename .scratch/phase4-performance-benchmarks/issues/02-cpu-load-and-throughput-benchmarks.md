# 02: Real-Time CPU Load Profiling & Per-Rig Throughput Benchmarking

**What to build:** Quantitative microbenchmark suite measuring processing throughput in Megasamples/sec (MS/s) and Real-Time Speedup Factors across all 5 factory rigs in both standard (1x) and 4x Oversampling modes. Verify worst-case throughput exceeds real-time audio deadlines by at least 25x.

**Blocked by:** 01 (Multi-Sample-Rate & Buffer Stress Testing)

**Status:** resolved

- [x] Measure and log MS/s and real-time factor for Bluesbreaker, Tweed, Blackface, JCM800, and AC30.
- [x] Measure worst-case full modular chain load (Pedal + Preamp + Poweramp + Klippel + Stereo Convolver + 4x Oversampling).
- [x] Verify execution time per 128-sample block satisfies `< 15%` CPU core load (407 us / 2666 us budget).
- [x] Generate structured markdown benchmark table for release documentation.
