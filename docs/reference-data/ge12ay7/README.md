# GE12AY7 plate-current reference table

Source: General Electric12AY7 datasheet, July1963 printing, average plate
characteristics dated1June1955, pages2–3. Original PDF:
https://www.r-type.org/pdfs/12ay7.pdf
PDF SHA256: 96921c44c235ee95f36debf868eec195b9ecfb0e39edcd28e1f5a933a58f9de0 (not stored
here, see `../third-party-sources.md`). Used by the Tweed 4x10 V1 input stage
(`DualInputStage`, `make12AY7Params()`).

## Reproduction and API
Run `python docs/reference-data/ge12ay7/generate.py` using the versions in
requirements.txt. This generates `src/dsp/wdf/DataSheet12AY7Table.h` and validation.json.
The header exports `dsp::wdf::data_sheet_12ay7::table`, a constexpr256x256 nested
std::array of float currents in AMPERES. Rows span Vgk=-30..6V, columns span
Vpk=0..500V, both inclusive and uniform. Runtime has no Python/SciPy dependency.
Regeneration with the pinned dependencies produces identical data.

## Data and interpolation
JSON points preserve original source pixels, grid voltage, fit/holdout split,
and estimated pixel uncertainty (`ge-points-reviewed.json` holds the reviewed
coordinates).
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

The two lowest 38 uA anchors at Vg0/-0.5 use observed pixels216/224 on row1695.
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
The generator checks the emitted table itself. At 250V/-4V:2.985034mA,
gm1.803418mS and rp25.126656kOhm, compared with GE3mA/1.75mS/25kOhm.
At250V/-8V:10.619097uA, compared with GE approximately10uA.

All24 independent holdouts pass the unchanged10%or10uA absolute-floor limit.
Maximum holdout relative error9.5553%; maximum absolute error27.7219uA;
low-current holdout maximum7.25062uA. All65536 table entries pass the monotonic,
finite and nonnegative checks. Nominal current tolerance5%, gm/rp10%.

All111 source-point comparisons are retained as well. One far-negative corner
(-12V,458.294V) predicts0.331539mA versus calibrated0.300742mA:10.2403% error.
This is slightly above the 10 % point limit. The measured point is followed by an
extrapolated 0.398 mA contour at 460.921 V; that short interval and the table grid cause the
interpolation error.

## Runtime evaluation

`wdf::TriodeTableC1` evaluates the 65536 nodes with bicubic Hermite interpolation (same scheme
as the GE 12AX7, see `../ge12ax7/README.md`): node currents exact, monotone PCHIP node slopes,
linear C1 continuation outside the table, zero current for Vpk <= 0 or Vgk < -30 V.
`triode_12ay7_tests` runs on this evaluation with the limits above.
