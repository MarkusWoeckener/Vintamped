# Brit KT66 Tremolo '62: tremolo values and open-back cabinet

## Circuit source

Marshall **BASIC SCHEMATIC FOR MARSHALL TREM AMPS TYPES 1961, 1962, 1987/T**:
https://www.drtube.com/schematics/marshall/jtm45tr.gif (mirror with the same drawing:
https://el34world.com/charts/Schematics/files/Marshall/Marshall_jtm45tr.gif). Later
drawings (1970 Unicord 1987T, 1988 reissue) are different revisions and are not used.

Tremolo values in the model (`preamps/BritKT66Tremolo.h`):

| Position / connection | Value | Reading |
|---|---:|---|
| V2 plate to transistor base, series resistor | 680k | readable |
| V2 plate supply / parallel shunt | 330k / 150k | readable |
| V2 cathode | 2.7k parallel 50 uF | readable |
| Phase capacitors | 22 nF / 10 nF / 10 nF | readable |
| Speed pot | 1M rheostat | readable |
| Speed minimum series resistor | 220k | print damaged, nominal reading |
| RC middle return / grid leak | 1M to cathode / 1M to ground | readable |
| Base coupling capacitor | 100 nF | readable |
| Base-ground resistor | 33k | first digit damaged, nominal reading |
| Normal-volume tap capacitor | 100 nF | label damaged, nominal reading |
| Tap resistor / Intensity / ground return | 10k / 50k / 33k | readable |
| Bright volume capacitor | 100 pF | readable |
| Bright mixer capacitor | 500 pF | ink over the label, nominal reading |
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
- Open-back cancellation: first-order dipole high-pass f/sqrt(f^2 + 100^2) with an
  engineering estimate of 100 Hz. No sealed-box air stiffness.
- Minimum phase at the host rate, 21.33 ms impulse, 2.67 ms cosine taper, unity at 1 kHz.
  No microphone model, stereo delay or room.
- Output level: Celestion Blue 1 kHz sensitivity (99.09 dB), two drivers
  (`RigManager::cabAcoustics`).
- Electrical load of the two parallel drivers, symmetry-reduced: Re 5.9 ohm, Mms 44 g,
  Kms 9770.9 N/m (Fs 75 Hz), Rms 2.6 kg/s, Bl 14.14, Le 0.4 mH. Re and Fs from the source
  above; the other values are nominal. The speaker back-EMF stays active; cone breakup is
  linear.
