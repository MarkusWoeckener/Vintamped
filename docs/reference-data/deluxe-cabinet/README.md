# Blackface 1x12 (Blackface '65 cabinet): Jensen C12N 8 ohm manufacturer-curve proxy

Same method, generator and limits as `../v30-cabinet/README.md`.

- Product page: https://www.jensentone.com/vintage-ceramic/c12n (Vintage Ceramic series;
  Jensen names it the top 12" speaker of the blackface era). Chart "Frequency Response on
  IEC Baffle (DIN45575) @ 1W, 1 m - Free Air Impedance".
- Jensen embeds the chart data (121 points, 20 Hz-20 kHz, same grid as the P10Q in
  `../bassman-cabinet`). Series "Sound Pressure - 8 ohm" -> `jensen-c12n-8ohm-response.csv`;
  "Impedance - 8 ohm" -> `jensen-c12n-8ohm-impedance.csv` (reference only). Sums of the series
  as a check: x 357193.7344, SPL 10970.29107151.
- `thiele-small.json`: Jensen's 8 ohm T/S table (reference only; the electrical speaker load
  uses the project's `KlippelModel` parameters).
- Output level: C12N 1 kHz sensitivity (101.35 dB), one driver (`RigManager::cabAcoustics`).
- Check (`driver_proxy_cabinet_tests`): max 0.083 dB (80 Hz-8 kHz), 0.379 dB (40 Hz-18 kHz),
  cross-rate spread 0.017 dB.
