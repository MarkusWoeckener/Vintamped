# AC30 PI + output stage: ngspice cross-check

Checks the discrete solver (PI nodal network, output Newton, shared cathode C11,
EL84 grid conduction through the stoppers, blocking) against ngspice 42 with the
same device laws: EL84 Mullard fit as B-sources, GE 12AX7 table via XSPICE
`table2d` (dumped from the model's own table), ideal OT with the 200 pF / 50k
assumptions referred to the 8 R tap, 8 R resistive load. Rails are frozen
(supply capacitors set to 2 F in the model, the model's rails fed as ideal
sources to SPICE), drive is the hybrid input (sine through R9 220k into the mixer).

Steps: `run_model -1 x` dumps `ge12ax7.tbl`; `run_model <amp> cpp<amp>.txt`;
`python3 make_netlist.py <amp> cpp<amp>.txt <amp>`; switch the netlist to
`reltol=1e-4 method=gear` (trap stalls at t=0); `ngspice -b ac30_<amp>.cir`;
`python3 compare.py <amp>`.

Result 2026-12-08 (192 kHz, 110 Hz sine, last 0.5 s of 1 s):

| Drive | Peak model / SPICE | RMS difference | EL84 cathode mean | Time near 0 V (<5 % peak) |
|---|---|---|---|---|
| 3 V | 27.74 / 27.74 V | 0.02 % | 16.21 / 16.21 V | 8.0 % / 8.0 % |
| 10 V | 27.44 / 27.45 V | 0.02 % | 19.52 / 19.53 V | 9.5 % / 9.5 % |
| 40 V | 27.29 / 27.29 V | 0.02 % | 21.43 / 21.43 V | 3.4 % / 3.4 % |

So the crossover gap at high drive (bias shift of the shared cathode from 11 V
to 16-21 V plus grid blocking on the 0.15 uF / 220k coupling) is what this
circuit does with these laws, not a solver artefact. Still open: the EL84
control-grid current law is generic (not on the Mullard sheets).

## Sensitivity to the non-sourced constants (issue #44)

`sensitivity.py` builds `sens_model.cpp` against copies of `src/` with one constant
changed and compares the output with the unchanged model (192 kHz, 110 Hz sine
through R9, real supply, last 0.5 s of 1 s; "null" = RMS of the difference over
RMS of the model output). Result 2026-12-08:

| Variant | Null at 3 / 10 / 40 / 100 V drive | Output peak | EL84 cathode mean |
|---|---|---|---|
| kGridK x0.25 | -44.5 / -39.7 / -40.5 / -40.2 dB | +0.8..+2 % | +0.1..+0.2 V |
| kGridK x4 | -50.0 / -46.8 / -46.0 / -45.7 dB | -0.1..-0.8 % | -0.05..-0.1 V |
| Caa 50 pF | -67.4 / -63.1 / -58.5 / -54.6 dB | unchanged | unchanged |
| Caa 800 pF | -55.3 / -51.1 / -46.5 / -42.9 dB | unchanged | unchanged |
| Rcore 25k | about -29 dB | -4 % | +0.2 V |
| Rcore 100k | about -35 dB | +2 % | -0.1 V |

The grid-current law and the 200 pF shunt do not shape the sound: the grid is fed
from the phase inverter (tens of kOhm) through 1k5 stoppers, so the source limits
the grid current. The 50k core-loss resistance matters most of the three.

No EL84 datasheet found (Mullard 454-1..4, Philips 1955/57, Tesla 1959, all on
frank.pocnet.net) has positive-grid curves; the only figure is the Philips limit
-Vg1 (Ig1 = +0.3 uA) max 1.3 V.
