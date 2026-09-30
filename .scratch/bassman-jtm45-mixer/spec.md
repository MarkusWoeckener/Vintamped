# Spec: Bassman 5F6-A & JTM45 Channel Mixer Network Coupling

## 1. Overview
Fulfill Codex requirements from Gitea Issue #2 (#2301, #2309):
Replace the unphysical `vVol * 0.5f` / `vGain * 0.5f` and unloaded volume potentiometer filters in `src/dsp/circuits/preamps/BassmanPreamp.h` and `src/dsp/circuits/preamps/BluesbreakerPreamp.h` with exact Kirchhoff Current Law (KCL) channel mixer coupling derived from authentic historical schematics (Fender 5F6-A 1959 and Marshall JTM45 / 1962 Bluesbreaker 1965/1966).

## 2. Circuit Topologies & Schematic Reference
- **Fender 5F6-A Tweed Bassman (1959)**:
  - Source: 12AY7 input stage ($R_a = 100\text{ k}\Omega, r_p \approx 25\text{ k}\Omega \implies R_s = 20\text{ k}\Omega$).
  - Volume Potentiometer: $R_p = 1\text{ M}\Omega$ audio taper ($w = \text{volume}^2$).
  - Bright Capacitor: $C_b = 100\text{ pF}$ across upper track (active when `bright_ == true`).
  - Active Channel Mixer Resistor: $R_{mix1} = 270\text{ k}\Omega$.
  - Unused Channel Mixer Resistor: $R_{mix2} = 270\text{ k}\Omega$ to AC ground (wiper grounded, $w_2 = 0$).
  - Mixer Node: Grid of V2a 12AX7.

- **Marshall Model 1962 / JTM45 Bluesbreaker (1965/1966)**:
  - Source: 12AX7 input stage ($R_a = 100\text{ k}\Omega, r_p \approx 62.5\text{ k}\Omega \implies R_s = 38.46\text{ k}\Omega$).
  - Loudness / Gain Potentiometer: $R_p = 1\text{ M}\Omega$ audio taper ($w = \text{gain}^2$).
  - High Treble (Bright) Channel: $C_b = 100\text{ pF}$ across upper track.
  - Normal Channel: No bright cap ($C_b = 0$).
  - Active Channel Mixer Resistor: $R_{mix1} = 270\text{ k}\Omega$.
  - Unused Channel Mixer Resistor: $R_{mix2} = 270\text{ k}\Omega$ to AC ground (wiper grounded, $w_2 = 0$).
  - Mixer Node: Grid of V2a 12AX7.

## 3. Mathematical Derivation (KCL)
From V1 Thevenin output $V_s$ (behind $R_s$) to mixer node $V_{mix}$:
$$H(s) = \frac{V_{mix}(s)}{V_s(s)} = \frac{b_1 s + b_0}{a_1 s + a_0}$$
with:
- $\text{gainScale} = \frac{R_s + R_p}{R_p}$ (since $v_{1Out}$ is measured across $R_p$)
- $R_{load} = R_{mix1} + R_{mix2} = 540\text{ k}\Omega$
- $b_0 = \text{gainScale} \cdot R_{mix2} R_p w$
- $b_1 = \text{gainScale} \cdot C_b R_{mix2} R_p^2 w (1 - w)$
- $a_0 = R_{load}(R_p + R_s) + R_p^2 w(1 - w) + R_p R_s w$
- $a_1 = C_b R_p (1 - w) [ R_{load}(w R_p + R_s) + w R_p R_s ]$

When bright cap is inactive or bypassed ($C_b = 0$, or $w \ge 0.9999$):
$b_1 = 0, a_1 = 0$, yielding pure loaded DC attenuation $K_{dc} = b_0 / a_0$.
When $w \le 0.0001$:
$b_0 = 0, b_1 = 0, a_1 = 0 \implies V_{mix} = 0$.

Digital transformation via Bilinear Transform ($s \to \frac{2}{T} \frac{1 - z^{-1}}{1 + z^{-1}}$) with $K = 2 f_s$:
- $a_{0,z} = a_0 + K a_1$
- $B_0 = (b_0 + K b_1) / a_{0,z}$
- $B_1 = (b_0 - K b_1) / a_{0,z}$
- $A_1 = (a_0 - K a_1) / a_{0,z}$

Direct execution in DF2T without any post-hoc `* 0.5f` factor.

## 4. Affected Callers
- `BassmanPreamp::processSample` -> `RigManager::processAmpSample:674`, `tests/test_preamps.cpp:testBassmanPreamp`
- `BluesbreakerPreamp::processSample` -> `RigManager::processAmpSample:671`, `tests/test_preamps.cpp:testBluesbreakerPreamp`
- Existing accepted real-time approximations (`processV2Pair`) explicitly preserved.

## 5. Acceptance Verification
1. Verification against independent KCL nodal analysis across all control settings ($w \in \{0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 1.0\}$) and audio frequencies (100 Hz, 1 kHz, 5 kHz, 10 kHz).
2. Existing test suites (`preamps_tests`, `acceptance_tests`, `rigs_tests`) pass with exit code 0.
3. Native numerical exit codes and hashes captured for deployment to all 4 required locations.
