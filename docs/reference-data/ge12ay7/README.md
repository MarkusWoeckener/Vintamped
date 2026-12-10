# GE12AY7 plate-current reference table

Source: General Electric12AY7 datasheet, July1963 printing, average plate
characteristics dated1June1955, pages2–3. Original PDF:
https://www.r-type.org/pdfs/12ay7.pdf
PDF SHA256:96921c44c235ee95f36debf868eec195b9ecfb0e39edcd28e1f5a933a58f9de0.
The archived PDF and image overlays are in the Codex task
`work/bassman-20261101/`; no runtime download is needed.

## Reproduction and API
Run `python docs/reference-data/ge12ay7/generate.py` using the versions in
requirements.txt. This generates `src/dsp/wdf/DataSheet12AY7Table.h` and validation.json.
The header exports `dsp::wdf::data_sheet_12ay7::table`, a constexpr256x256 nested
std::array of float currents in AMPERES. Rows span Vgk=-30..6V, columns span
Vpk=0..500V, both inclusive and uniform. Runtime has no Python/SciPy dependency.
The header is frozen after the generator assertions pass; regeneration should
produce identical data with the pinned dependencies.

## Data and interpolation
JSON points preserve original source pixels, grid voltage, fit/holdout split,
and estimated pixel uncertainty. The reviewed-point file corrects misread
vertical grid lines; particularly x289.5 became275.25 on the -0.5V curve.
The upper plot is tilted: zero-current baseline y842(left) to845(right),
upper boundary103to106. Its calibrated current is the nominal row current
multiplied by738/739 plus Vpk*21/(500*739)mA. The lower plot is level.

The main region uses monotone PCHIP interpolation of constant-current contours
and then of plate current versus plate voltage. The actual upper-axis current
shear is applied to upper observations only. Additional -6..-12V curves extend
the measured range. Their sparse contours return to the core continuation
outside their measured negative-grid span; they do not overwrite near-grid
curves. The neighboring -6V and -5.5V characteristics are linearly interpolated
across their half-volt gap. Every generated cell is finite, nonnegative and
monotone in both input voltages; current at zero plate voltage is exactly zero.

The two earliest38uA anchors at Vg0/-0.5 use observed pixels216/224 on row1695.
Their proximity to the axis makes them approximate; these are not precision
measurements. Other38uA training points and all75uA holdout points remain
separate. Holdout points were never used as fitting anchors.

## Explicit continuation outside measured characteristics
The GE approximate cutoff point250V/-8V/10uA constrains a10uA contour below the
lowest38uA measured row. A monotone Hermite segment matches the measured-region
slope at38uA; a power tail matches at10uA and reaches zero at zero plate voltage.
For grids below-12V, the full cutoff characteristic translates with nominal
mu44. Positive-grid plate current uses the zero-grid tangent with a monotone
conductance envelope; GE does not provide positive-grid curves here.
Above the highest measured current, the common conductance0.0485177mS comes
from the last two zero-grid source rows. These are declared continuations,
not measurements of positive-grid saturation, extreme cutoff or high current.
The table calibrates static plate current only; it is not a new measurement
of grid current, capacitance, tube aging, production spread or thermal behavior.

## Measured validation of the generated float32 table
All reported checks evaluate bilinear interpolation of the emitted table,
not just the smooth construction functions. At250V/-4V:2.985034mA,
gm1.803418mS and rp25.126656kOhm, compared with GE3mA/1.75mS/25kOhm.
At250V/-8V:10.619097uA, compared with GE approximately10uA.

All24 independent holdouts pass the unchanged10%or10uA absolute-floor limit.
Maximum holdout relative error9.5553%; maximum absolute error27.7219uA;
low-current holdout maximum7.25062uA. All65536 table entries pass the monotonic,
finite and nonnegative checks. Nominal current tolerance5%, gm/rp10%.

All111 source-point comparisons are retained as well. One far-negative corner
(-12V,458.294V) predicts0.331539mA versus calibrated0.300742mA:10.2403% error.
This marginally exceeds the nominal10% point limit and is reported, not hidden.
Its measured point is followed by an extrapolated0.398mA contour at460.921V;
that compressed interval plus the coarse grid causes interpolation error.
The scan itself has approximately2px uncertainty, but the discrepancy must not
be attributed solely to the scan. This is an explicit boundary limitation;
no claim of sub10% accuracy over every possible bias point is made.

Production integration, coupled-circuit validation and real-host delivery are
performed separately by the parent task. This source table alone is not a
complete Bassman circuit or live-playability acceptance.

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
