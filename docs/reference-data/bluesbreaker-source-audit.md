# Bluesbreaker Model 1962: source audit, 31 October 2026

## Circuit: same OEM drawing, no variant substitution

The single circuit source remains Marshall's **BASIC SCHEMATIC FOR MARSHALL
TREM AMPS TYPES 1961, 1962, 1987/T**, pinned by ADR0007:
https://www.drtube.com/schematics/marshall/jtm45tr.gif
Mirror inspected:
https://el34world.com/charts/Schematics/files/Marshall/Marshall_jtm45tr.gif
The mirror is the same degraded drawing, not independent corroboration.
The later 1970 Unicord 1987T and 1988 JTM45 Reissue drawings are different
revisions and were NOT used to overwrite early component values.

| Position / connection | Previously modeled | Audit / action |
|---|---:|---|
| V2 plate to transistor-base coupling capacitor, series resistor | 180k | **680k**, readable in the pinned drawing; corrected |
| V2 plate supply / parallel shunt | 330k / 150k | Confirmed, retained |
| V2 cathode | 2.7k parallel 50uF | Confirmed, retained |
| Phase capacitors | 22nF / 10nF / 10nF | Confirmed, retained |
| Speed potentiometer | 1M rheostat | Confirmed, retained |
| Speed minimum series resistor | 220k | Damaged print; nominal reading retained, not independently settled |
| RC middle return / grid leak | 1M to cathode / 1M to ground | Confirmed topology, retained |
| Base coupling capacitor | 100nF | 0.1uF readable, retained |
| Base-ground resistor | 33k | Damaged first digit; nominal reading retained, not independently settled |
| Normal-volume tap capacitor | 100nF | Label damaged; nominal retained, still open |
| Tap resistor / Intensity / ground return | 10k / 50k / 33k | Confirmed, retained |
| Bright volume capacitor | 100pF | Confirmed in chosen drawing, retained |
| Bright mixer capacitor | 500pF | Ink overlaps the label; nominal retained, still open |
| Transistor | 2G374 PNP | Type retained; nominal germanium curve, no measured specimen |

An unreadable value is not declared verified merely because the model passes
tests. Resolving the four remaining readings requires a genuinely cleaner copy
of this drawing or traceable information about this exact revision. No automatic
substitution with standard modern reissue values.

## Cabinet target and quality of evidence

Target: early Model 1962 combo, open-backed 2x12 Alnico, T652 family. The
Marshall-authorized Softube account of their museum original identifies this
configuration, and also documents a T650 variant. Source:
https://media.uaudio.com/support/manuals/dd/Marshall%20Bluesbreaker%201962%20Manual.pdf
This implementation explicitly chooses the **two 15-ohm T652 configuration in
parallel** as nominal target. It does not claim to reproduce Clapton's lost
individual amplifier, or the particular T650 specimen in the Softube account.

No licensed measurement of the exact historical Marshall cabinet was available.
The new response is therefore a **documented proxy**, not an original IR:

- Modern Celestion Blue, related Alnico G12 family: manufacturer Fs75Hz,
  DC resistance11.8ohm for the15ohm driver, diameter12in.
  https://celestion.com/product/Celestion-Blue/
- Numerical frequency-curve data extracted from the manufacturer's published
  image at61 logarithmic points,20Hz–20kHz; grid20Hz x69,20kHz x829,
  110dB y30,50dB y331. Median red-curve pixel in a five-pixel column window.
  https://celestion.com/wp-content/uploads/2019/09/T4427-Celestion-Blue-copy.jpg
- CSV is numerical source data, not an original cabinet capture.
  Modern8ohm frequency shape is used as a proxy for historical15ohm T652;
  impedance and curve versions are not misrepresented as identical devices.
- Open-back acoustic cancellation: first-order dipole high-pass magnitude
  f/sqrt(f²+100²). **100Hz is an engineering approximation**, not a measured
  Series-I enclosure parameter. No sealed-box air stiffness is added.
- Minimum-phase reconstruction at the actual sample rate,21.33ms impulse
  duration, final2.67ms cosine taper, relative unity response at1kHz.
  No fabricated microphone model, stereo delay, absolute SPL or room capture.
  Output level since #56: Celestion Blue 1 kHz sensitivity (99.09 dB) with two
  drivers, see `RigManager::cabAcoustics` (the former fixed gain 4.5116396 was
  the old synthetic Greenback 1 kHz level without physical meaning).
- Two matched parallel drivers are represented by a symmetry-reduced load:
  Re5.9ohm, aggregate Mms44g, Kms9770.9084N/m (Fs75Hz), Rms2.6kg/s,
  Bl14.1421356, Le0.4mH. Re/Fs have the stated modern proxy source;
  mass, damping, force factor, inductance and nonlinear/thermal coefficients
  remain nominal, not measured historical T/S or Klippel data.
- The previous arbitrary cone-mode peaks are not added over the new measured
  *speaker frequency shape*. Electrical nonlinear back-EMF remains active.
  Cone breakup is linear in the proxy; historical dynamic compression,
  driver differences, enclosure resonances and off-axis radiation remain open.

The former Greenback4x12 and other legacy cabinets were generated from
damped sinusoidal functions, not captured IRs. Their earlier "reference" /
"calibrated SM57/R121" descriptions were unsupported. Existing custom cabinet
choices remain available; the Bluesbreaker factory configuration now selects
the new open2x12 approximation. Saved projects retain their explicit cabinet
choice; reselect the Bluesbreaker factory preset to adopt the new default.

This advances the cabinet configuration and replaces an unsupported response,
but does not complete original-device acoustic validation. The amp progress
indicator remains6/8 packages (75%), not an accuracy percentage.
