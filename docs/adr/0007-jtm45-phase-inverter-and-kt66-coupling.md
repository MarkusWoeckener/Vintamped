# 0007. JTM45 Long-Tailed Pair Phase Inverter & Dynamic KT66 Grid Coupling

Date: 2026-09-30
Status: Accepted

## Context
The Marshall JTM45 / Model 1962 "Bluesbreaker" power section previously used a heuristic sigmoid phase inverter (`PhaseInverterLTP`) with an arbitrary 38V clipping limit. To achieve full circuit authenticity, the phase inverter is replaced by a physical 12AX7 Long-Tailed Pair (LTP) solver (`PhaseInverterJTM45`) coupled dynamically to the KT66 push-pull grids.

## Schematic Reference & Revision
- **Primary Reference**: Marshall Amplification Ltd., JTM45 / Model 1962 "Tremolo 50W".
  - **Document Title**: "BASIC SCHEMATIC FOR MARSHALL TREM AMPS TYPES 1961, 1962, 1987/T".
  - **PI Tube**: V4 (12AX7 / ECC83; V2 is tremolo oscillator/modulator).
  - **Scan Source**: https://www.drtube.com/schematics/marshall/jtm45tr.gif
  - **SHA-256**: `c27eff2376373c6d3dfb98de0ce6b3212f4b5c5f67928b73e19c8a5bdf9d322f`
- **Secondary Reference**: Fender Musical Instruments, Tweed Bassman 5F6-A (1958/1960, Sheet 1).
  - **Scan Source**: https://www.drtube.com/schematics/fender/bassman-5f6-a-schematic.gif
  - **SHA-256**: `5ad1f6e4df855d96db011d65efaf2669b4ca5a80379ada4ba5f53476fd92b34c`

### Circuit Diagram (ASCII)
```
                          B+ (+390V Rail)
                           |           |
                        Ra1 82k     Ra2 100k
                           |           |
                           +--Cc1 0.1uF+---------> DriveNeg (KT66 V2 Grid)
                           |           |            |
                        Pin 1       Pin 6          220k Rg1
                         V4A         V4B            |
                        Pin 2       Pin 7         -38V (Vbias)
                           |           |
      Preamp In ---------->+           +----Cg2 0.1uF----+
                           |           |                 |
                         1M Rg1      1M Rg2              |
                           |           |                 |
                           +-----T-----+ (Tail tap node) |
                                 |                       |
                              Rk 470R                    |
                                 |                       |
                              Pins 3 & 8                 |
                               Node K (Cathodes)         |
                                 |                       |
                             Rtail 10k                   |
                                 |                       |
                               Node F (NFB node) <-------+--- Rfb 27k <--- OT Sec (16 Ohm)
                                 |
                          +------+------+
                          |             |
                       Rpres 5k      Cpres 0.1uF
                          |             |
                         GND           GND
                           |
                           +--Cc2 0.1uF---------> DrivePos (KT66 V1 Grid)
                           |                       |
                        (from Pin 6)              220k Rg2
                                                   |
                                                 -38V (Vbias)
```

## Component Mapping & Node Equations
1. **Tube**: 12AX7 / ECC83 twin triode (V4). Non-linear $I_a(V_{gk}, V_{pk})$ and derivatives evaluated via 2D look-up table based on Norman Koren equations with grid conduction.
2. **Anode Loads**:
   - $R_{a1} = 82\,\text{k}\Omega$ on V4A (inverting stage, Pin 1).
   - $R_{a2} = 100\,\text{k}\Omega$ on V4B (non-inverting stage, Pin 6).
   - Plate asymmetry compensates for cathode attenuation factor $\alpha_k \approx 0.484$, delivering balanced push-pull drive to output tetrodes.
3. **Full DC Return Path**:
   - Node K (cathodes) $\to R_k (470\,\Omega) \to$ Node T $\to R_{\text{tail}} (10\,\text{k}\Omega) \to$ Node F.
   - At DC, Node F connects to ground via Presence pot ($5\,\text{k}\Omega$) in parallel with NFB resistor ($27\,\text{k}\Omega$ returned to grounded 16-ohm secondary):
     $$R_{F,\text{DC}} = 5000 \parallel 27000 = 4218.75\,\Omega$$
     $$R_{\text{tail\_total,DC}} = R_k + R_{\text{tail}} + R_{F,\text{DC}} = 470 + 10000 + 4218.75 = 14688.75\,\Omega$$
   - Quiescent DC solution at $V_b = 390\,\text{V}$:
     $$V_{k0} \approx 42.76\,\text{V} \quad (\text{Marshall Valve Voltage Chart: } 40\,\text{V})$$
     $$V_{p10} \approx 262.6\,\text{V}, \quad V_{p20} \approx 254.2\,\text{V} \quad (\text{Marshall Chart: } 250\,\text{V} / 250\,\text{V})$$
     $$V_{F0} \approx 12.28\,\text{V}, \quad V_{T0} \approx 41.39\,\text{V}$$
