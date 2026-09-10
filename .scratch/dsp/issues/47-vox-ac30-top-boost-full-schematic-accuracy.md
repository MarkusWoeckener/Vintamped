# Issue 47: Vox AC30 Top Boost Complete Schematic & Component Accuracy

## Status: resolved
- Date: 2026-09-10
- Priority: High
- Blocked by: #46
- Component: \src/dsp/circuits/preamps/AC30Preamp.h\, \src/dsp/circuits/poweramps/PowerampEL84.h\, \src/dsp/circuits/ToneStack.h\

## Problem Description
Adversarial audit revealed multiple non-physical components and schematic deviations:
1. **Grid Stopper:** V1a has unhistorical 68k grid-stopper in code. Real schematic OS/065 has 0 ohm (jacks connect directly to grid/1M leak). 68k creates 15.6 kHz lowpass eating chime.
2. **Coupling Cap Cout:** V1a Cout is 4.7 nF in code, should be 47 nF (0.047 uF WIMA Tropydur). Current 4.7 nF cuts bass at 68 Hz instead of 6.8 Hz.
3. **Cathode Bias:** V1a and V1b share 1.5k || 25uF in the real amp (yielding ~3.0V bias). In code, single triode on 1.5k || 25uF yields ~1.5V bias (runs too hot, premature clipping).
4. **Gain Pot & Bright Cap:** Real OS/065 has 500k Log pot with NO bright cap. Code has 1M with 120pF bright cap copied from Fender.
5. **V2a to V2b DC Coupling:** V2a to V2b is directly DC coupled (~200V DC). In code, 22 nF AC coupling was used, blocking grid conduction loading on V2a anode.
6. **Cathode Follower Load:** Rk is 56k in Top Boost circuit (OS/010), not 100k.
7. **Tone Stack Tapers:** Treble and Bass pots are 1M Log (audio taper). Linear pots in code scooped mids drastically at 12 o'clock.
8. **LTP Inverter Symmetry:** OS/065 has 47k/47k plate loads (symmetric), code had 4% artificial asymmetry.

## Acceptance Criteria
- [x] V1a: 0 ohm grid stopper, Cout = 47 nF, shared cathode bias Vk ~ 3.0V.
- [x] 500k Log gain potentiometer without bright cap.
- [x] Galvanic DC-coupling from V2a anode to V2b cathode follower with Rk = 56k.
- [x] Authentic audio tapers on Vox Tone Stack pots.
- [x] Symmetric 47k/47k LTP phase inverter.
- [x] Clean headroom restored; smooth chime transitions to warm saturation.
