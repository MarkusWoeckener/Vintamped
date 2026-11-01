# Bassman full-circuit candidate, 2026-11-01

This checkpoint is development work, not a release. Installed release remains
0.9.18, commit2e38853be1d889ab5c149bca0c4029fb4360debf from separate delivery branch
codex/bassman-input-cab-0.9.18. Do not deploy this candidate with its old version label.

Implemented candidate: explicit Tung-Sol5881 plate/screen model, two470ohm feeds,
original GZ34/supply capacitor/choke/bias network and Power/Standby/Ground switches,
mutually coupled V1/V2/tone/PI/output/supply with four-speaker electrical load.
Original input network and modern P10Q cabinet source data are already delivered in0.9.18.

Blocking full delivery: actual48k/128 Focusrite callback deadlines exceeded.
5881 held-out source validation passes42/43 points; remaining point conflicts
locally between manufacturer's panels (see reference-data/tungsol5881/README.md).
Strong6137Hz excitation generates several-kV ideal-transformer plate excursions
outside calibration and many bracket fallbacks despite converged residuals.
No physical completeness, realtime or listening acceptance is claimed by this checkpoint.

Replacement-OT DCR/Lm/leakage proxy is now integrated and removes secondaryDC.
Current work: joint13-unknown nonlinear step to remove nested repeated local solves. Dropping4x to2x
fails the declared strong-drive alias criterion. Relaxed tolerances deliver only
3.6-3.8percent and worsen fallback counts, so neither was promoted.

Task evidence: work/bassman-20261101/full, rate-study, input/tolerance,
switches, transformer. Circuit inventory has85 positions accounted for by explicit
models/reductions/healthy-boundary assumptions; this is not an accuracy percentage.

Latest actualASIO afterOT integration:5/5cases still exceed48k/128 deadline; p993.37-4.25ms,max5.67ms. Evidence task/work/bassman-20261101/transformer/current-asio.json.
