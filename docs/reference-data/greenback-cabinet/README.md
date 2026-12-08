# Greenback4x12: Celestion G12M Greenback manufacturer-curve proxy (#21)

Same method, generator and limits as `../v30-cabinet/README.md`: one driver's
published 8-ohm on-axis response, minimum phase, no microphone or 4x12 enclosure.

- Product page: https://celestion.com/product/G12M-Greenback/ ("8Ω Frequency Response";
  Fs 75 Hz, Re 6.7 Ω for 8 Ω, 98 dB, 25 W, range 75–5000 Hz).
- Chart image: https://celestion.com/wp-content/uploads/2019/09/T1221-G12M-Greenback-copy.jpg
  (886x367 px, 24468 bytes, SHA-256 in `source.json`), retrieved 2026-12-08.
- Note: the image's y-axis caption reads "(dB) Impedance". The page heads it as the
  8 Ω frequency response, the scale is 50–110 dB and the shape is an SPL curve
  (98 dB sensitivity region), so it is used as SPL. Celestion's caption is a template slip.
- Digitized trace: `chart-trace.csv`; CSV: `celestion-g12m-greenback-8ohm-response.csv`.
- Output gain 3.8348940 (former synthetic Greenback, left channel, 1 kHz, 48 kHz).
- Validation 2026-12-08: max 0.167 dB (80–8k), 0.241 dB (40–18k), spread 0.022 dB.
- No factory preset uses Greenback4x12 today; it is selectable as cabinet.

The chart image itself is not stored here (Celestion terms of use); see `../celestion-charts.md`.
