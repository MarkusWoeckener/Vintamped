# 6V6GT law fit (RCA table values)

Source: RCA 6V6GT typical operation, as printed in the RCA receiving tube manuals
(e.g. RCA Receiving Tubes 1950/1956, worldradiohistory.com) and tabulated in the
TubePad 6V6GT chart (qsl.net/wd4nka/TOOLS/Manual/6v6gt.html). Only the numbers are
stored here (`data.json`).

Used rows:

- Class A1, single valve: 180/180/-8.5 V (5.5k, 2 W), 250/250/-12.5 V (5k, 4.5 W),
  315/225/-13 V (8.5k, 5.5 W): Ia, Ig2 (zero and max signal), gm, rp, power.
- Class AB1, push-pull pair: 250/250/-15 V into 10k (10 W) and 285/285/-19 V into 8k
  (14 W): zero- and max-signal pair currents, power.

the maintainer's rule for power valves applies: the table values are the reference. No anode
curve family was digitised; the knee shape is set by the stated powers and max-signal
currents (`fit.py` simulates the single-ended and push-pull load lines with an ideal
transformer and a grid drive whose peak equals the bias).

Law (`src/dsp/circuits/poweramps/Tube6V6GT.h`): space current `G*softplus(Vg1+Vg2/mu)^ex`,
anode knee `va/sqrt(va^2+(kv*Vg2)^2)`, anode slope `1+va/(kl*Vg2)`, the rest of the
space current goes to the screen. Knee and slope scale with the screen voltage
(Child-law similarity of beam tetrodes): the Deluxe Reverb runs its screens at
~410 V, far outside the table (180-285 V).

Result (`fit_residuals.txt`; gated in `tests/test_ab763_complete.cpp`): anode currents
within 3 %, gm within 5 %, rp within 5 %, powers within 4 % except the 180 V row (-8 %).
Zero-signal screen currents scatter by up to 35 % (the table's screen values are not
consistent with a single law); max-signal screen currents within 7 %.

Run: `pip install numpy scipy && python3 fit.py` (writes `fit_params.json`).
