# Spec: Phase 4 – Real-Time Performance Benchmarks & Stress Testing

## 1. Overview & Objective
Validate and measure real-time DSP performance, latency compliance, and stability under extreme buffer and sample rate configurations across all 5 factory rigs and the full modular signal path (WDF Tubes + ToneStack + Poweramp + Klippel + Stereo Convolver + 4x Oversampling).

## 2. Requirements & Acceptance Criteria

### 2.1 Multi-Sample-Rate & Low-Latency Buffer Stress Test (Ticket 01)
- Verify flawless processing across 44.1 kHz, 48 kHz, 88.2 kHz, 96 kHz, and 192 kHz.
- Verify stability under ultra-low-latency buffer sizes: 32, 64, 128, 256, 512, 1024 samples.
- Zero dynamic memory allocations (`malloc`/`new`) inside audio processing loops.
- Verify DC / sub-bass stability and immediate recovery from parameter sweeps at high sample rates.

### 2.2 CPU Load Profiling & Real-Time Throughput Benchmarking (Ticket 02)
- Benchmark throughput (MSamples/sec and Real-Time Speedup Factor `X >= 25x`) for all 5 factory rigs in both 1x and 4x Oversampling modes.
- Measure execution time per buffer under worst-case full modular load (FuzzFace -> AC30 TopBoost -> EL34 Push-Pull -> Klippel Speaker -> Stereo IR Convolver).
- Ensure CPU budget per 128-sample block is strictly `< 15%` single-core utilization on modern x86_64 CPUs.

### 2.3 Denormal Immunity & Memory Subsystem Alignment (Ticket 03)
- Verify zero CPU performance degradation (denormal stalls) during input silence, decaying tails, and extreme negative feedback transients.
- Verify SIMD vector alignment and zero cache thrashing in convolution partitioned buffers and FIR polyphase delay lines.

## 3. Tickets
- [ ] 01: Multi-Sample-Rate & Low-Latency Buffer Stress Testing (`01-sample-rates-and-buffer-stress.md`)
- [ ] 02: Real-Time CPU Load Profiling & Per-Rig Throughput Benchmarking (`02-cpu-load-and-throughput-benchmarks.md`)
- [ ] 03: Denormal Immunity & Audio Thread Allocation Safety (`03-denormal-immunity-and-rt-safety.md`)
