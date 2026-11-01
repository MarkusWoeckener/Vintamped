# Bassman full-circuit candidate, 2026-11-01

## Delivered

Installed version: **0.9.18**, released **01.11.2026 14:58:18 MEZ**.
Commit: `2e38853be1d889ab5c149bca0c4029fb4360debf`, separate delivery branch
`codex/bassman-input-cab-0.9.18`. Original input network and P10Q cabinet response
are delivered. Four actual Focusrite ASIO tests at 48 kHz / 128 frames / 4x passed;
maximum callback 1942.4 us of 2666.7 us, zero overruns in the measured runs.

## Development candidate — not deployed

The candidate adds the coupled 5881 pair, plate/screen/grid capacitances,
GZ34 supply, choke/filter/bias network, Power/Standby/Ground, and the output
transformer loaded by four parallel speakers. All 85 printed schematic positions
are accounted for. This is a connectivity inventory, not an accuracy percentage.

The primary schematic is unchanged. Nominal 5881 curves come from Tung-Sol.
The capacitance reduction uses explicitly documented 6L6G data; the missing
screen-capacitance partition is an approximation. Hammond 1750K transformer
DCR/Lm/leakage and modern Jensen P10Q data are identified parameter proxies,
not measurements of a particular vintage amplifier. Heater operation is a
healthy warm boundary. No invented warm-up time or undocumented magnetic
saturation/loss curve is claimed.

The dynamic model has 15 physical unknowns. Exact block elimination and cached
speaker coefficients reduce its cost without changing the circuit equations.
Independent KCL/Jacobian, charge, energy and state-history checks passed.
42/43 held-out 5881 points meet their numerical gate; the remaining point is
0.273 mA beyond the 10% gate, with 0.412 mA/pixel source resolution and conflicting
manufacturer panels. It remains recorded as a failed gate with source uncertainty.

## Current delivery blockers

The real PluginProcessor path, with the same input and control schedule as the
actual host test, exposes unresolved internal samples over ten seconds:

| Case | Failed internal samples |
|---|---:|
| Bright High | 53 |
| Bright Low | 90 |
| Normal High | 110 |
| Preset changes | 0 |
| Power / Standby / Ground | 2037 |

These failures are not visible through a NaN/peak check alone. No failed trial
commits physical histories. Holding the old sample is diagnostic containment,
not acceptable released behavior.

The first failure was reproduced at internal sample 1442212. Newton stalls near
a 39 V normalized plate-table boundary. Complete-circuit subdivisions of 2 and 4
still fail; 16, 64 and 256 subdivisions converge. The 64/256 endpoint difference
is 1.197 mV at the secondary, so temporal convergence is not yet established.
This motivates a separately reviewed BDF2/Gear integration candidate for the
stiff circuit; physical parameters and residual limits remain unchanged.
Numerical damping must be checked against a fine trapezoidal reference, because
it can also suppress genuine oscillation. See [ngspice integration options](https://ngspice.sourceforge.io/docs/ngspice-manual.pdf)
and [Analog Devices SPICE differentiation](https://www.analog.com/en/resources/technical-articles/spice-differentiation.html).

Actual ASIO also fails all five candidate cases at 48 kHz / 128 frames / 4x:
p99 callback times 3.63–4.85 ms, above 2.667 ms. A real JUCE/MinGW LTO link failed;
the experiment was reverted and the normal Release build restored.

## Completion and delivery

Codex owns the work. No new assignment or availability dependency on Antigravity.
The next release requires zero failed internal steps in the full product path,
acceptable audio-band error against the temporal reference, and actual ASIO
callback deadlines. Preserve the verified parameter IDs/legacy restore behavior,
set a new visible version and release timestamp, deploy to all four established
targets, and verify their hashes. Existing 0.9.18 stays installed until then.

Current evidence under the task folder `work/bassman-20261101/`:
- `delivery-0.9.18/deployment.json`, `full/delivery-asio.json`
- `input/dynamic-5881/actual-asio.json`, `lto-rejected.md`
- `input/native-convergence/README.md`, `first-stage/README.md`
- `input/dynamic-substep/first-step.txt`, `fine-step.txt`
- `transformer/capacitance/review/README.md`, `speaker-cache/README.md`
