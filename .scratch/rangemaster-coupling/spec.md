# Dallas Rangemaster Treble Booster Output Coupling & Load Specification

## Reference
- **Source**: General Guitar Gadgets (GGG) redraw by JD Sleep (19.04.2003, `Dallas_Rangemaster_pnp.pdf`).
- **Classification**: Historical enthusiast redraw/adaptation (not an original 1965 Dallas Arbiter factory service sheet).

## Physical Topology
- **Transistor**: Mullard OC44 (Germanium PNP, common emitter), positive ground (+9V ground, -9V Vee).
- **Input**: $C_{\text{in}} = 5\,\text{nF}$, $R_1 = 470\,\text{k}\Omega$ to -9V, $R_2 = 68\,\text{k}\Omega$ to 0V ground.
- **Emitter**: $R_e = 3.9\,\text{k}\Omega \parallel C_e = 47\,\mu\text{F}$ to 0V ground.
- **Collector Load / Potentiometer**:
  - $R_{\text{pot}} = 10\,\text{k}\Omega$ potentiometer:
    - Lug 1 connected to -9V supply rail (AC ground).
    - Lug 3 connected to Q1 collector.
    - Lug 2 is the wiper picking off the boosted AC signal.
  - Collector output impedance looking into the wiper:
    $$Z_{\text{out}}(r) = r R_{\text{pot}} \parallel ((1 - r) R_{\text{pot}} + r_o)$$
    where $r_o$ is the BJT Early resistance ($r_o \approx 50\text{--}100\,\text{k}\Omega$ or $r_o \to \infty$).
    - At $r = 0.0$ (Mute): $Z_{\text{out}} = 0\,\Omega$.
    - At $r = 0.5$ (Mid): $Z_{\text{out}} \approx 5\,\text{k}\Omega$.
    - At $r = 1.0$ (Full Boost): $Z_{\text{out}} = R_{\text{pot}} \parallel r_o \approx 9.1\text{--}10\,\text{k}\Omega$ (strictly resolving the old $5\,\text{k}\Omega$ error).
- **Output Coupling**:
  - $C_{\text{out}} = 10\,\text{nF}$ connects from the wiper to the output jack.
  - Interacts with connected load $R_{\text{load}}$ (e.g. tube preamp grid leak $R_{\text{leak}} = 1\,\text{M}\Omega$):
    $$f_{c,\text{out}} = \frac{1}{2\pi (Z_{\text{out}} + R_{\text{load}}) C_{\text{out}}} \approx 15.75\,\text{Hz} \quad (\text{for } 1\,\text{M}\Omega \text{ load})$$
  - High-frequency roll-off governed by $R_{\text{thev}} \cdot C_{\text{in}}$ (Miller + cable capacitance in `RigManager`).
