# Brit Lead '81, model 2203 power supply (100 W): sources and values

The 2203 variant follows the Marshall JCM800 2203 drawings. Code:
`src/dsp/circuits/poweramps/BritLeadPowerSupply.h`, used by `PowerampEL34` (2203). Tests:
`tests/test_brit_lead_supply.cpp`, `tests/test_poweramps.cpp` (test 9). The 2204 supply is
described in `brit-lead-2204-output-stage.md`.

## Sources

| Key | Source | Content |
|---|---|---|
| M88 | Marshall, "2203 STD Output Stage & PSU", issue 6, 7-12-88 (https://www.drtube.com/schematics/marshall/2203pwrm.gif) | power transformer T4145, HT winding with centre tap "Ye - C.T. unused", bridge D2-D5 4x 1N4007 across the whole winding, standby S2, C23 50+50 uF parallel, HT fuse T1A, output transformer centre tap, choke T3, C22 50+50 uF parallel, R35-R38 1k 5 W, R29 10k 1 W -> X. No voltages printed |
| M88P | Marshall, "2203 STD Preamp", issue 4, 19-5-88 (.../2203prem.gif) | node X: C21 50 uF, V2a (R12 100k), V2b plate; R8 10k 1 W -> C21 50 uF: V1a (R4 100k), V1b (R7 100k) |
| MS | Marshall spec sheet 2203/2103, 11/81 (.../2203specs.gif) | "115 W RMS typical power at clipping", 4 % distortion; 170 W at 10 % into 4 ohm; max. 375 W consumption; HT fuse T1A |
| H290 | Hammond 290HX, replacement power transformer for 100 W amps of this type, drawing https://www.hammfg.com/files/parts/pdf/290HX.pdf | 175-0-175 V @ 420 mA; no-load GRY-BLU 370.3 V and ORG-VIO 241.6 V at 120 V on ORG-RED; secondary DCR 21.08 ohm, DCR ORG-VIO 4.830 ohm |
| H194 | Hammond 194F, replacement choke for the 100 W model (Digi-Key listing; values octopart.com) | 5 H @ 120 mA, 115 ohm |
| FOR | forum reports of stock 2203 amps (rig-talk.com, "What's the plate voltage on your Marshall 2203") | idle plate voltage ~480-500 V (earlier models 450-485 V) |

## Values in the model

| Quantity | Value | Source |
|---|---|---|
| Mains | 240 V, 50 Hz on the 240 V tap | M88 (SEL1), UK |
| HT no-load voltage (whole winding) | 370.3 x 240 / 241.6 = 367.8 V RMS | H290 |
| Source resistance | 21.08 + 4.830 x (370.3/241.6)^2 = 32.43 ohm | H290 (cross-check: 370.3 - 0.42 A x 32.43 ohm = 356.7 V ~ rated 356 V) |
| Rectifier | bridge, 2 diodes conduct in series, 1N4007 IS 7.03 nA, N 1.808, RS 34 mohm | M88; SPICE model from LTspice `standard.dio` (0.91 V at 1 A, data sheet max. 1.1 V) |
| C23 / C22 | 100 uF each (50+50 uF parallel) | M88 |
| Choke T3 | 5 H, 115 ohm | H194 |
| R29 / C21 (X) | 10 kohm / 50 uF | M88, M88P |
| R8 / C21 (V1) | 10 kohm / 50 uF | M88P |
| Loads | plate currents -> C23, screen currents -> C22, PI current from the model + 2.90 mA (V2a, V2b) -> X, 0.92 mA (first stage, cold clipper) -> V1 node | tube currents of the model; preamp currents from the operating point of `BritLeadPreamp` |
| Idle current | 44.77 mA per EL34 (bias pot RV1 at -39.64 V) | bias setting |

## Results

| | Model | Reference |
|---|---|---|
| Idle plate B+ | 477.0 V (mean), 16 V ripple (peak-to-peak, 100 Hz, common mode) | ~480-500 V (FOR) |
| Screen rail / node X at idle | 473.2 / 405.0 V | |
| Full drive 440 Hz (16 V input) | 116.3 W, B+ 436.5 V | 115 W typical at clipping (MS) |
| Sag at full drive | 40.5 V (8.5 %), recovery through transformer, C23, choke and C22 | |

## Assumptions (not sourced)

- Power transformer as an ideal voltage source with winding resistance; leakage inductance
  and magnetising current are not specified and are missing. Constant mains voltage.
- Hammond replacement parts instead of the originals (Drake T4145, original choke); no data is
  published for the originals. Older chokes of this maker had 3 H / 110 ohm.
- The preamp runs on fixed supply nodes from the voltage table of its drawing
  ([brit-lead-preamp.md](brit-lead-preamp.md)); only its DC currents load the supply.
- The bias voltage comes from a separate winding (D1, R30 27k, C19/C20) and stays ideal.
- The output transformer has no winding resistance; the plate sees B+ minus Ia x 875 ohm.
