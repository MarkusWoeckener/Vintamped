# Blackface1x12 (Blackface65 preset): Jensen C12N 8-ohm manufacturer-curve proxy (#21)

Same method, generator and limits as `../v30-cabinet/README.md`.

- Product page: https://www.jensentone.com/vintage-ceramic/c12n (Vintage Ceramic
  series; Jensen names it the top 12" speaker of the blackface era). Chart titled
  "Frequency Response on IEC Baffle (DIN45575) @ 1W, 1 m - Free Air Impedance".
- Jensen embeds the exact chart data (121 points, 20 Hz–20 kHz, same grid as the
  P10Q in `../bassman-cabinet`). Taken unchanged from the page's chart JSON on
  2026-12-08: series "Sound Pressure - 8 Ω" → `jensen-c12n-8ohm-response.csv`,
  "Impedance - 8 Ω" → `jensen-c12n-8ohm-impedance.csv` (kept for reference; not used).
  Sums of the series as cross-check: x 357193.7344, SPL 10970.29107151.
- `thiele-small.json`: Jensen's 8-ohm T/S table. Not used by #21 (the electrical load
  model stays unchanged); kept for a later load-model ticket.
- Output level since #56: C12N 1 kHz sensitivity (101.35 dB), one driver, see `RigManager::cabAcoustics` (replaced the former continuity gain 3.1872801).
- Validation 2026-12-08: max 0.083 dB (80–8k), 0.379 dB (40–18k), spread 0.017 dB.
