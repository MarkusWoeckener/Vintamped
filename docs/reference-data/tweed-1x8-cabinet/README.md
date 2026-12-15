# Tweed 1x8 (Tweed '58 1x8 cabinet): Jensen P8R 4 ohm manufacturer data

Manufacturer data of the driver in the simulated cabinet (`../../simulated-cabinets.md`):
the 1 kHz sensitivity sets the output level, the curves are the reference for the simulation.

- Product page: https://www.jensentone.com/vintage-alnico/p8r (Vintage Alnico series; Jensen
  names it the speaker of Champ and Princeton style amps). Chart "Frequency Response on IEC
  Baffle (DIN45575) @ 1W, 1 m - Free Air Impedance"
  (https://www.jensentone.com/frequency-response-chart/44/0).
- Jensen embeds the chart data (121 points, 20 Hz-20 kHz, same grid as the P10Q and C12N).
  Series "Sound Pressure - 4 Ω" -> `jensen-p8r-4ohm-response.csv`; "Impedance - 4 Ω" ->
  `jensen-p8r-4ohm-impedance.csv` (reference only; its peak, 16.1 ohm at 126 Hz, agrees with
  the T/S Fs of 129 Hz). Sums of the series as a check: x 357193.7344, SPL 10658.45269557,
  impedance 687.286683807. The 4 ohm version is used because the 5F1 output transformer
  drives a 4 ohm speaker (3.2 ohm tap).
- `thiele-small.json`: Jensen's 4 ohm T/S table. Re, Le, Bl, Mms, Cms and Qms are inputs of the simulated driver whose
  load the 1x8 output stage sees (`SimCabinet::load`, `CabType::Tweed1x8`).
- Output level: P8R 1 kHz chart level (96.21 dB), one driver, 4 ohm load
  (`RigManager::cabAcoustics`, `ampLoadOhms`).
