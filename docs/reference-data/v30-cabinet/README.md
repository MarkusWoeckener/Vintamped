# Brit 60W 4x12 (Brit Lead '81 cabinet): Celestion Vintage 30 manufacturer-curve proxy

`src/dsp/convolver/DriverProxyCabinet.h` builds the cabinet response from Celestion's
published 8 ohm frequency response of the Vintage 30. It is a **proxy**: one driver on Celestion's measurement
baffle, on axis. It is **not** a microphone capture, not a measurement of a 4x12
enclosure and not a room response. All factory cabinets are built this way from published
manufacturer data; no licensed or purchased IRs are used.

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

## Generator (shared by all driver-proxy cabinets)

`python tools/generate_driver_proxy_cabinets.py` writes all four driver tables into
`src/dsp/convolver/DriverProxyCabinetData.h`. `DriverProxyCabinet::generate()` works
exactly like `Tweed4x10Cabinet`: target magnitude relative to 1 kHz, 12 dB/oct below
20 Hz and 24 dB/oct above 20 kHz, minimum phase via real cepstrum (65536-point FFT),
2048 samples at 48 kHz (42.7 ms, scaled with the host rate), 5.3 ms cosine tail
taper, unity at 1 kHz. Generated at prepare time in the host rate; no resampling.

Not added on purpose: microphone model, stereo/second-mic delay, cabinet resonances,
closed-back air stiffness, four-driver interference, cone-breakup modes (the curve
already contains the cone behaviour; `ConeBreakup` is set to 0 for this cabinet).
The electrical speaker load uses the project's `KlippelModel` parameters.

Output level: V30 1 kHz sensitivity (100.85 dB), four drivers (`RigManager::cabAcoustics`);
relative levels only, no absolute SPL.

## Validation

`tests/test_driver_proxy_cabinets.cpp` (`driver_proxy_cabinet_tests`) feeds an
impulse through the rig's own cabinet convolvers at 44.1/48/96 kHz and compares the
DTFT at 1200 log frequencies with this CSV, read at run time. Limits as for the Tweed 4x10:
0.5 dB 80 Hz–8 kHz, 1 dB 40 Hz–18 kHz, cross-rate spread ≤ 0.5 dB, 1 kHz within 0.001 dB.
Result: max 0.231 dB (80 Hz-8 kHz), 0.403 dB (40 Hz-18 kHz), spread 0.026 dB. This checks
that the proxy reproduces the manufacturer curve.

The chart image itself is not stored here (Celestion terms of use); see `../celestion-charts.md`.
