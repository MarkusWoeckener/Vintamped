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
