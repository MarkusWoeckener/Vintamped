# Blackface 1x12 (Blackface '65 cabinet): Jensen C12N 8 ohm manufacturer data

Manufacturer data of the driver in the simulated cabinet (`../../simulated-cabinets.md`):
the 1 kHz sensitivity sets the output level, the curves are the reference for the simulation.

- Product page: https://www.jensentone.com/vintage-ceramic/c12n (Vintage Ceramic series;
  Jensen names it the top 12" speaker of the blackface era). Chart "Frequency Response on
  IEC Baffle (DIN45575) @ 1W, 1 m - Free Air Impedance".
- Jensen embeds the chart data (121 points, 20 Hz-20 kHz, same grid as the P10Q in
  `../bassman-cabinet`). Series "Sound Pressure - 8 ohm" -> `jensen-c12n-8ohm-response.csv`;
  "Impedance - 8 ohm" -> `jensen-c12n-8ohm-impedance.csv` (reference only). Sums of the series
  as a check: x 357193.7344, SPL 10970.29107151.
- Voice coil of the Blackface '65 2x12 output stage: L0 0.069 mH + (6.68 ohm || 1.17 mH) +
  (26.1 ohm || 0.303 mH) + (133.9 ohm || 0.122 mH) in series with Re 6.05 ohm, fitted to the
  impedance curve from 400 Hz up. Curve / fit: 17.4 / 17.3 ohm at 3 kHz, 22.0 / 22.1 at 5 kHz,
  36.5 / 37.1 at 12 kHz, 48.7 / 48.5 at 20 kHz.
- `thiele-small.json`: Jensen's 8 ohm T/S table (inputs of the simulated driver).
- Output level: C12N 1 kHz sensitivity (101.35 dB), one driver (`RigManager::cabAcoustics`).
