# GE 12AX7 plate-current table

Source: General Electric 12AX7 ET-T509B, June 1953, pages 1 and 3,
https://www.r-type.org/pdfs/12ax7.pdf (not stored here, see `../third-party-sources.md`).
The table is the average manufacturer characteristic, not a measured specimen; it describes
static plate current only (no grid current, capacitance, ageing or thermal behaviour).

Used by the Tweed 4x10 (V1, V2 and phase inverter) and the Class-A 30 phase inverter through
`wdf::makeDataSheet12AX7Params()`. The other amps use the Koren 12AX7 law.

## Data and construction

- `ge12ax7-points.json`: 65 page 3 plate-curve samples, 44 training / 21 held out.
- `ge12ax7-extra.json`: one zero-grid low-current training point near the axis and 10
  held-out low-current points. Source pixels and reading estimates (+-2 V horizontal,
  +-0.02 mA vertical) are kept.
- `sample-ge12ax7.py` reproduces the selection; `ge12ax7-points-meta.json` records source
  pixels, the affine axis correction and source hashes.

`generate.py` builds a 256x256 float current table over Vgk -30..+6 V and Vpk 0..500 V. At
each training current level monotone PCHIP interpolates plate voltage against grid voltage;
these current contours are inverted with monotone PCHIP. The page 1 nominal points are not
training data; they are checks.

## Continuation outside the printed curves

- Below the lowest contour (0.207 mA): power-law continuation to zero current, matching
  that contour's value and slope; checked by the 10 low-current held-out points near
  0.121 mA.
- An upper monotone envelope removes crossings of neighbouring sub-microamp tails (largest
  change 0.36 uA, below the 20 uA reading uncertainty).
- Above the highest contour: constant plate conductance from the two highest zero-grid rows
  (0.0208 mS).
- Grids below -5 V: the complete curve translated by the nominal mu of 100.
- Positive grids: continuation of the zero-grid current with a non-negative,
  monotone-enveloped derivative. Grid current is modelled separately in the circuits.
- Outside the table: linear continuation of edge value and edge gradient; zero current for
  Vpk <= 0 or Vgk < -30 V.

## Checks

`python docs/reference-data/ge12ax7/generate.py` (NumPy, SciPy) asserts finite non-negative
values, zero current at zero plate voltage, monotone current in both variables over all
65536 entries, held-out errors within max(10 %, 20 uA) and both nominal points (Ia 5 %,
gm/rp 10 %). It writes `src/dsp/wdf/DataSheet12AX7Table.h`
(`dsp::wdf::data_sheet_12ax7::table`) and `validation.json`.

| Vpk / Vgk | GE Ia / gm / rp | Table Ia / gm / rp |
|---|---|---|
| 100 / -1 V | 0.5 mA / 1.25 mS / 80 k | 0.501 mA / 1.148 mS / 86.7 k |
| 250 / -2 V | 1.2 mA / 1.6 mS / 62.5 k | 1.198 mA / 1.646 mS / 62.2 k |

The 21 held-out curve points are within 4.55 %; the 10 low-current points within 18 uA
(14.9 %), inside the 20 uA reading allowance. `tests/test_12ax7_curves.cpp`
(`triode_12ax7_tests`) checks the runtime lookup against the same limits;
`tests/test_tweed_pi.cpp` compares the Tweed phase inverter with independent nodal
DC/transient/AC solutions.

The 5F6-A voltage chart is not used to tune the table: its 385 V rail and 220/230 V plate
values imply 3.56 mA and a 52.3 V cathode through the 14.69 k DC return, which does not match
the printed 34 V cathode.

## Runtime evaluation

`wdf::TriodeTableC1` evaluates the 65536 nodes with bicubic Hermite interpolation: node
currents are reproduced exactly, node slopes are monotone PCHIP slopes along each axis, the
cross slope is the mean central difference (zero next to plateaus of the monotone envelope).
Outside the table edge value and gradient continue linearly (C1 at the edge). Inside cells
next to envelope plateaus the patch can have slightly negative slopes (at most 27 nS, deep
cutoff, a few uA); `triode_c1_tests` checks this bound.
