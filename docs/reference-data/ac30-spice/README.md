# AC30 PI + output stage: ngspice cross-check

Checks the discrete solver (PI nodal network, output Newton, shared cathode C11,
EL84 grid conduction through the stoppers, blocking) against ngspice 42 with the
same device laws: EL84 Mullard fit as B-sources, GE 12AX7 table via XSPICE
`table2d` (dumped from the model's own table), ideal OT with the 200 pF / 50k
assumptions referred to the 8 R tap, 8 R resistive load. Rails are frozen
(supply capacitors set to 2 F in the model, the model's rails fed as ideal
sources to SPICE), drive is the hybrid input (sine through R9 220k into the mixer).

Steps: `run_model -1 x` dumps `data_sheet_12ax7.tbl`; `run_model <amp> cpp<amp>.txt`;
`python3 make_netlist.py <amp> cpp<amp>.txt <amp>`; switch the netlist to
`reltol=1e-4 method=gear` (trap stalls at t=0); `ngspice -b ac30_<amp>.cir`;
`python3 compare.py <amp>`.

Result 2026-12-08 (192 kHz, 110 Hz sine, last 0.5 s of 1 s):

| Drive | Peak model / SPICE | RMS difference | EL84 cathode mean | Time near 0 V (<5 % peak) |
|---|---|---|---|---|
| 3 V | 27.74 / 27.74 V | 0.02 % | 16.21 / 16.21 V | 8.0 % / 8.0 % |
| 10 V | 27.44 / 27.45 V | 0.02 % | 19.52 / 19.53 V | 9.5 % / 9.5 % |
| 40 V | 27.29 / 27.29 V | 0.02 % | 21.43 / 21.43 V | 3.4 % / 3.4 % |

Re-run 2026-12-09 with the #46 EL84 law (offset `c`, screen share `kd`; same
setup). ngspice 42 from Debian aborts at the first time step for the 3 V and 10 V
drives ("timestep too small", node MIX), with the old law as well, so those two
were replaced by 15 V and 20 V:

| Drive | Peak model / SPICE | RMS difference | EL84 cathode mean | Time near 0 V (<5 % peak) |
|---|---|---|---|---|
| 15 V | 27.20 / 27.21 V | 0.02 % | 19.60 / 19.61 V | 7.6 % / 7.6 % |
| 20 V | 27.18 / 27.19 V | 0.02 % | 20.06 / 20.07 V | 6.3 % / 6.3 % |
| 40 V | 27.15 / 27.15 V | 0.02 % | 20.57 / 20.57 V | 3.5 % / 3.5 % |

So the crossover gap at high drive (bias shift of the shared cathode from 11 V
to 16-21 V plus grid blocking on the 0.15 uF / 220k coupling) is what this
circuit does with these laws, not a solver artefact. Still open: the EL84
control-grid current law is generic (not on the Mullard sheets).

## Sensitivity to the non-sourced constants (issue #44)

`sensitivity.py` builds `sens_model.cpp` against copies of `src/` with one constant
changed and compares the output with the unchanged model (192 kHz, 110 Hz sine
through R9, real supply, last 0.5 s of 1 s). It runs two loads: a resistive 8 R,
and the Blue Alnico voice coil that RigManager passes to this stage (6.2 R +
0.40 mH; the speaker back-EMF of the full rig is not part of this run). "Null" is
the RMS of the difference over the RMS of the model output, over the full band
and below 5 kHz (what a 12" guitar speaker passes). Summary 2026-12-08 (full
table: run the script):

| Variant | Null full band, 8 R / voice coil | Null below 5 kHz, voice coil | Notes |
|---|---|---|---|
| kGridK x0.25 | -39.7..-44.5 / -36.5..-40.7 dB | -37.7..-40.7 dB | cathode +0.1..+0.2 V |
| kGridK x4 | -45.7..-50.0 / -42.1..-46.2 dB | -43.3..-46.2 dB | cathode -0.1 V |
| Caa 50 pF | -54.6..-67.4 / -26.8..-68.0 dB | -54.3..-68 dB | |
| Caa 800 pF | -42.9..-55.3 / -17.0..-56.1 dB | -41.3..-56 dB | |
| Rcore 25k | about -29 / -24.9..-28.5 dB | about -28 dB | level -4 % |
| Rcore 100k | about -35 / -27.7..-34.3 dB | about -34 dB | level +2 % |

Results:

- Control-grid current law: not critical. The grid is fed from the phase inverter
  (tens of kOhm) through 1k5 stoppers, so the source limits the grid current.
- 200 pF shunt: with a resistive load it does not matter. With the voice-coil
  inductance it sets the cut-off flyback at heavy drive: at 100 V drive the output
  peak is 54.8 V (24.5 V resistive), and 50..800 pF change it by up to 10 % (full
  band null down to -17 dB). That energy sits above the speaker band: below 5 kHz
  the null stays at -41 dB or lower. So it shapes the waveform spikes, hardly
  what a speaker plays.
- 50k core-loss resistance: the unsourced value that matters most, in band too
  (level and speaker damping, about -28 dB for 25k).

No EL84 datasheet found (Mullard 454-1..4, Philips 1955/57, Tesla 1959, all on
frank.pocnet.net) has positive-grid curves; the only figure is the Philips limit
-Vg1 (Ig1 = +0.3 uA) max 1.3 V.
