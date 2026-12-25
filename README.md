# Vintamped

*Vintage Amp & Pedal Simulation* (VST3 `Vintamped.vst3`, standalone `Vintamped.exe`; pedal and
amp also as separate plugins `Vintamped Pedals` and `Vintamped Amp`)

**Real-time physical circuit simulation of vintage guitar amps, pedals and speakers**  
*C++20 with AVX2/FMA SIMD, zero-latency convolution and a JUCE 7 plugin.*

---

## Contents
1. [Overview](#overview)
2. [Architecture & core technology](#architecture--core-technology)
3. [The amps](#the-amps)
4. [CPU cost](#cpu-cost)
5. [Project structure](#project-structure)
6. [Building & testing](#building--testing)
7. [Audio demo renderer](#audio-demo-renderer)
8. [Original circuits](#original-circuits)
9. [Licence, trademarks & development principles](#licence-trademarks--development-principles)

---

## Overview

Vintamped is a real-time guitar amp and speaker simulation. It models historical tube circuits
and speakers component by component with wave digital filters and nodal (state-space)
solvers, not with statistical black-box neural networks. Each model follows a published
schematic of an original circuit; the sources and every assumption are documented.

### Highlights
- **C++20 audio engine:** real-time safe (`noexcept`, no heap allocation in the audio thread).
- **Wave digital filters (WDF):** nodal K-method solvers for nonlinear circuits with multiport
  adaptors; coupled Newton solvers where stages interact (preamp, phase inverter, output
  stage, supply).
- **C1-continuous triode characteristics:** Koren triodes (12AX7, 12AT7) through the
  exact law from cubic Hermite tables; manufacturer curve sets (GE 12AX7, 12AY7) bicubic
  (Hermite, PCHIP slopes) instead of bilinear; Ia, gm and gp without kinks on the table grid.
- **Power tubes:** EL34, 5881/6L6, 6V6GT, KT66 and EL84 fitted to manufacturer tables; output
  transformers with flux-dependent core saturation.
- **Tube supply dynamics:** GZ34 tube and silicon rectifiers, chokes and filter chains from
  the schematics; sag comes from these components, not from an envelope.
- **Three-stage hybrid speaker:**
  1. Nonlinear electromechanics of the simulated drivers ($Bl(x), K_{ms}(x), L_e(x)$, two-node thermal
     compression, back-EMF).
  2. Modal cone resonance synthesis (cone breakup).
  3. Zero-latency partitioned FFT convolver (head FIR + tail overlap-save FFT with AVX2/FMA)
     with physically simulated cabinet IRs (driver, cone, enclosure, air, three mic positions).
- **Bidirectional coupling:** the speaker back-EMF feeds back into the output stage and its
  negative feedback loop.
- **JUCE 7 APVTS:** VST3 and standalone; settings remembered per amp and per pedal slot; the plugin
  shows version, commit and build time of the loaded build.
- **Pedal chain:** four pedal slots in any order, each with its own pedal, controls and
  footswitch; neighbouring pedals load each other like the originals.
- **Three plugins:** Vintamped (pedals, amp and cabinet in one), and the pedals and the amp as
  separate plugins (Vintamped Pedals, Vintamped Amp) so other effects can go between them
  ([docs/architecture.md](docs/architecture.md#three-plugins)).

---

## Architecture & core technology

```
[Guitar input] ──► [1-4 pedals] ─► [Preamp + tone stack WDF] ──► [Power amp + supply WDF]
                                                                        │ ▲
                                                     (drive voltage)    │ │ (back-EMF feedback)
                                                                        ▼ │
[Audio output] ◄── [Partitioned convolver] ◄── [Cone breakup] ◄── [Nonlinear speaker]
```

### 1. Wave digital filters (WDF)
- **Linear elements:** resistors, capacitors, inductors, ideal transformers, potentiometers
  with the original tapers.
- **Nonlinear elements:** diode pairs (Lambert W / Wright omega iteration), triode stages with
  Miller effect and cathode bypass dynamics, germanium and silicon transistors.
- **Adaptors:** parallel and series three-port adaptors with a reflection-free port for
  modular nesting.

### 2. Oversampling and smoothing
- The amp core runs at 176.4/192 kHz: 4x oversampling at 44.1/48 kHz, 2x at 88.2/96 kHz, with
  minimum-phase IIR half-band filters (latency 3.44 or 2.29 samples).
- Control changes are smoothed; WDF port resistances are updated every 16 samples.

### 3. Zero-latency partitioned convolver
- **Head partition ($B = 64$ samples):** direct time-domain FIR for **0 samples latency**.
- **Tail partitions:** overlap-save FFT convolution in the frequency domain.

Details: [docs/architecture.md](docs/architecture.md); the domain vocabulary is in
[CONTEXT.md](CONTEXT.md).

---

## The amps

Every amp is one original circuit with a fixed preamp and power-amp path. There are no free
preamp/power-amp combinations; factory variants are chosen in the amp's own panel (Brit Lead
'81: switch MODEL 2204/2203). Pedals and cabinet are freely selectable. Each amp has only the
controls of its original. Model descriptions: [docs/models.md](docs/models.md).

| Amp | Circuit | Output stage / supply | Factory cabinet (simulated) |
| :--- | :--- | :--- | :--- |
| **Tweed '58 1x8** | 5F1, one channel, VOLUME, inputs 1/2 | 1x 6V6GT single-ended, DC pre-magnetised output transformer, 5Y3 supply | Tweed 1x8 |
| **Tweed '57 1x12** | 5E3, Normal and Bright channels, four inputs, interacting volumes, TONE | 2x 6V6GT cathode bias, no NFB, 5Y3 supply | Tweed 1x12 |
| **Tweed '59 4x10** | 5F6-A, both channels | 2x 5881, GZ34 supply, replacement-transformer proxy | Tweed 4x10 |
| **Blackface '65 1x10** | AA1164, one channel, two inputs, spring reverb, bias-vary tremolo, REVERB and VIBRATO pedals | 2x 6V6GT fixed bias, 5U4GB supply | Blackface 1x10 |
| **Blackface '65 Reverb** | AB763, both channels, tremolo V5, spring reverb type 4AB3C1B | 2x 6V6GT, 12AT7 PI, GZ34 supply | Blackface 1x12 |
| **Blackface '65 2x12** | AB763 2x12, two channels with BRIGHT and MIDDLE, spring reverb, opto vibrato, REVERB and VIBRATO pedals | 4x 6L6GC fixed bias, silicon rectifier and choke | Blackface 2x12 |
| **Solid State '85 1x10** | June 1985 factory drawing, op-amp preamp with diode clipper, VOLUME/GAIN, three-band active EQ, PRESENCE, MASTER, spring reverb, REVERB pedal | 25 W discrete class-AB transistor amp, unregulated +/- supply | Solid State 1x10 |
| **Class-A 15 '60** | factory drawing OA/031 (EF86 Normal channel, Volume, Brilliance, Cut) | 2x EL84 cathode bias, EZ81 supply | Brit Alnico 1x12 |
| **Class-A 30 Treble '63** | factory drawings OS/065 iss. 4 + treble boost OS/010 iss. 3, all three channels incl. Vib/Trem | 4x EL84 cathode bias, GZ34 supply | Brit Alnico 2x12 |
| **Brit KT66 Tremolo '62** | 1962 combo with tremolo | 2x KT66, GZ34 | 2x12 Alnico open back |
| **Brit KT66 '65 Head** | trem-amp drawing (types 1961, 1962, 1987/T) without tremolo, both channels, no master | 2x KT66 fixed bias, GZ34 supply with choke | Brit 25W 4x12 |
| **Brit EL34 '69** | 1959 (default) or 1987 after drawings 70-6-11 / 70-19-11, both channels, no master | 4x EL34 100 W / 2x EL34 50 W, solid-state supply from the drawings | Brit 25W 4x12 |
| **Brit Lead '81** | 2204 (default) or 2203 | 2x EL34 / 4x EL34, flux-dependent core saturation, 2203 supply from the drawing | Brit 60W 4x12 |

Pedals: Red Comp (compressor); Treble Booster (boost); Yellow Asym OD, Green OD 9, Brit Blues OD, Gold Transparent OD
(overdrive); Plus Dist, Black Op Dist, Orange Dist 1, Brit Drive (distortion); Brit Fuzz MkII, Round Fuzz
(germanium or silicon), Sustain Fuzz ('77 or '73) (fuzz); Photo Vibe, Orange Phase ('74 or '77), Blue Chorus (modulation); Analog Echo (delay). The menus list the amps by family and
the pedals by type, in the order of the tables here. The original circuits that were studied are listed
under [Original circuits](#original-circuits).

---

## CPU cost

The criterion is a test over ASIO at 48 kHz/128 samples (deadline 2.667 ms; at 96 kHz
1.333 ms). Windows builds use clang-cl; release builds of the plugin use profile-guided
optimisation (`tools/pgo/build_pgo.ps1`).

Block times of the CPU benchmark (`bench_cpu_models`, release build with clang-cl + PGO on the
maintainer's PC, no ASIO), block 128, all amps at their factory settings with their cabinet:

| Amp | 48 kHz, 4x OS: mean / p99 | 96 kHz, 2x OS: mean / p99 |
| :--- | :--- | :--- |
| Tweed '58 1x8 | 919 / 1044 us | 478 / 551 us |
| Tweed '57 1x12 | 653 / 834 us | 340 / 445 us |
| Tweed '59 4x10 | 504 / 676 us | 247 / 361 us |
| Blackface '65 1x10 | 581 / 685 us | 308 / 373 us |
| Blackface '65 Reverb | 851 / 1037 us | 434 / 535 us |
| Blackface '65 2x12 | 401 / 440 us | 207 / 231 us |
| Solid State '85 1x10 | 304 / 365 us | 166 / 196 us |
| Class-A 15 '60 | 531 / 713 us | 282 / 384 us |
| Class-A 30 Treble '63 | 792 / 960 us | 411 / 513 us |
| Brit KT66 Tremolo '62 | 424 / 530 us | 228 / 287 us |
| Brit EL34 '69 (1959) | 527 / 635 us | 280 / 340 us |
| Brit Lead '81 (2204) | 397 / 431 us | 212 / 232 us |

No amp exceeds the deadline at its factory settings. The most expensive pedal chain at
48 kHz is the Sustain Fuzz in front of the Tweed '59 4x10 (mean 802 us, p99 1181 us = 44 % of
the deadline). With amp and pedal at full drive the Tweed '59 4x10 and the Blackface '65 Reverb
reach a p99 of about 61 % of the deadline at 48 kHz and 64 % at 96 kHz. The Blackface '65 2x12
needs more at full drive: with a distortion or fuzz pedal and all tone controls up, single
blocks can exceed the deadline at 48 kHz/128 samples; a buffer of 256 samples leaves headroom
there. `tools/ci/cpu-baseline-windows.json` is the
regression baseline of the CI runner, not a reference for these numbers.

Oversampling latency: 3.44 samples at 4x (44.1/48 kHz), 2.29 samples at 2x (88.2/96 kHz). The
cabinet convolution adds no latency.

---

## Project structure

```
.
├── CMakeLists.txt              # build: tests, benchmark, demo tool, JUCE plugin (VST3/standalone)
├── src/
│   ├── dsp/
│   │   ├── circuits/           # RigManager and complete amp circuits
│   │   │   ├── pedals/         # overdrive, fuzz and treble booster circuits
│   │   │   ├── preamps/        # preamps (AB763, 5F6-A, 1962, OS/065, 2203/2204), tremolos
│   │   │   ├── poweramps/      # 6V6, 5881/6L6, KT66, EL84, EL34 (2203/2204), PIs, supplies
│   │   │   └── reverb/         # AB763 spring reverb tank (type 4AB3C1B)
│   │   ├── convolver/          # partitioned convolution, simulated cabinet IRs
│   │   ├── speaker/            # speaker load, cone breakup
│   │   ├── utils/              # smoothing
│   │   └── wdf/                # WDF primitives, tubes, diodes, adaptors, oversampler
│   └── plugin/                 # JUCE processor/editor, amp models, per-model memory, build info
├── tests/                      # test programs (suites in tools/ci/test_suites.json), CPU benchmark
├── tools/                      # demo renderer, curve digitiser, CI scripts, PGO build, trademark check
└── docs/                       # architecture, models, component maps, reference data
```

---

## Building & testing

Requirements: CMake 3.22+, a C++20 compiler (Windows: Visual Studio 2022 with clang-cl; Linux:
GCC or Clang), Python 3 with numpy for the test runner. JUCE 7.0.12 is fetched by CMake. ASIO
support in the standalone is optional (`-DWDF_ASIO_SDK_DIR=<path to the ASIO SDK>`).

```bash
# DSP and tests only (no plugin)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_PLUGIN=OFF
cmake --build build -j
python tools/ci/run_tests.py --suite accuracy --build-dir build --log-dir ci-logs/accuracy
```

```powershell
# Windows plugin build with clang-cl (run from PowerShell)
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -T ClangCL -DBUILD_PLUGIN=ON -DCMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2"
cmake --build build --config Release --target Vintamped_All   # all three plugins
# or the profile-guided build used for releases
powershell -ExecutionPolicy Bypass -File tools/pgo/build_pgo.ps1
```

On Linux the plugin targets need the GTK, WebKit, ALSA and JACK development packages and
`-DCMAKE_CXX_FLAGS="-DJUCE_WEB_BROWSER=0 -DJUCE_USE_CURL=0"`. Copying the built plugin to
your plugin folders after a build is optional; see `AGENTS.md` (`VINTAMPED_DEPLOY_*`).

Commands for the accuracy and plugin suites and the CPU benchmark:
[docs/agents/ci.md](docs/agents/ci.md). The accuracy suite
starts with `tools/check_trademarks.py`. Tests with a documented known deviation are listed with the reason in
`tools/ci/test_suites.json` (`known_red`). Accuracy limits are never loosened to make a test
pass.

---

## Audio demo renderer

`tools/render_demo.cpp` (CMake target `render_demo`) generates a 5-second guitar signal
(power chord E2-A2-D3-G3 with string harmonics and sustain decay) and renders it to 24-bit PCM
WAV files for twelve of the amps:

```bash
cmake --build build --target render_demo
./build/render_demo
```

Output files:
1. `output_brit_kt66_62.wav` - Brit KT66 Tremolo '62 (KT66 + GZ34)
2. `output_tweed59.wav` - Tweed '59 4x10 (5F6-A + 5881)
3. `output_blackface65.wav` - Blackface '65 Reverb (AB763, 6V6 + bright cap)
4. `output_brit_lead.wav` - Brit Lead '81 (factory preset)
5. `output_class_a30.wav` - Class-A 30 Treble '63 (class-A EL84, no negative feedback)
6. `output_class_a15.wav` - Class-A 15 '60 (EF86, 2x EL84, EZ81)
7. `output_brit_el34.wav` - Brit EL34 '69 (1959, 4x EL34, no master)
8. `output_tweed_1x12.wav` - Tweed '57 1x12 (5E3, 2x 6V6, 5Y3)
9. `output_blackface_1x10.wav` - Blackface '65 1x10 (AA1164, 2x 6V6, spring reverb, tremolo)
10. `output_blackface_2x12.wav` - Blackface '65 2x12 (AB763, 4x 6L6GC, spring reverb, vibrato)
11. `output_solid_state_1x10.wav` - Solid State '85 1x10 (op-amp preamp, 25 W transistor amp, spring reverb)
12. `output_brit_kt66_head.wav` - Brit KT66 '65 Head (2x KT66, GZ34, no master)

---

## Original circuits

The models simulate the circuits of the following original units. Manufacturer and product
names appear here only to describe which circuit was studied (see the
[trademark notice](#trademark-notice)).

| Name in the plugin | Original circuit studied |
| :--- | :--- |
| Tweed '58 1x8 | Fender Champ, circuit 5F1 |
| Tweed '57 1x12 | Fender Deluxe, circuit 5E3 |
| Tweed '59 4x10 | Fender Bassman, circuit 5F6-A |
| Blackface '65 1x10 | Fender Princeton Reverb, circuit AA1164 |
| Blackface '65 Reverb | Fender Deluxe Reverb, circuit AB763 |
| Blackface '65 2x12 | Fender Twin Reverb, circuit AB763 |
| Solid State '85 1x10 | Fender Sidekick Reverb 25 (made in Japan, drawing JUN 1985) |
| Class-A 15 '60 | Vox AC15 (JMI) with EF86, drawing OA/031 |
| Class-A 30 Treble '63 | Vox AC30 (JMI) with Top Boost, drawings OS/065 + OS/010 |
| Brit KT66 Tremolo '62 | Marshall 1962 "Bluesbreaker" combo |
| Brit KT66 '65 Head | Marshall JTM45 head (model 1987 without tremolo), drawing for types 1961, 1962, 1987/T |
| Brit EL34 '69 (1959 / 1987) | Marshall 1959 Super Lead (100 W) and 1987 Lead (50 W), Unicord drawings 70-6-11 / 70-19-11 |
| Brit Lead '81 (2204 / 2203) | Marshall JCM800 2204 (50 W) and 2203 (100 W) |
| Treble Booster | Dallas Rangemaster Treble Booster (OC44) |
| Yellow Asym OD | Boss SD-1 Super OverDrive |
| Green OD 9 | Ibanez Tube Screamer TS9 |
| Brit Blues OD | Marshall Bluesbreaker pedal (BB-1) |
| Gold Transparent OD | Klon Centaur |
| Plus Dist | MXR Distortion+ |
| Black Op Dist | ProCo RAT |
| Orange Dist 1 | Boss DS-1 |
| Brit Drive | Marshall Drive Master |
| Brit Fuzz MkII | Sola Sound Tone Bender MkII (1966) |
| Round Fuzz | Arbiter/Dallas Fuzz Face (germanium; silicon BC108 version) |
| Sustain Fuzz | Electro-Harmonix Big Muff Pi |
| Orange Phase | MXR Phase 90 |
| Blue Chorus | Boss CE-2 |
| Analog Echo | Boss DM-2 (MN3005 version) |
| Red Comp | MXR Dyna Comp |
| Photo Vibe | Uni-Vibe |
| Cabinet Blackface 1x12 | 1x12 with Jensen C12N |
| Cabinet Tweed 4x10 | 4x10 with Jensen P10Q |
| Cabinet Brit 25W 4x12 | 4x12 with Celestion G12M "Greenback" |
| Cabinet Brit Alnico 2x12 | 2x12 with Celestion Alnico Blue |
| Cabinet Brit Alnico 1x12 | 1x12 with Celestion Alnico Blue (AC15 combo) |
| Cabinet Brit 60W 4x12 | 4x12 with Celestion Vintage 30 |
| Cabinet 2x12 Alnico open back | open 2x12 with Celestion Alnico Blue (1962 combo) |
| Cabinet Tweed 1x8 | 1x8 with Jensen P8R |
| Cabinet Tweed 1x12 | 1x12 with Jensen P12R |
| Reverb tank type 4AB3C1B | Accutronics spring reverb tank of this type |

The cabinets are physical simulations of the drivers in their cabinets
([docs/simulated-cabinets.md](docs/simulated-cabinets.md)), not measured impulse responses of the
originals.

---

## Licence, trademarks & development principles

### Licence

Copyright (C) 2026 Markus Woeckener.

This program is free software: you can redistribute it and/or modify it under the terms of
the GNU General Public License as published by the Free Software Foundation, version 3. It is
distributed WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
FITNESS FOR A PARTICULAR PURPOSE. The full licence text is in [LICENSE](LICENSE).

Third-party software used (JUCE, VST3 SDK, optional ASIO SDK) and its licences:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

### Trademark notice

All product and manufacturer names mentioned are trademarks of their respective owners.
Vintamped is not affiliated with, endorsed by or sponsored by any of these manufacturers. The
names are used only to describe the circuits whose sound was studied.

VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other
countries. ASIO is a trademark of Steinberg Media Technologies GmbH.

### Development principles

- **Original circuits only:** each model follows a documented schematic with its original
  controls; deviations and assumptions are written down.
- **YAGNI:** minimal, focused changes without speculative abstractions.
- **DRY:** reuse of WDF primitives and SIMD kernels.
- **Clean code:** C++20 standard facilities before external dependencies.
