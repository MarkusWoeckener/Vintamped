# Brit 25W 4x12: Celestion G12M Greenback manufacturer-curve proxy

Same method, generator and limits as `../v30-cabinet/README.md`: one driver's published
8 ohm on-axis response, minimum phase, no microphone or 4x12 enclosure. No amp uses this
cabinet by default; it is selectable in the cabinet menu.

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
- Check (`driver_proxy_cabinet_tests`): max 0.167 dB (80 Hz-8 kHz), 0.241 dB (40 Hz-18 kHz),
  cross-rate spread 0.022 dB.

The chart image is not stored here (Celestion terms of use); see `../celestion-charts.md`.
