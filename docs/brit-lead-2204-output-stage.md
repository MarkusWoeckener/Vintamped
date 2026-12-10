# Brit Lead '81, model 2204 output stage (50 W, 2x EL34): sources and values

Issue #24. On 2026-12-08 the maintainer chose the 2204 (after the Marshall JCM800 2204
schematic) as the reference for the Brit Lead '81. Code:
`src/dsp/circuits/poweramps/PowerampEL34_2204.h`, tests: `tests/test_brit_lead_2204.cpp`.

## Sources

| Key | Source | Content |
|---|---|---|
| M89 | Marshall, "2204 STD Output Stage & PSU", issue 1 19-5-88 CPV, issue 2 18-6-89 CPV (https://www.drtube.com/schematics/marshall/2204pwrm.gif), read on 2026-12-08 | all output-stage components, see below; no voltages, no OT impedance printed |
| M81 | Marshall preamp drawing "JCM800 Lead Series 50W & 100W Preamp" (drawing 1, 24-4-81); index: https://www.drtube.com/marshall-jcm800/ | preamp identical for 2203 and 2204 |
| AB | ampbooks.com, "Marshall JCM800 Model 2204 Power Amp" | 345-0-345 V PT, ~460 V plate B+, ~455 V after the choke, 1k screens, 3.2k Zaa (800 ohm per tube), ~40 mA idle current, ~60 V sag at full drive, 100 uF per choke side, NFB 100k from the 4 ohm tap |
| RR | robrobinette.com, "How the Marshall Plexi, 2204 and JCM800 Amplifiers Work" | 2204 = two EL34, 2203 = four; 1k/5 W screens; 100k NFB from the 4 ohm tap; 22k presence, 4.7k, 0.1 uF; 220k grid leaks |
| HM | Hammond 1750N (replacement for the original 50 W output transformer), dealer data sheet partsconnexion.com; Hammond drawing 1750N (farnell.com/datasheets/4011683.pdf) | 3,200 ohm CT primary, 4/8/16 ohm, 50 W, 70 Hz-15 kHz, primary inductance 18.3 H (1 kHz, 1 V), distortion < 1 % at 70 Hz |

## Values in the model

| Quantity | Value | Source |
|---|---|---|
| Tubes per push-pull side | 1 EL34 (V4, V5) | M89, RR |
| Primary impedance Zaa | 3,200 ohm (800 ohm per tube) | AB, HM (the ticket said "about 3.4k"; both sources give 3.2k) |
| B+ plate / screen rail / PI | 460 V / 455 V / 400 V | AB; PI node as in the 2203 model (shared drawing) |
| Screen resistors | R33/R34 1 kohm 5 W | M89, AB, RR |
| Grid stoppers, leaks, coupling C, snubber | R31/R32 5k6, R24/R25 220k, C14/C16 22 nF, C18 47 pF | M89 (same as the 2203 drawing) |
| Phase inverter | R18 82k, R21 100k, R16 470, R20 10k, R17/R19 1M, C9 22 nF, C15 0.1 uF, R29 10k dropping resistor | M89 (same as the 2203 drawing) |
| Power supply | 4x 1N4007, C23 50+50 uF before, C22 50+50 uF after choke T3; transformer 789-139; bias R26 56k / R27 15k / RV1 22k lin (adjustable) | M89 |
| Idle current | 40 mA per tube | AB |
| Grid voltage | -38.71 V | computed from the idle current and the Mullard table characteristic (#8); AB gives ~-40 V on real curves |
| NFB/presence | R22 100k from the 4 ohm tap (Ye), R23 4.7k, C17 0.1 uF, VR6 22k | M89, AB, RR |
| Sag | 60 V at full drive, tau = 333 ohm x 100 uF ~ 33 ms | AB (source resistance = 60 V / 180 mA current rise at 50 W) |
| Output power | 50 W at full drive (test: 45-60 W) | rated 50 W; AB estimates ~57 W |

## Deliberate deviations and open points

- **Components checked against the 2204 drawing (M89):** all values of PI, grid coupling,
  screens, NFB/presence and supply topology match the model. The drawing prints no DC
  voltages and no transformer impedance; B+, idle current, Zaa and sag stay sourced from
  AB/HM. The bias is adjustable through RV1, so the idle current (40 mA) sets the grid
  voltage.
- **Transformer saturation (#29):** the earlier frequency-independent 420 V limiter would have
  capped the 2204 at ~23 W and the 2203 at ~54 W. It is replaced by flux-dependent core
  saturation (see the section below); the 2204 uses the Hammond 1750N with 18.3 H.
- Not sourced, taken over from the 2203: the 16 kHz leakage-inductance low-pass and the
  voice-coil load factor `kLoadImpedance`.
- The closed loop has 0.7-0.9 dB more feedback in the model than the simple A/(1+A*H),
  because the PI tail current flows back into node F. The test checks this band one-sided
  against the analytic value.

## Transformer core of both Brit Lead output stages (#29)

A transformer core saturates at a fixed magnetic flux, not at a fixed voltage. The flux is
the time integral of the plate-to-plate voltage; at equal power it halves with every octave
up. Code: `src/dsp/circuits/poweramps/OutputTransformerFluxCore.h`, tests:
`tests/test_brit_lead_ot_core.cpp`.

Model: the tubes feed a differential current into Zaa; in parallel sits the magnetising
branch iM(lambda) = lambda/Lp * (1 + (lambda/lambdaKnee)^8). It is solved per sample with the
trapezoidal rule and Newton's method. The 16 kHz low-pass stays as before.

| | 2203 (`PowerampEL34`) | 2204 (`PowerampEL34_2204`) |
|---|---|---|
| Replacement transformer | Hammond 1750U "OUTPUT 100W JMP & JCM 800", 1700 ohm CT (hammfg.com/part/1750U; drawing farnell.com/datasheets/4011642.pdf) | Hammond 1750N, 3200 ohm CT |
| Rated power, band | 100 W, 50 Hz-12 kHz | 50 W, 70 Hz-15 kHz |
| Primary inductance Lp (1 kHz, 1 V) | 8.85 H | 18.3 H |
| Distortion | < 1 % at 70 Hz | < 1 % at 70 Hz |
| Zaa in the model | 1750 ohm (previous value) | 3200 ohm |
| Knee flux lambdaKnee | 1.902 Vs | 1.791 Vs |
| Lower corner Zaa/(2 pi Lp) | 31.5 Hz | 27.8 Hz |

**Assumptions (not sourced):**
- lambdaKnee is set so that the core alone produces exactly 1 % distortion at rated power
  and 70 Hz. That is the data-sheet limit, i.e. the worst transformer that still meets the
  spec. Cross-check: the 2203 core loses 0.65 dB at 100 W and 50 Hz (data sheet: full power
  from 50 Hz, 0/-1 dB).
- The knee curve follows H ~ B^9, a typical characteristic of silicon steel.
- Lp is measured at 1 V. At higher flux the permeability rises, so the real Lp is rather
  larger. The model is therefore rather too soft than too hard in the bass.
- Not modelled: hysteresis, eddy currents, winding resistance (primary DCR about 2 % of Zaa).

**Consequences:**
- At full drive in the midrange the 2203 now delivers 112-120 W instead of 46-52 W.
- The core blocks DC. Unbalanced tube currents no longer appear as DC at the speaker. That
  is why the 2204 test measures 48.1 W instead of 50.0 W at 440 Hz: the 1.9 W were DC.
- At low notes and full drive the core saturates (2203 at 41 Hz: ~62 W, at 82 Hz: ~100 W;
  2204 at 82 Hz: ~42 W).
- Until #43 the 2203 ran on an unsourced 4 % sag supply (up to 120 W). Since #43 its supply
  follows the Marshall drawing, see `docs/brit-lead-2203-power-supply.md` (116 W at full
  drive, manufacturer figure 115 W).
