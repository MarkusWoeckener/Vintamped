# Brit 25W 4x12: Celestion G12M Greenback manufacturer data

Manufacturer data of the driver in the simulated cabinet (`../../simulated-cabinets.md`):
the 1 kHz sensitivity sets the output level, the curves are the reference for the simulation.
The Brit EL34 '69 uses this cabinet.

- Product page: https://celestion.com/product/G12M-Greenback/ ("8 ohm Frequency Response";
  Fs 75 Hz, Re 6.7 ohm, 98 dB, 25 W, 75-5000 Hz).
- Chart image: https://celestion.com/wp-content/uploads/2019/09/T1221-G12M-Greenback-copy.jpg
  (886x367 px, 24468 bytes, SHA-256 in `source.json`).
- The image's y-axis caption reads "(dB) Impedance", but the page heads it as the 8 ohm
  frequency response, the scale is 50-110 dB and the shape is an SPL curve, so it is used
  as SPL.
- Digitized trace: `chart-trace.csv`; resampled: `celestion-g12m-greenback-8ohm-response.csv`.
- Output level: G12M 1 kHz sensitivity (98.12 dB), four drivers
  (`RigManager::cabAcoustics`).

The chart image is not stored here (Celestion terms of use); see `../celestion-charts.md`.
