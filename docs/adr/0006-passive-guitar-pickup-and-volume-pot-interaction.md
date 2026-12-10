# ADR 0006: Passive Guitar Pickup, Cable & Volume Pot Interaction with Low-Z Vintage Pedals

* **Status:** Deferred (minimal priority)
* **Date:** 2026-09-07
* **Related:** issue #18 (old local tracker)
* **Decision:** Topic deferred. The already active and sonically more important couplings
  pedal <-> amp (ADR 0004) and amp <-> speaker come first.

## Context

The interaction between a passive electric guitar and unbuffered vintage fuzz and booster
pedals (Round Fuzz Ge and Treble Booster, after the Fuzz Face and Rangemaster schematics) is
one of the most characteristic effects in guitar sound. The "clean-up" effect, where turning
the guitar volume down from 10 to 7 turns a saturated fuzz into a bright clean sound instead
of only making it quieter, comes from the direct electrical interaction of pickup, cable,
volume pot and the unbuffered pedal input.

In a DAW this connection does not exist by default:
1. **The physical effect:**
   - A passive pickup is not an ideal voltage source but a high-impedance RLC network
     ($L_{\text{pu}} \approx 2.2 - 5.0\,\text{H}$, $R_{\text{pu}} \approx 6.0 - 9.0\,\text{k}\Omega$,
     $C_{\text{pu}} + C_{\text{cable}} \approx 500 - 800\,\text{pF}$).
   - Into a modern Hi-Z interface input ($R_{\text{in}} \ge 1\,\text{M}\Omega$) the pickup runs
     almost unloaded and shows a pronounced presence resonance ($3.0 - 4.5\,\text{kHz}$) with
     high Q ($Q \approx 2.5 - 3.5$).
   - Vintage pedals have no active input buffer:
     - **Fuzz Face type:** input resistance $R_{\text{in}} \approx 8.2\,\text{k}\Omega$ to $10\,\text{k}\Omega$.
     - **Rangemaster type treble booster:** $R_{\text{in}} \approx 2.4\,\text{k}\Omega$ to $4.0\,\text{k}\Omega$.
   - Plugged straight into such a pedal, the low input resistance damps the RLC resonance
     heavily ($Q \ll 0.2$). The resonance peak collapses and the basic sound becomes warmer,
     rounder and more mid-heavy.
2. **The DAW dilemma:**
   - A DI recording through an audio interface already contains the unloaded pickup
     resonance.
   - Fed digitally into a fuzz model, it sounds unnaturally shrill because the real loading of
     the guitar coil is missing.
   - Turning a software volume down only scales the signal ($V \cdot k$). The real guitar pot
     adds a large series resistance ($R_1 \le 125\,\text{k}\Omega$) to the signal path, which
     changes the feedback of the fuzz circuit.

## Decisions

### 1. Equivalent circuit and Thevenin equivalent

The passive guitar circuit consists of generator, pickup coil, stray capacitances, guitar
cable and volume pot:

```
                  +---[ L_pu ]----[ R_pu ]---+
                  |                          |
               (~) V_gen                     +----[ R1 ]-----+-----> V_out (Wiper)
                  |                          |               |
                  +-----------+--------------+               [ R2 ]  Load: R_in
                              |              |               |       (Pedal)
                            [C_pu]        [C_cable]          |
                              |              |               |
GND --------------------------+--------------+---------------+-----> GND
```

#### Circuit parameters of common pickup types
| Parameter | Vintage single coil | Vintage-style humbucker | P-90 type single coil |
|---|---|---|---|
| Inductance $L_{\text{pu}}$ | $2.4\,\text{H}$ | $4.4\,\text{H}$ | $3.5\,\text{H}$ |
| DC resistance $R_{\text{pu}}$ | $6.2\,\text{k}\Omega$ | $8.2\,\text{k}\Omega$ | $7.8\,\text{k}\Omega$ |
| Pickup capacitance $C_{\text{pu}}$ | $110\,\text{pF}$ | $140\,\text{pF}$ | $120\,\text{pF}$ |
| Cable capacitance $C_{\text{cable}}$ (3 m / 10 ft) | $450\,\text{pF}$ | $450\,\text{pF}$ | $450\,\text{pF}$ |
| Total capacitance $C_{\text{tot}}$ | $560\,\text{pF}$ | $590\,\text{pF}$ | $570\,\text{pF}$ |
| Volume pot $R_{\text{pot}}$ | $250\,\text{k}\Omega$ (audio / log) | $500\,\text{k}\Omega$ (audio / log) | $500\,\text{k}\Omega$ (audio / log) |
| Unloaded resonance $f_0$ | $4.34\,\text{kHz}$ | $3.12\,\text{kHz}$ | $3.56\,\text{kHz}$ |
| Unloaded Q $Q_0$ into $1\,\text{M}\Omega$ | $3.2$ | $2.6$ | $2.8$ |

