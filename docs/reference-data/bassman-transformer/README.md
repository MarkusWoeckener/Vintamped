# Tweed 4x10 output transformer: Hammond 1750K parameter proxy

The circuit topology is the 5F6-A schematic (original transformer 45249). The winding values
come from the Hammond 1750K, a replacement part for that transformer, because no data for the
original are published. Manufacturer sheet: https://www.hammfg.com/files/parts/pdf/1750K.pdf
(not stored here, see `../third-party-sources.md`; SHA-256 in `source.json`).

## Sheet values

4000 ohm centre-tapped primary, 2 ohm secondary; primary DCR 89.43 ohm (brown-blue),
secondary DCR 0.180 ohm; primary inductance 12.5 H open-circuit and leakage 3.34 mH
short-circuit, both at 1 kHz / 1 V.

## Mapping in `TweedOutputStage`

| Quantity | Mapping | Value |
|---|---|---:|
| Full-primary turns ratio N | sqrt(4000/2) | 44.72136 |
| Half-primary ratio n | N/2 | 22.36068 |
| Copper per primary half | 89.43/2 (symmetry assumed) | 44.715 ohm |
| Magnetizing inductance, referred to the secondary | 12.5 H / N^2 | 6.25 mH |
| Leakage, referred to the secondary | 3.34 mH / N^2 | 1.67 uH |
| Secondary copper | sheet | 0.180 ohm |
| Winding capacitance per primary half | estimate, see `../../tweed-ot-parasitics.md` | 500 pF |
| Core loss, plate to plate | estimate, see `../../tweed-ot-parasitics.md` | 100 kohm |

Equations, with E the internal secondary EMF, V the terminal voltage, I the total terminal
current (all four speakers plus the feedback branch) and Im the magnetizing current:

```
Vp1 = B - Rh*Ia1 - n*E
Vp2 = B - Rh*Ia2 + n*E
n*(Ia1 - Ia2) = I + Im + E/Rc'
E = V + Rs*I + Lleak*dI/dt
E = Lm*dIm/dt
```

The two Rh terms already produce the differential primary copper resistance, so it is not
added again on the secondary side. Idle and common-mode copper loss are kept. The leakage is
one aggregate series branch on the secondary; the sheet does not allow splitting it between
the windings. The screens keep their original 470 ohm feeds.

Winding current, leakage voltage, magnetizing current and EMF use trapezoidal companions.
Trial solves keep these histories frozen; an accepted amplifier step commits them once. The
core is linear (no saturation or hysteresis data on the sheet).

## Checks

`tweed_transformer_tests` closes the port with a 2 ohm resistor at 96/192/384 kHz: KCL below
1e-11 A, reactive work minus stored-energy change below 2e-21 J, copper power identity below
1e-12 W, non-negative copper loss, repeated commit a no-op. The power identity includes the
core loss.
