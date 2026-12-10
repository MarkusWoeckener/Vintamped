# BlueAlnico2x12 (AC30 preset): Celestion Blue manufacturer-curve proxy (#21)

Same method, generator and limits as `../v30-cabinet/README.md`.

- Data: `../celestion-blue-response.csv`, the Celestion Blue 8-ohm curve already
  digitized for the Bluesbreaker cabinet (61 points from
  https://celestion.com/wp-content/uploads/2019/09/T4427-Celestion-Blue-copy.jpg;
  method and limits in `../bluesbreaker-source-audit.md`). Re-used, not re-traced.
- Product page: https://celestion.com/product/Celestion-Blue/ (Fs 75 Hz).
- Unlike `OpenBackAlnicoCabinet`, no open-back dipole high-pass is added here: the AC30
  cabinet geometry is not documented in the repo, and #20 rules out guessed filters.
  The AC30 2x12 is open-backed; the missing open-back bass loss is a known limit.
- Output gain 2.8547163 (former synthetic Blue, left channel, 1 kHz, 48 kHz).
- Validation 2026-12-08: max 0.130 dB (80–8k), 0.187 dB (40–18k), spread 0.024 dB.

The chart image itself is not stored here (Celestion terms of use); see `../celestion-charts.md`.
