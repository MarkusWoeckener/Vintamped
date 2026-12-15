# Blackface 1x10 (Blackface '65 1x10 cabinet): Jensen C10R 8 ohm manufacturer data

Manufacturer data of the driver in the simulated cabinet (`../../simulated-cabinets.md`):
the 1 kHz sensitivity sets the output level, the curves are the reference for the simulation.

- Product page: https://www.jensentone.com/vintage-ceramic/c10r (Vintage Ceramic series). Chart "Frequency Response on IEC
  Baffle (DIN45575) @ 1W, 1 m - Free Air Impedance"
  (https://www.jensentone.com/frequency-response-chart/14/0).
- Jensen embeds the chart data (same grid as the P8R, P10Q, P12R and C12N; the SPL series
  has 120 points from 21.2 Hz, the impedance series 121 points from 20 Hz). Series
  "Sound Pressure - 8 Ω" -> `jensen-c10r-8ohm-response.csv`; "Impedance - 8 Ω" ->
  `jensen-c10r-8ohm-impedance.csv` (reference only; its peak, 46.8 ohm at 94.6 Hz, agrees
  with the T/S Fs of 96.6 Hz). Sums of the series as a check: SPL x 357173.7344, SPL
  10777.76913979, impedance x 357193.7344, impedance 1650.287405752.
- `thiele-small.json`: Jensen's 8 ohm T/S table. Re, Le, Bl, Mms, Cms and Qms are inputs of the simulated driver whose
  load the AA1164 output stage sees (`SimCabinet::load`, `CabType::Blackface1x10`).
- Output level: C10R 1 kHz chart level (95.60 dB), one driver, 8 ohm load
  (`RigManager::cabAcoustics`, `ampLoadOhms`).
