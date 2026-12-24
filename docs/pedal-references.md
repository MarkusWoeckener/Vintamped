# Pedal references: Brit Blues OD, Green OD 9, Round Fuzz, Brit Drive

One reference drawing per pedal and the assignment of every part to the model. The
references are independent traces and redrawings of the original
units. The drawings are linked, not stored in the repository; size and SHA-256 are listed in
[third-party-sources.md](reference-data/third-party-sources.md). Tests: `tests/test_pedals.cpp`
(`pedals_tests`), `tests/test_round_fuzz_versions.cpp` and `tests/test_op_amp_pedals.cpp`.

Parts marked "ideal" are part of the circuit but not solved: they set a DC bias, sit across an
ideal source or have no effect in the audio band, as noted.

## Brit Blues OD (after the BB-1 schematic)

Code: `src/dsp/circuits/pedals/BritBluesOD.h`.

Reference: General Guitar Gadgets, "Marshall Vintage BluesBreaker Stompbox", original wiring,
version 2019May20 (JD Sleep),
https://generalguitargadgets.com/pdf/ggg_mbb_orig_sc.pdf. It shows the unit in the black
enclosure and prints the alternate values some factory units had (R2 27k, R3 33k, C4 10 pF).
Those are the FIRST position of the version switch; the printed values are the PROD
position.

| Part | Drawing | Model |
| :--- | :--- | :--- |
| R1 | 1M5 input pull-down | ideal (across the source) |
| C1, R4 | 0.01 uF, 1M to VREF | same, 15.9 Hz high-pass |
| R2 | 4k7 (alternate 27k) | same, by version |
| R3, C2 | 3k3 (alternate 33k) in series with 0.01 uF, across R2 | same, by version |
| C3 | 0.01 uF to ground | same |
| R15 GAIN | 100k linear: one end on IC1a pin 2, wiper on IC1a pin 1, other end to stage 2 | same, both track parts change together |
| C4 | 47 pF (alternate 10 pF) | same, by version |
| C6, R8, C7, R7 | 0.22 uF, 4k7, 0.22 uF, 4k7 in series into IC1b pin 6 | 0.11 uF and 9.4k in series |
| R10 | 220k | same |
| R11, D | 6k8 in series with 4x 1N4148 (2 + 2 anti-parallel) | same |
| IC1 | TL072 | ideal amplifier, output limited to +/-3.0 V |
| R9 | 1k | same |
| R16 TONE | 25k linear | same |
| C8 | 0.01 uF to VREF | same |
| R12, C9 | 6k8, 0.01 uF to VREF | same |
| R17 VOLUME | 100k log | same, 10 % of the track at mid position |
| C10, R13 | 0.1 uF, 1M5 output pull-down | ideal (below 3 Hz into a 1M amp input) |
| R5, R14, C11, D5 | 47k / 47k bias divider, 100 uF, 1N4001 | ideal 4.5 V bias |
| R18, D6, Sw1 | LED and bypass switch | not in the signal path while the pedal is on |

