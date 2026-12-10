# Brit KT66 Tremolo '62: phase inverter and KT66 grid coupling

Code: `src/dsp/circuits/poweramps/PhaseInverterBritKT66.h`, `PowerampKT66.h`. Tests:
`tests/test_brit_kt66_pi.cpp`, `tests/test_poweramps.cpp`.

## Schematic reference

- Marshall JTM45 / Model 1962 "Tremolo 50W", drawing "BASIC SCHEMATIC FOR MARSHALL TREM AMPS
  TYPES 1961, 1962, 1987/T". Phase inverter tube V4 (12AX7 / ECC83; V2 is the tremolo
  oscillator/modulator). Scan: https://www.drtube.com/schematics/marshall/jtm45tr.gif,
  SHA-256 `c27eff2376373c6d3dfb98de0ce6b3212f4b5c5f67928b73e19c8a5bdf9d322f`.
- Second reference for the shared long-tailed-pair topology: Fender 5F6-A, sheet 1,
  https://www.drtube.com/schematics/fender/bassman-5f6-a-schematic.gif, SHA-256
  `5ad1f6e4df855d96db011d65efaf2669b4ca5a80379ada4ba5f53476fd92b34c`.

## Topology and nodes

- **V4A anode (pin 1):** to B+ (390 V rail) via R_a1 = 82 k; coupling C_c1 = 0.1 uF to the
  KT66 V2 grid (DriveNeg), grid leak R_g1 = 220 k to V_bias = -38 V.
- **V4B anode (pin 6):** to B+ via R_a2 = 100 k; coupling C_c2 = 0.1 uF to the KT66 V1 grid
  (DrivePos), grid leak 220 k to -38 V.
- **V4A grid (pin 2):** preamp AC input, DC-referenced to node T via 1 M.
- **V4B grid (pin 7):** AC-coupled to node F via C_g2 = 0.1 uF, DC-referenced to node T via 1 M.
- **Node K (pins 3 and 8):** common cathodes, R_k = 470 ohm to node T.
- **Node T (tail tap):** R_tail = 10 k to node F.
- **Node F (NFB node):** R_fb = 27 k from the 16 ohm secondary; to ground via the presence pot
  (5 k || 0.1 uF).

## Model

1. **Tube:** 12AX7 twin triode, Koren law with grid conduction (C1-continuous evaluation).
2. **Plate loads:** 82 k on V4A (inverting), 100 k on V4B (non-inverting). The asymmetry
   compensates the cathode attenuation factor (alpha_k ~ 0.484) and gives balanced push-pull
   drive.
3. **DC return:** node K -> 470 ohm -> node T -> 10 k -> node F; at DC node F sees the presence
   pot (5 k) in parallel with the NFB resistor (27 k to the grounded secondary):
   R_F,DC = 5000 || 27000 = 4218.75 ohm, total tail 14688.75 ohm. Quiescent point at
   V_b = 390 V: V_k ~ 42.76 V (valve voltage chart: 40 V), V_p1 ~ 262.6 V, V_p2 ~ 254.2 V
   (chart: 250 V / 250 V), V_F ~ 12.28 V, V_T ~ 41.39 V.
4. **NFB and presence:** the feedback voltage from the secondary is injected at node F
   (v_F = V_F0 + v_nfb). Tail KCL: (v_k - v_F) - (R_k + R_tail)(i_k1 + i_k2) = 0. The V4B grid
   follows node F through C_g2 with the 1 M leak to node T (tau = 0.1 s, f_c = 1.59 Hz):
   v_cg2[n] = alpha v_cg2[n-1] + (1 - alpha)(v_T[n] - v_F[n]). Input and NFB differential gains
   are equal in magnitude (+54.76 / -54.78) with opposite sign, giving -13.52 dB closed-loop
   gain reduction (KT66 RMS 0.1766 V -> 0.03725 V for beta 0 -> 0.15625).
5. **KT66 grid coupling:** backward-Euler companions for C_c1, C_c2 = 0.1 uF into the 220 k
   leaks returned to -38 V (G_c = C_c f_s, G_g = 1/R_g, G_0 = G_c + G_g). Forward grid
   conduction (R_g0 = 1 k) is solved in closed form when V_target > 0:
   v_g = R_g0/2 * (-G_0 + sqrt(G_0^2 + 4 G_0 V_target / R_g0)). The solved grid voltage goes
   straight into the KT66 law. Charge on the coupling capacitors shifts the bias negative under
   drive (blocking distortion). The coupling RC alone is 22 ms; the stage recovers more slowly
   together with C_g2 (100 ms) and supply sag. The dynamic load
   G_load = G_c (G_g + g_g) / (G_c + G_g + g_g) enters the PI plate KCL.
6. **PI supply:** the phase inverter hangs on node C (10 k from the screen rail, 390 V from
   400 V B+). The model scales the supply proportionally:
   V_supply,PI(t) = 0.975 * V_supply(t), so it sags with the supply under drive without a
   separate RC ladder for node C.

Miller capacitance from the V4 plates back into the preamp mixer is treated as high impedance
at audio frequencies. The solver is analytic inside the sample loop and allocates nothing.

## Checks

- Quiescent voltages against the Marshall valve voltage chart (above).
- Two-sided frequency-response bounds, stored charge, negative bias shift, recovery trajectory
  and node/charge balance in `tests/test_brit_kt66_pi.cpp`.
- PI supply tracking in `tests/test_poweramps.cpp`: the PI rail sags under load; a constant
  supply is rejected.
- Mutation tests reject a bypassed high-pass, a disconnected C_g2, uncompensated plates,
  frozen capacitor charge and a missing load back-reaction.
