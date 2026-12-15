# Tweed 4x10 cabinet: Jensen P10Q manufacturer data

Manufacturer data of the Jensen P10Q in the simulated open-back 4x10
(`../../simulated-cabinets.md`): the 1 kHz sensitivity sets the output level (four drivers,
`RigManager::cabAcoustics`), the curve is the reference for the simulation.

## Driver and source

The 5F6-A Bassman of 1959 uses Jensen P10Q drivers (the earlier 5D6 used P10R); see
`fender-source.md`. Driver data: https://www.jensentone.com/vintage-alnico/p10q and
https://www.jensentone.com/specification-sheet/35. Jensen publishes 121 sound-pressure points
per impedance variant in the chart data of that page; `jensen-p10q-8ohm-response.csv` holds
the "Sound Pressure - 8 ohms" trace only. Measurement conditions: IEC baffle, 1 W / 1 m,
anechoic (https://www.jensentone.com/what-is-frequency-response-chart). The chart values and
an own plot of them are kept; the Jensen web pages are not (see `../third-party-sources.md`).

## Electrical load parameters

`thiele-small.json`: P10Q 8 ohm, Re 5.57 ohm, Le 0.52 mH at 1 kHz, Bl 6.07 N/A,
Mms 0.0197 kg, Cms 159e-6 m/N, Fs 89.9 Hz, Qms 9.96. Derived Rms 1.117 N*s/m and
Kms 6289 N/m reproduce 89.93 Hz. Four 8 ohm drivers in parallel give 2 ohm. These are inputs of the simulated driver; the complete Tweed '59 loads one per driver. The driver is
linear (Jensen publishes Xmax +-1 mm but no Bl(x), Kms(x) or thermal data).