#### Pot division
For pot position $\alpha \in [0.0, 1.0]$ and audio taper ($\alpha_{\text{taper}} \approx \alpha^{2.5}$,
i.e. 10 % resistance at 50 % rotation):
- Series branch (hot to wiper):
  $$R_1(\alpha) = (1 - \alpha_{\text{taper}}) \cdot R_{\text{pot}}$$
- Shunt branch (wiper to ground):
  $$R_2(\alpha) = \alpha_{\text{taper}} \cdot R_{\text{pot}}$$

#### Thevenin equivalent at the wiper
1. **Thevenin impedance of the pickup network before the pot ($Z_A(s)$):**
   $$Z_{\text{pu}}(s) = R_{\text{pu}} + s L_{\text{pu}}$$
   $$Z_A(s) = Z_{\text{pu}}(s) \parallel \frac{1}{s C_{\text{tot}}} = \frac{R_{\text{pu}} + s L_{\text{pu}}}{s^2 L_{\text{pu}} C_{\text{tot}} + s R_{\text{pu}} C_{\text{tot}} + 1}$$
2. **Thevenin voltage at the wiper (open circuit):**
   $$V_{\text{th}}(s) = V_{\text{gen}}(s) \cdot \frac{R_2}{R_{\text{pot}} + Z_A(s)}$$
3. **Thevenin source impedance $Z_{\text{th}}(s)$ seen from the pedal input:**
   $$Z_{\text{th}}(s) = R_1 + (R_2 \parallel Z_A(s))$$

---

### 2. De-embedding correction

If the audio comes from the DAW as an uncorrected Hi-Z DI signal $V_{\text{DI}}$:
$$V_{\text{DI}}(s) = V_{\text{gen}}(s) \cdot H_{\text{HiZ}}(s)$$
with
$$H_{\text{HiZ}}(s) = \frac{R_{\text{HiZ}}}{R_{\text{HiZ}} + Z_{\text{pu}}(s) \left(1 + s C_{\text{tot}} R_{\text{HiZ}}\right)} \approx \frac{1}{s^2 L_{\text{pu}} C_{\text{tot}} + s R_{\text{pu}} C_{\text{tot}} + 1}$$

With a real pedal of input resistance $R_{\text{in}}$ the physical transfer function is:
$$H_{\text{loaded}}(s) = \frac{V_{\text{pedal\_in}}(s)}{V_{\text{gen}}(s)} = \frac{R_2 \parallel R_{\text{in}}}{R_1 + (R_2 \parallel R_{\text{in}}) + Z_A(s)}$$

The conditioning filter that turns the neutral DI signal into the loaded signal is:
$$H_{\text{condition}}(s) = \frac{H_{\text{loaded}}(s)}{H_{\text{HiZ}}(s)}$$

#### Properties of $H_{\text{condition}}(s)$
1. **Zeros:** the numerator equals the denominator poles of $H_{\text{HiZ}}(s)$. The filter
   puts an inverse notch exactly on the pickup resonance $f_0$ and removes the unloaded
   presence peak completely.
2. **Poles:** the denominator forms a heavily damped two-pole low-pass with $Q \approx 0.15 - 0.25$.
3. **Discrete realisation:** with the bilinear transform
   ($s = \frac{2}{T} \frac{1 - z^{-1}}{1 + z^{-1}}$), $H_{\text{condition}}(s)$ becomes a small,
   latency-free direct-form-II biquad:
   $$H(z) = \frac{b_0 + b_1 z^{-1} + b_2 z^{-2}}{1 + a_1 z^{-1} + a_2 z^{-2}}$$
   Cost: $< 0.02\,\%$ CPU at 48 kHz.

