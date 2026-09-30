# Specification: Marshall Bluesbreaker BB-1 Pedal Alignment & Verification

## Overview
Alignment of the Marshall Bluesbreaker BB-1 pedal simulation (`MarshallBluesbreaker.h`) with the authentic early 1991/1992 UK "Original Wiring" traced by JD Sleep (General Guitar Gadgets). Verification of small-signal and large-signal responses, output impedance consistency, and strict test suite integration.

## Circuit Analysis & Component Inventory (Pre-95 UK "Original Wiring")
1. **Input & Stage 1 (IC1A Non-Inverting Pre-Gain Stage)**:
   - AC coupling: Cin = 10 nF, Rin = 2.2 MΩ to VREF (biasing).
   - Inverting reactive ground network:
     - R2 = 4.7 kΩ
     - R3 = 3.3 kΩ in series with C2 = 10 nF
     - In parallel: Zp = R2 || (R3 + 1/(s*C2))
     - In series with C3 = 10 nF to VREF (AC ground)
     - Exact continuous impedance: Zg(s) = [1 + s*((R2+R3)*C2 + R2*C3) + s^2*R2*R3*C2*C3] / [s*C3 * (1 + s*(R2+R3)*C2)]
   - Drive potentiometer dual-use: R15 = 100 kΩ linear:
     - Wiper connects to IC1A op-amp output.
     - Bottom track (Wiper to Lug 1): Rfb1 = drive * 100 kΩ in feedback loop of Stage 1.
     - Non-inverting gain: A1(s) = 1 + Rfb1 / Zg(s).
     - At drive = 0: A1(s) = 1 (unity gain buffer).
     - At drive = 1: A1(s) = 1 + 100k / Zg(s) (bass rolloff below ~330 Hz, mid/high boost).
   - Op-amp rails: TL072 powered by 9V (+/- 3.0V linear headroom around VREF = 4.5V).

2. **Interstage Coupling & Stage 2 (IC1B Inverting Soft-Clipper)**:
   - Top track of Drive pot (Wiper to Lug 3): rSeries2 = (1 - drive) * 100 kΩ.
   - Fixed series resistor: R8 = 4.7 kΩ.
   - AC interstage coupling capacitor: C6 = 0.22 µF (pre-95 UK specification).
   - Total series input impedance: Rin2(s) = rSeries2 + R8 + 1/(s*C6).
   - Feedback network:
     - R10 = 220 kΩ in parallel with series diode branch: R11 = 6.8 kΩ in series with 4x 1N4148 diodes (2+2 antiparallel).
     - Thevenin equivalent seen by diodes:
       - Open-circuit voltage: Vthev = R10 * iIn
       - Port resistance: Rth = R10 + R11 = 226.8 kΩ
       - Resulting feedback voltage: vf = (R10 * vDiode + R11 * vThev) / (R10 + R11)
     - Inverting op-amp output: vOpAmp = clamp(-vf, -3.0V, +3.0V).

3. **Stage 3 (Passive Tone Ladder)**:
   - Source resistor from IC1B output: R9 = 1.0 kΩ.
   - Tone pot: P = 25 kΩ linear (or 22 kΩ).
   - Tone capacitor: C8 = 10 nF to VREF.
   - Bridge resistor: R12 = 6.8 kΩ.
   - Shunt capacitor: C9 = 10 nF to VREF.
   - Load resistance: Volume pot Rvol = 100 kΩ.
   - Discretized 2nd-order transfer function H_tone(s) via Bilinear Transform.

4. **Stage 4 (Volume Control & Output Impedance)**:
   - Commercial 100 kΩ audio log potentiometer (10A taper).
   - Wiper output impedance Zout(r) derived directly from circuit Norton/Thevenin equivalent:
     - Source resistance driving top of pot: Rs(w) from Tone stage Thévenin impedance.
     - At DC: Rs(w) = R9 + (1 - w)*P + R12.
     - With Rvol = 100 kΩ, looking into wiper at electrical position r in [0, 1]:
       Zout(r) = [ r * Rvol * ((1 - r) * Rvol + Rs) ] / [ Rvol + Rs ]
     - For r = 0 (mute): Zout = 0 Ω.
     - For r = 1 (max): Zout = Rvol || Rs ≈ Rs * Rvol / (Rvol + Rs).

## Acceptance Criteria
1. Full component and topology mapping verified against JD Sleep "Original Wiring".
2. Small-signal frequency response across Drive / Tone / Volume matched to analytical reference model.
3. Large-signal clipping ceiling, diode conduction knee, and rail saturation verified with analytical bounds.
4. Mutation testing: intentionally corrupted component values (e.g. R11, R8, C6, Rvol) cause test failure.
5. Strict output impedance consistency between `MarshallBluesbreaker.h` and `RigManager.h`.
6. Zero heap allocations, no NaN/inf, stable reset and recovery.
7. Acceptance test suite (`acceptance_tests.exe`) single-pass passes with 0 overruns and 0 allocations.
8. Bit-exact binary deployment to all 4 required locations per `AGENTS.md`.
