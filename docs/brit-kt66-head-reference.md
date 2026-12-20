# Brit KT66 '65 Head: sources, values and assumptions

Two-channel KT66 head without tremolo. Code: `src/dsp/circuits/preamps/BritKT66HeadPreamp.h`,
`src/dsp/circuits/poweramps/PowerampBritKT66Head.h`, `TubeKT66.h`, `NFBNetworkBritEL34.h`
(`NFBNetworkBritKT66Head`), `BritEL34PowerSupply.h` (GZ34 option). Tests:
`tests/test_brit_kt66_head.cpp` (`brit_kt66_head_tests`).

## Sources

- Marshall drawing "JTM 45 / Basic schematic for Marshall trem amps, types 1961, 1962, 1987/T",
  https://www.drtube.com/schematics/marshall/jtm45tr.gif (74192 bytes, SHA-256
  `c27eff2376373c6d3dfb98de0ce6b3212f4b5c5f67928b73e19c8a5bdf9d322f`). The head without
  tremolo is this chassis without the tremolo valve; the drawing's gain stage / cathode
  follower V3 is V2 here. The drawing's note on a later revision (1N4007 diodes and EL34 when
  the rectifier valve is not fitted) is not modelled.
- GEC KT66 data sheet, issue 4, April 1963 (table values, `reference-data/kt66-gec/`).
- Replacement-part data (used where the drawing prints no value): Hammond 291KX mains
  transformer (listed replacement for this amp), Hammond 159Q choke, Hammond 1750Q output
  transformer (drop-in for the Drake 784-103, as on the Brit KT66 Tremolo '62).

## Circuit as drawn

| Part | Value |
| :--- | :--- |
| V1 (both channels) | ECC83, 100k plates, one shared cathode 820 R \|\| 250 uF, 68k / 68k grid feed per channel |
| Volume network | .02 uF into LOUDNESS I / II (1M), 100 pF bright capacitor on LOUDNESS I, 270k mixers, 500 pF across the LOUDNESS I mixer |
| V2a | 100k plate, 820 R cathode, no bypass capacitor |
| V2b | cathode follower, 100k to ground |
| Tone stack | 270 pF, TREBLE 250k, slope 56k, 2x .02 uF, BASS 1M, MIDDLE 25k |
| Phase inverter | ECC83 long-tailed pair, .02 uF input, 1M grid resistors, 470 R, 10k tail, 82k / 100k plates, 47 pF across the plates |
| Grid coupling | .1 uF, 220k bias feed, no grid stoppers |
| Output valves | 2x KT66, screens 1k 2 W common + 470 R 1 W each |
| Feedback | 27k from the 16 R tap, PRESENCE 5k with .1 uF |
| Supply | GZ34, 350-0-350 V, 32 uF reservoir, 20 H choke, 32 uF anode / screen node (output transformer centre tap after the choke, as drawn), 8.2k 1 W to the phase inverter node (16 uF), 10k 1 W to the preamp node (16 uF) |

## Assumptions (not printed)

- Pot tapers: audio for LOUDNESS I / II, TREBLE, BASS, MIDDLE; PRESENCE linear.
- Mains transformer Hammond 291KX: 707.1 V CT no load, DCR 51.54 R (HT), primary 4.862 R,
  referred to the secondary at 240 V mains.
- Choke resistance 100.2 R (Hammond 159Q); inductance 20 H as printed.
- Output transformer: 8k anode to anode, 38 H, core knee from the 1750Q rating (50 W, < 1 %
  at 70 Hz).
- Bias: the bias network is not readable on the scan; idle set to 17.5 W anode dissipation per
  KT66 (70 % of the 25 W rating), -47.1 V.
- Phase inverter input: .02 uF into 1M to ground instead of the bootstrapped tail node.
- Feedback loop: closed with a one-sample delay at >= 176.4 kHz (the oversampled rate; with
  oversampling off the output stage runs substeps up to that rate).

## Verification (brit_kt66_head_tests)

| Quantity | Chart | Model |
| :--- | :--- | :--- |
| GZ34 cathode | 450 V | 453.5 V |
| KT66 plate / screen | 430 / 440 V | 444.3 / 439.1 V |
| Phase inverter node | 380 V | 377.3 V |
| Preamp node | 310 V | 323.6 V |
| V1 plate / cathode | 220 / 1.6 V | 217.5 / 1.74 V |
| V2a plate / cathode | 190 / 1.1 V | 181.1 / 1.17 V |
| Cathode follower | 190 V | 181.6 V |
| PI plates / cathode | 250 / 40 V | 254.4 / 246.2 / 40.0 V |

Tone stack within 0.1 dB of an independent nodal analysis; feedback network within 0.01 dB of
its analytic response; output power at full drive (440 Hz, 8 R) 47 W, above the 30 W GEC
rating for a sine below clipping.

## Factory cabinet

Brit 25W 4x12 (simulated, Celestion G12M Greenback). The 1960 cabinets of the time of the
drawing were loaded with Celestion G12 alnico speakers (15-20 W) until late 1965 / early 1966,
then with ceramic G12M; the plugin has no alnico 4x12, so the factory cabinet is the
Greenback 4x12.
