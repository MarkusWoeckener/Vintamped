Status: deferred
Type: research
Priority: lowest
Blocked by: none

# Issue 18: Research: Passive Guitar Pickup & Volume Pot Interaction with Low-Z Vintage Pedals

## Question
How can the physical interaction between a passive guitar pickup (RLC network), the guitar's onboard volume potentiometer, and the low input impedance of vintage unbuffered pedals (e.g. Fuzz Face ~8-10k, Treble Booster ~2.4k) be modeled accurately when the incoming DAW signal is an ideal, already-buffered DI voltage from an audio interface?

## Decision: Deferred
**Ergebnis der Evaluation:** Forschung abgeschlossen und in [ADR 0006](../../docs/adr/0006-passive-guitar-pickup-and-volume-pot-interaction.md) archiviert. Eine Implementierung wird **komplett zurückgestellt mit minimaler Priorität**. Die bestehenden und hörbar relevanteren Kopplungen (Pedal <-> Amp und Amp <-> Speaker) haben klaren Vorrang.

## Summary of Research Findings
Comprehensive research completed and documented in [ADR 0006](../../docs/adr/0006-passive-guitar-pickup-and-volume-pot-interaction.md).

### 1. Electrical Equivalent Circuit & Thévenin Representation
- **Pickup & Cable Network:** Modeled as $V_{\text{gen}}$ in series with $R_{\text{pu}}$ ($6.2\,\text{k}\Omega$ Strat, $8.2\,\text{k}\Omega$ PAF), inductance $L_{\text{pu}}$ ($2.4\,\text{H}$ Strat, $4.4\,\text{H}$ PAF), and total shunt capacitance $C_{\text{tot}} = C_{\text{pu}} + C_{\text{cable}} \approx 560 - 590\,\text{pF}$.
- **Volume Potentiometer:** Divided at wiper position $\alpha$ into series arm $R_1(\alpha) = (1 - \alpha_{\text{taper}}) R_{\text{pot}}$ and shunt arm $R_2(\alpha) = \alpha_{\text{taper}} R_{\text{pot}}$ ($250\,\text{k}\Omega$ audio for Single-Coil, $500\,\text{k}\Omega$ audio for Humbucker).
- **Thévenin Values at Pedal Input:**
  $$V_{\text{th}}(s) = V_{\text{gen}}(s) \cdot \frac{R_2}{R_{\text{pot}} + Z_A(s)}$$
  $$Z_{\text{th}}(s) = R_1 + (R_2 \parallel Z_A(s))$$
  where $Z_A(s) = (R_{\text{pu}} + s L_{\text{pu}}) \parallel \frac{1}{s C_{\text{tot}}}$.

### 2. Frequency-Dependent Loading & De-Embedding Formulation
- **The DAW Hi-Z Distortion:** Modern audio interfaces record with $R_{\text{in}} \ge 1\,\text{M}\Omega$, imprinting an undamped pickup resonance peak ($Q \approx 2.5 - 3.5$ at $3.0 - 4.5\,\text{kHz}$) into the DI file.
- **Physical Low-Z Pedal Loading:** Real connection into Dallas-Arbiter Fuzz Face ($R_{\text{in}} \approx 8.2\,\text{k}\Omega$) or Dallas Rangemaster ($R_{\text{in}} \approx 2.4\,\text{k}\Omega$) severely overdamps the RLC network ($Q \ll 0.2$), eliminating the peak entirely.
- **Conditioning Filter:**
  $$H_{\text{condition}}(s) = \frac{H_{\text{loaded}}(s)}{H_{\text{HiZ}}(s)}$$
  Implemented via bilinear transform as a zero-latency Direct Form II biquad ($< 0.02\%$ CPU at 48 kHz). The numerator cancels the artificial DAW Hi-Z peak, while the denominator introduces authentic low-Z loading poles.

### 3. Fuzz Face Dynamic Clean-Up Physics
- The Dallas-Arbiter Fuzz Face is a transimpedance shunt-feedback amplifier ($R_f = 100\,\text{k}\Omega$ from Q2 emitter to Q1 base).
- Closed-loop voltage gain: $A_v \approx -R_f / R_s$.
  - At Volume = 10: $R_s = R_{\text{pu}} \approx 6.2\,\text{k}\Omega \implies |A_v| \approx 16.1$ ($+24.1\,\text{dB}$, heavy square-wave clipping).
  - At Volume = 7: Upper pot track inserts $R_1 \approx 90\,\text{k}\Omega \implies R_s \approx 96.2\,\text{k}\Omega \implies |A_v| \approx 1.04$ ($+0.3\,\text{dB}$, gain collapses by $24\,\text{dB}$).
- This drop in loop gain transitions Q1/Q2 out of saturation into the linear operating region, while Miller decoupling restores top-end chime ("sparkling clean").

### 4. UI & Workflow Recommendation
- **Architecture:** Compact "Rig Input Conditioner" integrated into top header bar.
- **Parameters:**
  - `input_pickup_voice`: `Direct DI (Flat / High-Z)` (Default), `Single Coil (Vintage Strat)`, `Humbucker (PAF 500k)`.
  - `input_guitar_volume`: `0.0 .. 10.0` (Default `10.0`, Audio Taper).
  - `input_cable_length`: `Short (1.5m / 200pF)`, `Standard (3.0m / 450pF)`, `Long (6.0m / 900pF)`.
- **Zero Regression:** Defaults to `Direct DI` at 10.0 for 100% bit-identical backward compatibility.

## Acceptance Criteria
- [x] Technical research memo documenting the electrical equivalent circuit for passive pickup + volume pot + low-Z pedal loading.
- [x] Mathematical formulation for calculating effective source impedance and frequency-dependent loading from a normalized DI signal.
- [x] Recommendation for UI presentation (virtual guitar knob vs. automated impedance compensation).
