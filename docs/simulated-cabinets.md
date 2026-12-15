# Simulated cabinets

Every factory cabinet is a physical simulation of its drivers in its enclosure: voice coil and
magnet, cone, suspension, enclosure and air. There is no measured, licensed or curve-fitted IR.
Code: `src/dsp/convolver/SimCabinet.h` with the generated table `SimCabinetData.h`. The
simulation itself (Python, CuPy/CUDA) lives in `research/speaker-116/`.

## Model

- **Motor:** Re, Bl, magnet and gap from the data sheets; the gap flux of the Jensens is checked
  with a finite-volume magnet solve. Voice-coil inductance with an eddy-current model Le(f),
  scaled to the data-sheet Le.
- **Suspension:** Cms and Rms from the published Thiele/Small values (Celestion: Cms from Fs).
- **Cone:** axisymmetric conical shell FEM (Kirchhoff) with the dust cap as a spherical dome and
  a compliant voice-coil former. The paper density follows from the published Mms. The paper
  stiffness E = 5.5 GPa and loss factor 0.03 are identified once from the C12N curve and used
  unchanged for all paper cones.
- **Enclosure and air:** FP32 FDTD of the air field (4 mm grid) with rigid walls, baffle cutouts,
  chassis and magnets, open back (top and bottom back panels) or closed back. Closed backs add the
  box air spring to the cone. Two to four drivers radiate in phase. Anechoic.
- **Microphones:** three positions per cabinet, chosen with MIC POSITION:
  Close (2.5 cm in front, 4 cm off axis at the dust cap edge, default), Close Axis (dust cap
  centre) and Room 1 m (on axis).
- **IR:** 48 kHz, 40 ms with a 5 ms fade, band limit 9-10 kHz (grid resolution). Resampled to the
  host rate with a Kaiser-windowed sinc; the magnitude response is rate independent.

## Speaker load

The output stage sees the linear Thiele/Small equivalent of the same simulated drivers as
wired: N drivers in parallel (Re/N, Le/N, N x Mms, N x Rms, N x Kms), the 4x12s in series-parallel, the
Celestion Blue cabinets with 15 ohm drivers, closed backs with the box air spring. The complete
Tweed '59 solves its four-driver load itself with one simulated P10Q per driver. Nonlinear
Bl(x)/Kms(x), voice-coil heating and the frequency dependence of Le are not part of the load.

## Level

Each IR's mean power over 200 Hz-5 kHz equals that of the driver's published on-axis curve
normalised to 0 dB at 1 kHz, minus 6.5 dB headroom for all cabinets: the close positions carry
5-9 dB of near-field bass around 200 Hz that the far-field curves do not. The absolute level
then follows the published 1 kHz sensitivity and the driver count
(`RigManager::cabAcoustics`, `tests/test_output_calibration.cpp`).

## Agreement with the manufacturer data

Single driver on an infinite baffle, 2.83 V / 1 m, against the published curve, mean deviation
in dB (positive = simulation louder):

| Driver | 60-200 Hz | 200 Hz-1 kHz | 1-3 kHz | 3-6 kHz | Impedance peak sim / published |
|---|---|---|---|---|---|
| Jensen C12N | +0.1 | +0.2 | -5.7 | -0.1 | 116 / 106-113 Hz |
| Jensen P10Q | -0.9 | -0.1 | -3.3 | -2.5 | - |
| Jensen P8R (4 ohm) | +2.7 | +5.6 | +0.1 | +4.0 | 133 / 126 Hz |
| Jensen P12R | +1.3 | +1.0 | -7.0 | +3.5 | 81 / 80 Hz |
| Jensen C10R | +0.1 | +1.4 | -4.5 | -0.9 | 102 / 95 Hz |

Simulated 1 kHz sensitivity of the Celestions against the data sheet: G12M 98.0 / 98 dB,
Vintage 30 99.7 / 100 dB, Blue 100.0 / 100 dB (Bl partly estimated from the sensitivity).

Known limits: the Jensens are 3-7 dB quiet between 1 and 3 kHz (the axisymmetric cone has no
non-axisymmetric modes, ribs or corrugations). The P8R curve is probably 1 W into 4 ohm, which
accounts for 3 dB of its offset. Not modelled: slanted baffles, vent slots, braces, grille
cloth, mutual coupling between drivers, standing waves in closed boxes. Below about 60 Hz the
35 ms simulation window limits accuracy. Driver positions, back panel heights, Celestion moving
mass and Alnico motor internals are estimates; their sources are in `research/speaker-116/params/`.

## Tests

`tests/test_sim_cabinet.cpp`: every cabinet and mic position plays through the rig's convolvers
(finite, L = R, ends within the IR), equals the table times its level gain at 48 kHz, stays
within 0.5 dB between 44.1, 48, 96 and 384 kHz (80 Hz-8 kHz), and the speaker load (including the
Tweed '59's own four-driver load) equals the simulated one.
