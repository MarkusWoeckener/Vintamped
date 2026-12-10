# Nominal GE12AX7 plate-current surface

Primary device source: General Electric12AX7 ET-T509B, June1953, pages1 and3,
https://www.r-type.org/pdfs/12ax7.pdf. The PDF and its page3 rendering are not in
the repo (see `../third-party-sources.md`). Device data supplements the pinned circuit schematic; it does not introduce
a different amplifier revision. This is an average manufacturer model, not a
measured valve specimen or a complete high-frequency/electrothermal device model.

## Data and representation

`ge12ax7-points.json`:65independent page3 plate-curve samples,44training/21held-out.
`ge12ax7-extra.json`: one training zero-grid low-current point close to the axis,
plus10independent held-out low-current points. Their pixel coordinates and
conservative digitization estimates (+/-2V horizontal,+/-0.02mA vertical) are
retained. These estimates are NOT manufacturer production tolerances.
`sample-ge12ax7.py` reproduces the initial selections/centers; metadata records
source pixels, affine axis correction and source hashes. Extra row centers were
independently read after that script, before the interpolation fit was evaluated.

A five-parameter Koren refit was attempted first. Three starts converged to the
same solution; its nominal points passed but held-out errors reached27.01percent
and training errors62.43percent. Negative results remain in task evidence
`work/bassman-20261101/pi/fit-ge12ax7.json`. Merely altering Koren constants was
therefore insufficient for the requested range.

The generated256x256float current table spans Vgk=-30..+6V and Vpk=0..500V.
At each training current level, monotone PCHIP interpolates plate voltage against
grid voltage. These current contours are inverted with monotone PCHIP. The
manufacturer page1 nominal points were not added to the interpolation training;
they are independent acceptance checks. Runtime requires no Python/SciPy.

## Explicit continuation outside printed samples

- Below the first0.207mA source contour: positive power continuation to zero plate
  current, matching that contour's value and slope. This is not a measured cutoff
  curve. The10extra low-current held-out points check it near0.121mA.
- The extrapolated sub-microamp tails can cross between neighboring grid rows.
  An upper monotone envelope removes these unphysical crossings. Its maximum
  change is0.3633microamp, independently bounded below the20microamp scan-reading
  uncertainty and reported in validation.json. This is not a hidden current clamp.
- Beyond the highest printed contour: a positive constant plate conductance
  derived from the highest two zero-grid current rows (0.0208173mS).
- More-negative grids than-5V: translate the complete curve by nominal mu100,
  rather than extrapolate independent contours until they cross.
- Positive grids: continue from zero-grid current and its nonnegative derivative;
  the derivative's upper monotone envelope preserves plate monotonicity.
  Separate grid-current conduction must remain active in the circuit solver.
- Beyond the generated table: recommended integration policy is the same table's
  edge-cell linear continuation, zero current for Vpk<=0 or Vgk<-30. Do not return
  to the old Koren law outside the table. The compiled evidence probe checks120
  boundary/continuation points through Vgk100V/Vpk2000V for finite nonnegative
  current and derivatives. These extreme voltages carry no hardware-fidelity claim.

## Validation before header emission

Run `python docs/reference-data/ge12ax7/generate.py` with NumPy/SciPy. It asserts
finite nonnegative values, exact zero at zero plate, monotonically increasing
current in both variables across all65536float entries, all held-out errors
<=max(10percent,20microamp), and both primary nominal points (Ia5percent,gm/rp10percent).
It validates the actual float32 table and production-style float reciprocal cell
coordinates, not just a plotting function. The generated header is
`src/dsp/wdf/DataSheet12AX7Table.h`, namespace `dsp::wdf::data_sheet_12ax7::table`.

Current compiled-header results:

| Vpk/Vgk | GE Ia / gm / rp | Table Ia / gm / rp |
|---|---|---|
|100/-1V|0.5mA /1.25mS /80k|0.500757mA /1.147644mS /86.658k|
|250/-2V|1.2mA /1.6mS /62.5k|1.198196mA /1.646171mS /62.163k|

The100V point lies exactly on a plate grid line in ideal arithmetic. One-sided
cell slopes differ; validation uses the same floating reciprocal as production.
Central finite-difference slopes average two cells and must not be mistaken for
that actual Newton derivative.

Original21held-out points: maximum4.549percent current error. Extra10low-current
points: maximum18.012microamp (14.94percent) error, within the stated20microamp
reading allowance. `validation.json` contains every prediction, versions and hashes.
Compiled check evidence: task/work/bassman-20261101/pi/ax7-table-check.cpp/.txt.

Integration since0.9.16 explicitly selects makeDataSheet12AX7Params for Bassman V2 and
PhaseInverterTweed only. Other amplifiers retain their existing device model;
make12AX7Params has not been switched globally. Production lookup checks live in
tests/test_12ax7_curves.cpp, and tests/test_tweed_pi.cpp compares the integrated
PI against independent full nodal DC/transient/AC solutions. Delivery and host
measurement details are recorded in docs/releases/0.9.16.md.

## Bassman voltage chart

Do not retune this source-based characteristic to force the34V cathode annotation.
The pinned chart's385V rail and220/230V plate centers imply3.562mA and52.324V cathode
through the actual14.68875kDC return, so chart centers are not mutually consistent.
Manufacturer-based correction may move cathode voltage upward. Circuit KCL and
manufacturer curve checks are separate from that source annotation; see task
`pi/12ax7-assessment.md` for the arithmetic and its limits.

## Runtime evaluation since issue #51

The runtime no longer interpolates the emitted table bilinearly (only C0: gm and gp jumped
at every grid line and made small-signal k2/k3 depend periodically on the operating point).
`wdf::TriodeTableC1` evaluates the same 65536 nodes with bicubic Hermite interpolation:
stored node currents are reproduced exactly, node slopes are monotone PCHIP slopes along
each axis, the cross slope is the mean central difference (zero next to plateaus of the
monotone envelope). Outside the table the edge value and edge gradient continue linearly
(C1 at the edge); zero current for Vpk<=0 or Vgk<-30 as before. Inside cells the bicubic
patch can show slightly negative slopes (at most 27 nS, deep cutoff, Ia of a few uA) where
the monotone envelope has plateaus; gated in `triode_c1_tests`. The validation numbers above
were recorded with bilinear evaluation; `triode_12ax7_tests`/`triode_12ay7_tests` now run on
the C1 evaluation with the unchanged limits.
