# 01: Code Review Remediations (Standards & Spec Alignment)

**What to build:** Remediate all critical findings from the code review: eliminate potential heap allocations in `Oversampler4x`, make `EmbeddedCabinetIRs` thread-safe, centralize preset configurations in `RigEnums.h`, fix DAW automation preset synchronization, and update host latency notification on dynamic oversampling toggle.

**Blocked by:** none

**Status:** resolved

- [x] Eliminate `std::vector::resize` in RT audio path of `Oversampler4x.h`; allocate maximum buffer sizes in `prepare()`.
- [x] Thread-safe embedded IR generation in `EmbeddedCabinetIRs.h` with zero static mutable shared state (`thread_local`).
- [x] Centralize preset sweet-spot definitions in `RigEnums.h` (`PresetConfig` struct & `getPresetConfig` helper as single source of truth).
- [x] DRY helper `applyParamsToRig` in `PluginProcessor.cpp` eliminating duplicated setter cascades.
- [x] Automatic preset sweet-spot synchronization on DAW automation parameter changes in `PluginProcessor`.
- [x] Dynamic host latency notification (`setLatencySamples`) on oversampling toggle.
