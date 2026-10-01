# Spec: TS9 Circuit, Filter Topologies & Amplifier Grid Load Integration

## Overview
Implement the full physical circuit revision for the Ibanez TS9 Tube Screamer pedal model, matching the authentic Maxon/Ibanez schematic (Jack A. Orman circuit tracing 1995-1999, Sheet 2 of Ibanez TS-9 Distortion Schematic).

## Circuit Reference & Topology Mapping
1. **Input Buffer & Highpass Stage**:
   - Series protection / RF resistor: $R_1 = 1\,\text{k}\Omega$.
   - Pull-down bias resistor: $R_2 = 510\,\text{k}\Omega$ to $V_b = 4.5\,\text{V}$ (AC ground).
   - Input coupling capacitor: $C_1 = 22\,\text{nF}$ (maintained for declared TS9 model; Orman notes 27 nF).
   - Active buffer: Q1 (2SC1815) emitter-follower modeled as high-input-impedance unity gain buffer ($A_v \approx 1.0$).
   - Post-buffer DC blocking highpass: $C_2 = 1.0\,\mu\text{F}$ into IC1A (+) pin 3 with $R_{\text{bias}} = 10\,\text{k}\Omega$ to $V_b$.
2. **Clipping Amplifier Stage (IC1A - JRC4558D)**:
   - Inverting non-linear loop with 2 antiparallel 1N4148 silicon diodes ($\sim 0.6\,\text{V}$ conduction knee).
   - Feedback resistance: $R_4 = 51\,\text{k}\Omega$ (Stock) or $4.7\,\text{k}\Omega$ (Clean Mod), Drive pot $\text{VR}_1 = 500\,\text{k}\Omega$ (reverse log taper $w_{\text{drive}} = 1 - (1 - \text{drive})^{2.5}$).
   - Feedback capacitor: $C_4 = 51\,\text{pF}$ (high-frequency roll-off).
   - Frequency-selective ground leg: $R_3 = 4.7\,\text{k}\Omega$, $C_3 = 47\,\text{nF}$ ($0.047\,\mu\text{F}$, 720.5 Hz mid-hump).
   - Rail headroom: $\pm 3.0\,\text{V}$ op-amp saturation clamp.
3. **Active Tone Control Stage (IC1B - JRC4558D)**:
   - Pre-tone input resistor: $R_5 = 1\,\text{k}\Omega$.
   - Tone input bias resistor: $R_{\text{bias}} = 10\,\text{k}\Omega$ to $V_b$ (AC ground, $k_{\text{in}} = 1 + R_5 / R_{\text{bias}} = 1.10$).
   - Pre-tone capacitor: $C_4 = 220\,\text{nF}$ ($0.22\,\mu\text{F}$).
   - Tone pot: $\text{VR}_2 = 20\,\text{k}\Omega$ W-taper.
   - Wiper ground leg: $R_8 = 220\,\Omega$, $C_6 = 220\,\text{nF}$ ($0.22\,\mu\text{F}$).
   - Feedback resistor: $R_9 = 1\,\text{k}\Omega$.
   - Implemented via exact 2nd-order Direct Form II Transposed biquad with `double` precision states.
4. **Loaded Level Potentiometer Network**:
   - Pre-level DC blocking capacitor: $C_8 = 1.0\,\mu\text{F}$.
   - Series current limiting resistor: $R_{11} = 1.0\,\text{k}\Omega$.
   - Level pot: $\text{VR}_3 = 100\,\text{k}\Omega$ audio log taper ($w = \text{level}(0.2 + 0.8\text{level})$).
   - Wiper coupling capacitor: $C_7 = 100\,\text{nF}$ ($0.1\,\mu\text{F}$).
   - Q2 base bias resistor: $R_{13} = 510\,\text{k}\Omega$ to $V_b$.
   - Modeled as exact 2nd-order DF2T biquad $H_{\text{level}}(s) = \frac{B_2 s^2}{A_2 s^2 + A_1 s + A_0}$.
   - Clean mute: $\text{level} \le 1.0\times 10^{-6} \implies 0.0\,\text{V}$ clean zero output.
5. **Output Buffer Stage (Q2) & Preamp Grid Termination**:
   - Active buffer: Q2 (2SC1815) emitter-follower modeled as unity gain buffer ($A_v \approx 1.0$).
   - Series stopper: $R_{14} = 470\,\Omega$.
   - Output coupling capacitor: $C_9 = 10\,\mu\text{F}$.
   - Shunt pull-down: $R_{15} = 100\,\text{k}\Omega$.
   - Preamp grid termination: $r_{\text{leak}}, r_{\text{stopper}}, c_{\text{in}}$ (Thévenin output impedance $Z_{\text{out}} = 470\,\Omega$).
   - Implemented via exact 2nd-order DF2T biquad with `double` precision states.

## Verification Requirements
- 288-point small-signal discrete transfer matrix across Stock & Clean Mod ($< 2.0\%$ complex error).
- 40-point 5-preset amplifier grid load frequency match ($< 2.0\%$ complex error).
- Mutation counter-checks (strictly reject missing $C_2$, bypassed grid load, bypassed level network, missing tone bias).
- Real-time safety: 0 deadline overruns, 0 heap allocations in `acceptance_tests`.
- 4 deployment destinations bit-exact synchronization.
