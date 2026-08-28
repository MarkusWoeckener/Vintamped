Status: ready-for-agent

# Specification: Phase 3 - JUCE 8 UI, APVTS Parameter Smoothing, Minimum-Phase Oversampling & Embedded Stereo IR Convolver

## Problem Statement
The high-gain tube stages and diode-clipping circuits in the Wave Digital Filter (WDF) engine generate rich harmonic overtones that produce audible aliasing artifacts when processed at standard sample rates (44.1 kHz / 48 kHz). Furthermore, rapid potentiometer adjustments in the UI cause audible clicking/zipper noise when WDF scattering matrices are recalculated on every audio sample. Additionally, the plugin currently depends on local external files for cabinet impulse responses, preventing standalone portability, and lacks automatic parameter preset adaptation when changing amplifier rigs.

## Solution
Implement a high-performance 4x Global Block Oversampling engine with Minimum-Phase IIR Halfband filtering (< 0.2 ms latency) surrounding the non-linear amplifier chain. Introduce sub-sampled parameter smoothing (every 16 samples) for all tone stack, gain, and master controls to ensure artifact-free automation without CPU spikes. Embed the 5 core reference cabinet impulse responses directly into the plugin binary with mono-to-stereo spatial convolution. Provide a single-view, pure vector GUI with automated sweet-spot preset loading upon rig selection.

## User Stories

1. As a guitarist playing live through an audio interface, I want the non-linear amplifier stages to be oversampled at 4x with minimum phase filtering, so that I get authentic tube distortion without aliasing artifacts and with imperceptible latency (< 0.2 ms).
2. As a music producer automating amplifier gain in a DAW, I want potentiometer values to be smoothly interpolated with sub-sampled WDF matrix updates, so that rapid automation sweeps do not introduce zipper noise or audio dropouts.
3. As a plugin user loading the VST3/AU instrument in any DAW or host, I want all factory speaker cabinet impulse responses embedded in the binary, so that the plugin works immediately out-of-the-box without missing asset dialogs or external directory dependencies.
4. As a studio engineer mixing a guitar track, I want mono guitar inputs to be rendered through stereo cabinet impulse responses, so that I get a realistic acoustic space and stereo depth.
5. As a guitarist switching from a Tweed amp to a JCM800 high-gain rig, I want the tone stack, gain controls, and speaker cabinet selection to automatically load authentic sweet-spot default settings, so that I immediately get a production-ready tone.
6. As a power user wanting custom tone sculpting, I want a custom rig mode where I can independently combine any pedal, tube preamp, poweramp, and cabinet model, so that I can create hybrid amplifier configurations.
7. As a guitarist playing on a laptop with battery power, I want the option to toggle oversampling on/off, so that I can conserve CPU resources when tracking rough demos.
8. As a user operating on high-resolution 4K and Retina screens, I want the entire user interface to be rendered with pure vector graphics, so that all knobs, labels, and chassis graphics remain crisp at any scaling factor.
9. As a DAW user recalling complex project sessions, I want all plugin parameters and states to be saved and restored via APVTS XML state chunks, so that my exact rig configuration is restored seamlessly upon reopening the DAW project.
10. As a live performer using MIDI control surfaces, I want all parameters mapped to standard continuous normalized ranges, so that external hardware controllers can modulate amp drive, tone, and volume in real-time.

## Implementation Decisions

### Signal Chain & Oversampling Engine
- The entire non-linear amplifier chain (stompbox, multi-stage tube preamps, cathode followers, tone stack, and push-pull poweramps) is processed inside a 4x oversampling block.
- Oversampling utilizes multi-stage IIR Halfband Minimum-Phase filters (Direct Form II Transposed structure) to maintain total latency under 8 samples (< 0.2 ms @ 48 kHz).
- Linear stage processing, Klippel speaker physical mechanics, and partitioned convolution run at native sample rate (1x) to keep total CPU load under 3%.

### Parameter Smoothing & WDF Port Updates
- All continuous parameters (Drive, Tone, Level, Gain, Bass, Mid, Treble, Presence, Sag, Master) are smoothed via exponential/linear parameter smoothers.
- WDF component port resistances ($R_0$) and tree scattering matrices are updated on a sub-sampled schedule of once every 16 samples (~0.33 ms @ 48 kHz), eliminating zipper noise while minimizing matrix inversion overhead.

### Channel Routing & Convolution
- Audio input is received as mono or stereo; if mono, the signal is routed through a single WDF amplifier core.
- The output of the poweramp feeds a stereo partitioned FFT convolver applying discrete left/right cabinet impulse responses for authentic room and microphone placement acoustics.
- Five factory cabinet models (Greenback 4x12, Tweed 4x10, Deluxe 1x12, Vintage 30 4x12, Blue Alnico 2x12) are embedded as compiled binary memory blocks.

### User Interface & APVTS
- The UI follows a Single-View Rack layout divided into three sections: Rig & Topology Selection, Tube Preamp & Tone Stack, and Poweramp / Cabinet / Master.
- All controls, rotary knobs, sliders, and chassis borders are rendered dynamically via vector drawing primitives (paths, linear and radial gradients) with zero external image dependencies.
- A flat APVTS parameter layout is maintained with unique identifiers: `rig_preset`, `pedal_type`, `preamp_type`, `poweramp_type`, `pedal_drive`, `pedal_tone`, `pedal_level`, `gain`, `bass`, `middle`, `treble`, `presence`, `sag_amount`, `master`, `cab_bypass`, `cab_type`, `oversampling_enabled`.

## Testing Decisions

- **Good Test Criteria:** Tests must verify observable audio characteristics (THD, harmonic distribution, frequency response curves, parameter smoothness without step-discontinuities, and zero-latency buffer integrity) rather than private internal implementation details.
- **Modules Tested:**
  - `AudioProcessor` oversampling block: Verify aliasing attenuation (> 60 dB suppression of mirror frequencies above Nyquist) and latency compensation.
  - Parameter Smoothing: Verify continuous ramp response over 16-sample blocks with zero audio glitches.
  - Preset Synchronization: Verify state updates upon rig preset selection across APVTS.
  - Convolver & Embedded IRs: Verify impulse response validity, stereo correlation, and uniform partition execution.
- **Prior Art:** `tests/test_vst_signal_flow.cpp`, `tests/test_rigs.cpp`, and `tests/test_convolver.cpp`.

## Out of Scope
- Dynamic user-authored schematic layout editor (schematics remain fixed WDF topologies).
- Neural network black-box models (pure physical WDF simulation only).
- Multi-microphone 3D visual room simulator.

## Further Notes
- Compliant with ADR 0001, ADR 0002, and ADR 0003.
- Ready for breakdown into tracer-bullet implementation issues via `/to-tickets`.
