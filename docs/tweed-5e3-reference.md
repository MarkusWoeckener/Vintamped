# Tweed '57 1x12 (after the 5E3 schematic): schematic position -> model

The model follows the Fender 5E3 factory drawing (tweed narrow-panel combo, 12AY7 + 12AX7,
2x 6V6GT, 5Y3GT, one 12" speaker). Code: `src/dsp/circuits/poweramps/Tweed5E3Network.h`
(input jacks to 6V6 grids), `src/dsp/circuits/Tweed5E3Amplifier.h` (output stage, transformer,
supply coupling) and `src/dsp/circuits/poweramps/Tweed1x8PowerSupply.h` (5Y3 supply ladder,
5E3 values). Tests: `tests/test_tweed_5e3.cpp`.

## References

- **[F]** Fender 5E3 factory drawing as annotated by R. Robinette (URL and SHA-256 in
  `reference-data/third-party-sources.md`). All component values below are read from it.
- **[V]** Typical 5E3 voltages, Weber layout as published by R. Robinette
  (robrobinette.com, "5E3_Voltages"): B+1 370 V, B+2 318 V, B+3 247 V; 6V6 anodes 362 V,
  screens 317 V, cathode 20 V; V1 anodes 135/138 V, cathode 1.9 V; V2A cathode 1.2 V; V2B
  anode 200 V, cathode 45 V.
- **[HE]** Hammond 1750E, drop-in replacement for the original output transformer (Fender
  part 50246): 8500 ohm CT : 8 ohm, 15 W, < 1 % distortion at 70 Hz, primary DCR 150 + 150 ohm,
  secondary 0.45 ohm, primary inductance 24.0 H, printed leakage 469.2 mH (primary, secondary
  shorted).
- **[HP]** Hammond 290BBX, replacement power transformer: 710 V CT at 115 mA, no-load 759.9 V
  CT at 120 V mains, HV DCR 204.4 ohm, primary DCR 3.49 ohm.
- **[R]** RCA 6V6GT fit (`reference-data/6v6gt-rca/`), GE 12AY7 and 12AX7 tables
  (`reference-data/ge12ay7/`, `reference-data/ge12ax7/`); interelectrode capacitances RCA:
  12AY7 g-p 1.3 pF, g-k 1.3 pF; 12AX7 g-p 1.7 pF, g-k 1.6 pF.
- **[J]** Jensen P12R product page and chart (`reference-data/tweed-1x12-cabinet/`).

## Preamp and phase inverter (`Tweed5E3Network.h`)

One nodal network with ten nonlinear ports (discrete-K, Newton per sample), as the Class-A 15.

| Schematic position | Value | Model | Source |
|---|---|---|---|
| Four input jacks | 68k/68k per channel, 1M leak | high jack: 34k; low jack: 68k/68k divider (V/2 behind 34k); Y cable feeds both channels | [F] |
| V1 12AY7 (Normal, Bright) | shared cathode 820 R \|\| 25 uF, anodes 100k from B+3 | GE 12AY7 table | [F], [R] |
| Coupling to the volume pots | 0.1 uF to the pot **wiper** | | [F] |
| Normal / Bright volume | 1M audio; one end ground, other end V2A grid | both pots load the V2A grid (no separate grid leak); the unused channel's anode load sits on it through its pot | [F] |
| Bright cap | 500 pF from the Bright wiper to the top of the tone pot | | [F] |
| Tone | 1M audio; wiper V2A grid, bottom 0.005 uF to ground | | [F] |
| V2A 12AX7 | cathode 1500 \|\| 25 uF, anode 100k | GE 12AX7 table | [F] |
| V2A -> V2B | 0.02 uF | | [F] |
| V2B cathodyne | grid leak 1M to the 1500/56k junction; anode 56k; cathode 1500 + 56k tail | | [F] |
| Output coupling | 0.1 uF (anode side), 0.1 uF (cathode side), 220k leaks, 1500 grid stoppers | grid current: project square law, 1 mA at 1 V | [F] |

Pots use the project's audio taper (`pedals::taper::audio`). The two volumes interact as in
the original: with the Bright channel played, turning up the unused Normal volume lowers its
level by about 5 dB (test). The bright cap lifts the 3 kHz / 300 Hz tilt of the Bright channel
by 2.4 dB against the Normal channel at volume 0.3 and tone 0.5; an independent passive solve
of the same network gives 2.5 dB.

## Output stage (`Tweed5E3Amplifier.h`)

| Position | Value | Source |
|---|---|---|
| 2x 6V6GT | common cathode 250 R 5 W \|\| 25 uF; screens on B+2 without resistors | [F], law [R] |
| Negative feedback | none | [F] |
| Output transformer | 8500 CT : 8 ohm, Lp 24.0 H, DCR 150 + 150 / 0.45 ohm, core knee from the 15 W / 70 Hz / 1 % rating | [HE] |
| Leakage inductance | 46.92 mH (primary) | see below |
| Primary capacitance / core loss | 250 pF anode to anode / 25 x Zaa | estimates as the Tweed 4x10 (`tweed-ot-parasitics.md`) |

The 1750E sheet prints 469.2 mH leakage, but its own measured response (8.5k source, 8 ohm
load) is flat within 0.1 dB beyond 7 kHz, which needs 20-50 mH; 469 mH would put -3 dB at
5.8 kHz. The model uses 46.92 mH. Newton unknowns: anode-to-anode primary voltage, common
cathode voltage and speaker current; each anode sits behind its half of the primary copper.
The voice coil (Re, Le) of the active cabinet is part of the solve; its motional back-EMF
comes from the speaker model.

Output power into 8 ohm resistive, 440 Hz, Bright volume full: 13.1 W at 5 % THD (rating
15 W), about 14 W fully saturated.

## Supply (`Tweed1x8PowerSupply.h`, 5E3 parameters)

| Position | Value | Source |
|---|---|---|
| Rectifier | 5Y3GT (the 5F1 law) | [F] |
| Power transformer | 759.9 V CT no-load at 120 V mains, scaled to the mains; winding resistance 102.2 ohm per half plus the primary referred | [HP] |
| Mains | 110 V | see below |
| B+1 (OT centre tap) | 16 uF | [F] |
| B+1 -> B+2 (screens) | 5000 ohm, 16 uF | [F] |
| B+2 -> B+3 (preamp, PI) | 22k, 16 uF | [F] |

At 120 V mains the 290BBX data give B+1 398 V, about 8 % above [V]; 110 V mains, the line
voltage of the era, gives 364 V. Model idle point against [V]: B+1 363.9 (370), B+2 316.3
(318), B+3 229.2 (247), 6V6 anode 357.5 (362), cathode 19.8 (20), V1 cathode 1.93 (1.9),
V2A cathode 1.22 (1.2), V2B anode 185.3 (200), V2B cathode 45.1 (45) V. The stage currents of
[V] itself (3.9 mA through the 22k) give 233 V at B+3, not 247 V; the test allows 10 % there.

## Controls

Normal volume, Bright volume, Tone and the four input jacks; no master, no presence, no
negative feedback, as in the original. In the plugin: NORMAL VOLUME, BRIGHT VOLUME, TONE and the
INPUT selector.

## Cabinet

Factory cabinet "Tweed 1x12": one Jensen P12R, 8 ohm, in the simulated open-back 1x12 (see
`simulated-cabinets.md`). Driver inputs: Re 6.05 ohm, Le 0.5 mH, Bl 5.53 Tm, Mms 25.2 g,
Cms 157 um/N, Qms 13.07; the output stage sees the linear T/S equivalent of the same
simulation. Reference curve: `reference-data/tweed-1x12-cabinet/`.

## Not modelled

Heater hum, 5Y3 warm-up, the extra speaker jack, component tolerances.
