# Architecture

How the signal chain, the processing rates, the parameters and the UI are organised. The
models themselves are described in [models.md](models.md); the domain vocabulary is in
[CONTEXT.md](../CONTEXT.md).

## Signal chain

```
guitar in -> pedals (up to 4) -> preamp + tone stack -> phase inverter -> output stage + transformer + supply
                                                                     |  ^
                                                    (drive voltage)  v  | (back-EMF)
line out  <- level match + OUTPUT <- cabinet convolver <- cone breakup <- speaker
```

`RigManager` (`src/dsp/circuits/RigManager.h`) owns all stages. Every amp has a fixed preamp and
power-amp path; pedals and cabinet are chosen independently. The speaker's back-EMF feeds back
into the output stage and its negative-feedback loop.

### Three plugins

The same sources build three plugins (`VINTAMPED_EDITION`, `src/plugin/Edition.h`):

| Plugin | Contents | VST3 / standalone |
|---|---|---|
| Vintamped | pedals, amp, reverb, cabinet | `Vintamped.vst3`, `Vintamped.exe` |
| Vintamped Pedals | the pedals | `Vintamped Pedals.vst3`, `Vintamped Pedals.exe` |
| Vintamped Amp | amp, its reverb, cabinet, LEVEL MATCH, OUTPUT | `Vintamped Amp.vst3`, `Vintamped Amp.exe` |

With the two separate plugins other effects can sit between pedal and amp. Each plugin has
only its own controls, with the same parameter IDs, ranges and defaults as Vintamped, and
the same per-pedal / per-amp memory. Their saved states carry their own root tag
(`VintampedPedals`, `VintampedAmp`), so a state is never applied to another plugin type.
Both use the same pedal chain, `PedalChain` (`src/dsp/circuits/PedalChain.h`): `RigManager` in
Vintamped, `PedalRig` (`src/dsp/circuits/PedalRig.h`) in the pedal plugin.

### Pedal chain

`PedalChain` holds four slots, each a `PedalBoard` with all pedal circuits of which one is
selected, and the signal order of the slots.

- **Coupling:** every pedal drives the input of the next active one, the last pedal the amp's
  input network. Pedals whose input loads or depends on the source are solved with the network
  before them; see [models.md](models.md#pedal-to-pedal-coupling).
- **Off or empty:** a slot that is off or empty is skipped and costs nothing. The buffered
  bypass of the originals that have one stays in the signal path as source for the next pedal.
- **Switching:** a change of pedal, footswitch or order leaves a step in the signal; its offset
  decays with 2 ms (`SwitchDeclick`), so the output has no step.
- **Parameters:** slot 1 uses the IDs `pedal_type`, `pedal_drive` and so on, slots 2 to 4 repeat
  them as `pedal2_type`, `pedal2_drive`. `pedal_order` is one of the 24 orders ("1-2-3-4" to
  "4-3-2-1"). Moving a pedal changes only `pedal_order`, so automation stays with its pedal. A
  state without these parameters loads into slot 1 with the other slots empty.

Interface between Vintamped Pedals and Vintamped Amp:

- **Level:** 1.0 full scale is 0.35 V at the pedal input, between the plugins and at the amp
  input, as in Vintamped. The pedal plugin writes unclipped floating point: a fuzz or boost
  can exceed 0 dBFS between the plugins, and effects in between must pass that level through
  for the amp to see the pedal's real output voltage.
- **Pedal load:** in Vintamped the pedal drives the input network of the selected amp and
  jack. The pedal plugin cannot know the amp, so it drives a fixed reference input: 1 MΩ to
  ground, without grid stopper or input capacitance (the amp plugin adds its own behind its
  jack). Pedals that model their load (`PedalBoard::loadsItsOutput`) use this load; for the
  others the plugin applies the divider of their output resistance into 1 MΩ.
- **Amp source:** the amp plugin sees a passive guitar (6.5 kΩ) at its jack, as Vintamped
  does without a pedal, also when a pedal plugin feeds it.
- **Pedal off or "None":** the pedal plugin passes its input through unchanged, delayed by
  its reported latency.
- **Gate:** the output gate of the amp plugin follows the amp plugin's input, that is the
  pedal output when a pedal plugin feeds it; in Vintamped it follows the guitar.
- **Oversampling:** each plugin oversamples its own part (pedal plugin latency 3 samples at
  44.1/48 kHz, 2 at 88.2/96 kHz). The signal between the plugins is band-limited to the host
  rate, and the pedal's output passes one more resampler pair than in Vintamped.

Consequences: Vintamped Amp alone is bit-identical to Vintamped with no pedal. Pedal plugin
into amp plugin matches Vintamped closely on the amps' first input (the reference load);
on other input jacks (for example Input 2, 136 kΩ) the pedal does not see the amp's real
input. `split_plugins_tests` measures both.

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

Cabinet responses are simulated IRs at 48 kHz, resampled to the host rate in `prepare`
([simulated-cabinets.md](simulated-cabinets.md)), and run through `PartitionedConvolver`: a direct time-domain FIR head partition of 64 samples
(0 samples latency) followed by overlap-save FFT partitions (AVX2/FMA).

## Reverb

The reverb combos have their original spring reverb inside the amp circuit, before the power
amp: the Blackface '65 Reverb (AB763: V3 12AT7 driver with TR4 into a type 4AB3C1B tank, one
dispersive waveguide per spring, recovery stage V4a, REVERB pot and footswitch; details:
[ab763-component-map.md](ab763-component-map.md)), the Blackface '65 1x10 and 2x12 (paralleled
12AT7 driver, reverb transformer, 4AB3C1B tank, recovery triode) and the Solid State '85 1x10
(bridged op-amp driver and recovery stage). The tank runs at 48 kHz at most.

The other amps have no reverb in their original circuits: they show no reverb control and
ignore the shared parameter `reverb_mix`.

## Parameters and state

The APVTS uses flat parameter IDs (listed in `CONTEXT.md`) so hosts can automate every control
without nesting. IDs are stored in host projects and are never renamed. Choice parameters are
stored as indices, so their labels can change without breaking projects.

Per-model settings (`src/plugin/ModelMemory.h`): the last settings of each amp and of each
pedal in each slot are kept as a child of the plugin state. The host parameters are shared by the models; on an amp or pedal
switch
the message thread loads the stored or factory values of the incoming model. Until then
`processBlock` uses lock-free target tables, so an automated switch renders like a menu
switch.

## User interface

One view: pedals, amp front panel, cabinet and output (Vintamped Pedals: the pedals only, in a
narrower window; Vintamped Amp: amp, cabinet and output). Each amp panel shows only the controls of
its original circuit (plus the variant switch where the original existed in several versions).
The strip above the pedal (`src/plugin/PedalChainStrip.h`) shows the four slots in signal order:
click a tile to show its controls, click its lamp to switch it, drag it to move the pedal.
Everything is drawn as vectors with `juce::Graphics` (`juce::Path`, gradients): no bitmaps,
sharp at every display scaling, in the plugin's own neutral look without manufacturer logos.
