# Celestion Blue / G12M Greenback / Vintage 30 / G12H: physical parameters for FEM/FDTD/magnetostatic model

Research date 2026-12-14. Tags: **P** = published by Celestion, **P3** = published by a third party (measured or quoted), **E** = estimated (reasoning given).

## Key finding first
Celestion does **not** publish full T/S data for its guitar speakers. Product pages, the spec-sheet PDFs and the 2020 and 2026 catalogues give only Fs, Re, sensitivity, power, coil diameter, magnet type and weight, and mounting dimensions. audioXpress (Voice Coil, Feb 2015) says this explicitly. The catalogue T/S blocks (Mms, Qts, Vas, Bl...) belong to the bass and FRFR models, not to these three drivers.

Sources used:
- [S1] Celestion Blue page: https://celestion.com/product/Celestion-Blue/
- [S2] G12M Greenback page: https://celestion.com/product/G12M-Greenback/
- [S3] Vintage 30 page: https://celestion.com/product/Vintage-30/ (spec PDF https://celestion.com/productpdf.php?id=888, same data)
- [S4] Celestion Guitar Speaker Catalogue 2020: https://celestion.com/wp-content/uploads/2020/03/Guitar_Speaker_Catalogue.pdf
- [S5] Celestion Guitar Catalogue 2026: https://celestion.com/brochures/Celestion_Guitar_Catalogue_2026.pdf
- [S6] Voice Coil Test Bench, Celestion G12H(55) Heritage "Greenback", 16 ohm, Feb 2015 (LEAP 5 + Klippel): https://celestion.com/wp-content/uploads/2019/10/141.pdf and https://audioxpress.com/article/Test-Bench-Celestion-G12H-GreenBack-12-Guitar-Speaker-Reissue
- [S7] tube-town.de forum, post #53, V30 16 ohm T/S as sent by Celestion customer service ("Dr. Decibel"), plus user measurements #52/#58: https://www.tube-town.de/ttforum/index.php?topic=4938.45
- [S8] Celestion blog "Vintage 30: A Tonal History": https://celestion.com/blog/vintage-30-a-tonal-history/ (V30 cone was modelled on an original Blue using laser Doppler, with a new cone of "similar mass and physical properties")

Common estimation basis (used below as "E-common"):
- **Sd:** Celestion customer service gives an effective diameter D = 0.26 m for the V30 [S7], which is Sd = 531 cm2. [S6] used Sd = 543 cm2 (0.0543 m2) for the G12H. All three drivers share the same 12" pressed-steel frame (OD 309, cut-out 283, PCD 297), so 531 to 543 cm2 applies to all three.
- **Mounting relations:** Bl is scaled between 8 and 16 ohm as Bl ~ sqrt(Re), assuming the same winding volume. The relative Bl between models comes from the published sensitivity difference, using eta ~ Bl^2/(Re*Mms^2). Cms = 1/((2*pi*Fs)^2*Mms), Vas = rho*c^2*Sd^2*Cms with rho*c^2 = 1.42e5 Pa, Qes = 2*pi*Fs*Mms*Re/Bl^2.
- **Motor [S6], G12H:** 8 mm front and back plates, 168 mm ceramic magnet (50 oz), 1.75" coil on an aluminium former with round copper wire. Klippel gives physical Xmax 0.7 mm, XBl(82%) of about 2 mm, and a 1.6 mm coil-out rest offset. The motor is "high inductance", with only 0.04 mH Le swing. Gap depth = top plate = 8 mm, which matches the "Gap depth 8 mm" Celestion lists for its 12" steel bass models [S4].
- **Construction [S6], G12H Heritage:** One-piece ribbed paper cone with an integral twin-roll edge. Stiff breathable cloth dust cap of 2.25" (57 mm). Elevated cloth spider of 4.5" (114 mm). Cork gasket. Four-spoke stamped frame.

---

## 1. Celestion Blue (Alnico, 15 W, 8 ohm)

