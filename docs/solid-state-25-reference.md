# Solid State '85 1x10 (after the June 1985 Sidekick Reverb 25 drawing): schematic position -> model

The model follows the factory drawing "SCHEMATIC-SIDEKICK-25-REVERB", dated JUN 1985 (the
made-in-Japan 25 W solid-state combo with spring reverb, one 10" speaker). Code:
`src/dsp/circuits/SolidState25Amplifier.h` (input jack to speaker terminal),
`src/dsp/circuits/solidstate/OpAmpNetwork.h` (nodal solver for the op-amp stages) and
`src/dsp/circuits/poweramps/SolidState25PowerSupply.h` (unregulated +/- supply). Tests:
`tests/test_solid_state_25.cpp`.

## References

- **[F]** Factory drawing "SCHEMATIC-SIDEKICK-25-REVERB", JUN 1985 (URL and SHA-256 in
  `reference-data/third-party-sources.md`; not stored in the repository). All part numbers
  and values below are read from it.
- **[P]** Fender replacement parts list, June 1985, and dealer letter of 12 July 1985 for the
  Sidekick series (same table): reverb pan SR01542C, power transformer "SK-25, 20VC",
  footswitch FT-1.
- **[M]** Mitsubishi M5218 dual op-amp data: gain-bandwidth 7 MHz, slew rate 3 V/us, open-loop
  gain 110 dB.

## Preamp (op-amp stages, +/-15 V)

| Schematic position | Value | Model | Source |
|---|---|---|---|
| INPUT 1 / INPUT 2 | R1, R2 33k; INPUT 1 uses both in parallel, INPUT 2 is the R2/R1 divider | Input 1: 16.5k source; Input 2: half the voltage behind 16.5k | [F] |
| Input node | C1, R3 470k, C2 10p, D1/D2 to the 15 V rails | D1/D2 omitted (they conduct only beyond the rails) | [F] |
| IC1a gain stage | non-inverting; T feedback R4/R5 10k, C3 33p; tap R7 100, C5 4.7u, GAIN R9 10k (rheostat) | | [F] |
| VOLUME R8 10k | wiper to ground; one end via R6 3.3k + C4 10u from IC1a (-), the other end on node X after C6 10u + R10 1k | both halves are part of the network | [F] |
| IC2a active EQ | R11 6.8k into (+), R12 6.8k \|\| C7 1n feedback; BASS, MIDDLE, TREBLE 50k from (+) to (-) | | [F] |
| BASS resonator | C8 10u + gyrator C9 0.1u, R16 1k, R17 27k (about 2.7 H, 31 Hz) | gyrator with its own follower op-amp | [F] |
| MIDDLE resonator | C10 0.15u + gyrator C11 47n, R18 1k, R19 33k (about 1.55 H, 330 Hz) | as above | [F] |
| TREBLE shelf | C12 68n + R20 820 | | [F] |
| Clipper | R21 1.5k, C13 0.1u, D3/D4 DS442 anti-parallel to ground, R23 22k | silicon small-signal diode, Is 2.52 nA, n 1.752 (1N4148 class, DS442 data not found); scalar Newton per sample | [F] |
| Presence stage IC3 | inverting; R22 10k (dry) and R69 10k (reverb) in; T feedback R24/R25 10k, C14 100p; tap R26 2.2k, C15 22n, PRESENCE R27 50k (rheostat) | | [F] |
| Pre-out / power-in | C16 10u, R28 680, R29 10k; loop jacks without plug | | [F] |
| MASTER | C17 1u, R30 50k linear, C18 1u, R31 5.6k, R32 47k \|\| C19 100p | | [F] |

Op-amps: ideal inside their linear range, output swing +/-13.5 V on the +/-15 V zener rails
(assumed: 1.5 V headroom, M5218 data give the swing only for +/-15 V supplies with 10k
load), slew rate 3 V/us [M]. Each op-amp stage is one linear nodal network with trapezoidal
capacitors; an op-amp that reaches its swing or slew limit is held there until its input
difference reverses (active-set iteration, inverses cached per clamp state).

Pot tapers: "RA" on the drawing is reverse audio,
"L" linear. For an RA pot the resistance from the lug the wiper touches at rotation 0 follows
1 - audio(1 - x). VOLUME: the X-to-wiper part; GAIN and PRESENCE: the rheostat part left in
circuit falls as audio(1 - x), so the IC1a and presence gains rise evenly in dB over the
rotation (IC1a: about 19 to 50 dB, 1.6 to 4.3 dB per tenth of the rotation); BASS and
TREBLE: the share from the cut end. MIDDLE, MASTER and REVERB are linear. Q1
(2SK30, turn-on mute) is off in normal operation and omitted.

## Reverb

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Driver | R56 10k from the clipper node; non-inverting, R58 18k \|\| C33 1n over R57 1k + C32 3.3u (gain 19) | | [F] |
| Bridge drive | inverter R59/R60 10k, paralleled buffers, 2x (270 \|\| 270) = 2x 135 ohm, C34 1u in series with the input coil | | [F] |
| Pan | SR01542C | not documented: the project's 4AB3C1B tank model (input coil 0.81 ohm, 1.27 mH) stands in, its output scaled by 45 (fitted, see below) | [P] |
| Recovery | non-inverting, R65 10k \|\| C36 2.2n over R66 4.7k (gain 3.1); C35 3.3n across the output coil omitted | | [F] |
| REVERB | C37 1u, R67 2.2k, R68 10k linear (the footswitch shorts its top to ground), C38 1u, R69 10k into the presence stage | | [F] |

The recovery stage has a gain of only 3.1 and the wet signal enters the presence stage
through the same 10k as the dry signal, so the original pan delivers far more output than
the 4AB3C1B (6.5 mV at its rated 28 mA, made for a tube recovery stage of about 50x). The
proxy output is therefore scaled by 45 (+33 dB): at REVERB 10 the tail returns about as loud
as the dry signal (-0.6 dB in the test), at REVERB 5 about 7 dB lower.

The tank runs decimated (2x at 96 kHz, 4x at 192 kHz) behind a 6 kHz anti-aliasing filter.

## Power amplifier

| Position | Value | Model | Source |
|---|---|---|---|
| Input | Q2/Q3 long-tailed pair, Q4 tail source, Q5 driver, Q7 VAS with Q6 current source | not modelled transistor by transistor | [F] |
| Feedback | R44 47k \|\| C24 100p, R37 1k + C21 4.7u | closed-loop gain 48 (33.6 dB), C21 corner 34 Hz | [F] |
| Output | quasi-complementary Q8/Q10 (2SD438 + 2SD313) and Q9/Q11 (2SB560 + 2SD313), R46/R47 0.5 ohm | swing = rail - 1.65 V - 0.5 ohm x load current | [F] |
| Zobel | R48 10 ohm + C25 47n | | [F] |

The power amplifier is one op-amp loop whose open-loop gain-bandwidth lies far above the
audio band; it clips at the rail-dependent swing above. The speaker current (Re, Le of the
cabinet driver and the plugin's motional EMF) is solved with it. Output power into 8 ohm,
440 Hz: 25.1 W at 5 % THD (rated 25 W).

## Supply

| Position | Value | Model | Source |
|---|---|---|---|
| Transformer | "SK-25, 20VC", centre-tapped | 20-0-20 V AC at 120 V / 60 Hz mains (assumed from "20VC" and the 35 V capacitors) | [P] |
| Rectifier | D15 bridge | 0.9 V per diode | [F] |
| Reservoir | C30/C31 3300 uF 35 V | | [F] |
| Preamp rails | R53/R54 270 ohm, 15 V zeners, 100 uF; R51/R52 220 ohm, 100 uF | constant 15 V; zener and LED currents load the main rails | [F] |

The transformer source resistance (1.9 ohm, referred to the half winding) is fitted to the
25 W rating at 5 % THD; the transformer data are not published. Idle rails of the model:
+26.2 / -26.3 V. At full drive the positive rail sags to about 19 V.

## Controls

VOLUME, GAIN, TREBLE, MIDDLE, BASS, PRESENCE, REVERB, MASTER, INPUT 1 / INPUT 2 and the REVERB
footswitch, as on the original. The front-panel order in the plugin follows the drawing's
control list.

## Cabinet

Factory cabinet "Solid State 1x10": the original's own open-back box, simulated like all
factory cabinets (`simulated-cabinets.md`), IR and speaker load from the same simulation.

- **Box:** outer 16 W x 15.25 H x 8.25 D in (406 x 387 x 210 mm), a seller's tape
  measurement of a Sidekick Reverb 25. Shell, baffle, back panels, chassis and speaker position
  are estimates (`research/speaker-116/params/cabinets.md`, section 11). Gross inner volume about
  25 l; with the open back it sets no air spring.
- **Speaker:** the drawing only notes "same as SK20"; the original is a Fender-labelled 10" 8 ohm
  driver of Japanese manufacture without published data. The simulation uses a Jensen C10R
  (8 ohm, 25 W), the same driver as the Blackface 1x10.
