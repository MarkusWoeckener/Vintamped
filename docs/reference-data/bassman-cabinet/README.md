# Tweed 4x10 cabinet: Jensen P10Q manufacturer-curve proxy

`src/dsp/convolver/Tweed4x10Cabinet.h` builds the cabinet response from Jensen's published
P10Q 8 ohm sound-pressure data. It is a proxy from manufacturer data, not a recording of an
original cabinet.

## Driver and source

The 5F6-A Bassman of 1959 uses Jensen P10Q drivers (the earlier 5D6 used P10R); see
`fender-source.md`. Driver data: https://www.jensentone.com/vintage-alnico/p10q and
https://www.jensentone.com/specification-sheet/35. Jensen publishes 121 sound-pressure points
per impedance variant in the chart data of that page; `jensen-p10q-8ohm-response.csv` holds
the "Sound Pressure - 8 ohms" trace only. Measurement conditions: IEC baffle, 1 W / 1 m,
anechoic (https://www.jensentone.com/what-is-frequency-response-chart). The chart values and
an own plot of them are kept; the Jensen web pages are not (see `../third-party-sources.md`).

## API and signal meaning

`Tweed4x10Cabinet::capacity` is 8192. `generate(rate, float*)` returns the IR length; call it
during preparation only (FFT buffers allocate). `responseDb(f)` returns the magnitude target,
0 dB at 1 kHz; the generated IR has unity gain at 1 kHz. The line-output level is set in
`RigManager` (see `docs/models.md`, Cabinets).

The response maps speaker terminal voltage to acoustic shape. The electrical load of the four
parallel drivers (transformer loading, back-EMF) is modelled separately. The broad
2.2-4.3 kHz rise is part of the manufacturer data; no extra resonators, cancellation filters,
stereo delay or microphone EQ are added.

Minimum phase is reconstructed from the published magnitude by real cepstrum. Cabinet
geometry, open-back cancellation, four-driver interference, room and microphone are not part
of the proxy. Outside 20 Hz-20 kHz the magnitude continues at 12 dB/octave below 20 Hz and
24 dB/octave above 20 kHz. The IR is about 42.67 ms with a 5.33 ms tail taper, generated at
the host rate without resampling.

## Electrical load parameters

`thiele-small.json`: P10Q 8 ohm, Re 5.57 ohm, Le 0.52 mH at 1 kHz, Bl 6.07 N/A,
Mms 0.0197 kg, Cms 159e-6 m/N, Fs 89.9 Hz, Qms 9.96. Derived Rms 1.117 N*s/m and
Kms 6289 N/m reproduce 89.93 Hz. Four 8 ohm drivers in parallel give 2 ohm. The driver is
linear (Jensen publishes Xmax +-1 mm but no Bl(x), Kms(x) or thermal data).

## Checks and reproduction

The C++ IRs at 44.1/48/96 kHz are compared with the CSV by direct complex DTFT at 1200
logarithmic frequencies (`response-validation.json`, `validated-response.png`): maximum error
0.224 dB over 80-8000 Hz and 0.312 dB over 40-18000 Hz (limits 0.5 / 1 dB), cross-rate spread
0.020 dB, IR lengths 1882/2048/4096 samples, 1 kHz gain within 1e-6 dB of unity.

`build_header.py` regenerates the header from the CSV; `verify_cabinet.cpp` renders the
product IRs; `check_response.py` compares them with the CSV.
