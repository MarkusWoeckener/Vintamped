# Architecture

How the signal chain, the processing rates, the parameters and the UI are organised. The
models themselves are described in [models.md](models.md); the domain vocabulary is in
[CONTEXT.md](../CONTEXT.md).

## Signal chain

```
guitar in -> pedal -> preamp + tone stack -> phase inverter -> output stage + transformer + supply
                                                                     |  ^
                                                    (drive voltage)  v  | (back-EMF)
line out  <- reverb (Blackface '65: inside the preamp) <- cabinet convolver <- cone breakup <- speaker
```

`RigManager` (`src/dsp/circuits/RigManager.h`) owns all stages. Every amp has a fixed preamp and
power-amp path; pedal and cabinet are chosen independently. The speaker's back-EMF feeds back
into the output stage and its negative-feedback loop.

### Mono in, stereo out

The amp DSP runs once, in mono: the guitar input is the left channel, or L+R if the channels
differ. The output is written to both channels.

## Processing rates

### Oversampling

The nonlinear chain from the pedal to the output stage runs at 176.4/192 kHz: 4x oversampling
at 44.1/48 kHz, 2x at 88.2/96 kHz. Up- and down-sampling use minimum-phase IIR half-band
filters (direct form II transposed) for low latency: 3.44 samples at 4x, 2.29 samples at 2x.
The 4x decimator has > 70 dB stop-band attenuation from 30 kHz. The speaker and the cabinet
convolution run at the host rate.

### Parameter smoothing

Control values are smoothed with `juce::SmoothedValue<float>`. WDF port resistances and adaptor
coefficients, which are expensive to recompute, are updated every 16 samples (~0.33 ms at
48 kHz).

### Zero-latency partitioned convolution

Cabinet responses are generated at the host rate in `prepare` (see models.md, Cabinets) and
run through `PartitionedConvolver`: a direct time-domain FIR head partition of 64 samples
(0 samples latency) followed by overlap-save FFT partitions (AVX2/FMA).

## Reverb

The Blackface '65 has the original AB763 spring reverb inside its coupled preamp network: V3
12AT7 driver with TR4 into a type 4AB3C1B tank (one dispersive waveguide per spring), recovery
stage V4a, REVERB pot and reverb footswitch. The tank runs at 48 kHz at most. Details:
[ab763-component-map.md](ab763-component-map.md).

The other amps show no reverb control. For them the shared parameter `reverb_mix` drives a
convolution with an embedded studio spring-reverb impulse response (`EmbeddedReverbIRs`,
resampled to the host rate) after the cabinet; at `reverb_mix` 0 the branch is skipped.

## Parameters and state

The APVTS uses flat parameter IDs (listed in `CONTEXT.md`) so hosts can automate every control
without nesting. IDs are stored in host projects and are never renamed. Choice parameters are
stored as indices, so their labels can change without breaking projects.

Per-model settings (`src/plugin/ModelMemory.h`): the last settings of each amp and each pedal are
kept as a child of the plugin state. The host parameters are shared; on an amp or pedal switch
the message thread loads the stored or factory values of the incoming model. Until then
`processBlock` uses lock-free target tables, so an automated switch renders like a menu
switch.

## User interface

One view: pedal, amp front panel, cabinet and output. Each amp panel shows only the controls of
its original circuit (plus the variant switch where the original existed in several versions).
Everything is drawn as vectors with `juce::Graphics` (`juce::Path`, gradients): no bitmaps,
sharp at every display scaling, in the plugin's own neutral look without manufacturer logos.
