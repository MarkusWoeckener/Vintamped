# Frozen before fitting: Tung-Sol 5881 nominal device

Source: Tung-Sol 5881, 1962-06-01, https://frank.pocnet.net/sheets/127/5/5881.pdf.
SHA256 b9fdc643bb11b52ccc2fae074f36eec73a0ce7f7e5ecc22d666ec170bfda7e3c.

- Printed page 1 nominal currents/derivatives remain validation-only: Ia 5%, Is max(10%,0.25mA), gm and rp 10%.
- Printed AB1/AB2 zero-signal pair currents remain validation-only: 10%, divide by two for a single tube.
- Entire page 4 Vg=-5/-15 plate curves, Vs=200 Vg=0 curve and page 6 Vg=-40 UL curve are validation-only. Alternate points of the clearly marked Vg=0 screen trace are validation-only.
- Digitized validation currents: Ia max(10%,2mA), Is max(20%,2mA). The 1800-pixel rendering has approximately 1.21px/mA in page 4 upper; 2mA is 2.42px. This is fixed before fitting.
- Finite current and consistent partial derivatives with respect to grid/plate/screen; physical unpowered/cutoff behavior. No embedded circuit load line or nonzero floor. No blanket monotonicity forcing across the positive-grid secondary-emission knee or screen-current fall.
- The voltage/current similarity law is a candidate, not assumed accuracy. Test variable-screen and UL measurements independently. High-screen Is remains extrapolation unless independent evidence becomes available.
- Failure stays failure; no use of validation points in calibration or threshold widening after fitting. Root independently checks integration and delivery.
