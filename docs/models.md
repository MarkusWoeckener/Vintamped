# Models

Vintamped contains thirteen amps, thirteen pedals, twelve cabinets and the spring reverbs of the
reverb combos. Every model follows a published schematic of an original circuit and has only
the controls of that original (one agreed exception: CLEAN MOD on the Green OD 9).

Model names are the plugin's own. The column "after" names the original circuit that was
studied; manufacturer and model names are trademarks of their owners and are used here only
to identify the source circuit.

| Model | After | Factory cabinet |
| :--- | :--- | :--- |
| Tweed '58 1x8 | Fender Champ 5F1 | Tweed 1x8 (Jensen P8R) |
| Tweed '57 1x12 | Fender Deluxe 5E3 | Tweed 1x12 (Jensen P12R) |
| Tweed '59 4x10 | Fender Bassman 5F6-A | Tweed 4x10 (Jensen P10Q) |
| Blackface '65 1x10 | Fender Princeton Reverb AA1164 | Blackface 1x10 (Jensen C10R) |
| Blackface '65 Reverb | Fender Deluxe Reverb AB763 | Blackface 1x12 (Jensen C12N) |
| Blackface '65 2x12 | Fender Twin Reverb AB763 | Blackface 2x12 (2x Jensen C12N) |
| Solid State '85 1x10 | Fender Sidekick Reverb 25 (drawing JUN 1985) | Solid State 1x10 (Jensen C10R) |
| Class-A 15 '60 | Vox AC15 with EF86 (JMI OA/031) | Brit Alnico 1x12 (Celestion Blue) |
| Class-A 30 Treble '63 | Vox AC30 with Top Boost (JMI OS/065, OS/010) | Brit Alnico 2x12 (Celestion Blue) |
| Brit KT66 Tremolo '62 | Marshall 1962 "Bluesbreaker" combo | 2x12 Alnico open back (Celestion Blue) |
| Brit KT66 '65 Head | Marshall JTM45 head (drawing for types 1961, 1962, 1987/T, without tremolo) | Brit 25W 4x12 (Celestion G12M Greenback) |
| Brit EL34 '69 (1959 / 1987) | Marshall 1959 / 1987 (Unicord 70-6-11 / 70-19-11) | Brit 25W 4x12 (Celestion G12M Greenback) |
| Brit Lead '81 (2204 / 2203) | Marshall JCM800 2204 / 2203 | Brit 60W 4x12 (Celestion Vintage 30) |
| Treble Booster | Dallas Rangemaster (OC44) | - |
| Yellow Asym OD | Boss SD-1 Super OverDrive | - |
| Green OD 9 | Ibanez Tube Screamer TS9 | - |
| Brit Blues OD | Marshall Bluesbreaker pedal (BB-1) | - |
| Gold Transparent OD | Klon Centaur | - |
| Plus Dist | MXR Distortion+ | - |
| Black Op Dist | ProCo RAT (LM308) | - |
| Orange Dist 1 | Boss DS-1 (NJM2904 revision) | - |
| Brit Drive | Marshall Drive Master | - |
| Brit Fuzz MkII | Sola Sound Tone Bender MkII (1966, OC81D) | - |
| Round Fuzz | Arbiter/Dallas Fuzz Face (germanium, silicon BC108) | - |
| Sustain Fuzz | Electro-Harmonix Big Muff Pi ('77 "V3", '73 "Ram's Head") | - |
| Orange Phase | MXR Phase 90 ('74 "script logo", '77 "block logo") | - |
| Blue Chorus | Boss CE-2 | - |
| Analog Echo | Boss DM-2 (first version, MN3005) | - |
| Red Comp | MXR Dyna Comp | - |
| Photo Vibe | Uni-Vibe | - |

## Amp selection in the plugin

Every amp is one original circuit with a fixed preamp and power-amp path
(`src/plugin/AmpModels.h`). Amps with several factory variants choose them in their own panel;
currently the Brit Lead '81 (switch MODEL: 2204 = default, 2203). Pedals (up to four in
a row) and cabinet are freely selectable.

The amp menu changes the amp controls, the amp's original cabinet and the reverb, never the
pedals. The plugin remembers the last settings per amp and, in each pedal slot, per pedal; RESET
buttons return only the active amp or pedal to its factory settings. Factory values are applied
on the message thread; until then the audio thread uses the target values lock-free, so
automated switches render like menu switches.

The amp menu groups the amps by family (USA Tweed, USA Blackface, USA Solid State, UK Class-A,
UK Brit; small to large within a family), the pedal menu groups the pedals by type (Boost,
Overdrive, Distortion, Fuzz, Modulation; by year of the original within a type). The order lives in
`src/plugin/MenuOrder.h` and is display only: the `rig_preset` / `pedal_type` parameters keep
their index order, so projects, model memory and automation always select the same model, and
new models are appended at the end of the parameter lists.

The plugin header shows `v<version> | <commit>` (`*` = built with local changes); the footer
shows product, version, branch, commit and build time. A footer button opens the licence and
trademark notice.

## Blackface '65 Reverb (after the AB763 schematic)

AB763 Deluxe Reverb circuit, both channels. The amp runs through the coupled AB763 preamp
network, a component-level 12AT7 phase inverter with the 820R/47R feedback inside the same
Newton step, and the AB763 supply (GZ34, 32 uF, 4 H choke, 10k/16 uF filter chain); sag comes
from the circuit. Normal channel (V1a, own treble/bass/volume, inputs 1/2, Y cable), Vibrato
channel (fixed 47 pF bright capacitor at the volume pot), tremolo V5 (phase-shift oscillator, driver, neon and LDR at the
intensity pot, footswitch at the bias filter node) and the original spring reverb (V3 12AT7
with TR4 into the 8 ohm coil of a type 4AB3C1B tank, dispersive two-spring model calibrated to
data-sheet values, recovery V4a, reverb pot, reverb footswitch). No master, as in the
original.

Power section: 6V6GT fitted to the RCA table (screen current from the law), output transformer
after the Hammond 1750H (drop-in for the original: 21.4 H, 428 ohm, flux saturation), bias
network from the schematic (470 ohm, diode, 25 uF, 10k pot, 10 k). Against the manufacturer's
figures: 25 W at 5 % distortion against 22 W, supply nodes A-D within 2 % of the voltage chart,
bias filter node -57 V against -55 V. All triodes use the C1-continuous Koren law
(`TriodeKorenSmooth`).

Component positions, sources and assumed values (tank, neon/LDR, replacement transformers):
[ab763-component-map.md](ab763-component-map.md).

## Tweed '59 4x10 (after the 5F6-A schematic)

Both V1 channels (12AY7 from the GE table), original input and output networks, the six
controls, coupled V2/phase inverter (GE 12AX7 table), coupled 5881 pair (Tung-Sol table), GZ34
supply with choke, filter and bias network, output transformer into four parallel speakers. All
85 printed schematic positions are mapped. The amp always runs with POWER on, STANDBY at PLAY
and GROUND at the AC switch side; the plugin shows no switches for them.

The output transformer uses the Hammond 1750K values (replacement for the original 45249) plus
an estimated winding capacitance (500 pF per half) and core loss (100 k plate to plate), see
[tweed-ot-parasitics.md](tweed-ot-parasitics.md) and `reference-data/bassman-transformer/`.
Tube data: `reference-data/tungsol5881/`, `reference-data/ge12ax7/`, `reference-data/ge12ay7/`;
supply: `reference-data/bassman-supply/`.