| Parameter | Value | Source / estimate |
|---|---|---|
| Nominal diameter | 305 mm (12") | P [S1] |
| Power / sensitivity | 15 W / 100 dB | P [S1] |
| Impedance | 8 or 15 ohm | P [S1] |
| Frequency range | 75-5000 Hz | P [S1] |
| Fs | 75 Hz | P [S1] |
| Re | 6.4 ohm (8 ohm version); 11.8 ohm (15 ohm version) | P [S1] |
| Le | ~0.5-0.8 mH (1 kHz) | E: typical for an 8 ohm 1.75" round-copper guitar coil with no shorting ring. Not published anywhere found |
| Bl | ~12.3 T*m | E: the Blue has the same 100 dB sensitivity as the V30 and, per [S8], a similar cone mass. Bl = 13.1*sqrt(6.4/7.3) |
| Mms | ~29 g | E: taken from the V30 (29 g [S7]), because [S8] says the V30 cone was matched to the Blue's mass and behaviour |
| Cms | ~0.155 mm/N | E: from Fs and Mms |
| Rms / Qms | ~1.7 kg/s / Qms ~8 | E: a typical light paper cone with an integral edge. Comparison values: V30 Qms 10.2 [S7], G12H Qms 9.5-15 [S6] |
| Qes | ~0.58 | E: computed |
| Qts | ~0.54 | E: computed |
| Vas | ~62 L | E: computed with Sd 531 cm2 |
| Sd | ~531 cm2 (range 531-543) | E-common |
| Voice coil | 44.5 mm (1.75") dia, round copper | P [S1], [S4] |
| Voice-coil radius | 22.25 mm | P (derived from the published diameter) |
| Magnet type | Alnico | P [S1] |
| Magnet weight | Not published ("n/a" in the Celestion catalogue). One retailer listing says 30 oz (0.85 kg), unverified | P [S4] "n/a"; retailer figure unverified |
| Magnet structure | Centre alnico slug in a steel pot under a bell cover; structure dia 128 mm; magnet depth 73 mm | P (dia, depth) [S1]; topology is E (the Blue is described as derived from the CT3757 hammertone G12, voxac30.org.uk) |
| Alnico slug | dia ~45-50 mm, height ~35-45 mm, ~0.4-0.6 kg (Alnico 5, 7.3 g/cm3) | E: sized to fit a 43-44 mm pole and the 73 mm magnet depth |
| Top plate | ~8 mm | E: same Celestion G12 family [S6] |
| Pole dia / gap width | pole ~43.5 mm; radial gap ~1.0-1.1 mm total (top plate ID ~46 mm) | E: 44.5 mm former ID with typical clearances |
| Winding height / Xmax | ~9.4 mm / ~0.7 mm | E: same as the G12H [S6] (gap 8 mm + 2*0.7 mm) |
| Frame OD | 309 mm | P [S1] |
| Cut-out | 283 mm | P [S1] |
| Mounting holes | 4 x 7.9 mm on 297 mm PCD | P [S1] |
| Chassis depth incl. gasket (flange to plate) | 92 mm | P [S1] |
| Overall (mounting) depth | 165 mm | P [S1] |
| Unit weight | 4.2 kg | P [S1] |
| Cone | Straight-sided paper cone with an integral edge; ribbed or smooth not confirmed | E. The original T530 cone was code H.1668 (voxac30.org.uk) |
| Cone rim radius / surround outer radius | ~124 mm / ~139 mm | E: effective radius 130 mm (from Sd); cut-out radius 141.5 mm |
| Cone depth | ~72-75 mm | E: 92 mm chassis depth minus plate, coil-joint and gasket allowances (Jensen C12N template has 72 mm) |
| Surround | Integral paper roll edge with edge treatment (doping) | E. Celestion text about a "thin and light edge treatment" in [S5] refers to the Celestion 100 reissue, not to the Blue directly |
| Dust cap | ~57 mm dome; material not confirmed (felt or paper) | E |

## 2. Celestion G12M Greenback (25 W, 8 ohm)

| Parameter | Value | Source / estimate |
|---|---|---|
| Nominal diameter | 305 mm | P [S2] |
| Power / sensitivity | 25 W / 98 dB | P [S2] |
| Impedance | 8 or 16 ohm | P [S2] |
| Frequency range | 75-5000 Hz | P [S2] |
| Fs | 75 Hz | P [S2] |
| Re | 6.7 ohm (8 ohm version); 13.1 ohm (16 ohm version) | P [S2] |
| Le | ~0.5-0.8 mH | E: same reasoning as the Blue. [S6] calls the G12H motor "high inductance" |
| Bl | ~10.5 T*m (range 10-11) | E: sensitivity is 2 dB below the V30, giving sqrt(0.631*171.6*6.7/7.3*(30/29)^2) = 10.3 T*m. The 0.70 magnet-mass ratio to the V30 gives ~11 T*m |
| Mms | ~30 g | E: the same frame and cone family as the G12H/V30. [S6] implies ~45-47 g for the heavier 55 Hz G12H(55) bass cone, but the standard G12M cone is lighter |
| Cms | ~0.15 mm/N | E: from Fs and Mms |
| Rms / Qms | ~1.8 kg/s / Qms ~8 | E |
| Qes | ~0.86 | E: computed |
| Qts | ~0.78 (plausible range 0.7-1.0) | E. For comparison, the WGS Green Beret clone claims Qts 1.18 (not a Celestion part) |
| Vas | ~60 L | E: Sd 531 cm2 |
| Sd | ~531-543 cm2 | E-common ([S6] used 543 cm2 for the G12H) |
| Comparison: G12H(55) Heritage, 16 ohm, measured [S6] | Fs 56.5 / 67.4 Hz; Re 12.17 / 12.54 ohm; Qms 10.3 / 15.5; Qes 0.40 / 0.53; Qts 0.38 / 0.51; Vas 70.4 / 51.5 L; Sd 543 cm2; Xmax 0.7 mm; SPL 99.5 dB | P3 [S6]. Two samples, LEAP TSL; the factory value is Fs 55 Hz |
| Voice coil | 44.5 mm dia, round copper; aluminium former | P [S2]/[S4]; former material is P3 [S6] (G12H) |
| Magnet | Ceramic (ferrite), 0.99 kg (35 oz) | P [S2] |
| Magnet structure dia | 150 mm (2020 catalogue and web page); 154.5 mm (2026 catalogue) | P [S2], [S4], [S5] |
| Magnet depth (back plate + magnet + top plate) | 39 mm | P [S2] |
| Magnet ring | OD ~140-150 mm, ID ~75-100 mm, height ~18-20 mm | E: 0.99 kg / 4.95 g/cm3 = 200 cm3, inside 39 mm = 2*8 mm plates + ring. The OD/ID split is uncertain |
| Top / back plate | 8 mm / 8 mm | E (G12H measured [S6], same family) |
| Pole dia / gap width | ~43.5 mm / ~1.0-1.1 mm total | E |
| Gap depth | 8 mm | E (= top plate) |
| Winding height / Xmax | ~9.4 mm / ~0.7 mm | E/P3: Xmax measured on the G12H [S6] |
| Spider | Elevated cloth, ~114 mm (4.5") | P3 [S6] (G12H) |
| Frame OD | 309 mm | P [S2] |
| Cut-out | 283 mm | P [S2] |
| Mounting holes | 4 x 7.9 mm on 297 mm PCD | P [S2] |
| Chassis depth incl. gasket (flange to plate) | 91 mm | P [S2] |
| Overall depth | 130 mm | P [S2] |
| Unit weight | 3.6 kg | P [S2] |
| Cone | One-piece ribbed paper cone with integral surround | P3 [S6] for the Heritage G12H/G12M reissues. Applying it to the standard G12M is E |
| Surround | Integral twin-roll paper edge with edge doping | P3 [S6] (G12H), applied to the G12M as E |
| Cone rim radius / surround outer radius | ~124 mm / ~139 mm | E |
| Cone depth | ~70-74 mm | E (91 mm chassis depth) |
| Dust cap | Stiff breathable cloth, 57 mm (2.25") dia | P3 [S6] (G12H); E for the G12M |

## 3. Celestion Vintage 30 (60 W, 8 ohm)

| Parameter | Value | Source / estimate |
|---|---|---|
| Nominal diameter | 305 mm | P [S3] |
| Power / sensitivity | 60 W / 100 dB | P [S3] |
| Impedance | 8 or 16 ohm | P [S3] |
| Frequency range | 70-5000 Hz | P [S3] |
| Fs | 75 Hz | P [S3] |
| Re | 7.3 ohm (8 ohm version); 12.9 ohm (16 ohm version) | P [S3] |
| **Celestion customer-service T/S, 16 ohm** | Fs 75 Hz, Re 12.9 ohm, Qms 10.2, Qes 0.56, Qts 0.53, Vas 60 L, Mms 29 g (labelled "Mmt"), Bl 17.4 T*m, Cms 0.15 mm/N, Rms 1.3 kg/s, D 0.26 m | P3 [S7]: quoted on a forum from a Celestion support email, not on a Celestion web page. It is internally consistent: Fs, Vas and Qes recompute to 76 Hz, 60 L and 0.58 |
| Bl (8 ohm) | ~13.1 T*m | E: 17.4*sqrt(7.3/12.9) |
| Mms | ~29 g | P3 [S7]. Whether this includes the air load is unclear |
| Mmd (cone assembly without air) | ~22-25 g | E: Mms minus ~4-7 g radiation mass for a ~130 mm effective radius |
| Cms | 0.15 mm/N | P3 [S7] |
| Rms / Qms | 1.3 kg/s / 10.2 | P3 [S7] (mechanical, same for both impedances) |
| Qes (8 ohm) | ~0.58 | E: computed |
| Qts (8 ohm) | ~0.55 | E: computed |
| Vas | 60 L | P3 [S7] |
| Sd | 531 cm2 (D 0.26 m) | P3 [S7] |
| Le | ~0.6-0.9 mH | E (not published) |
| User measurements, 16 ohm (tube-town) | #52: Fs 72, Qms 3.7, Qes 0.29, Qts 0.27, Vas 67 L. #58: Fs 75, Qms 4.42, Qes 0.31, Qts 0.29, Vas 71 L, Mms 27 g, Re 14.5 ohm | P3 [S7]: Audiotester and soundcard method, no bridge. Re of 14.5 ohm vs 12.9 ohm suggests a calibration error, so treat these as low confidence |
| Voice coil | 44.5 mm dia, round copper | P [S3] |
| Magnet | Ceramic "H" magnet, 1.42 kg (50 oz) | P [S3], [S8] |
| Magnet structure dia | 156 mm | P [S3] ([S6] reports a 168 mm magnet for the 50 oz G12H, which conflicts) |
| Magnet depth | 38 mm | P [S3] ([S5] prints "1.52 in / 385 mm", a typo) |
| Magnet ring | OD ~156 mm, height ~22 mm, ID ~88 mm | E: 1.42 kg / 4.95 g/cm3 = 287 cm3; height = 38 - 2*8 mm |
| Top / back plate | 8 mm / 8 mm | E (from the 50 oz G12H [S6]) |
| Pole dia / gap width | ~43.5 mm / ~1.0-1.1 mm total | E |
| Gap depth | 8 mm | E |
| Winding height / Xmax | ~9.4 mm / ~0.7 mm | E (G12H Klippel value [S6]) |
| Frame OD | 309 mm | P [S3] |
| Cut-out | 283 mm | P [S3] |
| Mounting holes | 4 x 7.9 mm on 297 mm PCD | P [S3] |
| Chassis depth incl. gasket (flange to plate) | 97 mm (web page and spec sheet); ~94 mm (2026 catalogue, column alignment unclear) | P [S3], [S5] |
| Overall depth | 135 mm (web page); 132.5 mm (2026 catalogue) | P [S3], [S5] |
| Unit weight | 4.7 kg | P [S3] |
| Cone | Paper cone, newer material, mass matched to the original Blue; ribbed per the brief and community descriptions | P [S8] (material and mass statement); "ribbed" is not confirmed in Celestion documents |
| Surround | Integral paper edge with edge doping | E (community accounts say doping amount varies between versions, e.g. Mesa vs standard) |
| Cone rim radius / surround outer radius | ~124 mm / ~139 mm | E (from D 0.26 m) |
| Cone depth | ~75-78 mm | E: the chassis is 6 mm deeper than the G12M |
| Dust cap | ~57 mm paper or felt dome | E |

## 4. Celestion G12H 30 W (T1217, 75 Hz cone, 8 ohm version)

| Parameter | Value | Source / estimate |
|---|---|---|
| Power / sensitivity / Fs | 30 W / 100 dB / 75 Hz | P Heritage G12H(75), https://celestion.com/product/heritage-series-g12h75/; T1217 = 15 ohm, 75 Hz, 30 W, 100 dB in the T-number list on bygonetones.com |
| Re | 6.53 ohm | P Heritage G12H(75) |
| Le | 0.65 mH | E: as the G12M |
| Bl | 16.0 T*m | E: from the G12H(55) measured in [S6] (same motor), scaled to 8 ohm |
| Mms / Cms | 37 g / 0.122 mm/N | E: from Fs 75 Hz and 100 dB with this Bl |
| Qms | 12.9 | E: mean of the two samples in [S6] |
| Magnet | ceramic 50 oz (1.42 kg), 168 mm | P Heritage page, [S6] |
| Voice coil, gap, plates, Xmax | 44.5 mm, 8 mm, 8 mm, 0.7 mm | P3 [S6] |
| Chassis depth incl. gasket | 97 mm | P G12H Anniversary |
| Cone, edge, dust cap | as the G12M | E: same frame and cone family |

---

## Open gaps
1. **No Celestion-published T/S for any of them.** Only the V30 has a coherent set, and it comes from a Celestion support email quoted on a forum, for the 16 ohm version. Blue and Greenback Bl, Mms, Qms, Qes, Vas and Le here are estimates.
2. **Le (and Le(f), R2/L2 semi-inductance) not found for any model.** It needs an impedance measurement, or can be fitted to the impedance curve if the project has one.
3. **Motor internals are not published:** magnet ring OD/ID/height, plate diameters, pole diameter, gap width and winding height. The G12H plate thickness (8 mm) and Xmax (0.7 mm) [S6] are the only measured anchors. There is a conflict on the 50 oz magnet diameter: 156 mm (Celestion structure diameter) vs 168 mm ([S6]).
4. **The Blue alnico slug geometry and mass are unknown.** Celestion lists magnet weight as "n/a"; the 30 oz retailer figure is unverified.
5. **Cone geometry was not measured:** cone depth, rim radius, surround roll width, dust-cap diameter and material for the Blue and V30, rib pattern, and paper thickness/density. No teardown with dimensions was found. Cone/cap mass (Mmd) is only inferred.
6. **Vintage 30 cone ribbing and surround type are unconfirmed** in Celestion literature.
7. **No Klippel LSI data for the Blue, G12M or V30** (only for the G12H(55) [S6], whose figure values were not readable as text). Bl(x) and Kms(x) shapes would have to be borrowed from the G12H.
8. **Version spread:** the 2020 and 2026 catalogues differ slightly (G12M magnet structure 150 vs 154.5 mm; V30 depths). Also unclear whether the 16 ohm V30 T/S transfers to the 8 ohm version beyond simple Bl scaling.
