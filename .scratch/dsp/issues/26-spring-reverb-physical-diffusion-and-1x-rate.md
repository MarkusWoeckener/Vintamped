Status: closed
Type: bug
Priority: high
Blocked by: none

# Issue 26: Calibrate Spring Reverb with Dense Physical Diffusion and Rate Decoupling

## Problem
1. When running inside the oversampled amplifier chain (192 kHz), `SpringTankConvolver`'s fixed 32,768 buffer yielded only 170 ms of IR duration instead of a multi-second spring tail, sounding like a short slap-back echo.
2. The synthetic IR in `SpringTankConvolver.h` used 48 static sinusoidal modes, acting as a resonant comb filter / flanger / chorus instead of an authentic diffuse acoustic spring decay.
3. Lack of dense stochastic/diffuse wave scattering left individual chirps isolated and dry.

## Proposed Changes
1. Decouple `SpringTankConvolver` from oversampling: operate tank convolution at base rate (~48 kHz) via linear decimation/interpolation in `SpringReverb`, or dimension IR for authentic decay time (>= 1.5s).
2. Replace static sinusoidal modes with a physically authentic dense scattering diffusion field with frequency-dependent decay and transducer bandpass filtering.
3. Preserve authentic dispersion chirp ("drip/boing") on early reflections without comb-filter artifacts.
4. Verify via `reverb_tests`, `rigs_tests`, `cpu_throughput_tests`, rebuild and deploy.

## Acceptance Criteria
- [x] Convolver reproduces full authentic spring decay (> 1.36 s tail at base rate).
- [x] No flanger/chorus/comb-filtering artifacts (smooth diffuse reverb tail).
- [x] Authentic spring "drip" transient response on pick attack.
- [x] All unit tests pass and plugin deployed.