## Brit KT66 Tremolo '62 (after the 1962 combo schematic)

Both input channels with their volumes, shared cathode and mixer; High/Low and parallel input
selection. Tremolo on the Normal channel with speed, intensity and footswitch (680k driver).
Phase inverter: 12AX7 long-tailed pair with dynamic coupling into the KT66 grids, see
[brit-kt66-power-amp.md](brit-kt66-power-amp.md). The output transformer has flux-dependent
core saturation (Drake 784-103, 8 k; core data of the drop-in replacement Hammond 1750Q):
about 31 W into 8 ohm. Simulated open-back alnico 2x12 with two Celestion Blues (15 ohm). Tremolo values and cabinet: `reference-data/bluesbreaker-source-audit.md`.

## Class-A 30 Treble '63 (after the AC30 Top Boost drawings)

JMI OS/065 issue 4 (11-9-64) plus Top Boost OS/010 issue 3 (15-2-65); values and model
boundaries in [class-a30-reference.md](class-a30-reference.md). Brilliant channel with the Top
Boost unit, Normal channel (V1b) and Vib/Trem channel (V7 preamp and splitter, V8 phase
modulator, V9 phase-shift oscillator); treble/bass network, mixer, ECC83 phase inverter, Cut and EL84 grid coupling as one
nodal network; 4x EL84 fitted to Mullard and Philips table values (`reference-data/el84-mullard/`),
cathode bias 50 R || 250 uF, GZ34 supply with choke and filter chain, the Vib/Trem section on
its own R42/C19 node; sag only from these components. Quiescent voltages within 10 % of the
printed values (V9 cathodes reported only). Controls: Brilliant, Normal and Vib/Trem volume,
Treble, Bass, Cut, Vib/Trem speed (3 positions), Vib/Trem switch, footswitch, input jack
selection including Y-cable linking. No master, as in the
original. Output stage and phase inverter are cross-checked against ngspice with the same
laws (`reference-data/ac30-spice/`).

## Class-A 15 '60 (after the AC15 EF86 drawing)

JMI OA/031 "AC.15 amplifier circuit No.3" (29-4-60); values and model boundaries in
[class-a15-reference.md](class-a15-reference.md). Normal channel: EF86 pentode stage
(fitted to the Philips sheet, `reference-data/ef86-philips/`), Volume and Brilliance, ECC83
long-tailed pair, Cut and the EL84 grid coupling as one nodal network; 2x EL84 with common
cathode bias 130 R || 50 uF and no negative feedback, speaker on the 15 R tap; EZ81 supply
(`reference-data/ez81-philips/`) with choke and the DC load of the Vib/Trem channel. Quiescent
voltages within 10 % of the printed values (cathodes within 15 %). Controls: Volume, Cut
(Middle slot) and the BRILLIANCE switch. No master, as in the original.

## Brit KT66 '65 Head (after the JTM 45 trem-amp drawing)

Drawing "Basic schematic for Marshall trem amps, types 1961, 1962, 1987/T" without the
tremolo valve; values and assumptions in [brit-kt66-head-reference.md](brit-kt66-head-reference.md).
Preamp: both V1 channels with one shared cathode, LOUDNESS I with its 100 pF bright capacitor,
LOUDNESS II, the 270k mixers, V2a, the V2b cathode follower and the tone stack (270 pF, 56k)
as one nodal network with four ECC83 triodes. Long-tailed pair phase inverter with .1 uF
coupling into 2x KT66 (law fitted to the GEC table values, `reference-data/kt66-gec/`),
screens 1k + 470 R, 8k output transformer, feedback 27k from the 16 R tap with the 5k PRESENCE
network. GZ34 supply with 20 H choke and the anode / screen, phase inverter and preamp nodes
of the drawing. Fixed bias at 17.5 W anode dissipation; about 47 W at full drive. Idle
voltages within 10 % of the printed chart. Controls: PRESENCE, BASS, MIDDLE, TREBLE,
LOUDNESS I, LOUDNESS II and the four inputs. No master and no tremolo, as in the original.

## Brit EL34 '69 (after the 1959 / 1987 drawings)

Unicord drawings 70-6-11 (1959, 100 W) and 70-19-11 (1987, 50 W), July 70; values and
assumptions in [brit-el34-reference.md](brit-el34-reference.md). Preamp: both V1 channels,
LOUDNESS I with its 0.005 uF bright capacitor, LOUDNESS II, the 470k mixer, V2a, the V2b
cathode follower and the tone stack as one nodal network with four ECC83 triodes. Long-tailed
pair phase inverter with 47 pF across the anodes, feedback 47k from the 16 R tap with the 5k
PRESENCE network. MODEL 1959 (default): 4x EL34 with grid stoppers and screen resistors,
1.75k output transformer, bridge-rectified supply, about 110 W at full drive. MODEL 1987: 2x
EL34, 3.2k, centre-tap full-wave supply, about 57 W. Fixed bias at 17.5 W anode dissipation.
Controls: PRESENCE, BASS, MIDDLE, TREBLE, LOUDNESS I, LOUDNESS II and the four inputs. No
master, as in the original.

## Brit Lead '81 (after the JCM800 2204 / 2203 schematics)

MODEL 2204 (default): 50 W, two EL34, `PowerampEL34_2204`, 3.2 k transformer, 40 mA idle
current, B+ 460 V / screen rail 455 V, supply with ~60 V sag at full drive. MODEL 2203: 100 W,
four EL34, 1.75 k, supply after the manufacturer drawing (bridge, 2x 100 uF, 5 H choke, X and V1
nodes): 477 V idle, 116 W at full drive against 115 W specified. Preamp, phase inverter and
NFB/presence are the same for both, as in the original drawings. Both output transformers
saturate with flux (Hammond 1750U / 1750N data). Cabinet: closed 4x12 with Celestion Vintage 30.

Preamp after the 1981 master volume drawing, every position checked against it. INPUT on the
panel: High (default) through the first stage, or Low, which goes straight onto the 470k/470p
network before the Preamp Volume, as the original Low jack does (about 34 dB less gain). The
preamp stages run on the supply voltages of the drawing's voltage table (2204: 256/264 V,
2203: 280/290 V); the model meets its DC operating points within 4 %.

Sources and values: [brit-lead-preamp.md](brit-lead-preamp.md),
[brit-lead-2204-output-stage.md](brit-lead-2204-output-stage.md),
[brit-lead-2203-power-supply.md](brit-lead-2203-power-supply.md).

## Tweed '58 1x8 (after the 5F1 schematic)

One channel with INPUT 1 (1M, 34k) and INPUT 2 (68k/68k divider) and the single VOLUME control
(1M audio taper). V1a (1.5k cathode, not bypassed) and V1b (1.5k cathode with the 22k feedback
from the speaker jack) drive one 6V6GT with cathode bias (470 ohm, 25 uF) and the screen on
B+2. The single-ended output transformer (Hammond 1750C data, 8k : 3.2 ohm, 20.42 H) carries
the plate current's DC, which pre-magnetises its core: saturation is asymmetric and its knee
follows from the transformer's 5 W / 50 mA rating. Supply: 5Y3GT, 16 uF, 10k, 8 uF, 22k,
8 uF; B+1 360 V (fitted), B+2 312 V and B+3 270 V against 325 V and 250 V on the schematic,
6V6 cathode 19.2 V. The whole circuit including the speaker's voice coil is one nodal Newton
solve per sample. Clean output up to about 4 W; the 2nd harmonic dominates at moderate level.
Cabinet: Jensen P8R, 4 ohm. Sources and values:
[tweed-1x8-reference.md](tweed-1x8-reference.md).

