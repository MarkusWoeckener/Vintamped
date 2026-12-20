# KT66 law fit (GEC table values)

Source: GEC (M-O Valve Co.) KT66 data sheet, issue 4, April 1963, pages 1-3
(URL and SHA-256 in `../third-party-sources.md`). Only the numbers are stored here
(`data.json`).

Used rows:

- Tetrode characteristic at Va 250 V, Vg2 250 V, Vg1 -15 V: gm 7 mA/V, ra 22.5k.
- Triode connection: zero-signal cathode currents of the class A and class AB1 rows
  (250 V / -20 V, 400 V / -38 V, 250 V / -19 V, 400 V / -38 V) and the triode characteristic
  (250 V / -15 V: gm 7.3 mA/V, ra 1.3k). They constrain the space current at Vg2 = Va.
- Tetrode class AB1 push-pull, cathode bias: zero signal Va 415 V, Vg2 300 V, Vg1 -27 V,
  Ia 2x 52 mA, Ig2 2x 2.5 mA; maximum signal Va 390 V, Vg2 275 V, 8k anode to anode, 30 W,
  Ia 2x 62 mA, Ig2 2x 9 mA. The bias at maximum signal follows from the 500 R cathode
  resistor of each valve: -(62 + 9) mA x 500 R = -35.5 V.

Law and method: as `../6l6gc-sylvania/README.md` (`fit.py` is that script with the triode
rows added and the push-pull row simulated at the printed maximum-signal voltages). Header:
`src/dsp/circuits/poweramps/TubeKT66.h`.

Result (`fit_residuals.txt`): tetrode gm -1.7 %, ra +14 %; AB1 zero-signal pair current
+3.3 %, screen current +1.6 %, power 30.6 W (+2 %); maximum-signal anode current -11 %,
screen current +18 %; triode cathode currents -11 % to +8 %, triode gm -9 %, ra -10 %.

Run: `pip install numpy scipy && python3 fit.py` (writes `fit_params.json`).