4. **NFB & Presence Loop**:
   - Feedback voltage $v_{\text{nfb}}$ from output transformer secondary is injected at node $F$: $v_F = V_{F0} + v_{\text{nfb}}$.
   - Tail resistor connects node $T$ to node $F$ with dynamic AC KCL:
     $$F_1 = (v_k - v_F) - (R_k + R_{\text{tail}}) (i_{k1} + i_{k2}) = 0$$
   - V4B grid (pin 7) is AC-coupled directly to node $F$ via $C_{g2} = 0.1\,\mu\text{F}$ with $R_{g2} = 1\,\text{M}\Omega$ grid leak to node $T$:
     $$\tau = R_{g2} C_{g2} = 1.0\times 10^6 \times 0.1 \times 10^{-6} = 0.1\,\text{s} \quad (f_c = 1.5915\,\text{Hz})$$
     $$v_{g2}[n] = v_F[n] + v_{cg2}[n]$$
     $$v_{cg2}[n] = \alpha_{g2} v_{cg2}[n-1] + (1 - \alpha_{g2}) (v_T[n] - v_F[n])$$
   - Differential NFB gain matches input gain in magnitude ($|A_{\text{diff}}| \approx 56.5$) with opposing polarity, yielding authentic $-13\,\text{dB}$ closed-loop gain reduction.
5. **Dynamic KT66 Grid Coupling with Stored Charge & Plate Back-Reaction**:
   - Backward Euler companion model for $C_{c1}, C_{c2} = 0.1\,\mu\text{F}$ into $R_g = 220\,\text{k}\Omega$ grid leaks returned to $V_{\text{bias}} = -38\,\text{V}$:
     $$G_c = C_c \cdot f_s, \quad G_g = 1 / R_g, \quad G_0 = G_c + G_g$$
   - KT66 forward grid conduction ($R_{g0} = 1000\,\Omega$) solved analytically via exact closed-form quadratic equation when $V_{\text{target}} > 0$:
     $$v_g = \frac{R_{g0}}{2} \left( -G_0 + \sqrt{G_0^2 + \frac{4 G_0 V_{\text{target}}}{R_{g0}}} \right)$$
   - Accumulates physical capacitor charge on $v_{Cc1}, v_{Cc2}$, shifting effective DC bias negatively (blocking distortion) with physical exponential recovery:
     $$\tau_{\text{rec}} = R_g C_c = 220000 \times 100 \times 10^{-9} = 22\,\text{ms}$$
   - Dynamic load conductance $G_{\text{load}} = G_c \frac{G_g + g_g}{G_c + G_g + g_g}$ feeds directly into PI plate KCL, compressing plate voltage swing under heavy drive.

## Real-Time DSP Boundaries & Approximations
1. **Miller Capacitance**:
   - Dynamic Miller feedback capacitance from V4A/V4B plates back to the preamp treble/normal mixer is treated as high impedance at audio frequencies.
2. **Zero Heap Allocations**:
   - Deterministic real-time execution with inline analytical solver.

## Consequences & Verification
- Validated against Marshall original scan (title: "BASIC SCHEMATIC FOR MARSHALL TREM AMPS TYPES 1961, 1962, 1987/T", SHA-256 `c27eff23...`) and Fender Bassman 5F6-A scan (SHA-256 `5ad1f6e4...`).
- Quiescent DC voltages match Marshall Valve Voltage Chart ($V_k \approx 42.76\,\text{V}$ vs 40V, $V_p \approx 254-262\,\text{V}$ vs 250V).
- Two-sided frequency response bounds verified in `tests/test_jtm45_pi.cpp`.
- Stored charge, negative bias shift, and 22ms recovery verified against independent differential node equations.
- Strict mutation counter-tests reject bypassed highpass, common-mode NFB, uncompensated plates, frozen capacitor charge, and missing load back-reaction.
