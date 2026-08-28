# Low Frequency Voicing & Sub-Bass Resonance Audit

## Context
Across all 5 physical amplifier rigs and custom modular topologies, extreme low-frequency content and string handling rumble / DC bass energy are disproportionately pronounced, persisting even when the Tone Stack Bass potentiometer is turned fully down to 0.0.

## Objective
Analyze the root cause across the full signal chain and refine the low-frequency voicing:
1. **Guitar Input Coupling & High-Pass Filtering:**
   - Input jack grid leak / high-pass boundary (typically ~20-40 Hz sub-bass roll-off from guitar pickup source impedance + cable capacitance).
2. **Preamp Cathode Bypass Capacitors:**
   - Values like $25\,\mu\text{F}$ on 12AX7 stages create full gain down to sub-audible frequencies ($< 5\text{ Hz}$).
   - Interstage coupling capacitors (e.g. $22\text{ nF}$ to $47\text{ nF}$) without adequate low-cut slopes.
3. **Poweramp & Transformer Low-End Transfer:**
   - Primary inductance of output transformers saturating / passing excessive sub-bass.
4. **Speaker Mechanical Compliance & Cabinet IR Voicing:**
   - Thiele-Small voice coil impedance resonance peak ($f_s \sim 75-110\text{ Hz}$) and synthesized IR sub-bass energy.
