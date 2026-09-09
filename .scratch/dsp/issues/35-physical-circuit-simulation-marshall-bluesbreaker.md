# Issue 35: Physical Circuit Simulation of Marshall Bluesbreaker

## Status: ready-for-agent
- Date: 2026-09-09
- Priority: High
- Blocked by: none
- Component: `src/dsp/circuits/pedals/MarshallBluesbreaker.h`

## Problem Description
The Marshall Bluesbreaker (1991/1992) is currently modeled with separated digital filters:
1. Stage 1 (IC1A pre-gain) is computed using two decoupled IIR high-pass filters ($R_2 = 33\text{ k}\Omega + C_2 = 10\text{ nF}$ and $R_3 = 27\text{ k}\Omega + C_3 = 10\text{ nF}$) added together.
2. Stage 2 (IC1B inverting soft-clipper) feeds an isolated diode solver without modeling the dynamic parallel capacitor ($C_7 = 100\text{ pF}$ across the diodes) and parallel feedback resistor ($R_9 = 220\text{ k}\Omega \parallel R_{10} = 6.8\text{ k}\Omega$).
3. The passive tone control is implemented as a general biquad instead of the exact 4-component ladder ($R_{16} = 25\text{ k}\Omega$ pot, $R_{12} = 6.8\text{ k}\Omega$, $C_8 = 10\text{ nF}$, $C_9 = 10\text{ nF}$).

## Target Architecture
1. **Stage 1 (IC1A Non-Inverting Dual-Branch Stage):**
   - Discretize the dual parallel ground branches ($R_2 + C_2$ in parallel with $R_3 + C_3$) via coupled companion models.
   - Dual-ganged drive pot track interaction: feedback resistance $R_{fb1} = \alpha_{drive} \cdot 100\text{ k}\Omega$.
2. **Stage 2 (IC1B Inverting Soft Clipper):**
   - Inter-stage AC coupling capacitor ($C_6 = 0.1\ \mu\text{F}$) and series input resistance $R_{in2} = (1 - \alpha_{drive}) \cdot 100\text{ k}\Omega + R_8 (10\text{ k}\Omega)$.
   - Feedback loop: Parallel combination of $R_{fb2} = R_9 (220\text{ k}\Omega)$, diode branch with $R_{10} (6.8\text{ k}\Omega)$ in series with 4 antiparallel diodes (2+2 1N4148), and feedback capacitor $C_7 = 100\text{ pF}$.
   - Coupled Norton companion model solved via Newton-Raphson.
3. **Stage 3 (Passive Tone Network):**
   - Exact transfer function derived directly from the physical component ladder ($R_{16} = 25\text{ k}\Omega$ pot, $R_{12} = 6.8\text{ k}\Omega$, $C_8 = 10\text{ nF}$, $C_9 = 10\text{ nF}$).
4. **Stage 4 (Volume & Output Buffer):**
   - Authentic 100k audio taper volume pot and output impedance.

## Acceptance Criteria
- [ ] No isolated, ad-hoc digital filter splittings in Stage 1 or Stage 2.
- [ ] Physical companion integration of $C_7 = 100\text{ pF}$ and $C_2, C_3, C_6$.
- [ ] Authentic 4-diode soft saturation threshold (~1.2V .. 1.45V peak ceiling).
- [ ] Passive tone ladder accurately replicates vintage Bluesbreaker treble cut/boost.
- [ ] All unit tests in `pedals_tests` pass.