Cross-check: the EMS kit drawing
(https://www.mikrocontroller.net/attachment/267490/EMS_kit_Marshall_Blues_Breaker.pdf), which
states that it follows the 1992 design, has the same topology with the alternate values
(R4 27k, R3 33k, C2 10 pF) and a 22k TONE pot. The Aion FX Cerulean documentation
(https://aionfx.com/app/files/docs/cerulean_documentation.pdf) gives the same two value sets
for the first stage and a 25k TONE pot.

## Green OD 9 (after the TS9 schematic)

Code: `src/dsp/circuits/pedals/GreenOD9.h`.

Reference: "Ibanez Tube Screamer TS9", traced by kanengomibako from a current-production unit
(page of 30 March 2024), https://kanengomibako.github.io/pages/00336.html. The TS9 in
production is a reissue of the 1982 pedal; R. G. Keen
(http://www.geofex.com/article_folders/tstech/tsxtech.htm) finds TS808, TS9 and TS9 reissue on
the same board pattern, different only in the op-amp type and the two output resistors
(TS9: 470 ohm and 100k). The designators below are those of the trace.

| Part | Drawing | Model |
| :--- | :--- | :--- |
| C1 | 22 nF | same |
| R1, R2 | 1k, 510k to the bias | same, 14.2 Hz high-pass |
| Q1, R3 | emitter follower, 10k | ideal buffer |
| C2, R5 | 1 uF, 10k to the bias | same, 15.9 Hz high-pass |
| R4, C3 | 4.7k, 47 nF to the bias | same |
| R6 | 51k | same; 4.7k with CLEAN MOD on |
| VR1 DRIVE | 500k A | same, 10 % of the track at mid position |
| D1, D2 | 1N4148 anti-parallel | same |
| C4 | 51 pF (print worn, measured 49 pF) | 51 pF |
| IC1 | NJM4558D | ideal amplifier, clipping stage limited to +/-3.0 V |
| R7, C5 | 1k, 0.22 uF | same |
| R9 | 10k to the bias | same |
| VR2 TONE | 20k W, between pins 5 and 6 of IC1B | 20k; travel law w = 0.5 +/- 0.5 (2 \|x - 0.5\|)^1.6 |
| C6, R8 | 0.22 uF, 220 ohm from the wiper to ground | same |
| R10 | 1k | same |
| C7, R11 | 1 uF, 1k | same |
| VR3 LEVEL | 100k B | 100k; audio travel law, 10 % of the track at mid position |
| Q2, R17 | bypass FET (on), 510k to the bias | ideal closed switch, no load |
| C8, R12 | 100 nF, 510k to the bias | same |
| Q3, R13 | emitter follower, 10k | ideal buffer |
| R14, C9, R15 | 470 ohm, 10 uF, 100k | same, solved with the amp's input network |
| R32, R33, C16, C17, D8 | 10k / 10k bias divider, 47 uF, 100 uF, 1N4002 | ideal 4.5 V bias |
| all others | bypass flip-flop, LED, dry path through C11 and Q4 | not in the signal path while the pedal is on |

Input capacitor: 22 nF in this trace and in the General Guitar Gadgets drawing, "0.02 uF" in
the ElectroSmash parts list. 27 nF, as one other trace shows, would move the input high-pass
from 14 Hz to 11.5 Hz.

LEVEL law: the published drawings differ. The trace and the ElectroSmash parts list
(https://electrosmash.com/posts/tube-screamer-analysis/) have a linear pot, Keen and General
Guitar Gadgets (https://generalguitargadgets.com/pdf/ggg_its8_sc.pdf) an audio pot; the model
uses the audio law. The law decides only where on the travel a level lies, not which levels
can be reached.

## Round Fuzz (after the Fuzz Face schematic)

Code: `src/dsp/circuits/pedals/RoundFuzzGe.h`.

References: Fuzz Central, "Fuzz Face PNP Ge."
(https://fuzzcentral.ssguitar.com/fuzzface/fuzzfacepnpschematic.gif) for GE and "Fuzz Face NPN
Silicon" (https://fuzzcentral.ssguitar.com/fuzzface/fuzzfacenpnschematic.gif) for SI. The
drawings carry no designators; the parts are named by position.

| Part | Drawing GE / SI | Model |
| :--- | :--- | :--- |
| Battery | 9 V, positive / negative ground | ideal 9 V |
| Input capacitor | 2.2 uF | same, in series with an 8.2k source for the guitar |
| Q1 collector | 33k | same |
| Q2 collector to output tap | 8k2 | same |
| Output tap to battery | 470 / 330 ohm | same, by version |
| Feedback | 100k from the Q2 emitter to the Q1 base | same |
| FUZZ | 1k linear in the Q2 emitter | same |
| FUZZ wiper capacitor | 20 uF to ground | same |
| Output capacitor | 0.01 uF | same |
| VOLUME | 500k A | same, 10 % of the track at mid position |
| Q1, Q2 (GE) | NKT275, AC128 or SFT363E, no gain given | Ebers-Moll, hFE 40 / 100, leakage 0.5 / 1 uA |
| Q1, Q2 (SI) | BC108C, BC109, BC109C, BC183L or BC209C | Ebers-Moll, BC108C, hFE 500 |

Germanium operating point of the model: Q1 base -0.19 V, Q1 collector -0.94 V, Q2 emitter
-0.72 V, Q2 collector -2.74 V. The ElectroSmash parts list
(https://electrosmash.com/posts/fuzz-face-analysis/) has the same values as the GE drawing.

A 15 kHz low-pass after the output tap stands for the transistors' transit frequency and
collector-base capacitance.

## Brit Drive (after the Drive Master schematic)

Code: `src/dsp/circuits/pedals/BritDrive.h`.

Reference: "Marshall Drive Master" stripboard layout with part values (IvIark, December 2012),
https://tagboardeffects.blogspot.com/2012/12/marshall-drive-master.html, confirmed as working by
its builders. The connections agree with two drawings: the Drive Master schematic of Handmakers
Brasil (https://www.scribd.com/document/680600633/Marshall-Drive-Master) and the Guv'nor
schematic of the ElectroSmash analysis
(https://electrosmash.com/posts/marshall-guvnor-analysis/). The Aion FX Equinox documentation
(https://aionfx.com/app/files/docs/equinox_legacy_documentation.pdf) finds both pedals identical
except for the effects loop of the Guv'nor.

| Part | Reference | Model |
| :--- | :--- | :--- |
| R1 | 2M2 input pull-down | loads the pedal in front |
| C1, R2 | 10 nF, 1M to the bias | same, 15.9 Hz high-pass |
| IC1 | TL072 | 3 MHz, 13 V/us, output +-3.0 V around the bias |
| R3, C3 | 2k2 and 100 nF from pin 2 to ground | same |
| GAIN | 100k linear: wiper on pin 1, one end on pin 2, other end to stage 2 | same, both track parts change together |
| C2 | 100 pF, pin 1 to pin 2 | same |
| C4, R4, C5 | 220 nF, 10k, 100 nF in series into pin 6 | 68.75 nF and 10k in series |
| R5, C6 | 680k, 220 pF | same |
| C7, R6 | 220 nF, 1k | same |
| D1, D2 | two red LEDs, anti-parallel to ground | 2.0 V at 20 mA (Vishay TLUR5400), 1.715 V at 1 mA |
| R7, C9 | 1k5 into the stack, 4n7 to the TREBLE pot | same |
| BASS, C8, R9 | 10k linear, 100 nF to the wiper, 680 ohm to ground | same |
| R8, C12 | 680 ohm, 68 nF to ground | same |
| MIDDLE, C10, C11, R10 | 10k linear, 220 nF to the wiper, 10 nF + 100 ohm to the TREBLE pot | same |
| TREBLE | 10k linear | same |
| VOLUME | 20k log | same, 10 % of the track at mid position |
| R11, C13, R12 | 22k, 470 pF and 1M at the jack | same |
| bias, supply | 47k / 47k, 47 uF, 100 uF | ideal 4.5 V bias |

Values that differ between the sources; the model uses the reference:

| Part | Reference | Handmakers Brasil | ElectroSmash (Guv'nor) | Aion FX |
| :--- | :--- | :--- | :--- | :--- |
| R3 | 2k2 | 3k3 | 2k2 | 2k2 |
| C2 | 100 pF | 100 pF | 120 pF | 120 pF |
| C4, C5 | 220 nF, 100 nF | 100 nF only | 220 nF, 100 nF | 220 nF, 100 nF |
| C9 | 4n7 | 3n9 | 4n7 | 4n7 |
| R11, C13 | 22k, 470 pF | 33k, 330 pF | 22k, 470 pF | 22k, 470 pF |
| VOLUME | 20k | 20k | 100k | 100k |
| LEDs | red, red | - | red, green | red, red |

ElectroSmash draws C1 as 9.6 nF. Its tone control plots fit the same netlist with a load of 10k at the TREBLE
wiper within 2 dB (values read off the plots); the load of the plots is not stated there.
