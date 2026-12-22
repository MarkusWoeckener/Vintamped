# Brit KT66 Tremolo '62: tremolo values and open-back cabinet

## Circuit source

Marshall **BASIC SCHEMATIC FOR MARSHALL TREM AMPS TYPES 1961, 1962, 1987/T**:
https://www.drtube.com/schematics/marshall/jtm45tr.gif (mirror with the same file:
https://el34world.com/charts/Schematics/files/Marshall/Marshall_jtm45tr.gif; size and SHA-256 in
[third-party-sources.md](third-party-sources.md)). It is the reference for every value.

Some labels of the scan are damaged. They are read with two independent aids:

- The valve voltage chart on the same sheet: V2 plate 140 V, cathode 1.2 V.
- The Unicord drawing **70-21-11, "Marshall 1987T", July 1970** (attachment "Marshall 1987T
  Schematic.pdf" at https://el34world.com/Forum/index.php?topic=32583.0). It shows the same
  tremolo circuit in clear print. It is a later revision with other values elsewhere (plate
  resistor 100k, driver 68k, mixers 470k), so it only decides between readings that the damaged
  label allows and never replaces a readable value.

Tremolo values in the model (`preamps/BritKT66Tremolo.h`):

| Position / connection | Value | Reading |
|---|---:|---|
| V2 plate to transistor base, series resistor | 680k | readable |
| V2 plate supply | 220k | first digits blurred; 220k gives 141 V / 1.13 V at V2 (chart 140 V / 1.2 V), 330k would give 106 V / 0.83 V |
| V2 plate shunt | 150k | readable |
| V2 cathode | 2.7k parallel 50 uF | readable |
| Phase capacitors | 22 nF / 10 nF / 10 nF | readable |
| Speed pot | 2M rheostat | digit damaged, foot of a 2 visible; 2M in the 1970 drawing |
| Speed minimum series resistor | 100k | "00K" visible, first digit lost; 100k in the 1970 drawing |
| RC middle return / grid leak | 1M to cathode / 1M to ground | readable |
| Base coupling capacitor | 100 nF | readable |
| Base-ground resistor | 4.3k | "3K" readable, first digit blurred, gap of a decimal point as in "2.7K"; 4.3k in the 1970 drawing |
| Normal-volume tap capacitor | 100 nF | ".1" merged with the symbol; 0.1 uF in the 1970 drawing |
| Tap resistor / Intensity / ground return | 10k / 50k / 33k | readable |
| Bright volume capacitor | 100 pF | readable |
| Bright mixer capacitor | 500 pF | "5..pF" under ink; 500 pF in the 1970 drawing |
| Transistor | 2G374 PNP | nominal germanium curve |

## Open-back 2x12 cabinet (`OpenBackAlnico2x12`)

Target: early Model 1962 combo, open-backed 2x12 with alnico T652 drivers (two 15 ohm drivers
in parallel). The museum original described in Softube's Marshall-authorised manual
(https://media.uaudio.com/support/manuals/dd/Marshall%20Bluesbreaker%201962%20Manual.pdf)
has this configuration (a T650 variant also exists).

The response is a proxy from manufacturer data:

- Driver curve: modern Celestion Blue (alnico G12 family), Fs 75 Hz, 11.8 ohm DC for the
  15 ohm driver, https://celestion.com/product/Celestion-Blue/.
- `celestion-blue-response.csv`: 61 logarithmic points, 20 Hz-20 kHz, read from
  https://celestion.com/wp-content/uploads/2019/09/T4427-Celestion-Blue-copy.jpg (grid
  20 Hz x69, 20 kHz x829, 110 dB y30, 50 dB y331; median red-curve pixel in a five-pixel
  column window). The modern 8 ohm curve shape stands in for the 15 ohm T652.
- The cabinet itself (open back, two drivers, microphone positions) is simulated
  (`../simulated-cabinets.md`); the curve is a reference only.
- Output level: Celestion Blue 1 kHz sensitivity (99.09 dB), two drivers
  (`RigManager::cabAcoustics`).
- Electrical load: the two parallel 15 ohm drivers of the same simulation
  (`SimCabinet::load`, Re 5.9 ohm for the pair).
