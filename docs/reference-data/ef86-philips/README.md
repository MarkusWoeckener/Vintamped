# EF86 law fit (Philips EF86, 4.4.1956)

Source: Philips EF86 data sheet, sheets 1-3 (URL and SHA-256 in `../third-party-sources.md`;
the PDF is not stored here).

Files:

- `ef86_data.json`: typical operating point, the pentode resistance-coupled tables of sheet 2
  (Ra 100k / 220k), the triode-connected tables, and readings of the anode family at
  Vg2 = 140 V. The two Vb = 100 V pentode rows are marked `excluded`: their printed cathode
  current times Ra exceeds the supply, so they cannot be solved with the printed resistors.
- `fit.py` / `fit_params.json`: least squares (scipy, `python3 fit.py`). The parameters are
  copied into `src/dsp/circuits/preamps/EF86DataSheet.h`.

Law (same form as the EL84): `E = Vg1 + Vg2/mu + c`, `Es = s*ln(1+exp(E/s))`,
`Ik = G*Es^ex`, `kn = (2/pi)*atan(Va/kvb)`, `Ia = Ik*(1-r0)*kn*(1+Va/Vl)`,
`Ig2 = Ik*(r0 + kd*(1-r0)*(1-kn))`, mu = 38 (printed mu g2g1).

Result: pentode RC tables within 6.5 % (cathode current) and 6.6 % (gain); triode tables
within 9.1 % (Ia) and 5 % (gain); typical point Ia +1.2 %, Ig2 -3.8 %, S -7.1 %. Gated by
`tests/test_class_a15.cpp`.
