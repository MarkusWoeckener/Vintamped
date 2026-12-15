# Nonlinear speaker load (#116)

Generates `src/dsp/convolver/SimSpeakerNonlinear.h` (Bl(x), Kms(x), Le(x) tables and the two-node
thermal network of every simulated cabinet's drivers).

1. `python3 -I motor_nl.py all <dir> 0.25 0.25`: axisymmetric static field solve of each motor in
   `motors.json` (nonlinear steel), Bl(x) over +-10 mm, and the 1 kHz eddy-current inductance with the
   coil displaced by -8..+8 mm. Writes `motor_<name>.json` (copies kept here). About 1-9 min per
   motor on one CPU core.
2. `python3 -I nl_params.py . nl_params.json`: Kms(x) from `g12h_klippel_reference.json` (Klippel LSI
   of a Celestion G12H, Voice Coil Feb 2015) scaled by edge width; thermal network from coil and
   motor masses, gap conduction, motor convection and the published power rating. Prints the
   displacement limits and thermal values per driver.
3. `python3 -I gen_nl_header.py nl_params.json ../../../src/dsp/convolver/SimSpeakerNonlinear.h`.

Validation: `motor_G12H.json` against the G12H Klippel Bl(x): width at 82 % of the peak 5.75 mm
simulated vs 5.6 mm measured. Gap flux density at rest vs data sheet (shape only is used):
C12N 1.14/1.15 T, V30 1.28/1.2, G12M 1.03/1.1, C10R 0.89/1.0, Blue 0.98/1.1, P10Q 0.85/1.05,
P8R/P12R 0.70/0.96 T (alnico slug and U-yoke approximated axisymmetrically).