## Tweed '57 1x12 (after the 5E3 schematic)

Two channels (Normal, Bright) with four input jacks (high: 34k; low: 68k/68k divider; Y cable
on both high jacks), V1 12AY7 on one shared 820 R || 25 uF cathode, the coupling caps on the
volume-pot wipers so that both 1M volumes and the 1M Tone pot load the V2A grid together, the
500 pF bright cap from the Bright wiper to the top of the Tone pot, V2A 12AX7, cathodyne phase
inverter and 2x 6V6GT on a common 250 R || 25 uF cathode, screens on B+2, no negative feedback.
The unused channel's volume changes the played channel's level and tone, as in the original.
Output transformer Hammond 1750E data (8500 CT : 8 ohm, 24 H, flux core with the knee from its
15 W rating); 13 W at 5 % THD. Supply: 5Y3GT, 16 uF, 5k, 16 uF, 22k, 16 uF, Hammond 290BBX data
at 110 V mains: B+1 364 V, 6V6 cathode 19.8 V. Preamp to the 6V6 grids is one nodal Newton
solve per sample. Controls: NORMAL VOLUME, BRIGHT VOLUME, TONE, INPUT. Cabinet: Jensen P12R,
8 ohm. Sources and values: [tweed-5e3-reference.md](tweed-5e3-reference.md).

## Blackface '65 1x10 (after the AA1164 schematic)

One channel with two input jacks: V1A 12AX7, blackface tone stack (TREBLE 250k, BASS 250k,
fixed 6.8k mid) and VOLUME, V1B, then the dry path (3.3M || 10 pF) and the spring reverb
(paralleled 12AT7 driver, reverb transformer, 4AB3C1B tank, V3A recovery, REVERB 100k) mixed
at the V3B grid, cathodyne phase inverter and 2x 6V6GT in fixed bias. The tremolo is a 12AX7
phase-shift oscillator that varies the 6V6 bias through the INTENSITY pot (2.8 to 7.8 Hz,
about 7 dB level swing). Negative feedback: 2.7k from the speaker terminal into the V3B
cathode, solved together with the preamp, the output stage and the speaker current (no unit
delay). Output transformer Hammond 1750E data (the 125A10B replacement); 21 W at 5 % THD.
Supply: 5U4GB, 20 uF, 1k, 20 uF, 18k, 20 uF, 18k, 20 uF; transformer EMF and winding
resistance fitted to the printed bias (-34 V) and A node (420 V). Controls: VOLUME, TREBLE,
BASS, REVERB, SPEED, INTENSITY, INPUT, REVERB and VIBRATO pedals. Cabinet: Jensen C10R,
8 ohm. Sources and values: [blackface-1x10-reference.md](blackface-1x10-reference.md).

## Blackface '65 2x12 (after the AB763 2x12 schematic)

Two channels with two input jacks each. Normal: V1A 12AX7, blackface tone stack (TREBLE 250k,
MIDDLE 10k, BASS 250k), VOLUME with the BRIGHT switch (120 pF), V1B. Vibrato: the same with V2,
then the dry path (3.3M || 10 pF), the spring reverb (paralleled 12AT7 driver, reverb
transformer, 4AB3C1B tank, V4A recovery, REVERB 100k) and V4B, whose output passes the opto
vibrato (V5 oscillator, neon bulb, LDR on the INTENSITY pot, 4.2 to 11.4 Hz). Both channels mix
into a 12AT7 long-tailed-pair phase inverter; 4x 6L6GC in fixed bias (-52 V) with 1500 grid
stoppers and 470 screen resistors. Negative feedback: 820 from the 4 ohm speaker terminal into
the phase-inverter tail, solved together with the preamp, the output stage and the speaker
current (no unit delay). Output transformer Hammond 1750W data (the 125A29A replacement);
about 90 W below 10 % THD. Supply: silicon rectifier, 35 uF, choke (Hammond 194B data), 20 uF,
1k, 20 uF, 4.7k, 20 uF, transformer Hammond 290FX data; nothing fitted. Controls: per channel
BRIGHT, VOLUME, TREBLE, MIDDLE, BASS; REVERB, SPEED, INTENSITY, INPUT, REVERB and VIBRATO
pedals. Cabinet: two Jensen C12N in parallel (4 ohm), simulated like the 1x12. Sources and
values: [blackface-2x12-reference.md](blackface-2x12-reference.md).

## Solid State '85 1x10 (after the June 1985 Sidekick Reverb 25 drawing)

The transistor amp of the set. Preamp with M5218 op-amps on +/-15 V zener rails: input stage
IC1a (non-inverting, GAIN as a rheostat in its feedback tap), VOLUME 10k with the wiper to
ground (it shunts both the stage input and its output), active three-band EQ IC2a with
gyrator bass (about 31 Hz) and mid (about 330 Hz) resonators and a treble shelf, a 1.5k / 0.1
uF network into two silicon diodes to ground, the PRESENCE stage IC3 and MASTER 50k. Spring
reverb from the pre-out: bridged op-amp driver (2x 135 ohm into the tank coil), recovery
stage and REVERB 10k; the 4AB3C1B tank model stands in for the original pan, its output level
fitted (+33 dB) so that REVERB at 10 returns the tail about as loud as the dry signal. Power amp: a
discrete class-AB stage with closed-loop gain 48 (1 + 47k / 1k), modelled as an ideal
amplifier whose swing follows the unregulated rails (output drop and 0.5 ohm emitter
resistors), Zobel network, solved together with the speaker current. Supply: bridge
rectifier, 2x 3300 uF; transformer source resistance fitted to 25 W at 5 % THD into 8 ohm.
Op-amp networks are solved by nodal analysis with the op-amps as ideal amplifiers that clamp
at their swing and slew rate. Controls: VOLUME, GAIN, TREBLE, MIDDLE, BASS, PRESENCE, REVERB,
MASTER, INPUT 1 / 2, REVERB pedal. Cabinet: Solid State 1x10, the simulated open-back box of the
original with a Jensen C10R (the original speaker is not documented), 8 ohm. Sources and values:
[solid-state-25-reference.md](solid-state-25-reference.md).

## Brit Blues OD (after the BB-1 schematic)

Two linked gain stages with a dual-stage drive pot, diodes, tone and load network. Topology
after the General Guitar Gadgets drawing of the original black unit: input 10n/1M, stage-2 input
2x 220n + 2x 4k7, 47 pF feedback. Version switch on the pedal: production (4k7/3k3, 47 pF) or
first run (27k/33k, 10 pF). Op-amp as an ideal amplifier with limited swing. Reference drawing
and part table: [pedal-references.md](pedal-references.md).

## Green OD 9 (after the TS9 schematic)

Clipping stage with the 1N4148 pair in the feedback, tone and output network, ideal buffers,
simplified op-amp. Drive 500k A and level 100k A with audio taper (10 % at mid position). The
CLEAN MOD switch (agreed exception to the original-controls rule) changes the 51 k in series
with the drive pot to 4.7 k. Reference drawing and part table:
[pedal-references.md](pedal-references.md).

## Yellow Asym OD (after the SD-1 schematic)

Roland service notes 03.03.1981, sheet 2. Coupling, asymmetric diodes, tone and load network.
Drive 1M A, tone 20k W. Buffers and op-amp are idealised.

