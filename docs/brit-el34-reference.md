# Brit EL34 '69: reference and component values

The Brit EL34 '69 follows the Unicord drawings of the Marshall 1959 (100 W) and 1987 (50 W)
listed below. Manufacturer and model names identify the source circuit only.

## Reference revision

| Variant (MODEL switch) | Drawing | Date |
|---|---|---|
| 1959 (default): 100 W, 4x EL34 | Unicord 70-6-11 "Marshall 1959" | July 70 |
| 1987: 50 W, 2x EL34 | Unicord 70-19-11 "Marshall 1987" | July 70 |

Both drawings were read from the scans on drtube.com (URLs and SHA-256 in
[reference-data/third-party-sources.md](reference-data/third-party-sources.md); the scans are
not stored here). The preamp, the phase inverter and the feedback network are the same on both
drawings except for the Normal channel cathode capacitor.

Controls (all original): PRESENCE, BASS, MIDDLE, TREBLE, LOUDNESS I (High Treble channel) and
LOUDNESS II (Normal channel). Four inputs (High Treble I/II, Normal I/II) plus the common
jumper of both channels (input "Both I (Y cable)"). No master volume, as in the original.

## Preamp (`src/dsp/circuits/preamps/BritEL34Preamp.h`)

One nodal network with four ECC83 triodes (V1 both halves, V2a, V2b cathode follower),
solved by Newton on the triode port currents.

| Position | Value |
|---|---|
| Input resistors per channel | 68k / 68k, 1M at the jack |
| V1 High Treble: anode / cathode | 100k / 2.7k \|\| 0.68 uF |
| V1 High Treble: coupling, bright capacitor | 0.0022 uF; 0.005 uF from LOUDNESS I top to wiper |
| LOUDNESS I, LOUDNESS II | 1M (audio taper assumed) |
| Mixer resistors | 470k \|\| 500 pF (High Treble), 470k (Normal) |
| V1 Normal: anode / cathode | 100k / 820 \|\| 250 uF (1959), 320 uF (1987) |
| V1 Normal: coupling | 0.022 uF |
| V2a: anode / cathode | 100k / 820 \|\| 0.68 uF (printed "820 (1K)") |
| V2b cathode follower | grid on the V2a anode, 100k cathode resistor |
| Tone stack | 500 pF, TREBLE 250k, 33k slope, 2x 0.022 uF, BASS 1M rheostat, MIDDLE 25k with the 0.022 uF on its wiper |
| Supply nodes | V1 and V2: 10k + 50 uF each, fed from the phase inverter node |

## Phase inverter, output stage and feedback (`src/dsp/circuits/poweramps/PowerampBritEL34.h`)

| Position | Value | Source |
|---|---|---|
| V3 long-tailed pair | 0.022 uF in, 1M grid resistors, 470 R cathode, 10k tail to the feedback node, 0.1 uF on the second grid | drawings |
| V3 anodes | 82k / 100k, 47 pF across the anodes | drawings |
| Coupling / bias feed | 0.022 uF / 220k | drawings |
| 1959 output valves | 4x EL34, 5.6k grid stopper and 1k screen resistor per valve | 70-6-11 |
| 1987 output valves | 2x EL34, no grid stoppers or screen resistors drawn | 70-19-11 |
| Feedback | 47k from the 16 R tap, PRESENCE 5k (linear assumed) with 0.1 uF on the wiper | drawings |
| Bias | idle at 17.5 W anode dissipation per EL34 (70 % of 25 W): 1959 -40.7 V, 1987 -39.5 V | assumption (bias pot setting not printed) |
| 1959 output transformer | 1.75k a-a, 8.85 H, 100 W | Hammond 1750U (drop-in replacement) |
| 1987 output transformer | 3.2k a-a, 18.3 H, 50 W | Hammond 1750N (drop-in replacement) |

EL34 law, core saturation and voice-coil loading are those of the Brit Lead '81 output stages.
Output power at full drive into 8 R: 1959 about 110 W, 1987 about 57 W.

## Supply (`src/dsp/circuits/poweramps/BritEL34PowerSupply.h`)

| Position | 1959 (100 W) | 1987 (50 W) | Source |
|---|---|---|---|
| Rectifier | 4 silicon diodes as a bridge | 2 silicon diodes, centre-tap full wave | drawings |
| Reservoir (anodes) | 2x 100 uF in series (50 uF) | 2x 50 uF in parallel (100 uF) | drawings |
| Choke | 3 H, 110 R | 5 H, 115 R | 1968-70 part (Dagnall C1999 / Drake 352-114); Hammond 194F |
| Screen node | 2x 100 uF in series, 2x 56k | 50 uF | drawings |
| Phase inverter node | 20k, 50 + 50 uF | 10k + 10k, 50 uF | drawings |
| Mains transformer | Hammond 290HX: 367.8 V rms, 32.4 R | Hammond 290GX: 2x 352.5 V rms, 58.8 R per half | drop-in replacements; DCR from the Hammond drawings |

Idle voltages in the model: 1959 B+ 479 V, screens 475 V, phase inverter node 332 V; 1987 B+
461 V. Plate voltages of 460..490 V are reported for 1968-70 100 W units
(folk.ntnu.no/roef/JTM100.html).

## Cabinet

Factory cabinet "Brit 25W 4x12": four Celestion G12M "Greenback" in the simulated closed 4x12,
wired series-parallel (see `simulated-cabinets.md`).

## Tests

`tests/test_brit_el34.cpp`: tone stack against an independent nodal analysis, preamp DC
consistency, feedback network against its analytic response, idle B+ and bias, full-drive
power, control directions and rate independence.
