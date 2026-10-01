# JCM800 2203 Phase Inverter & EL34 Grid Coupling Specification

## 1. Primary References
- **Factory Schematic 1:** Marshall JCM 800 LEAD SERIES 50W & 100W PREAMP CIRCUIT DIAGRAM - STANDARD & MASTER VOLUME (Drawing 1, 24-4-81 SG). Source: `jcm800-1981.png` / `jcm800-1.png`. Output at Master Volume wiper (Node Y).
- **Factory Schematic 2:** Marshall 2203 STD Output Stage & PSU (Drawing 2, 19-5-88 / 24-4-81 CPV/SG). Source: `jcm800-2.png`. Input at Node Y into PI C9.

## 2. Circuit Topology & Component Audit

### 2.1 Phase Inverter (V3 ECC83 / 12AX7)
- **Input Coupling:**
  - Node Y connects to $C_9 = 22\,\text{nF}$ ($0.022\,\mu\text{F}$) DC blocking capacitor to V3 Pin 2 (Grid 1).
  - $R_{17} = 1\,\text{M}\Omega$ grid leak resistor to tail node $T$.
- **Cathode & Tail:**
  - Pins 3 and 8 tied together.
  - Cathode bias resistor: $R_{16} = 470\,\Omega$ between cathode node $K$ and tail tap node $T$.
  - Long tail resistor: $R_{20} = 10\,\text{k}\Omega$ between tail tap node $T$ and NFB injection node $F$.
- **Inverting Grid (Pin 7 / Triode B):**
  - Grid leak resistor: $R_{19} = 1\,\text{M}\Omega$ to tail tap node $T$.
  - AC grounding capacitor: $C_{15} = 0.1\,\mu\text{F}$ ($100\,\text{nF}$) from Pin 7 to ground bus $Z$.
- **Plate Loads:**
  - Triode A (Inverting, Pin 1): $R_{18} = 82\,\text{k}\Omega$.
  - Triode B (Non-inverting, Pin 6): $R_{21} = 100\,\text{k}\Omega$.
  - Feed from supply rail Node $X$ ($V_{b,\text{PI}} \approx 400\,\text{V}$ nominal, filtered from main B+ through $R_{29} = 10\,\text{k}\Omega$, $C_{22} = 50\,\mu\text{F}$).
- **High-Frequency Damping:**
  - $C_{18} = 47\,\text{pF}$ snubber connected across push-pull drive lines.

### 2.2 Presence & Negative Feedback Network
- **NFB Loop:**
  - Node $F$ connects to ground through $R_{23} = 4.7\,\text{k}\Omega$.
  - In parallel with $R_{23}$: Presence network $C_{17} = 0.1\,\mu\text{F}$ in series with $\text{VR}_6 = 22\,\text{k}\Omega$ LIN potentiometer.
  - NFB resistor: $R_{22} = 100\,\text{k}\Omega$ from OT secondary (4-Ohm tap).
- **DC Tail Resistance:**
  - Presence pot is AC-coupled via $C_{17}$, so DC path from node $F$ to ground is $R_{23} \parallel (R_{22} + R_{\text{sec}}) \approx 4.7\,\text{k}\Omega \parallel 100\,\text{k}\Omega = 4489\,\Omega$.
  - Total DC tail resistance from cathode to ground:
    $R_{\text{tail},\text{DC}} = R_{16} + R_{20} + (R_{23} \parallel R_{22}) = 470 + 10000 + 4489 = 14959\,\Omega \approx 15\,\text{k}\Omega$.

### 2.3 Push-Pull EL34 Grid Coupling
- **Coupling Capacitors:**
  - Inverting branch (V3A plate): $C_{14} = 22\,\text{nF}$ ($0.022\,\mu\text{F}$).
  - Non-inverting branch (V3B plate): $C_{16} = 22\,\text{nF}$ ($0.022\,\mu\text{F}$).
- **Bias & Grid Leak:**
  - $R_{24} = 220\,\text{k}\Omega$ grid leak to bias node.
  - $R_{25} = 220\,\text{k}\Omega$ grid leak to bias node.
  - Bias voltage: $V_{\text{bias}} \approx -38\,\text{V}$ to $-42\,\text{V}$.
  - Grid blocking recovery time constant: $\tau_{\text{grid}} = 220\,\text{k}\Omega \cdot 22\,\text{nF} = 4.84\,\text{ms}$ (authentic tight high-gain recovery vs JTM45's 22 ms).
- **Power Tube Grid Load & Conduction:**
  - 4x EL34 power pentodes (2 tubes per push-pull branch).
  - Each tube has an individual $R_g = 5.6\,\text{k}\Omega$ grid stopper ($R_{31}, R_{33}$ on upper branch; $R_{32}, R_{34}$ on lower branch).
  - Effective per-branch grid stopper resistance: $R_{g,\text{eff}} = 5.6\,\text{k}\Omega \parallel 5.6\,\text{k}\Omega = 2.8\,\text{k}\Omega$.
  - When instantaneous grid voltage exceeds cathode potential ($v_g > 0$), forward grid conduction draws current, producing physical bias shift (blocking distortion) and dynamic plate swing compression.

## 3. Product Integration Architecture
- Implement dedicated `PhaseInverterJCM800` (or parameterized physical LTP) with authentic 2203 component values:
  - $C_{\text{in}} = 22\,\text{nF}$, $R_{\text{in}} = 1\,\text{M}\Omega$.
  - $R_{a1} = 82\,\text{k}\Omega$, $R_{a2} = 100\,\text{k}\Omega$.
  - $R_k = 470\,\Omega$, $R_{\text{tail}} = 10\,\text{k}\Omega$.
  - $R_{F,\text{DC}} = 4489\,\Omega$.
  - $C_{c1} = C_{c2} = 22\,\text{nF}$, $R_{g1} = R_{g2} = 220\,\text{k}\Omega$.
  - $R_{\text{stopper}} = 2.8\,\text{k}\Omega$ per branch (2x 5.6k in parallel).
  - $C_{18} = 47\,\text{pF}$ cross-coupling snubber.
- Wire `PhaseInverterJCM800` into `PowerampEL34`:
  - `PowerampEL34::processSample` invokes `phaseInverter_.processSample(vInputMaster, vNfb, vSupply)`.
- Verification criteria:
  - DC operating point: $V_k \approx 42\,\text{V}$, $V_{p1} \approx 270\,\text{V}$, $V_{p2} \approx 260\,\text{V}$.
  - Grid conduction, charge storage, blocking recovery time constant $\tau = 4.84\,\text{ms}$.
  - Real-time safety: 0 allocations, 0 overruns.