## Round Fuzz (after the Fuzz Face schematic)

Coupled Q1/Q2 KCL, fuzz, volume (500k A) and loaded output. The guitar is a fixed 8.2 k source
impedance. A switch on the pedal selects the factory version:

- GE (default): germanium PNP pair, positive ground, 470 ohm + 8.2 k in the Q2 collector;
  germanium parameters are nominal.
- SI: the silicon version with BC108C NPN transistors and negative ground. The only other part
  change is 470 ohm to 330 ohm in the Q2 collector split
  (https://fuzzcentral.ssguitar.com/fuzzface.php). The NPN circuit is the mirror image of the
  PNP one and is solved that way. BC108C after the Central Semiconductor BC107-109 data sheet:
  hFE 500, VBE 0.62 V at 2 mA, reverse beta 5, leakage neglected. Operating point (NPN, above
  ground): Q1 base 0.56 V, Q1 collector 1.20 V, Q2 collector 3.81 V.

Reference drawings and part table: [pedal-references.md](pedal-references.md).

## Treble Booster (after the Rangemaster schematic)

All nine R/C/Q positions of the GGG reference (JD Sleep, 2003-04-19) are mapped; coupled
transistor/BOOST/output/load solver. C3 sits at an ideal battery. Germanium parameters and pot
taper are nominal.

## Plus Dist (after the Distortion+ schematic)

Netlist and values from the ElectroSmash analysis
(https://electrosmash.com/mxr-distortion-plus-analysis): C2 10n / R2 1M input high-pass,
741 non-inverting stage with R4 1M feedback and R3 4.7k + DISTORTION (1M) + C3 47n to ground
(gain 2 to 213), C4 1u and R5 10k into the 1N270 germanium pair with C5 1n, OUTPUT 10k from
that node to ground; the wiper drives the amp input directly. C1 1n sits at the input jack and
R1 10k in series with the op-amp input; with the ideal pickup source neither carries signal
current. The 741 is the dominant-pole op-amp model shared by the op-amp pedals
(`OpAmpStage.h`): GBW 1 MHz, slew rate 0.5 V/us (data sheet), open-loop gain 2e5, output swing
+-3.5 V around the 4.5 V bias, which C6 holds at AC ground. 1N270: Is 0.2 uA, n 1.5 (0.33 V at
1 mA, inside the 0.3-0.45 V forward voltage ElectroSmash gives). DISTORTION is a linear 1M
rheostat whose resistance falls clockwise, OUTPUT a 10k audio pot.

## Black Op Dist (after the RAT schematic)

Netlist and values from the ElectroSmash analysis (https://electrosmash.com/proco-rat): R1 1M
pull-down, C1 22n / R2 1M input high-pass, R3 1k with C2 1n into pin 3; LM308 non-inverting
stage with DISTORTION 100k A parallel C4 100p in the feedback and two legs to ground, R4 47R +
C5 2.2u and R5 560R + C6 4.7u (gain up to 1 + R_dist / (R4 || R5) = 2307). The LM308 with its
30 pF compensation uses the shared op-amp model (`OpAmpStage.h`) with the ElectroSmash figures:
slew rate 0.3 V/us, about 30 dB open-loop gain at 10 kHz (GBW 316 kHz), open-loop gain 3e5,
output swing +-3.5 V. C7 4.7u and R6 1k feed the 1N914 pair to ground; FILTER 100k A + R7 1.5k
into C8 3.3n (475 Hz to 32 kHz) is loaded by C9 22n into the Q1 gate (R8 1M). Q1 2N5458 is a
square-law source follower into R9 10k (nominal Idss 6 mA, Vgs(off) -3.5 V, gain 0.92), C10 1u
into VOLUME 100k A; the wiper drives the amp input directly.

## Gold Transparent OD (after the Centaur schematic)

Parts and designators from the Aion Electronics Refractor documentation, a part-for-part
replica (https://aionfx.com/app/files/docs/refractor_legacy_documentation.pdf); connections
cross-checked with the ElectroSmash analysis (https://electrosmash.com/klon-centaur-analysis),
J. Chowdhury's circuit model (https://github.com/jatinchowdhury18/KlonCentaur, BSD-3) and a
clone netlist (https://github.com/grant-cox/KLON). Voltages are relative to the 4.5 V bias.

- Input buffer: R1 10k, C1 100n, R2 1M, TL072 follower.
- Gain stage: C3 100n to node A, R6 10k || C5 68n into the non-inverting input, which the GAIN1
  track (input end to wiper, g x 100k) ties to the bias. Feedback R12 422k || C8 390p; to ground
  R11 15k || C7 82n, R10 2k and the rest of the GAIN1 track. Mid-band gain 1 + 422k / (17k +
  track) = 4.6 to 25.8.
- Feed-forward 1: R7 1.5k from node A to C16 1u and R19 15k into the summing node.
- Feed-forward 2 (GAIN2 gang, opposite sense): R5 5.1k || C4 68n to node X; R8 1.5k and C6 390n
  + R9 1k to ground; GAIN2 track from X to the wiper (g x 100k) and on to ground. From the wiper
  R17 27k and R18 12k + C12 27n into the summing node, R15 22k + C11 2.2n to the clipper output.
- Clipper: C9 1u and R13 1k into the germanium pair to ground, C10 1u and R16 47k into the
  summing node.
- Summing amplifier: inverting, R20 392k || C13 820p.
- TREBLE: inverting unity-gain shelf, R22 / R24 100k, C14 3.9n to the wiper of the 10k pot, R21
  1.8k to the input side and R23 4.7k to the output side.
- Output: C15 4.7u and R25 560 into OUTPUT 10k to ground; the wiper (R28 100k pull-down) drives
  the amp input directly.

All three op-amps are the shared TL072 model (`OpAmpStage.h`): GBW 3 MHz, slew rate 13 V/us,
open-loop gain 2e5. The gain stage runs on 9 V (swing +-3 V); the summing and treble stages on
the charge pump's +18 V / -9 V, an ideal supply in the model (swing +-12 V). The input networks
are solved with the summing node at virtual ground and see the summing amplifier's finite gain
through their driving-point conductance at that node. The original diodes are unidentified
germanium parts (ElectroSmash names 1N34A, Aion measures about 0.35 V): Is 0.12 uA, n 1.5,
0.35 V at 1 mA. The 68k anti-pop resistors on the bypass switch carry no signal while the pedal
is on and are not modelled. GAIN is a dual 100k linear pot, TREBLE and OUTPUT 10k linear.

## Orange Dist 1 (after the DS-1 schematic)

Netlist from the dual op-amp drawing credited by the ElectroSmash analysis
(https://electrosmash.com/boss-ds1-analysis; drawing:
https://thermionic-studios.com/wiki/images/5/50/Boss_DS-1Schematic2.png, see
`docs/reference-data/third-party-sources.md`). The op-amp is the NJM2904 the analysis uses. Supply
9 V, bias rail 4.5 V (R24/R25 10k, C15 47u).

- Input buffer: R1 1k and C1 47n into the base of Q1 (R2 470k to the bias), Q1 2SC2240 emitter
  follower with R3 10k. Q1 is linear: input resistance R2 || (beta + 1)(re + R3), emitter as a
  Thevenin source with re from its operating point (0.34 mA, re 77 ohm).
- C2 0.47u with R4 100k to the bias, the Q6 switch, R5 1M to the bias, C3 47n into Q2.
- Booster: Q2 2SC2240 common emitter with R6 100k base to ground, R7 470k || C4 250p from
  collector to base, R8 10k to 9 V, R9 22 ohm emitter; C5 68n into R10 100k to the bias and R39
  47k to IC1A pin 3, which D8 1N4148 clamps against ground. Q2 is an Ebers-Moll transistor
  (Is 1e-14 A, beta 300 from the GR rank 200-400, reverse beta 5); Q2, C3, C4, C5, R6-R10, R39
  and D8 are solved together by Newton's method every sample. The operating point of these
  values is 0.64 V base, 4.38 V collector, 0.45 mA. ElectroSmash quotes about 5.8 V for the
  collector; with R6 100k and R7 470k that needs a beta of about 65.
- IC1A follower, IC1B non-inverting gain stage: DIST 100k B from the output to the wiper with
  C7 100p across it, the wiper on pin 6 through R11 100k, the rest of the track + R13 4.7k +
  C8 0.47u to ground. Gain 1 to 1 + 100k / 4.7k = 22.3. Both halves use the shared op-amp model
  (`OpAmpStage.h`) with NJM2904 data: unity-gain bandwidth 0.6 MHz, slew rate 0.5 V/us, open-loop
  gain 100 dB, output 0.1 V to 7.5 V on 9 V. R40 1k (output pull-up of the M5223AL fit) does
  not change the gain and is not modelled.
- Clipper: R14 2.2k and C9 0.47u into the D4/D5 1N4148 pair and C10 10n to the bias.
- TONE: R16 6.8k + C12 100n (low-pass, 234 Hz) and C11 22n + R15 2.2k + R17 6.8k (high-pass,
  1063 Hz), mixed by TONE 20k B; LEVEL 100k B from the TONE wiper; R18 10k and the Q7 switch
  into R19 1M, C13 47n to the base of Q3 (R20 1M). The clip node, tone, level and Q3 input
  are one linear network, solved exactly around the diode pair.
- Output: Q3 2SC732 emitter follower (R21 10k, linear like Q1), R22 1k, C14 1u, R23 100k;
  C14 is solved with the amp's input network.

The 2SK30A switches Q6 and Q7 are on while the pedal is on and are modelled as their channel
resistance at zero gate voltage, 1 / |Yfs| = 833 ohm (data-sheet minimum |Yfs| 1.2 mS).

## Brit Drive (after the Drive Master schematic)

Netlist, value table and source comparison: [pedal-references.md](pedal-references.md). Controls:
GAIN, BASS, MIDDLE, TREBLE and VOLUME, as on the original.

- Input: C1 10 nF into R2 1M (15.9 Hz), R1 2.2M across the jack.
- IC1a non-inverting with R3 2.2k + C3 100 nF to ground. GAIN 100k has its wiper on the output:
  one side of the track is the feedback resistor (100 pF across it), the other side lies in
  series with R4 10k in front of the inverting second stage (R5 680k || C6 220 pF). The mid-band
  gains run from 1.0 x 6.2 (GAIN 0) to 46.5 x 68 (GAIN 10). Both halves use the shared op-amp
  model (`OpAmpStage.h`) with TL072 data (3 MHz, 13 V/us, output +-3 V around the bias).
- Clipper: C7 220 nF and R6 1k into two anti-parallel red LEDs (n Vt 51.7 mV, 1.715 V at 1 mA,
  from the 2.0 V at 20 mA of a standard red GaAsP LED).
- Tone stack and VOLUME hang on the LEDs without a buffer. LEDs, R6/C7, the stack, VOLUME 20k
  log, R11 22k, C13 470 pF, R12 1M and the amp's input network are one network of ten nodes: the
  node matrix is inverted when a pot or the load changes, and the LED pair is solved by
  Newton's method every sample.

`tests/test_op_amp_pedals.cpp` compares the small-signal response with an independent complex
node analysis of the netlist and the stack with the published tone control curves.

## Brit Fuzz MkII (after the Tone Bender MkII schematic)

There is no factory drawing; the netlist follows the Fuzz Central drawing "ToneBender
Professional MKII" (https://fuzzcentral.ssguitar.com/mkII.php; drawing
https://fuzzcentral.ssguitar.com/mkII/mkIIschematic.gif, see
`docs/reference-data/third-party-sources.md`) with the standard 1966 Sola Sound values. Three
OC81D germanium PNP transistors, positive ground, 9 V battery with 50 uF across it.

- Input: 0.01 uF from the jack to ground, 5 uF into the base of Q1, 100k from the base to ground.
  Q1 has no other bias path: its collector current comes from its own leakage.
- Q1: grounded emitter, 10k collector load, 0.1 uF into the base of Q2.
- Q2 and Q3 as a direct-coupled pair: Q2 grounded emitter with 100k collector load straight
  into the base of Q3, 100k from the emitter of Q3 back to the base of Q2.
- ATTACK 1k linear from the emitter of Q3 to ground, its wiper to ground through 5 uF.
- Q3 collector load 8.2k + 470 ohm to the battery; the output is taken between them through
  0.01 uF into LEVEL (100k audio), wiper to the output jack.

All six transistor nodes are solved together by Newton's method every sample (Ebers-Moll with
collector-base leakage, trapezoidal capacitors). Transistors: hFE 70 / 70 / 100 as drawn,
saturation current and reverse alpha as in the Round Fuzz, leakage 2 uA in each. With these
values the operating point is Q1 collector -8.5 V, Q2 collector -0.23 V, Q3 emitter -0.08 V
and Q3 collector -8.3 V, inside the typical MkII voltages of the vero-p2p value table
(https://vero-p2p.blogspot.com/2022/10/tone-bender-mkii-component-values-table.html). Small-signal
gain at 1 kHz with LEVEL full is 33 dB with ATTACK at zero and 55 dB at full; above a few
millivolts of input the pair clips. As for the Round Fuzz, the guitar is an 8.2k source and a
15 kHz low-pass after the output tap stands for the transistors' transit frequency and
collector-base capacitance.

## Sustain Fuzz (after the Big Muff Pi schematics)

Four-transistor fuzz in two factory versions with the same circuit (VERSION switch on the pedal):

- '77 (default): the 1976-77 "V3" as drawn by ElectroSmash
  (https://electrosmash.com/posts/big-muff-pi-analysis/, "Big Muff Pi Version3 Schematic").
- '73: the 1973 "Ram's Head" unit 73#18 as traced by Kit Rae
  (https://www.bigmuffpage.com, "Version 2 Big Muff - Ram's Head 73#18").

Both drawings use the same designators; values are given as '77 / '73. Supply 9 V.

- Input booster Q4: R2 39k / 33k and C1 1u / 100n into the base, R14 47k / 100k base to
  ground, R9 470k || C10 470p from collector to base, R13 10k / 12k to 9 V, R22 100 ohm emitter.
  Operating point: collector 7.15 V / 4.62 V.
- SUSTAIN 100k linear: C4 1u / 100n from the Q4 collector to the top of the track, the other end
  to ground through R23 1k / 820 ohm; the wiper feeds C5 100n / 150n and R19 10k / 7.5k.
- Two clipping stages Q3 and Q2: R20 / R16 100k base to ground, R17 / R15 470k || C12 / C11 470p
  from collector to base, C6 / C7 1u / 100n in series with an anti-parallel 1N914 pair
  (D3/D4, D1/D2) from collector to base, R18 / R11 10k / 12k to 9 V, R21 / R10 150 / 100 ohm
  emitter. C13 100n and R12 10k / 7.5k couple the two stages.
- TONE 100k linear between the high-pass C9 4n + R5 22k / 33k (clockwise, treble) and the
  low-pass R8 39k / 33k + C8 10n (counter-clockwise, bass); the wiper feeds C3 100n.
- Output booster Q1: R7 430k / 390k from 9 V and R3 100k to ground on the base, R6 15k / 12k
  collector, R4 3.3k emitter; C2 100n to VOLUME 100k linear.

The transistors are Ebers-Moll (Is 1e-14 A, reverse beta 5). The drawings give no gain:
forward beta 300 for the BC239 of the '77 (middle of its B group), 200 for the FS36999
(2N5133 family) of the '73. The diodes use the 1N4148 data of the other pedals.

The whole pedal and the amp's input network are one circuit of resistors and capacitors
(trapezoidal) with ten nonlinear ports: base-emitter and base-collector of the four transistors
and the two diode pairs. The linear part is reduced to those ports when a pot moves, and every
sample solves the ten port voltages by Newton's method with SPICE junction limiting. A junction
whose exponential is negligible (reverse-biased) drops out of the elimination, and once the steps
are below 0.1 mV the factored Jacobian of the previous iteration is reused.

## Orange Phase (after the Phase 90 schematic)

Four-stage JFET phaser in two factory versions (VERSION switch on the pedal). Netlist, values and
designators from the General Guitar Gadgets drawing "MXR Phase 90", version 2015June30
(https://generalguitargadgets.com/pdf/ggg_p90_sc.pdf, see
`docs/reference-data/third-party-sources.md`):

- '74 (default): the first production ("script logo"), without R15.
- '77: the later production ("block logo") with R15 22k from the last stage into the summing node
  of the second. The sweep gets a resonant peak and the upper notch becomes shallower.

SPEED is the only control. Supply 9 V, reference 5.1 V from the zener D2 (R16 10k, C6 10u).

- Input: R1 10k, C1 10n, R2 470k to the reference, op-amp follower.
- Four equal stages: 10k / 10k around the op-amp, 47n into the + input, from there 22k in parallel
  with the channel of a 2N5952 to the reference. Each stage turns the phase by 0 to 180 degrees
  around 1 / (2 pi R 47n), 154 Hz with the channel closed and about 3.4 kHz at the top of the sweep.
- Mixer: 2N4125 PNP with its emitter at the reference, 150k each from the dry and the wet signal
  into the base, 150k from collector to base, 56k collector load; 47n, 150k to ground and 10k in
  series to the jack. Operating point: collector 3.29 V.
- LFO: 15u charged from the op-amp output through 4.7k + SPEED (500k reverse log), thresholds from
  470k / 150k, 150k + 10n around the op-amp against switching clicks. The sweep follows the
  exponential charging curve and spends more time rising than falling: 0.13 Hz to 9.8 Hz, 1.1 Hz at noon.
- Gates: 3.9M from the 15u capacitor, 1M from the 250k bias trimmer, 47n to the reference. This is
  a 4 Hz low-pass, so the sweep gets shallower at high SPEED.

The JFETs follow the Shichman-Hodges law in all regions, including negative channel voltage, with
the values measured on a 2N5952 in "Wave Digital Model of the MXR Phase 90 Based on a Time-Varying
Resistor Approximation of JFET Elements" (DAFx24, paper 13, table 1,
https://www.dafx.de/paper-archive/2024/papers/DAFx24_paper_13.pdf): pinch-off -2.021 V, saturation
current 5.367 mA, lambda 0.004. The channel resistance depends on the signal, which causes the
pedal's slight distortion. The trimmer is set so that the gates reach 3.10 V at the low end of a
slow sweep, the low point of the gate signal in the same paper (3.25 V offset, 0.15 V amplitude);
the model gives 3.28 V and 0.16 V at the paper's 2 Hz.

Assumptions: matched JFETs, ideal op-amps with 1 V to 8 V output swing on 9 V, a stiff reference
voltage, 2N4125 with Is 1e-14 A and forward beta 100 (data sheet 50 to 150).

Every sample solves each stage as one implicit equation (Newton, trapezoidal capacitor). In the '77
an outer Newton iteration closes the feedback loop over stages two to four. The mixer is solved
together with the output network and the amp's input network.

## Blue Chorus (after the CE-2 schematic)

Bucket-brigade chorus with the two original knobs, RATE and DEPTH. Values and designators from the
factory schematic, checked against the redrawn schematic and part list of ElectroSmash (files and
hashes in `docs/reference-data/third-party-sources.md`). Supply 9 V, reference 4.5 V.

- Input: R1 1k, C1 47n, R2 470k, emitter follower Q1 (2SC732TM, R3 10k), C2 470n, then an inverting
  op-amp with treble boost: 47k || (6.8n + 10k) at the input, 47k || 100p feedback. Gain 1 at low
  frequencies, 5.7 above 2.3 kHz.
- Dry path: R21 47k straight into the output op-amp, which cuts the treble again with the same parts
  in its feedback. R25 470, C17 1u, R26 100k at the jack.
- Wet path: C5 33n / R8 100k and a third-order low-pass around Q2 (three 10k, 3.3n, 8.2n, 470p,
  about 6.6 kHz), the MN3007 with 1024 stages, the same low-pass around Q3 behind C10 33n / R15 330k,
  C14 33n and R22 47k into the output op-amp. The coupling capacitors and the filter capacitors
  divide the signal a little, so the wet path is 2.8 dB below the dry one at 330 Hz.
- LFO: Schmitt trigger and integrator (R29 33k, R30 47k, R32 1M, C19 100n) give a triangle; RATE
  runs from 0.32 to 3.56 Hz.
- Clock: the LFO voltage (R35 220k, C21 10n, Q4, R36 / R37, D1) sets where C22 47p starts to charge
  through R38 150k; the MN3101 halves that frequency. Clock 110 kHz (4.65 ms) with DEPTH at zero,
  99 to 124 kHz at noon, 91 to 146 kHz (5.6 to 3.5 ms) at full DEPTH.

A published measurement of a unit gives 110 kHz at DEPTH zero, 100 to 128 kHz at noon and an LFO of
0.3 to 3.5 Hz (diystompboxes.com topic 89044 and anasounds, both as quoted by
https://github.com/dataforte-audio/coral-ensemble). The 110 kHz set the one free value, the
switching time of Q5 and the clock chip (0.7 us); the other figures follow from the parts.

**Bucket brigade** (`src/dsp/circuits/pedals/BucketBrigade.h`): a clocked system, one step per
clock period. Every sample is taken from the input filter at the clock instant and leaves
stages / 2 clock periods later; the outputs hold it for one period. The filters are solved exactly
between the samples, so the clock is not tied to the sample grid and fold-over and images come out
as in the circuit. Distortion and transfer loss follow the data sheet of the MN3008 (same family,
15 V: 0.5 % at 0.78 Vrms, 2.5 % at 1.2 Vrms, -3 dB at 10 kHz with a 40 kHz clock); the voltage swing
scales with the supply, as the 5 V chip V3205 confirms (0.36 Vrms at 2.5 %), and the transfer loss
with the number of stages and the clock frequency.

Assumptions: transistors with a current gain of 300, op-amp swing of 3 V around the reference (LFO
op-amp 1 V to 8 V), clock threshold at half the supply, diode D1 0.5 V, bias trimmer set for symmetric
clipping. The clock residue at the output lies above 90 kHz and is left out. Switching the pedal on
starts with an empty delay line.

## Analog Echo (after the DM-2 schematic)

Bucket-brigade delay with the three original knobs REPEAT RATE, ECHO and INTENSITY, in the first
version with the MN3005 (4096 stages). Values and designators from the factory schematic (files and
hashes in `docs/reference-data/third-party-sources.md`). Supply 9 V, reference 4.5 V.

- Input, treble boost, dry path and output op-amp with the treble cut are those of the Blue Chorus,
  with R1 10k and C2 1u.
- Compander NE570 (data sheet ON Semiconductor NE570/D): the first half compresses 2:1 before the
  delay line, the second half expands behind it. Both rectifiers average over 2.2 ms (10k and 220n),
  so the attack of a note passes before the gain has followed.
- Before the delay line a third-order low-pass around Q2 (6.8n, 82n, 330p), behind it a third-order
  one around Q3 (2.2n, 33n, 1n) and a second-order one around Q4 (39n, 330p). Together they peak near
  1.6 kHz and cut steeply from about 2.5 kHz. They act on every repeat again.
- MN3005: the bucket-brigade model of the Blue Chorus with 4096 stages. The CANCEL trimmer joins
  the two outputs.
- Clock: RC oscillator of the MN3101 with 100p, 22k and REPEAT RATE (1M linear, clockwise = shorter).
  Its data-sheet table (5.2 to 440 kHz for 1M to 5k) gives the period. The CLOCK trimmer is set
  for the specified longest delay of 300 ms (clock 6.8 kHz); the shortest is then 19 ms (specified 20 ms).
- INTENSITY (50k linear) returns the expander output through 100n and 22k to the compressor, ECHO
  (50k linear) feeds it through 1u and 47k to the output.

The expander undoes the compressor, so a gain in the loop counts squared. With the peak of the
filters the loop gain passes one near 1.6 kHz at about three quarters of INTENSITY: the pedal
oscillates by itself, held by the op-amp swing and the saturation of the delay line.

Assumptions as for the Blue Chorus; also the output swing of the NE570 from 0.7 V to 7.6 V around its
3.0 V rest voltage, its rectifier bias current (50 nA, data sheet below 100 nA), and trimmers set
as in the service procedure (symmetric clipping, no clock residue at the output). Switching the pedal
on starts with an empty delay line.

## Red Comp (after the Dyna Comp schematic)

Compressor around the transconductance amplifier CA3080 with the two original knobs SENSITIVITY
and OUTPUT. Netlist and values from the ElectroSmash drawing; the drawing of General Guitar Gadgets
has the same circuit (files and hashes in `docs/reference-data/third-party-sources.md`). Supply 9 V.

- Input: 10n, 10k, follower Q1 with 1M to the 2.5 V reference and 10k at the emitter.
- OTA input: 1u to the inverting input, the 2k trimmer to the other one, there 15k || 10n and 1u to
  ground. The OTA amplifies the drop across the trimmer, 2 / 17 of the signal at low frequencies
  and more above 1 kHz. The 1n at the output takes the treble back.
- OTA: output current = control current x tanh(v / 2 V_T) into 150k, so large signals distort.
- Phase splitter Q2 (10k / 10k). Both outputs drive a detector (10n, 1M, 1N914, transistor) that
  discharges the 10u capacitor C8; 150k charges it again (1.5 s).
- Q5 turns the voltage of C8 into the control current through 27k and SENSITIVITY (500k linear).
  At full SENSITIVITY the current without a signal is 271 uA, at zero 15 uA (25 dB less gain).
- Output from the emitter of Q2 through 50n and 10k to OUTPUT (50k audio).

At full SENSITIVITY the output stays within 1 dB for inputs from 20 mV to 320 mV peak. The control
current needs some milliseconds to fall after a loud attack; in that time the OTA runs into its limits and the
attack is clipped, as in the original. Quiet passages, and with them noise and hum of the guitar,
come up when C8 charges again.

Where the two drawings differ, the ElectroSmash values are used: reference divider 56k / 22k (56k / 27k in
the other drawing), 50n at the output (47n), transistors 2N3904 (2N5089), no 1.5M resistor at the input jack.
The tapers of the pots come from the part list of General Guitar Gadgets.

Assumptions: published SPICE values of the 2N3904 without Early effect and junction capacitances;
CA3080 after its data sheet (Intersil FN475: transconductance, 2 uA input bias current and 0.71 V at the control
input for 500 uA, output limits), with its offset trimmed out; the supply
and reference capacitors are charged when the pedal is selected.

## Photo Vibe (after the Uni-Vibe schematic)

Four phase stages whose shift follows the light of one lamp on four photocells, with the original
controls SPEED, INTENSITY and VOLUME, the CHORUS / VIBRATO switch and the CANCEL footswitch.
Netlist and values from R.G. Keen's drawing G1 of the original (2003) with its part list, both at
General Guitar Gadgets (files and hashes in `docs/reference-data/third-party-sources.md`). The audio
part runs on a regulated 15 V supply, the lamp part on the 19.9 V in front of the regulator.

- Input: 22k / 47k divider and 1u, then the preamp Q1 to Q3 with feedback from the output emitter
  and a 1.2M collector resistor at Q1.
- Phase stages: Darlington splitter with 4.7k at collector and emitter. The collector feeds the next
  base through C5 15n, C9 220n, C12 470p and C15 4.7n, the emitter through 1u, the photocell and 4.7k.
  The base is biased through 100k with a 1u bootstrap, so the emitter gain is 0.98 and the collector gain 1.12.
- Mixer: CHORUS adds the preamp output and the last stage through 100k each. VIBRATO takes only the
  last stage through 47k / 100k, so the pitch moves and the frequency response stays nearly flat.
  VOLUME is 100k audio, unity gain is at about 0.9 of its travel.
- Oscillator: Q11 and Q12 with three 1u capacitors, SPEED as a double 100k reverse audio pot, 0.85 to 4.1 Hz.
  INTENSITY (50k linear) feeds the lamp driver Q13. The swing grows with the speed, as in the original.
- Lamp: tungsten filament, 12 V / 25 mA. Resistance, radiation and heat capacity follow from the
  rating and the temperature of the filament, so the light is slower and more uneven than the current.
- Photocells: `tau dn/dt = light - n^(1/gamma)` with gamma 0.7 and tau 11 ms, so they turn bright
  faster than dark. Full light gives 15.6k, 8.7k, 10.3k and 8.4k for the four cells, fitted to the
  minimum, average and maximum resistances and the slopes measured on an original
  (DAFx 2019, paper 31, table 1). The averages are within 7 %, the
  minima within 5 %, the maxima within a factor of 1.9.
- CANCEL shorts the base of the lamp driver, as the original footswitch does: the lamp goes dark and
  the signal still runs through preamp, phase stages and mixer. It is not a bypass.

All transistors of the audio path are solved together at every sample, with moving photocells and
the load of the next stages. The lamp part runs at about 6 kHz and the cell conductances between
its steps are interpolated.

Assumptions: transistors 2SC539 and 2SC828 with 10 fA saturation current and a current gain of 250
(data sheet range 130 to 520), without Early effect and junction capacitances; diodes as 1N914; the
first input jack is used and the second one is open; the emitter resistor of the lamp driver is
200 ohm, as the notes of the drawing give it for a 12 V / 25 mA lamp (other units have 150 ohm); 100 M dark resistance of the cells. The top speed
follows from the 4.7k resistors on the drawing. Units with 3.3k or 2.2k there run faster.

## Pedal-to-pedal coupling

In a chain every pedal sees the output network of the pedal before it and is loaded by the input
of the pedal after it (`src/dsp/circuits/pedals/PedalPort.h`):

- **Output:** series resistance and coupling capacitor with the resistance and capacitance to
  ground behind them, at the present pot positions, for each pedal.
- **Round Fuzz, Brit Fuzz MkII and Treble Booster** have low-impedance transistor inputs. Their
  first stage is solved together with that network, as with the guitar's 6.5 k. The Round Fuzz
  behind a buffered pedal gets about 19 dB more signal at very low level than from the guitar.
- **All other pedals** have high-impedance inputs (Green OD 9 511 k, Yellow Asym OD 480 k, Brit
  Blues OD 1 M, Plus Dist and Black Op Dist with 1 nF to ground, Gold Transparent OD 1.01 M, Brit Drive 688 k, Orange Phase 480 k,
  Blue Chorus 396 k, Analog Echo 405 k, Red Comp 430 k, Photo Vibe 68 k).
  They load the pedal before them; the Sustain Fuzz enters with its small-signal input
  resistance (44 k '77, 36 k '73).
- **Bypass:** Green OD 9, Yellow Asym OD, Orange Dist 1, Gold Transparent OD, Blue Chorus and Analog Echo have a buffered
  bypass. Switched off they stay in the chain as a unity-gain buffer between other pedals; the
  others are true bypass and connect their neighbours directly. The Photo Vibe has no bypass: switched
  off (CANCEL) its circuit stays in the path with the lamp dark.

Simplifications: the output network of the Brit Drive in front of a low-impedance pedal is exact
while its LEDs are off; when they conduct it deviates by up to about 1 % (VOLUME and GAIN full).
The output network of the Photo Vibe leaves out the part of the load current that comes back through
its phase stages: up to 1.7 % in front of 5 k and 0.7 % in front of 60 k at full VOLUME.
The diode clipper at the output of the Plus Dist counts as a voltage source for
the next pedal, and the amp sees the guitar when no pedal is on, also behind a buffered bypass.

## Pedal-to-amp coupling

Each pedal reports its circuit output impedance (`getOutputImpedance()`): Green OD 9, Blue Chorus and Analog Echo 470 ohm,
Yellow Asym OD 1 k, Brit Blues OD, Round Fuzz, Treble Booster, Plus Dist, Black Op Dist, Gold Transparent OD, Brit Drive and Brit Fuzz MkII from their volume, OUTPUT, LEVEL or BOOST
pot position, Orange Dist 1 from its output follower and R22 (1.1 k), Sustain Fuzz from R6 and its VOLUME
pot position, Orange Phase from its mixer transistor, R29 and R30, Red Comp from R14 and its OUTPUT pot position, Photo Vibe from its mixer and VOLUME
pot position. Pedals that load their own output solve against the amp's input network (grid
leak, grid stopper, input capacitance). For the Tweed 4x10 without such a pedal, the pedal's
Thevenin source enters the original jack and grid network of V1 directly. For the others
RigManager applies

H_div = R_leak / (R_out + R_leak), tau = (R_stopper + R_out || R_leak) * C_in

as a latency-free one-pole low-pass before the first tube stage.

## Cabinets

All factory cabinets are physical simulations of driver, cabinet and air, not measured or
licensed IRs (`docs/simulated-cabinets.md`): Jensen P10Q (Tweed 4x10), P8R (Tweed 1x8), P12R
(Tweed 1x12), C10R (Blackface 1x10, Solid State 1x10), C12N (Blackface 1x12, Blackface 2x12), Celestion Blue 15 ohm
(Brit Alnico 2x12, Brit Alnico 1x12, 2x12 Alnico open back), G12M Greenback (Brit 25W 4x12, closed)
and Vintage 30 (Brit 60W 4x12, closed). Each cabinet has three microphone positions (MIC POSITION):
Close (2.5 cm in front, 4 cm off axis at the dust cap edge, default), Close Axis (dust cap centre)
and Room 1 m (on axis). The IRs are mono, 48 kHz, resampled to the host rate in `prepare`. The
output stage sees the speaker load of the same simulation (the drivers as wired, with Bl(x), Kms(x),
Le(x) and voice-coil heating; `simulated-cabinets.md`).

Output level: the line output follows the radiated power, not the speaker voltage:
level ~ U / sqrt(Z_load) * 10^((S_1kHz + 10 lg N) / 20) with the 1 kHz sensitivity of the
manufacturer curve, N drivers of the original cabinet and the rated load of the output stage
(Tweed 4x10: 4x 8 ohm in parallel = 2 ohm, Tweed 1x8: 4 ohm, Class-A 15: 15 ohm tap, otherwise 8 ohm). Relative levels only, no absolute
sound pressure (`tests/test_output_calibration.cpp`).

LEVEL MATCH (header switch, on by default) adds a fixed trim per amp after the speaker so that
every amp at its factory settings is about as loud as the Brit Lead '81 (chord E2/B2/E3/B3,
0.1 full scale = 35 mV peak per note, factory controls and cabinet, Close mic): Blackface '65 +14.1 dB, Tweed '59 +1.9,
Brit KT66 +8.4, Class-A 30 +6.3, Brit Lead 0, Tweed '58 1x8 +32.9, Class-A 15 +14.8, Brit EL34 -0.3, Brit KT66 '65 Head +6.8, Tweed '57 1x12 +13.8, Blackface '65 1x10 +19.2, Blackface '65 2x12 +13.4, Solid State '85 1x10 +11.7 (`RigManager::levelMatchDb`).
A fixed trim matches one playing level only: the Brit Lead compresses, the clean amps follow
the pick attack, so softer playing leaves the clean amps quieter and harder playing louder.
Turned up further, a clean amp still gets louder, as the original does. Off, the calibrated
loudness differences above remain. The circuit is not changed either way. OUTPUT
is a digital trim from -36 to +24 dB (default -15 dB) in front of the safety limiter.

## Tube evaluation

Every model evaluates its triodes C1-continuously: Koren tubes through
`wdf::TriodeKorenSmooth` (cubic Hermite tables of the exact law), the GE 12AX7/12AY7 tables
through `wdf::TriodeTableC1` (bicubic Hermite with PCHIP node slopes). Current and its
derivatives have no kinks, so the distortion does not depend on the supply voltage.

## Oversampling and real time

At 44.1/48 kHz the amp core runs with 4x oversampling, at 88.2/96 kHz with 2x, so at
176.4/192 kHz in both cases. Latency 3.44 samples (4x) or 2.29 samples (2x); the 4x decimator is
a half-band low-pass with > 70 dB stop-band attenuation from 30 kHz. On stereo tracks one rig
runs for the guitar input.

Windows builds use clang-cl; the plugin for releases is built with profile-guided optimisation
(`tools/pgo/build_pgo.ps1`, output bit-identical to the plain build). Block times of all amps
are listed in the README (CPU cost).

## Approximations

Oversampling, 16-sample control smoothing, fitted tube and transistor models, simplified
transformers and supplies, and the anechoic cabinet simulation (band limit 9-10 kHz) are
approximations of the original circuits.
Sub-network checks in the tests compare the mathematical sub-models with independent
solutions. Tests with a documented known deviation are listed with the reason in
`tools/ci/test_suites.json` (`known_red`).
