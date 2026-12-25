# Class-A 15 '60: reference and component values

The Class-A 15 '60 follows the JMI drawing of the Vox AC15 with the EF86 Normal channel listed
below. Manufacturer and model names identify the source circuit only.

## Reference revision

| Part of the circuit | Drawing | Date |
|---|---|---|
| Normal channel, Vib/Trem channel, phase inverter, output stage, supply | JMI OA/031 "AC.15 amplifier circuit No.3" | 29-4-60, changes 7-2-61 |

The drawing was read from the scan on voxac30.org.uk (URL and SHA-256 in
[reference-data/third-party-sources.md](reference-data/third-party-sources.md); the scan is not
stored here). Values marked "*" on the drawing belong to the bass version and are not used.
The model has the changes of 7-2-61: C42 added across R32, C17 and R15 removed from the output
filter of the Vib/Trem channel.

Controls (all original): Normal volume (VR1, on the Gain slot), Vib/Trem volume (VR2), Cut (VR3,
on the Middle slot, clockwise = more cut), the Brilliance switch SW5 of the Normal channel (off =
C5 shorted), Vib/Trem speed (SW1, three positions as drawn), Vib/Trem switch (SW3) and the
footswitch (SW2, on the Tremolo button). The input selector picks the jack: Normal, Vib/Trem, or
both through a Y cable (both grid leaks in parallel, 500k). No master, bass or treble, as in the
original. Saved projects without the Vib/Trem settings load with the Normal input and the
Vib/Trem volume at zero.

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
| Vib/Trem supply node (C20) | 210 V | 208.3 V |
| V5b anode | 190 V | 188.2 V |
| V6 anodes | 80 V | 73.5 V |
| V6 cathode | 3.8 V | 3.2 V |
| V7a anode | 90 V | 87.5 V |
| V7a cathode | 2.2 V | 1.7 V |
| V7b anode | 200 V | 188.4 V |
| V7b cathode | 18.5 V | 21.3 V |

`tests/test_class_a15.cpp` gates these within 3 % (supply, EL84), 5 % (ECC83 anodes),
10 % (EF86 anode, Vib/Trem supply node and anodes) and 15 % (EF86 and ECC83 cathodes). The V6 and
V7 values are read with the footswitch open; the drawing prints a second set marked with a dagger
for V6 and V7. The V6 and V7 cathode voltages are reported only: they do not fit the printed
anode voltages and resistors of the same valve (V7a: (210 - 90) V across 270k is 0.44 mA, which
is 1.7 V on R60 3k9, not 2.2 V).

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
| VR2 Vib/Trem volume | 500k log (w^3 taper), driven by the Vib/Trem network |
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

### Vib/Trem channel (`src/dsp/circuits/preamps/ClassA30VibTrem.h`, `classA15()` values)

The circuit is the one of the Class-A 30 with other values: two nodal networks, the audio path at
the oversampled rate and the oscillator with its splitter at about 12 kHz. The channel runs at
every volume setting, as in the amp.

| Position | Value |
|---|---|
| R26/R27 stoppers, R28 grid leak | 68k, 1M |
| V5a (ECC83): cathode R29 2k2 + C18 25 uF, anode R31 150k to C20, C19 0.01 uF to V5b | |
| V5b cathodyne (ECC83): R39 22k anode, R38 1k5 + R37 22k cathode, R36 1M grid leak | 190 V anode printed |
| Phase network 1: C27 + R49 from the V5b anode; R46 \|\| C24 from the cathode; R45 \|\| C23 to ground | 500 pF + 68k; 330k \|\| 100 pF; 180k \|\| 200 pF |
| Phase network 2: C28 + R50; R48 \|\| C26; R47 \|\| C25 | 2 nF + 68k; 330k \|\| 500 pF; 180k \|\| 750 pF |
| V6 modulator (12AU7): C21/C22, R40/R43 from the oscillator, R41/R44, common cathode R42, anodes R34/R35 | 0.1 uF, 470k, 1M, 1k5 unbypassed, 10k |
| R32 \|\| C42, R30 to C20 | 47k \|\| 0.033 uF, 12k |
| Tremolo: C30 from phase network 2 to ground through SW3 | 0.1 uF |
| Output filter: C13-C16 in series, shunts R12-R14, into VR2 | 5 nF, 1M |
| V7a phase-shift oscillator (12AX7): R56, C34-C36, R54/R55 to the footswitch, SW1 R51/R52/R53, R60 + C37 | 270k, 0.01 uF, 1M, 330k / 560k / 1M, 3k9 + 25 uF |
| Oscillator filter: R58, C33, C32, R59, C39, VR4 depth preset + R64, C38 | 220k, 0.1 uF, 0.1 uF, 1M, 20 nF, 500k + 150k, 0.1 uF |
| V7b cathodyne splitter (12AX7): R57, R61 + R63, R62, C31/C29 | 22k, 1k5 + 22k, 560k, 0.1 uF |
| Supply: R33 from the 315 V node into C20 | 22k, 32 uF |

The depth preset VR4 sits inside the amp and its setting is not printed. The model uses 180k: the
V6 grids then stay 0.3 V out of grid current at the slowest speed, the margin of the Class-A 30.
Oscillator frequency: 5.7 / 6.8 / 8.1 Hz (slow / medium / fast), from the drawn ladder. The load
of C10 on the VR2 wiper is not fed back into the Vib/Trem network.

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
