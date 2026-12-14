# Brit Lead '81 preamp (2204 / 2203): sources and component table

The Brit Lead preamp follows the Marshall JCM800 master volume preamp, which is the same for
the 2204 (50 W) and the 2203 (100 W). Code: `src/dsp/circuits/preamps/BritLeadPreamp.h`
(tone stack values in `src/dsp/circuits/ToneStack.h`), tests:
`tests/test_brit_lead_preamp.cpp`, `tests/test_preamps.cpp`.

## Sources

| Key | Source | Content |
|---|---|---|
| M81 | Marshall, "JCM800 Lead Series 50W & 100W Preamp Circuit Diagram - Standard & Master Volume", drawing 1, 24-4-81 SG (https://www.drtube.com/schematics/marshall/jcm800pr.gif) | master volume preamp "used on 2103, 2203, 2104, 2204": all values, input jack wiring, DC voltage table (points 1-17, 50 W / 100 W, standard / MV) |
| M88 | Marshall, "2203 STD Preamp" and "2204 STD Preamp", issue 4, 19-5-88 CPV (https://www.drtube.com/schematics/marshall/2203prem.gif, .../2204prem.gif) | same circuit and values as M81, with designators R1-R15, C1-C12, VR1-VR5, J1/J2 |

The designators below are those of M88. Every position was compared with both drawings.

## Input jacks

| Jack | Wiring (M81, M88) | Model |
|---|---|---|
| High (J1) | tip: R2 1M to ground, R3 68k to the first grid; the jack's switch grounds the tip when no plug is in | default (`brit_lead_input` = High): first stage, then C3 into the R5/C4 node |
| Low (J2) | tip straight to the top of R5 470k / C4 470p (the node before VR1); the switch contact carries C3 (first-stage output) to that node only while the Low jack is empty | `brit_lead_input` = Low: the input voltage enters the R5/C4 node, the first stage is disconnected; it restarts from its operating point when High is selected again |

Low is therefore one stage gain (about 34 dB at 1 kHz) quieter than High; the rest of the
preamp is the same. The source sees R2 1M plus the R3 68k grid path on High, and R5 + VR1
(1.47 M at DC) on Low (`RigManager::getPreampInputSpec`).

## Components

| Position | Value | Where in the model |
|---|---|---|
| R2 | 1M, High jack to ground | input spec (`rLeak`, High) |
| R3 | 68k grid stopper | first stage `Rg` |
| R4 | 100k plate, first stage | first stage `Ra` |
| R1, C1 | 2k7 parallel 0.68 uF, first-stage cathode | first stage `Rk`, `Ck` |
| C3 | 0.022 uF first-stage coupling | first stage `Cout` (load R5 + VR1 = 1.47 M) |
| R5, C4 | 470k parallel 470 pF | preamp-volume network (`updateGainFilter`) |
| VR1 | 1M log, Preamp Volume | preamp-volume network, taper w = gain^2 |
| C5 | 1 nF, top of VR1 to its wiper | preamp-volume network |
| R7 | 100k plate, cold clipper | cold clipper `Ra` |
| R6 | 10k cathode, unbypassed | cold clipper `Rk` |
| C7 | 0.022 uF | cold clipper `Cout` (load R10 + R11 = 940k) |
| R10, C8 | 470k parallel 470 pF | interstage network (`updateInterstageFilter`) |
| R11 | 470k to ground (V2a grid) | interstage network |
| R12 | 100k plate, V2a | V2 pair solver `Ra` |
| R9 | 820R cathode, unbypassed | V2 pair solver `Rk2a` |
| V2b | grid on the V2a plate (DC-coupled), plate on node X | V2 pair solver, grid current loads R12 |
| R13 | 100k cathode, V2b | V2 pair solver `Rk2b` |
| R15 | 33k slope | tone stack |
| C10 | 470 pF treble | tone stack |
| VR3 | 220k lin, Treble | tone stack |
| C11 | 0.022 uF bass | tone stack |
| VR5 | 1M log, Bass | tone stack |
| C12 | 0.022 uF middle | tone stack |
| VR4 | 22k lin, Middle (wiper to C12) | tone stack |
| R14 | link (wire) | treble wiper to master |
| VR2 | 1M log, Master Volume | master scale, taper vol x (0.2 + 0.8 vol) |
| R8, C21 | 10k 1 W, 50 + 50 uF | supply nodes, see below |

V1 and V2 are 12AX7 (ECC83), modelled with the 12AX7 tables of `Triode12AX7.h`. M88 adds
C2 100 pF from the first-stage plate to its cathode, which M81 does not show; the model
follows M81 (with the cathode bypassed, C2 would act as a plate shunt with a pole near
40 kHz).

## Supply nodes and DC operating points

The preamp stages run on fixed supply nodes taken from the M81 voltage table (master volume
columns, "all voltages are average only"): node 5 (R4, R7) and node 6 (R12, V2b plate). They
follow the MODEL switch.

| Point (M81) | 2204 table | 2204 model | 2203 table | 2203 model |
|---|---|---|---|---|
| 5: supply, first stage and cold clipper | 256 V | 256 V (set) | 280 V | 280 V (set) |
| 6: supply, V2a and V2b | 264 V | 264 V (set) | 290 V | 290 V (set) |
| 3: first-stage cathode | 1.6 V | 1.61 V | 1.75 V | 1.77 V |
| 4: first-stage plate | 192 V | 196.3 V | 210 V | 214.4 V |
| 1: cold-clipper cathode | 2.4 V | 2.38 V | 2.6 V | 2.62 V |
| 2: cold-clipper plate | 230 V | 232.2 V | 250 V | 253.8 V |
| 7: V2a cathode | 0.9 V | 0.89 V | 1.0 V | 0.99 V |
| 8: V2a plate | 150 V | 155.2 V | 165 V | 169.6 V |
| 9: V2b cathode | 152 V | 155.4 V | 167 V | 169.9 V |

`brit_lead_preamp_tests` checks points 1-4, 8 and 9 for both models within 4 %. The preamp
nodes do not sag with the power supply; their DC currents load the 2203 supply model as
constant currents (`PowerampEL34::kPreampXCurrent`, `kPreampV1Current`).
