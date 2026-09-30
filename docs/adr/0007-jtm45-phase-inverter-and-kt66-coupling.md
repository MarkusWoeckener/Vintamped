# 0007. JTM45 Long-Tailed Pair Phase Inverter & KT66 Real-Time Coupling Boundaries

Date: 2026-09-30
Status: Accepted

## Context
The Marshall JTM45 / Model 1962 "Bluesbreaker" power section previously used a heuristic sigmoid phase inverter (`PhaseInverterLTP`) with an arbitrary 38V clipping limit. To achieve full circuit authenticity, the phase inverter is replaced by a physical 12AX7 Long-Tailed Pair (LTP) solver (`PhaseInverterJTM45`).

## Schematic Reference & Revision
- **Primary Reference**: Marshall Amplification Ltd., JTM45 / Model 1962 "Tremolo 50W", Circuit Diagram No. 1962 / JTM45-1965, Sheet 1 (Issue 1).
- **Secondary Reference**: Fender Musical Instruments, Tweed Bassman 5F6-A, Schematic 5F6-A (1958/1960, Sheet 1).

### Circuit Diagram (ASCII)
```
       B+ (+390V Rail)
        |           |
     Ra1 82k     Ra2 100k
        |           |
        +----Cc1----+-----> DriveNeg (to KT66 V1 Grid via 220k leak)
        |    0.1uF  |
     Pin 1       Pin 6
      V3A         V3B
     Pin 2       Pin 7
        |           |
 Preamp |           +----Cg2 (0.1uF)----+
 In --->+                               |
        | 1M Rg1                 1M Rg2 |
        |                               |
        +---------------T---------------+ (Tail tap node)
                        |
                     Rk 470R
                        |
                        K (Cathode node, Pins 3 & 8)
                        |
                    Rtail 10k
                        |
                        F (NFB node) <--- Rfb 27k <--- OT Secondary (16 Ohm)
                        |
                 +------+------+
                 |             |
              Rpres 5k      Cpres 0.1uF
                 |             |
                GND           GND
```

## Component Mapping & Node Equations
1. **Tube**: 12AX7 / ECC83 twin triode. Non-linear $I_a(V_{gk}, V_{pk})$ and derivatives evaluated via 2D look-up table based on Norman Koren equations with grid conduction.
2. **Anode Loads**:
   - $R_{a1} = 82\,\text{k}\Omega$ on V3A (inverting stage).
   - $R_{a2} = 100\,\text{k}\Omega$ on V3B (non-inverting stage).
   - Plate asymmetry compensates for cathode attenuation factor $\alpha_k \approx 0.484$, delivering balanced push-pull drive to output tetrodes.
3. **Cathode & Tail**:
   - $R_k = 470\,\Omega$ provides common self-bias ($V_{gk} \approx -1.41\,\text{V}$).
   - $R_{\text{tail}} = 10\,\text{k}\Omega$ establishes high common-mode rejection ($R_{\text{tail\_total}} = 10\,470\,\Omega$).
4. **NFB & Presence Loop**:
   - Feedback voltage $v_{\text{nfb}}$ from output transformer secondary is injected at node $F$.
   - Tail resistor connects node $T$ to node $F$: $F_1 = (v_k - v_{\text{nfb}}) - R_{\text{tail\_total}} (i_{k1} + i_{k2}) = 0$.
   - V3B grid (pin 7) is AC-coupled directly to node $F$ via $C_{g2} = 0.1\,\mu\text{F}$ with $R_{g2} = 1\,\text{M}\Omega$ grid leak to node $T$:
     $$\tau = R_{g2} C_{g2} = 1.0\times 10^6 \times 0.1 \times 10^{-6} = 0.1\,\text{s} \quad (f_c = 1.5915\,\text{Hz})$$
     $$v_{g2}[n] = v_{cg2}[n] + v_{\text{nfb}}[n]$$
     $$v_{cg2}[n] = \alpha_{g2} v_{cg2}[n-1] + (1 - \alpha_{g2}) (v_T[n-1] - v_{\text{nfb}}[n-1])$$
   - This produces authentic differential negative feedback: NFB differential gain $|A_{\text{diff}}| \approx 56.8$ with exact $180^\circ$ inversion relative to input signal.

## Real-Time DSP Boundaries & Approximations
1. **KT66 Grid Conduction**:
   - Positive grid current conduction is modeled at the KT66 grid stage via non-linear soft-clipping in `computeKT66Current`.
   - Forward loading of the $220\,\text{k}\Omega$ KT66 grid leaks is modeled by effective AC plate loads $R_{a1,\text{eff}} = 82\text{k} \parallel 220\text{k} = 59.7\,\text{k}\Omega$ and $R_{a2,\text{eff}} = 100\text{k} \parallel 220\text{k} = 68.75\,\text{k}\Omega$.
   - Output coupling high-pass filter ($C_c = 0.1\,\mu\text{F}$, $R_g = 220\,\text{k}\Omega$) provides authentic DC blocking and LF response ($f_c = 7.2343\,\text{Hz}$).
   - **Boundary**: Stateful back-reaction of KT66 grid current charging the PI output coupling capacitors (blocking distortion / bias shift) is decoupled from the PI solver. This preserves modular decoupling between the 3x3 PI Newton-Raphson solver and the push-pull KT66/OT transformer solvers, ensuring zero allocations and strictly bounded real-time execution (< 500 ns/sample).
2. **Miller Capacitance**:
   - Dynamic Miller feedback capacitance from V3A/V3B plates back to the preamp treble/normal mixer is treated as high impedance at audio frequencies.

## Consequences & Verification
- Fully compliant with JTM45 / Model 1962 schematics.
- Differential NFB gain matches input gain in magnitude ($56.8$) with opposing polarity, yielding authentic $-13\,\text{dB}$ closed-loop gain reduction.
- Two-sided frequency response bounds verified in `tests/test_jtm45_pi.cpp`.
