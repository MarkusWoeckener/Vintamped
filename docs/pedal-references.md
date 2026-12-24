# Pedal references: Brit Blues OD, Green OD 9, Round Fuzz

One reference drawing per pedal and the assignment of every part to the model. The
references are independent traces and redrawings of the original
units. The drawings are linked, not stored in the repository; size and SHA-256 are listed in
[third-party-sources.md](reference-data/third-party-sources.md). Tests: `tests/test_pedals.cpp`
(`pedals_tests`) and `tests/test_round_fuzz_versions.cpp`.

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
| Q1, Q2 (GE) | NKT275, AC128 or SFT363E, no gain given | Ebers-Moll, hFE 70 / 120, leakage 0.5 / 1 uA |
| Q1, Q2 (SI) | BC108C, BC109, BC109C, BC183L or BC209C | Ebers-Moll, BC108C, hFE 500 |

Germanium operating point of the model: Q1 base -0.19 V, Q1 collector -0.69 V, Q2 emitter
-0.48 V, Q2 collector -4.80 V. The ElectroSmash parts list
(https://electrosmash.com/posts/fuzz-face-analysis/) has the same values as the GE drawing.

Germanium gain: the drawing gives none, and the originals varied from unit to unit. The model
uses the usual selection for this circuit, hFE 70 for Q1 and 120 for Q2, which gives the bias
the sources name:

| Source | hFE Q1 / Q2 | Collector Q1 / Q2 |
| :--- | :--- | :--- |
| Fuzz Central (https://fuzzcentral.ssguitar.com/fuzzface.php) | 70 / 120 | Q2 -4.5 to -5 V |
| ElectroSmash | 70-80 / 110-130 | -0.5 to -0.7 V / -4.5 V |
| R. G. Keen (http://www.geofex.com/article_folders/fuzzface/fftech.htm) | 70-100 / 90-130 | Q1 about half a volt |
| Small Bear (https://diy.smallbearelec.com/HowTos/FuzzFaceFAQ/FFFAQ.htm) | 70-85 / 120-140 | - |
| Model | 70 / 120 | -0.69 V / -4.80 V |

One first-year unit with NKT275 is reported with -5 V at the Q2 collector
(https://vero-p2p.blogspot.com/2022/05/fuzz-face-schematic-and-component-table.html).

A 15 kHz low-pass after the output tap stands for the transistors' transit frequency and
collector-base capacitance.
