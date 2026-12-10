# Brit Alnico 2x12 (Class-A 30 cabinet): Celestion Blue manufacturer-curve proxy

Same method, generator and limits as `../v30-cabinet/README.md`.

- Data: `../celestion-blue-response.csv`, the Celestion Blue 8 ohm curve also used for the
  open-back 2x12 (61 points from
  https://celestion.com/wp-content/uploads/2019/09/T4427-Celestion-Blue-copy.jpg; method and
  limits in `../bluesbreaker-source-audit.md`).
- Product page: https://celestion.com/product/Celestion-Blue/ (Fs 75 Hz).
- No open-back dipole high-pass is applied for this cabinet (the Class-A 30 cabinet geometry
  is not documented); the response is the driver curve alone.
- Output level: Celestion Blue 1 kHz sensitivity (99.09 dB), two drivers
  (`RigManager::cabAcoustics`).
- Check (`driver_proxy_cabinet_tests`): max 0.130 dB (80 Hz-8 kHz), 0.187 dB (40 Hz-18 kHz),
  cross-rate spread 0.024 dB.

The chart image is not stored here (Celestion terms of use); see `../celestion-charts.md`.
