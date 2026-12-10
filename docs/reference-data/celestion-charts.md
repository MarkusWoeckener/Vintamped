# Celestion frequency-response charts: why the images are not in the repo

The cabinet proxies V30 (`v30-cabinet/`), G12M Greenback (`greenback-cabinet/`) and
Celestion Blue (`celestion-blue-response.csv`, used by `blue-alnico-cabinet/` and the
Bluesbreaker cabinet) are digitized from charts on celestion.com. The repo keeps the
digitized data, the axis calibration and the chart's URL, size and SHA-256, but **not
the JPG files themselves**. This is deliberate.

## Licence check (2026-12-08)

Celestion's Website Terms of Use (https://celestion.com/website-terms-of-use/,
section "How you may use material on our site") say that Celestion owns or licenses
all rights in the material on the site, that nothing may be copied, reproduced or
downloaded without its express prior written consent, and that use is allowed only for
personal, non-commercial informational purposes without modification. The Acceptable
Use Policy (https://celestion.com/?p=5065) adds: do not reproduce, duplicate or copy
any part of the site. Committing the JPGs would copy and redistribute them to every
clone of this repo (and to review bots), which those terms do not cover. Numerical
values read off a chart are facts used for measurement, not a copy of the image, so
the CSVs stay.

Re-adding the images needs Celestion's written permission. Record it here if obtained.

## How to verify a chart locally

Open the URL in a browser that can reach celestion.com (the cloud container and the
device VM are blocked by the network policy; the built-in browser on the maintainer's PC works),
save the image outside git and compare its SHA-256 with the value in `source.json`.
Keep local copies under a name ending in `-chart-original.jpg`; `.gitignore` excludes it.

| Driver | Chart URL | Bytes | SHA-256 |
|---|---|---|---|
| Vintage 30 | https://celestion.com/wp-content/uploads/2019/09/T3903-Vintage-30-copy.jpg | 24446 | `398c6cb56ccb490b6f98abfd3e5664a7f4ee263e97323a3eb755e8d53f5425f5` |
| G12M Greenback | https://celestion.com/wp-content/uploads/2019/09/T1221-G12M-Greenback-copy.jpg | 24468 | `b169df4b93b016b4bb2b883f4180246966d5fcddd5e55478dfb3e9dfda24121f` |
| Celestion Blue | https://celestion.com/wp-content/uploads/2019/09/T4427-Celestion-Blue-copy.jpg | not recorded | not recorded (digitized before hashes were kept) |

If a hash no longer matches, Celestion has replaced the chart: re-digitize with
`tools/digitize_speaker_chart.py` and check the cabinet tests before trusting the
old CSV.
