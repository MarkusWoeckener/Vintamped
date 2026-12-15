# Tweed 1x12 (Tweed '57 1x12 cabinet): Jensen P12R 8 ohm manufacturer data

Manufacturer data of the driver in the simulated cabinet (`../../simulated-cabinets.md`):
the 1 kHz sensitivity sets the output level, the curves are the reference for the simulation.

- Product page: https://www.jensentone.com/vintage-alnico/p12r (Vintage Alnico series).
  Chart "Frequency Response on IEC Baffle (DIN45575) @ 1W, 1 m - Free Air Impedance"
  (https://www.jensentone.com/frequency-response-chart/41/0).
- Jensen embeds the chart data (121 points, 20 Hz-20 kHz, same grid as the P8R, P10Q and
  C12N). Series "Sound Pressure - 8 Ω" -> `jensen-p12r-8ohm-response.csv`; "Impedance - 8 Ω"
  -> `jensen-p12r-8ohm-impedance.csv` (reference only; its peak, 38.2 ohm at 80 Hz, agrees
  with the T/S Fs of 80 Hz). Sums of the series as a check: x 357193.7344, SPL
  10931.52014261, impedance 1529.864321713.
- `thiele-small.json`: Jensen's 8 ohm T/S table. Re, Le, Bl, Mms, Cms and Qms are inputs of the simulated driver whose
  load the 5E3 output stage sees (`SimCabinet::load`, `CabType::Tweed1x12`).
- Output level: P12R 1 kHz chart level (95.69 dB), one driver, 8 ohm load
  (`RigManager::cabAcoustics`, `ampLoadOhms`).
