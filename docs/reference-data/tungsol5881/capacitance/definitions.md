# 5881 interelectrode capacitances

`TweedOutputStage` gives each 5881 an input capacitance Cin = 11.5 pF, an output capacitance
Cout = 9.5 pF and a grid-plate capacitance Cgp = 0.9 pF. These are Tung-Sol's printed values
for the 6L6G (`source.json`, Tung-Sol data sheet of 1 September 1952); Tung-Sol publishes no
separate set for the 5881. The 6L6 values of the same sheet (10 / 12 / 0.4 pF) are listed for
comparison.

## Definitions

Tung-Sol's symbols give Cgk as input, Cpk as output and Cgp separately (Technical Data of
Tung-Sol Electron Tubes, plate 1452 of 31 August 1944,
https://w140.com/tekwiki/images/8/85/Technical_Data_of_Tung-Sol_Electron_Tubes_%281948%29.pdf,
SHA-256 `4e0c5174b2a682bd7cc92ab6326453ef31b444b33de9be11c4a120ee723f49d0`). The RCA Receiving
Tube Manual RC-29, p. 98, defines input and output capacitance the same way (input electrode to
all others except the output electrode, and vice versa). Cgp is therefore not subtracted from
Cin or Cout.

## Model

With cathode, screen and heater as the AC reference:

```
ig_cap = Cin*dvg/dt + Cgp*(dvg/dt - dvp/dt)
ip_cap = Cout*dvp/dt + Cgp*(dvp/dt - dvg/dt)

C = [ Cin+Cgp     -Cgp     ]
    [   -Cgp     Cout+Cgp  ]

stored energy = 0.5*Cin*vg^2 + 0.5*Cout*vp^2 + 0.5*Cgp*(vg-vp)^2
```

The matrix is symmetric positive definite; the Miller effect follows from the circuit through
Cgp, with no extra Miller factor. The capacitor histories are held during Newton trials and
committed once per step. The screen is solved dynamically through 470 ohm, so treating it as
an AC reference for the capacitances is an approximation; the data give no split of plate-screen
or grid-screen capacitance. The output-transformer winding capacitance (500 pF per half, see
`docs/tweed-ot-parasitics.md`) is added to Cout.
