# Definition check and reduced capacitance matrix

**Yes: use the published input/output capacitances separately from Cgp. Do not subtract Cgp from Cin or Cout.** Original Tung-Sol's own symbols identify Cgk as input, Cpk as output, and Cgp separately.

Verified primary source: Technical Data of Tung-Sol Electron Tubes compilation, PDF page19, manufacturer plate1452 dated August31,1944. Full source: https://w140.com/tekwiki/images/8/85/Technical_Data_of_Tung-Sol_Electron_Tubes_%281948%29.pdf . Full PDF retained in the task under work/bassman-20261101/transformer/capacitance; SHA256 4e0c5174b2a682bd7cc92ab6326453ef31b444b33de9be11c4a120ee723f49d0; retained exact page `tung-sol-capacitance-definitions-page19.pdf` and visually inspected `manual-symbols-19.png`.

Independent primary terminology corroboration: RCA Receiving Tube Manual RC-29, printed page98, defines input as the input electrode to the other electrodes excluding the output electrode, and output conversely excludes the input electrode. Its indexed text was accessible; direct PDF fetch returned403 during this check. URL: https://www.worldradiohistory.com/BOOKSHELF-ARH/Technology/RCA-Books/RCA-Receiving-Tube-Manual-1973-RC-29.pdf . Tung-Sol's retained original page independently establishes the separate-capacitance convention; the RCA paragraph clarifies the aggregate multielectrode interpretation.

## Defensible reduced passive model

Let vg and vp be incremental control-grid and plate voltages relative to a common AC-fixed reference. Assume cathode, screen, heater and internal shield have zero incremental voltage for this reduced capacitive submodel. Lump the measured grid-to-those-other-electrodes capacitance into Cin, plate-to-those-other-electrodes into Cout, and keep the explicit Cgp bridge.

```
ig_cap = Cin*dvg/dt + Cgp*(dvg/dt - dvp/dt)
ip_cap = Cout*dvp/dt + Cgp*(dvp/dt - dvg/dt)

C = [ Cin+Cgp     -Cgp     ]
    [   -Cgp     Cout+Cgp  ]

stored incremental energy = 0.5*Cin*vg^2 + 0.5*Cout*vp^2
                          + 0.5*Cgp*(vg-vp)^2
```

This is a symmetric positive-definite matrix for the printed positive values. The mutual capacitor carries equal/opposite terminal currents and is counted once. The Miller effect emerges from circuit feedback through that bridge; do not additionally multiply Cin by an assumed Miller gain.

|Same-manufacturer proxy|Cin|Cout|Cgp|Cgg|Cpp|Cgp matrix off-diagonal|
|---|---:|---:|---:|---:|---:|---:|
|6L6|10pF|12pF|0.4pF|10.4pF|12.4pF|-0.4pF|
|6L6G|11.5pF|9.5pF|0.9pF|12.4pF|10.4pF|-0.9pF|

These remain explicit nominal proxy cases for5881, not a guarantee that actual5881 capacitances fall between them. No individual Cplate-screen or Cgrid-screen value can be extracted from the aggregate data. Do not invent their partition.

## Boundary and implementation interpretation

The full Bassman screen voltage is dynamically solved through470ohm, so it is not generally AC-fixed under strong drive. The reduced matrix above is therefore an explicitly stated approximation/sensitivity model for the capacitive part, not a complete three-electrode capacitance matrix. It neglects capacitive current driven by screen motion; it does not require replacing the existing DC/dynamic screen-current law or freezing the actual screen circuit. Its accuracy during large screen swings is unknown without the missing capacitance partition.

An output-only9.5/12pF plate-to-fixed-reference study isolates one missing dynamic element. It omits input displacement loading and Cgp feedback, and must not be called a complete tube-capacitance implementation. A comparison with the full reduced2-node matrix is physically interpretable if the AC-reference approximation is kept explicit. A change in static-root branch selection after adding capacitance would be a dynamic-model result, not proof that the newly chosen branch is historically exact.

Any eventual transient implementation must retain capacitor history during Newton trials, commit once, account for equal/opposite Cgp currents in both driver/grid and plate equations, and initialize warm DC histories consistently. No new resistor or clamp is justified by this source. No production code was changed during this review.
