# Implementation status

State: `main` on 2026-12-10 (version 0.9.21 plus the changes listed in
[releases/unreleased.md](releases/unreleased.md)). This document is the only status source;
the plugin itself shows no model status.

Each model is rated in eight equally weighted work packages. This is not a component ratio,
a fidelity score or a physical error figure. Partial or open counts as 0; the percentage is
rounded to whole percent. The number measures neither effort nor faithfulness.

1. Reference and variant fixed
2. Input network implemented
3. Nonlinear core implemented
4. Tone/output network implemented
5. Original controls complete
6. Every component individually mapped
7. Product real-time path at 48 kHz/128 checked
8. Whole model checked against a reference and accepted by ear

Package 7 counts as done when the maintainer has accepted the model in the product path over
ASIO (48 kHz/128 samples); a positive listening test in a DAW over ASIO counts. Package 8
also needs a comparison with an original unit; a listening test alone does not close it
(exception: Blackface '65, see there).

Model names are the plugin's own. The column "after" names the original circuit that was
studied; manufacturer and model names are trademarks of their owners and are used here only
to identify the source circuit.

| Model | After | Status | Done | Open |
| :--- | :--- | :--- | :--- | :--- |
| Blackface '65 Reverb | Fender Deluxe Reverb AB763 | 100 % (8/8) | 1-8 | - |
| Tweed '59 4x10 | Fender Bassman 5F6-A | 88 % (7/8) | 1-7 | 8 |
| Brit KT66 Tremolo '62 | Marshall 1962 "Bluesbreaker" combo | 75 % (6/8) | 1-5, 7 | 6, 8 |
| Class-A 30 Treble '63 | Vox AC30 with Top Boost (JMI OS/065, OS/010) | 75 % (6/8) | 1-4, 6, 7 | 5, 8 |
| Brit Lead '81 (2204 / 2203) | Marshall JCM800 2204 / 2203 | 63 % (5/8) | 1-4, 7 | 5, 6, 8 |
| Brit Blues OD | Marshall Bluesbreaker pedal (BB-1) | 63 % (5/8) | 2-5, 7 | 1, 6, 8 |
| Green OD 9 | Ibanez Tube Screamer TS9 | 50 % (4/8) | 2-4, 7 | 1, 5, 6, 8 |
| Yellow Asym OD | Boss SD-1 Super OverDrive | 75 % (6/8) | 1-5, 7 | 6, 8 |
| Round Fuzz Ge | Arbiter/Dallas Fuzz Face (germanium) | 63 % (5/8) | 2-5, 7 | 1, 6, 8 |
| Treble Booster | Dallas Rangemaster (OC44) | 88 % (7/8) | 1-7 | 8 |

No amp has been measured against an original unit.

## Amp selection in the plugin

Since #39 / PR #40 every amp is one original circuit with a fixed preamp and power-amp path
(`src/plugin/AmpModels.h`). There is no "Custom" rig and there are no free preamp/power-amp
selectors. Amps with several factory variants choose them in their own panel; currently only
the Brit Lead '81 (switch MODEL: 2204 = reference and default, 2203). Pedal and cabinet stay
freely selectable. Old sessions are migrated on load.

Since #67 / PR #69 the amp menu changes the amp controls, the amp's original cabinet and the
reverb, never the pedal. Since #68 / PR #70 the plugin remembers the last settings per amp and
per pedal (stored in the plugin state); RESET buttons return only the active amp or pedal to
its factory settings. Factory values are applied on the message thread; until then the audio
thread uses the target values lock-free, so automated switches render like menu switches.

The plugin header shows `v<version> | <commit>` (`*` = built with local changes); the footer
shows product, version, branch, commit and build time. A footer button opens the licence and
trademark notice.

## Blackface '65 Reverb (after the AB763 schematic): 100 % (8/8)

AB763 Deluxe Reverb circuit, both channels. The amp runs through the coupled AB763 preamp
network, a component-level 12AT7 phase inverter with the 820R/47R feedback inside the same
Newton step, and the AB763 supply (GZ34, 32 uF, 4 H choke, 10k/16 uF filter chain); sag comes
from the circuit (#13-#15, PR #26). Since #30-#32 (PR #36) the product path also contains the
Normal channel (V1a, own treble/bass/volume, inputs 1/2, Y cable), tremolo V5 (phase-shift
oscillator, driver, neon and LDR at the intensity pot, footswitch at the bias filter node) and
the original spring reverb (V3 12AT7 with TR4 into the 8 ohm coil of a type 4AB3C1B tank,
dispersive two-spring model calibrated to data-sheet values, recovery V4a, reverb pot, reverb
footswitch). All original controls are present. No master, as in the original. Cabinet:
Jensen C12N proxy from the manufacturer curve (#21).

Package 8, components and reference comparison (PR #49, accepted by ear 2026-12-09 on
e961dff): 6V6GT fitted to the RCA table (plate voltage as a real circuit quantity, screen
current from the law), output transformer after the Hammond 1750H (drop-in for the original:
21.4 H, 428 ohm, flux saturation), bias network from the schematic (470 ohm, diode, 25 uF, 10k
pot, 10 k). Compared with the original manufacturer's figures: 25 W at 5 % distortion against
22 W (before ~6 W), nodes A-D within 2 % of the voltage chart, bias filter node -57 V against
-55 V. Without an original unit available, the maintainer decided on 2026-12-09 that this
comparison counts as the reference comparison for package 8.

Since #48 (PR #50) all AB763 triodes use the C1-continuous Koren law (`TriodeKorenSmooth`);
the small-signal distortion no longer varies with the supply.

Limits: speaker load is the manufacturer-curve proxy; tank and roach are not measured
against an original part. Positions, sources and assumptions:
[ab763-component-map.md](ab763-component-map.md).

Done: 1, 2, 3, 4, 5, 6, 7, 8.

## Tweed '59 4x10 (after the 5F6-A schematic): 88 % (7/8)

Since 0.9.20 the complete path runs: both V1 channels, original input and output networks,
six controls and POWER/STANDBY/GROUND, coupled 5881 pair, GZ34 supply with choke, filter and
bias network, output transformer into four parallel speakers. All 85 printed schematic
positions are mapped. 0.9.20 was released on 2026-11-23 after the real-time qualification of
the 5F6-A path (commit `d2951fe`); package 7 is done.

Since #66 (PR #71) the output transformer has an estimated winding capacitance (500 pF per
half) and core loss (100 k plate to plate), documented in
[tweed-ot-parasitics.md](tweed-ot-parasitics.md). Without them both 5881s cutting off at full
drive produced kilovolt flyback and solver retries that caused dropouts.

Limits: nominal Tung-Sol 5881 curve (one holdout point outside the limit,
`tetrode_5881_tests` known red), Hammond 1750K transformer and Jensen P10Q speaker proxies,
no measurement of an original unit.

Done: 1, 2, 3, 4, 5, 6, 7. Open: 8.

## Brit KT66 Tremolo '62 (after the 1962 combo schematic): 75 % (6/8)

Both input channels / loudness, shared cathode and mixer in the product path; High/Low and
parallel input selection. The non-original master was removed. Tremolo on the Normal channel
with speed, intensity and footswitch since 0.9.12, 680k driver matched since 0.9.13; open-back
alnico 2x12 with a Celestion Blue curve proxy. Since #57 (PR #58) the output transformer has
flux-dependent core saturation (Drake 784-103, 8 k; core data of the drop-in replacement
Hammond 1750Q): ~31 W into 8 ohm instead of ~10 W behind the earlier 380 V limiter. The KT66
output stage itself remains a behavioural model. Comparison with an original unit and four
hard-to-read scan values are open (mixer C nominal 500 pF). Details: `releases/0.9.12.md`,
`releases/0.9.13.md`, `reference-data/bluesbreaker-source-audit.md`.

Done: 1, 2, 3, 4, 5, 7. Open: 6, 8.

## Class-A 30 Treble '63 (after the AC30 Top Boost drawings): 75 % (6/8)

Reference: JMI OS/065 issue 4 (11-9-64) plus Top Boost OS/010 issue 3 (15-2-65); values and
deviations in [class-a30-reference.md](class-a30-reference.md) (#16-#18, PR #27). Treble
boost network, mixer, ECC83 phase inverter, Cut and EL84 grid coupling as one nodal network;
4x EL84 fitted to Mullard and Philips table values (`reference-data/el84-mullard/`, refit #46 /
PR #52), cathode bias 50 R || 250 uF, GZ34 supply with choke and filter chain, sag only from
these components. Since #53 (PR #54) the DC load of the Vib/Trem section at C40 (4.6 mA) is
included; quiescent voltages within 10 % of the printed values. No master, as in the
original; controls Volume, Treble, Bass, Cut. Cabinet: Celestion Blue proxy from the
manufacturer curve (#21). Output stage and PI cross-checked against ngspice with the same
laws (`reference-data/ac30-spice/`); EL84 grid current and OT shunt sensitivity checked in #44
(PR #45).

Limits: ideal output transformer with an assumed winding capacitance of 200 pF (not from the
original documents), generic EL84 grid-current law (no positive-grid curves published), Normal
and Vib/Trem channels missing.

Done: 1, 2, 3, 4, 6, 7. Open: 5 (Normal and Vib/Trem channels), 8.

## Brit Lead '81 (after the JCM800 2204 / 2203 schematics): 63 % (5/8)

Reference since 2026-12-08: model 2204, 50 W, two EL34 (#24, PR #25). Output stage
`PowerampEL34_2204`: one EL34 per push-pull side, 3.2 kohm transformer, 40 mA idle current
(grid voltage -38.71 V with the Mullard table characteristic from #8), B+ 460 V / screen rail
455 V, supply with ~60 V sag at full drive. PI, NFB/presence and preamp from the shared 1981
drawing for 50 W and 100 W; components checked against the "2204 STD Output Stage & PSU"
drawing (18-6-89), voltages, idle current and transformer impedance from secondary sources
([brit-lead-2204-output-stage.md](brit-lead-2204-output-stage.md)). The 2203 (four EL34,
1.75 k) is selectable with the MODEL switch in the amp panel. Since #43 (PR #47) the 2203
supply follows the manufacturer drawing (bridge, 2x 100 uF, 5 H choke, X and V1 nodes):
477 V idle, 116 W at full drive against 115 W specified
([brit-lead-2203-power-supply.md](brit-lead-2203-power-supply.md)).

Since #29 (PR #34) both transformers saturate with flux (Hammond 1750U/1750N data: Lp, rated
power, < 1 % distortion at 70 Hz); the earlier 420 V limiter is gone. The spikes at 2-2.4 kHz
at high gain (#6) are fixed. Cabinet: Celestion Vintage 30 proxy from the manufacturer curve
(#20).

Limits: low-input switching missing; preamp components not individually documented.

Done: 1, 2, 3, 4, 7. Open: 5, 6, 8.

## Brit Blues OD (after the BB-1 schematic): 63 % (5/8)

Two linked gain stages, diodes, tone and load network modelled; 162 sub-network checks.
Topology after the EMS kit schematic (matching the 1992 production version): input 10n/1M,
stage-2 input 2x 220n + 2x 4k7, 47 pF feedback (#61). Version switch on the pedal: production
(4k7/3k3, 47 pF) or first run (27k/33k, 10 pF). Op-amp as an ideal amplifier with limited
swing, simplified output impedance. The manufacturer's own schematic is not available.

Done: 2, 3, 4, 5, 7. Open: 1, 6, 8.

## Green OD 9 (after the TS9 schematic): 50 % (4/8)

288 passive stock/clean sub-network cases checked. 22 nF in the model against 27 nF in the
Orman trace still to be resolved. Ideal buffers / simplified op-amp. The CLEAN MOD switch is
an agreed exception to the original-controls rule (maintainer's decision, #59): it changes
the 51 k in series with the drive pot to 4.7 k. Drive 500k A and level 100k A with audio taper
(10 % at mid position, #60). No overall accuracy figure.

Done: 2, 3, 4, 7. Open: 1, 5, 6, 8.

## Yellow Asym OD (after the SD-1 schematic): 75 % (6/8)

Roland service notes 03.03.1981, sheet 2. Coupling, asymmetric diodes, tone and load network
present. Drive 1M A, tone 20k W (#60). 144 passive reference cases; buffer/op-amp idealised,
bias and switching stages not fully verified component by component.

Done: 1, 2, 3, 4, 5, 7. Open: 6, 8.

## Round Fuzz Ge (after the Fuzz Face schematic): 63 % (5/8)

Coupled Q1/Q2 KCL, fuzz, volume (500k A, #60) and loaded output present. 54 passive cases and
18 local KCL points. Fixed 8.2 k source impedance instead of a fully dynamic pickup (see
ADR 0006); germanium parameters without specimen or temperature spread.

Done: 2, 3, 4, 5, 7. Open: 1, 6, 8.

## Treble Booster (after the Rangemaster schematic): 88 % (7/8)

All nine R/C/Q positions of the fixed GGG reference (JD Sleep, 2003-04-19) mapped; coupled
transistor/BOOST/output/load solver in the product path. C3 sits explicitly at an ideal
battery. Nominal germanium parameters, pot taper and ideal supply remain declared
approximations. Details: `releases/0.9.10.md`.

Done: 1, 2, 3, 4, 5, 6, 7. Open: 8.

## Cabinets

All factory cabinets are proxies from manufacturer frequency curves, not measured or licensed
IRs (decision #19): Jensen P10Q (Tweed 4x10), Celestion Blue (Brit Alnico 2x12, open-back
2x12 Alnico), Jensen C12N (Blackface 1x12), Celestion G12M Greenback (Brit 25W 4x12) and
Vintage 30 (Brit 60W 4x12) (PR #33). 8 ohm frequency curve, minimum phase, mono, generated at
the host rate in `prepare`. No microphone, enclosure or room measurement; the open back is not
modelled. Sources: `reference-data/*-cabinet/`. The Celestion chart images stay outside the
repository for licence reasons; URL and SHA-256 are in `source.json`
(`reference-data/celestion-charts.md`, PR #41).

Output level (#56, PR #58): the line output follows the radiated power, not the speaker
voltage: level ~ U / sqrt(Z_load) * 10^((S_1kHz + 10 lg N) / 20) with the 1 kHz sensitivity of
the manufacturer curve, N drivers of the original cabinet and the rated load of the output
stage (Tweed 4x10: 4x 8 ohm in parallel = 2 ohm, otherwise 8 ohm). Relative levels only, no
absolute sound pressure (`tests/test_output_calibration.cpp`).

## Tube evaluation

Since #51 (PR #55) every model evaluates its triodes C1-continuously: Koren tubes through
`wdf::TriodeKorenSmooth`, the GE 12AX7/12AY7 tables through `wdf::TriodeTableC1` (bicubic
Hermite with PCHIP node slopes). The earlier bilinear tables had kinks that made the
distortion depend on the supply voltage.

## Oversampling and real time

At 44.1/48 kHz the amp core runs with 4x oversampling, at 88.2/96 kHz with 2x (PR #35), so at
176.4/192 kHz in both cases. Latency 3.44 samples (4x) or 2.29 samples (2x); the 4x decimator
is a proper half-band low-pass since PR #23 (> 70 dB stop-band attenuation from 30 kHz). On
stereo tracks one rig runs for the guitar input (PR #27).

Windows builds use clang-cl (#66, PR #72, about 15 % faster than MSVC with the same strict
floating-point semantics); the plugin for releases and listening tests is built with
profile-guided optimisation (PR #85, `tools/pgo/build_pgo.ps1`, output bit-identical to the
plain build). With the Tweed 4x10 at full drive behind a pedal the p99 block time on the
maintainer's PC is about 72 % of the 48 kHz/128 deadline.

CPU reference values: `tools/ci/cpu-baseline-windows.json` (GitHub runner, no ASIO). A
measurement over ASIO on a real machine remains the criterion.

## Limits of the evidence

Sub-network errors only describe the compared mathematical sub-models, not the deviation
from an original unit. Oversampling, 16-sample control smoothing, fitted tube and transistor
models, simplified transformers and supplies, and cabinet proxies are methodical
approximations. Physical overall error bounds have not been determined. Known-red tests are
listed with a reason in `tools/ci/test_suites.json` (`known_red`).
