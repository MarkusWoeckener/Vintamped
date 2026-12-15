# Class-A 15 '60: reference and component values

The Class-A 15 '60 follows the JMI drawing of the Vox AC15 with the EF86 Normal channel listed
below. Manufacturer and model names identify the source circuit only.

## Reference revision

| Part of the circuit | Drawing | Date |
|---|---|---|
| Normal channel, phase inverter, output stage, supply | JMI OA/031 "AC.15 amplifier circuit No.3" | 29-4-60, changes 7-2-61 |

The drawing was read from the scan on voxac30.org.uk (URL and SHA-256 in
[reference-data/third-party-sources.md](reference-data/third-party-sources.md); the scan is not
stored here). Values marked "*" on the drawing belong to the bass version and are not used.
The changes of 7-2-61 (C42 added, C17 and R15 removed) concern the vibrato oscillator only.

Controls (all original): Volume (VR1, Normal channel), Cut (VR3, on the Middle slot, clockwise
= more cut) and the Brilliance switch SW5 (off = C5 shorted). No master, bass or treble, as in
the original. The Vib/Trem channel is not modelled: its volume is held at zero and its supply
current is a constant DC load (5.5 mA).

## Printed voltages and the model's idle values

| Node | Printed | Model (192 kHz) |
|---|---:|---:|
| C40 reservoir | 325 V | 324.9 V |
| C41 (OT centre tap, EL84 screens) | 315 V | 316.2 V |
| EL84 anodes | 310 V | 316.2 V |
| EF86 anode | 90 V | 87.3 V |
| EF86 cathode | 2.7 V | 2.45 V |
| ECC83 cathodes | 56 V | 61.4 V |
| ECC83 anodes | 220 V | 224.5 V |

`tests/test_class_a15.cpp` gates these within 3 % (supply, EL84), 5 % (ECC83 anodes),
10 % (EF86 anode) and 15 % (cathodes).

## Component values in the model

### Normal channel to the EL84 grids (`src/dsp/circuits/poweramps/ClassA15Network.h`)

One nodal network with nine nonlinear ports (EF86 anode, screen and grid; both ECC83 anodes and
grids; both EL84 grids through their stoppers), solved by Newton on the port currents.

| Position | Value |
|---|---|
| R5, R6 (input 1/2, jack 2 empty) | 68k each, 34k in parallel |
| R7 across the input | 1M (rig input coupling) |
| R1 / C2 (EF86 cathode) | 2k2 / 25 uF |
| R2 / C1 (EF86 screen) | 1M / 0.1 uF |
| R3 (EF86 anode) | 220k |
| R4 / C4 (decoupling) | 22k / 8 uF |
| C3, C5 (coupling, brilliance) | 0.01 uF, 250 pF |
| VR1 Volume | 500k log (w^3 taper) |
| C6, C10 (to the ECC83 grids) | 0.01 uF |
| R9, R11 (grid returns) | 1M |
| R10 / R8 (tail) | 1k2 / 47k |
| R17, R18 (anodes) | 100k |
| R16 / C8 (decoupling) | 22k / 8 uF |
| C7, C9 (to the EL84 grids) | 0.01 uF |
| R19, R20 (EL84 grid leaks) | 220k |
| VR3 Cut + C11 | 250k log (w^3 taper) + 0.005 uF between the grid lines |
| R21, R23 (EL84 grid stoppers) | 1k5 |

EF86 law: fitted to the Philips EF86 sheet (`reference-data/ef86-philips/`); ECC83: the GE
12AX7 table of the other models.

### Output stage (`src/dsp/circuits/poweramps/PowerampClassA15.h`)

| Position | Value | Source |
|---|---|---|
| V3, V4 | 2x EL84, class A/AB push-pull | OA/031; law `reference-data/el84-mullard/` |
| R22 / C12 (common cathode) | 130 R / 50 uF | OA/031 |
| R24, R25 (screens) | 100 R from the 315 V node | OA/031 |
| Output transformer | 8k a-a, speaker on the 15 R tap | taps on OA/031; 8k = Philips EL84 class AB load with Rk 130 R |
| Primary shunt / core loss | 200 pF / 100 R at the 8 R tap | as the Class-A 30 output stage |

No negative feedback, as on the drawing. Output power at 5 % THD into 15 R: 17 W (rating 15 W).

### Supply (`src/dsp/circuits/poweramps/ClassA15PowerSupply.h`)

| Position | Value | Source |
|---|---|---|
| Mains transformer | 300-0-300 V, 50 Hz | OA/031 |
| Winding resistance | 200 R per anode | Philips EZ81 minimum Rt for 2x300 V |
| Rectifier | EZ81, I = k Vd^1.5, k fitted to the sheet | `reference-data/ez81-philips/` |
| C40 | 16 uF | OA/031 |
| CH1 | 20 H, 110 R (from the 325 V / 315 V drop) | OA/031 (10-20 H, 100 mA) |
| C41 | 16 uF | OA/031 |

### Cabinet

Factory cabinet "Brit Alnico 1x12": one Celestion Blue (15 R) in the simulated open-back 1x12
(see `simulated-cabinets.md`); the output stage sees the single-driver load of the same
simulation.
