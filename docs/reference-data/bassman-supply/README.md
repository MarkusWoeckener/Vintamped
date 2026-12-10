# Original Bassman power/bias supply implementation

2026-11-01. New `BassmanPowerSupply.h` and `test_bassman_supply.cpp` frozen after `results.txt` passed. Parent owns amplifier integration and delivery.

## Implemented topology and boundaries

Sole topology source: Fender BASSMAN Model 5F6-A, I-EG, `task/work/verification-2317/bassman-original.gif`, SHA256 `5ad1f6e4df855d96db011d65efaf2669b4ca5a80379ada4ba5f53476fd92b34c`.

Two GZ34 anodes see opposite 325VAC secondary halves. Cathode has its separate 50nF capacitor **before** Standby. The switch connects this cathode node to the two parallel20uF reservoir capacitors and OT center-tap rail. Actual choke connects reservoir to the20uF screen rail. The4700R/20uF PI and10000R/8uF preamp filters follow. Separate half-wave bias rectification feeds8uF,15k,8uF and56k. No empirical sag envelope replaces any of these branches.

Power disables transformer excitation; heater boundary outputs become0V instead of5V/6.3V. Standby leaves heater and bias excitation intact and opens the original cathode/reservoir connection. Ground selects the original50nF capacitor between chassis and the upper or lower mains conductor **before** Power/fuse. With the explicitly declared ideal isolated transformer/chassis boundary, it changes chassis-capacitor current, not differential audio; no synthetic hum is injected.

Seven filter-capacitor states and the choke are discretized by trapezoidal companions. Ideal Standby closure conserves cathode/reservoir charge and adjusts the choke's new initial voltage while preserving its current. The known sinusoidal mains voltage is differentiated analytically for the Ground capacitor; a switch-voltage impulse is represented by its exact charge integrated over one sample. This avoids the alternating numerical current produced by trapezoidal differentiation with a discontinuous prescribed-voltage source.

## Explicit source uncertainties

-325VAC per HV half and117VAC nominal primary are printed. Default60Hz is the nominal excitation setting;50Hz is supported/tested.
-50VAC bias tap and4H choke are corroborated by modern replacement manufacturers, not measured original8087/14684 specimens.
-Original transformer winding resistance, regulation and core law, and original choke DCR/core law, are not established. Their configurable loss defaults are ideal0ohms. No fitted100ohm value is disguised as an original component measurement.
-The pinned bias diode has no readable type or part number. Default is an ideal one-way rectifier; optional forward drop and conducting resistance are explicit model parameters. No unverified named silicon diode is substituted. Under the declared50VAC/ideal-diode boundary, bias settles near-55V in the example rather than the printed-48V. Do not tune both unknown tap voltage and diode drop solely to force that annotation.
-GZ34 emission is an explicit warm-cathode boundary (default1). Heater voltage exists separately; no guessed warm-up/cool-down time constant, transformer leakage, capacitor leakage/ESR, fuse-blow or fault scenario is claimed. These do not require additional UI controls.

The circuit's sample loads must be actual currents from the amp. Positive values leave the named rail; bias loads may be negative. Fixed current sources can mathematically discharge rails below ground and are not a substitute for voltage-dependent tube loads. No hidden rail clipping masks such an external-boundary error.

## GZ34 primary evidence

Mullard GZ34 Issue2: https://frank.pocnet.net/sheets/129/g/GZ34_Mullard.pdf

Source PDF `gz34-mullard.pdf` (not in the repo, see `../third-party-sources.md`), SHA256 `7a4fbc1e7658b9210eb97cb844de56a50119a0c93b4d3573e4fd25213fccc918`. Page3 anode curve is sampled in `sample-gz34.py`/`gz34-digitized.json`: four fit points and six held-out points, original pixel positions/axis calibration retained. The law is `Ia=0.004043457197815738*Va*sqrt(Va)` amperes for positive anode/cathode voltage, zero otherwise. Six held-out points meet5% or5.5mA pixel-reading allowance. Highest absolute error9.674mA is at249.107mA (3.884%). Near26mA, graphical uncertainty dominates relative error. The law beyond the plotted approximately0.75A range is an extrapolation, not a measured overload characteristic.

Explicit source resistance is solved separately (`Vtotal=Vtube+R*Ia`). Independent Mullard page1 capacitor-input operating points,60uF and the listed anode resistances, give321.94/373.02/424.12/475.24/550.07/626.79V versus330/380/430/480/560/640V. All six are within5%; none is a fitted Bassman supply target.

Modern corroboration only: https://www.hammfg.com/part/290DX (8087 replacement,325-0-325VAC,50V bias); https://shin-ei.com/ASTRON-FENDER-TRIAD-CHOKE and https://www.mercurymagnetics.com/search/choke/?s=choke (14684 replacements,4H, differing current ratings).

## API and validation

`solveTrial(Loads{plate,screen,phaseInverter,preamp,bias}, chassisVoltage=0)` does not advance histories or phase. `commit()` advances once. `processSample` combines them. Rails order is plate,screen,phaseInverter,preamp,bias,rectifier. `reset(Rails initial, chokeCurrent, phase)` explicitly supplies initial capacitor voltages; zero-argument reset starts uncharged. `setSwitches(powerOn,standbyPlay,groundPosition)` uses Ground0=upper conductor,1=lower conductor.

Final independent full9-variable MNA reference includes all seven capacitor nodes, choke current and bias-rectifier current, without the product's inverse/Norton reduction. Across load variation, Standby open/close and Power-off: max node difference0.196microvolt, KCL2.47e-12A, voltage constraints1.25e-11V. Trial/commit state comparison passes. In the representative passive-load test, Standby lowers plate435V to300V in200ms while raw cathode remains460V and bias remains-55V. Power-off preserves the pre-switch Ground-capacitor current2.205mA RMS at117VAC/60Hz while heaters turn off and bias decays. Ground selection leaves differential rails bit-identical.

192000 supply samples took approximately16.5ms, excluding the amplifier.50Hz/192kHz startup and evolution have zero solver failures. Tests preserve source uncertainty instead of widening acceptance around a nominal voltage target.
