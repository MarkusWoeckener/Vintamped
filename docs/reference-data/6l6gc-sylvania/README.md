# 6L6GC law fit (Sylvania table values)

Source: Sylvania 6L6GC typical operation (1959 data), as tabulated in the TubePad 6L6GC
chart (qsl.net/wd4nka/TOOLS/Manual/6l6gc.html, data source "Syl-59"). Only the numbers are
stored here (`data.json`).

Used rows:

- Class A1, single valve: 250/250/-14 V (2.5k, 6.5 W), 300/200/-12.5 V (4.5k, 6.5 W),
  350/250/-18 V (4.2k, 10.8 W): Ia, Ig2 (zero and max signal), gm, rp, power.
- Class AB1, push-pull pair: 330/330/-24 (3.8k, 31.5 W), 400/300/-25 (6.6k, 34 W),
  450/350/-30 (6k, 50 W), 360/270/-22.5 (3.8k, 18 W and 6.6k, 26.5 W), 450/400/-37 (5.6k,
  55 W): zero- and max-signal pair currents, power. The grid drive is the printed peak
  grid-to-grid signal divided by two.
- Not used: the cathode-bias rows, the ultra-linear row and the class AB2 rows.

The 450/400/-37 V row has weight 3 (`"weight"` in `data.json`): it is the 6L6GC rating
row closest to the operating point of the Blackface '65 2x12 (460 V anodes, 458 V
screens, -52 V bias). Without it, the fit splits the difference between the 330 V and
450 V rows, which the table does not place on one law.

Law and method: as `../6v6gt-rca/README.md` (`fit.py` is that script with a per-row
grid drive and row weights). Header: `src/dsp/circuits/poweramps/Tube6L6GC.h`.

Result (`fit_residuals.txt`): class A anode currents within 3 %, gm within 7 %, rp within
20 %; AB1 powers within 14 % (3 % on the weighted row); zero-signal pair currents within
24 %; screen currents from -37 % to +62 %.

Run: `pip install numpy scipy && python3 fit.py` (writes `fit_params.json`).
