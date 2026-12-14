# EZ81 rectifier law (Philips EZ81, 9.9.1957)

Source: Philips EZ81 data sheet (URL and SHA-256 in `../third-party-sources.md`; the PDF is not
stored here).

`fit.py` fits the per-anode perveance k of I = k * Vd^1.5 so that a full-wave
capacitor-input rectifier with the printed minimum series resistance Rt, 50 uF and 150 mA
reproduces the printed output voltages:

| Transformer | Rt per anode | Printed | Model |
|---|---:|---:|---:|
| 2x250 V | 150 R | 245 V | 245.3 V |
| 2x300 V | 200 R | 293 V | 294.0 V |
| 2x350 V | 240 R | 347 V | 345.7 V |

k = 0.0019449 A/V^1.5 (`src/dsp/circuits/poweramps/ClassA15PowerSupply.h`), gated by
`tests/test_class_a15.cpp`.
