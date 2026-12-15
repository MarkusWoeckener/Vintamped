# Brit 60W 4x12 (Brit Lead '81 cabinet): Celestion Vintage 30 manufacturer data

Manufacturer data of the Celestion Vintage 30 in the simulated closed 4x12
(`../../simulated-cabinets.md`): the 1 kHz sensitivity sets the output level (100.85 dB, four
drivers, `RigManager::cabAcoustics`); the curve is a reference only.

## Source

- Product page: https://celestion.com/product/Vintage-30/ ("8Ω Frequency Response";
  Fs 75 Hz, Re 7.3 Ω for 8 Ω, 100 dB sensitivity, frequency range 70–5000 Hz).
- Chart image: https://celestion.com/wp-content/uploads/2019/09/T3903-Vintage-30-copy.jpg
  (886x367 px, 24446 bytes, SHA-256 in `source.json`).
- Celestion does not publish numerical data, so the red SPL curve was digitized.

## Digitizing

`source.json` holds the axis calibration and method; `chart-trace.csv` the raw trace
(one y value per image column). Gridlines were located from the image itself
(13 horizontal lines 110..50 dB, decade lines 20 Hz/200 Hz/2 kHz/20 kHz).
Per column the mean y of clearly red pixels is taken, followed continuously from the
left edge so legend and axis text are ignored. One pixel is about 0.2 dB vertically.
`python tools/digitize_speaker_chart.py docs/reference-data/v30-cabinet` resamples the
trace onto Jensen's 121-point log grid (20 Hz–20 kHz) → `celestion-v30-8ohm-response.csv`.

The chart image itself is not stored here (Celestion terms of use); see `../celestion-charts.md`.
