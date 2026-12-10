# Tweed 4x10 power and bias supply (`TweedPowerSupply.h`)

Topology: Fender Bassman 5F6-A schematic (scan SHA-256
`5ad1f6e4df855d96db011d65efaf2669b4ca5a80379ada4ba5f53476fd92b34c`). Tests:
`tests/test_tweed_supply.cpp`; reference output: `results.txt`.

## Topology

Two GZ34 anodes on opposite 325 VAC secondary halves (117 VAC primary). The rectifier cathode
has its own 50 nF capacitor before the Standby switch. Standby connects that node to the two
parallel 20 uF reservoir capacitors at the output-transformer centre tap. The choke feeds the
20 uF screen rail, followed by the 4700 ohm / 20 uF phase-inverter filter and the
10 kohm / 8 uF preamp filter. A separate half-wave bias rectifier feeds 8 uF, 15 k, 8 uF and
56 k. Sag, ripple and bias shift come only from these branches.

POWER removes transformer excitation (heater outputs 0 V). STANDBY keeps heaters and bias
powered and opens the cathode/reservoir connection. GROUND selects which mains conductor the
original 50 nF chassis capacitor connects to (before POWER and the fuse); with the ideal
isolated transformer it changes the chassis-capacitor current, not the differential audio.

Seven filter capacitors and the choke use trapezoidal companions. Closing Standby conserves
the cathode/reservoir charge and keeps the choke current. The mains voltage of the GROUND
capacitor is differentiated analytically; a switch-voltage step enters as its exact charge
over one sample.

## Component values and their sources

- 325 VAC per HV half and 117 VAC primary are printed on the schematic. Default mains
  frequency 60 Hz; 50 Hz is supported.
- 50 VAC bias tap and 4 H choke: values of modern replacement parts (Hammond 290DX for the
  8087 power transformer, https://www.hammfg.com/part/290DX; 14684 choke replacements). The
  original parts' winding resistance, regulation and core law are not published; their loss
  parameters default to 0 ohm.
- Bias diode: the schematic gives no type. The model uses an ideal one-way rectifier with
  optional forward drop and conducting resistance as parameters. With 50 VAC and the ideal
  diode the bias settles near -55 V (printed: -48 V).
- GZ34 emission is a warm-cathode parameter (default 1); there is no warm-up time constant.

The rails take the actual tube currents of the amp each sample (positive = leaving the rail;
bias loads may be negative). There is no rail clipping.

## GZ34 law

Mullard GZ34 issue 2, https://frank.pocnet.net/sheets/129/g/GZ34_Mullard.pdf (not stored
here, see `../third-party-sources.md`; SHA-256
`7a4fbc1e7658b9210eb97cb844de56a50119a0c93b4d3573e4fd25213fccc918`). The page 3 anode curve is
sampled in `sample-gz34.py` / `gz34-digitized.json` (four fit points, six held-out points):

`Ia = 0.004043457197815738 * Va^1.5` A for positive anode-cathode voltage, zero otherwise.

All six held-out points are within 5 % or 5.5 mA (largest error 9.7 mA at 249 mA, 3.9 %).
Above the plotted ~0.75 A the law is an extrapolation. The source resistance is solved
separately (`Vtotal = Vtube + R*Ia`). The six capacitor-input operating points of the
Mullard sheet (60 uF) come out at 322/373/424/475/550/627 V against 330/380/430/480/560/
640 V, all within 5 %.

## API

`solveTrial(Loads{plate, screen, phaseInverter, preamp, bias}, chassisVoltage = 0)` does not
advance histories or phase; `commit()` advances once; `processSample` combines both. Rail
order: plate, screen, phaseInverter, preamp, bias, rectifier. `reset(Rails initial,
chokeCurrent, phase)` sets the initial capacitor voltages; `reset()` starts uncharged.
`setSwitches(powerOn, standbyPlay, groundPosition)` with ground 0 = upper, 1 = lower
conductor.

## Checks (`results.txt`)

An independent 9-variable MNA solution (all seven capacitor nodes, choke current, bias
rectifier current) matches the product solver within 0.2 uV (KCL 2.5e-12 A) across load
changes, Standby and Power-off. In the passive-load example Standby lowers the plate rail
from 435 V to 300 V in 200 ms while the rectifier cathode stays at 460 V and the bias at
-55 V.