---

### 3. Physics of the fuzz "clean-up"

Why does a Fuzz Face type circuit clean up so much when the guitar volume is turned down?
1. **Transimpedance topology:**
   - Two direct-coupled bipolar transistors (Q1 and Q2) in common-emitter configuration.
   - A $100\,\text{k}\Omega$ resistor ($R_f$) runs from the emitter of Q2 back to the base of Q1
     (shunt-shunt feedback).
   - This forms a virtual ground at the base of Q1.
2. **Effect of the source resistance $R_s$:** the closed-loop gain of a shunt-feedback stage
   depends mainly on the ratio of $R_f$ to $R_s$:
   $$A_v \approx -\frac{R_f}{R_s}$$
   - **Guitar volume at 10:** $R_1 = 0\,\Omega$; the source resistance is just the coil,
     $R_s = R_{\text{pu}} \approx 6.2\,\text{k}\Omega$:
     $$\left| A_v \right| \approx \frac{100\,\text{k}\Omega}{6.2\,\text{k}\Omega} \approx 16.1 \quad (+24.1\,\text{dB})$$
     The stage clips hard into square-wave saturation.
   - **Guitar volume at 7** (e.g. a $500\,\text{k}\Omega$ pot turned back): the upper pot branch
     adds $R_1 \approx 90\,\text{k}\Omega$ in series:
     $$R_s \approx R_1 + R_{\text{pu}} \approx 96.2\,\text{k}\Omega$$
     $$\left| A_v \right| \approx \frac{100\,\text{k}\Omega}{96.2\,\text{k}\Omega} \approx 1.04 \quad (+0.3\,\text{dB})$$
     The gain drops by almost 24 dB.
3. **Dynamic frequency response:** the large series resistance $R_1$ also linearises the
   feedback, decouples the collector-base (Miller) capacitance of Q1, and together with the
   input capacitor $C_{\text{in}} = 2.2\,\mu\text{F}$ and any treble-bleed network of the guitar
   gives the typical glassy clean sound.

---

### 4. UI and workflow options

Three variants were evaluated:

| Criterion | Option A: automatic background compensation | Option B: separate "virtual guitar" front-panel module | Option C: compact "input conditioner" in the header (recommended) |
|---|---|---|---|
| **Visibility** | none | large panel of its own | small area in the header |
| **DI tracking workflow** | automatically active with the fuzz / treble booster | full control over a virtual pot | full control (virtual guitar volume, pickup voicing) |
| **Risk of misuse (double loading)** | high (if the player already turned the real guitar down) | medium | minimal (explicit switch `Pickup Voice: Direct DI / Single Coil / Humbucker`) |
| **UI minimalism** | maximal | poor | very good |

#### Recommended specification (option C)
1. **APVTS parameters:**
   - `input_pickup_voice` (choice: `Direct DI (Flat / High-Z)`, `Single Coil`, `Humbucker (500k)`)
   - `input_guitar_volume` (float `0.0 .. 10.0`, default `10.0`, audio taper)
   - `input_cable_length` (choice: `Short (1.5 m / 200 pF)`, `Standard (3.0 m / 450 pF)`, `Long (6.0 m / 900 pF)`)
2. **Default behaviour:**
   - Default `input_pickup_voice = Direct DI`, `input_guitar_volume = 10.0`, so existing
     presets and plain DI tracks stay bit-identical.
   - With `Single Coil` or `Humbucker` the biquad de-embedding filter runs before the pedal,
     and `input_guitar_volume` modulates $R_1$, $R_2$ and the Thevenin $Z_{\text{th}}$ seen by
     the pedals in real time.

## Consequences

### Pros
1. A physically correct fuzz clean-up from a DI track recorded at volume 10.
2. Removes the unloaded interface resonance in front of low-impedance vintage pedals.
3. Very cheap: one biquad (< 0.02 % CPU), no convolution, no latency.
4. Fully backwards compatible: Direct DI keeps the current sound.

### Cons and limits
1. If a DI track was recorded with the real guitar volume already turned down, the virtual
   conditioner must stay at Direct DI, otherwise the loading is applied twice.

## Note (current state)
Not implemented. The Round Fuzz Ge uses a fixed 8.2 k source impedance for the pickup
instead (see `docs/implementation-status.md`).
