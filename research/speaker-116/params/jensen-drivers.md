# Jensen P8R / P10Q / P12R / C10R: physical parameters for the FEM/FDTD/magnetostatic model

Research date: 2026-12-14. Template: C12N parameter set.
T/S tables already in the repo (Re, Le, Bl, Mms, Cms, Fs, Qms, SPL and impedance charts) were not re-researched. The few T/S values below are only those the repo lacks (Qes, Qts, Vas, Sd, Xmax) or that serve as consistency checks.

## Sources and conventions

- **[PP]** = Jensen product page: https://www.jensentone.com/vintage-alnico/p8r, /vintage-alnico/p10q, /vintage-alnico/p12r, /vintage-ceramic/c10r. The pages carry the "specification sheet" data. The spec-sheet PDFs (for example https://cdn.shopify.com/s/files/1/0543/2003/8061/files/Specification_Sheet_-_P12R___Jensen_Loudspeakers.pdf) are only browser prints of these pages and hold no extra data.
- **[DD]** = Jensen dimensional drawing, SVG, all dimensions in mm: https://www.jensentone.com/sites/jensentone.com/files/media_dimensional_drawing/{p8r,p10q,p12r,c10r}_drawing.svg. I read the dimension text labels from the SVG source. I assigned each label to its feature from its position in the drawing, then checked: flange-to-plate + motor height = overall depth holds exactly for all four drivers.
  - The same method on `c12n_drawing.svg` gives 307 / 277 / 91 / 30 / 8 / Ø134 / 121. These match the C12N template, so the labels map as follows:
    - "flange-to-plate": front of the frame flange to the rear mounting face of the frame, where the motor starts.
    - "motor height": from that face to the back of the magnet. It includes the top plate.
- **[DD-scaled]** = a dimension I measured off the drawing at drawing scale, calibrated on the labelled overall diameter. Uncertainty about ±2 mm.
- **[RK]** = aftermarket recone parts from reconingspeakers.com. These are close to the original part but not identical. Treat them as published secondary data:
  - P12R replacement cone: https://reconingspeakers.com/products-page/cone-12-od-3-0-deep-1-0-vc-all-paper-smooth
  - Jensen 10" ribbed cone (1" VC), listed as used in many Jensen/Fender/Oxford/CTS 10" speakers: https://reconingspeakers.com/products-page/10-cone-w45105-2-10″-od-1-0″-vc-od-2-225″-deep/
  - Jensen C12R kit: https://reconingspeakers.com/product/jensen-c12r-c7746-diy-aftermarket-recone-kit/
  - Jensen P12PS kit: https://reconingspeakers.com/products-page/jensen-p12ps-c6632-12-aftermarket-recone-kit/
- **EST** = my estimate; the reasoning is given in the row.
- **Sd convention.** Jensen's Sd values are nominal circle areas: 490.9 = π·12.5², 330.1 = π·10.25², 213.8 = π·8.25² cm². They are not measured Klippel areas. The effective radius is 125 / 102.5 / 82.5 mm.
- **Cone-rim estimates.** C12N reference: rs = 138 ≈ cutout/2, and r_cone = 122 ≈ Sd radius − 3 mm. I used the same ratios for the other drivers.
- **Cone-depth estimates.** These anchor on the [RK] cone depths:
  - P12R: 82.6 (flange-to-plate) − 76.2 (RK depth) = 6.4 mm offset.
  - 10": 65.5 − 56.5 = 9.0 mm offset.

## Jensen P8R (4 Ω version)

| Parameter | Value | Source / estimate |
|---|---|---|
| Overall outer diameter | 207.0 mm | [DD] |
| Cutout (baffle hole) diameter | 178.5 mm | [DD] |
| Mounting holes | 4 slots Ø8×5 at 90°, on Ø197.0 | [DD] |
| Front gasket | 1.0 mm | [DD] (left-side dim at the flange) |
| Flange thickness / rim step | 5.0 mm | [DD] |
| Flange-to-plate distance | 49.0 mm | [DD] |
| Motor height (behind frame, incl. top plate) | 49.5 mm | [DD] |
| Overall depth (mounting depth) | 98.5 mm (= 49.0 + 49.5) | [DD] |
| Voice-coil diameter | 25 mm, so r_neck = 12.5 mm | [PP] |
| VC winding height | 4 mm (underhung) | [PP] "voice coil winding depth" |
| Magnetic gap height (top-plate thickness) | 6 mm | [PP] "magnetic gap depth"; [DD] shows 6.0 at the plate |
| Xmax | ±1 mm | [PP]. Consistent with (6−4)/2 = 1 |
| VC winding / former | Copper / Epotex | [PP] |
| Gap flux density | 0.96 T | [PP] |
| Magnet type / mass | Alnico (grade not stated, presumably Alnico 5), 200 g | [PP] |
| Motor outline | ≈70 × 70 mm rectangular block behind the frame, 49.5 deep | [DD-scaled]. Interpreted as a vintage-style U-yoke (strap) around a centre alnico slug. Same motor as the P12R. Verify on hardware |
| Alnico slug diameter × length | ≈30 × 38 mm | EST. 200 g / 7.3 g/cm³ = 27.4 cm³, in 49.5 − 6 (plate) − ~5 (yoke strap) ≈ 38.5 mm of length |
| Sd | 213.8 cm² (effective r = 82.5 mm) | [PP] |
| Surround | Integrated paper edge (part of the cone blank), treated | [PP]. Profile not published |
| Surround outer radius rs | ≈89 mm | EST: cutout/2 (C12N rule) |
| Cone rim radius r_cone | ≈79.5 mm, so surround width ≈9.5 mm | EST: Sd radius − 3 mm (C12N rule) |
| Cone depth (neck to rim plane) | ≈41 mm (±4) | EST: flange-to-plate 49.0 − ~7.5 mm (mean offset from the RK anchors). Not published |
| Cone apex half-angle | ≈58° | EST: atan((79.5 − 12.5)/41) |
| Cone material | Paper | [PP]. Thickness and mass not published |
| Dust cap | Solid paper dome, Ø ≈45 mm | Material [PP]. Diameter EST from the 1" VC Jensen kits ([RK] P12PS 1.8", C12R 2.15") |
| Qes (4 Ω) | ≈1.63 to 1.71 | EST. 2πFs·Mms·Re/Bl² = 1.63; from Qms/Qts: 1.71. Jensen's single listed Qes of 3.09 belongs to the 8 Ω version (checked: 8 Ω data give 3.09) |
| Qts (4 Ω) | 1.43 | [PP] |
| Vas (4 Ω) | 10.5 L | [PP] |
| Power | 25 W rated / 50 W musical | [PP] |
| Sensitivity | 94.1 dB (1 W/1 m, 4 Ω) | [PP] |
| Overall weight | 1.2 kg | [PP] |

## Jensen P10Q (8 Ω)

| Parameter | Value | Source / estimate |
|---|---|---|
| Overall outer diameter | 259.0 mm | [DD] |
| Cutout diameter | 231.0 mm | [DD] |
| Mounting holes | 8 slots 8.4×6.5, on Ø245.0 | [DD] |
| Front gasket | 2.5 mm | [DD] |
| Flange thickness / rim step | 4.5 mm | [DD] |
| Flange-to-plate distance | 65.5 mm | [DD]. Same frame as the C10R |
| Motor height (incl. top plate) | 55.0 mm | [DD] |
| Overall depth (mounting depth) | 120.5 mm | [DD] |
| Voice-coil diameter | 32 mm, so r_neck = 16 mm | [PP] |
| VC winding height | 8 mm (overhung) | [PP] |
| Magnetic gap height (top plate) | 6 mm | [PP]; [DD] 6.0 |
| Xmax | ±1 mm | [PP]. Consistent with (8−6)/2 |
| VC winding / former | Copper / Nomex | [PP] |
| Gap flux density | 1.05 T | [PP] |
| Magnet type / mass | Alnico, 300 g | [PP] |
| Motor outline | ≈72 mm wide (side view) × 55 deep. Rear view ≈72 × 81 mm rectangle | [DD-scaled]. U-yoke + slug interpretation, as for the P8R |
| Alnico slug diameter × length | ≈35 × 43 mm | EST. 300 g / 7.3 = 41 cm³, in 55 − 6 − ~5 ≈ 44 mm of length |
| Sd | 330.1 cm² (effective r = 102.5 mm) | [PP] |
| Surround | Integrated paper edge, untreated ("surround treatment: No") | [PP] |
| Surround outer radius rs | ≈115 mm | EST: cutout/2 |
| Cone rim radius r_cone | ≈99.5 mm, so surround width ≈15.5 mm | EST: Sd radius − 3 |
| Cone depth | ≈56 mm (±4) | EST: [RK] 10" Jensen-type ribbed cone is 2.225" = 56.5 mm deep; that part is for a 1" VC, the P10Q has 1.25". 65.5 − 9 = 56.5 |
| Cone apex half-angle | ≈56° | EST: atan((99.5 − 16)/56) |
| Cone material | Paper | [PP] |
| Dust cap | Solid paper dome, Ø ≈55 to 60 mm | Material [PP]; diameter EST (scaled up for the 1.25" VC) |
| Qes (8 Ω) | 1.68 | EST/derived. Qms·Qts/(Qms − Qts) = 1.683 and 2πFs·Mms·Re/Bl² = 1.682. The listed 2.42 is the 16 Ω value (checked) |
| Qts (8 Ω) | 1.44 | [PP] |
| Vas (8 Ω) | 24.4 L | [PP] |
| Power | 40 W rated / 80 W musical | [PP] |
| Sensitivity | 93.8 dB | [PP] |
| Overall weight | 1.6 kg | [PP] |

## Jensen P12R (8 Ω)

| Parameter | Value | Source / estimate |
|---|---|---|
| Overall outer diameter | 305.5 mm (drawing); 307 mm nominal (page) | [DD] / [PP] |
| Cutout diameter | 277.0 mm | [DD]. Same as the C12N |
| Mounting holes | 8 slots 9×6.5 at 45°, on Ø298.5 (C12N: Ø293.5) | [DD] |
| Front gasket | 2.5 mm | [DD] |
| Flange thickness / rim step | 4.0 mm | [DD] |
| Flange-to-plate distance | 82.6 mm | [DD] |
| Motor height (incl. top plate) | 49.5 mm | [DD] |
| Overall depth (mounting depth) | 132.1 mm | [DD] |
| Voice-coil diameter | 25 mm, so r_neck = 12.5 mm | [PP]. [RK] C12R coil ID is 1.015" (25.8 mm) |
| VC winding height | 8 mm (overhung) | [PP]. [RK] C12R coil wind width 0.312" (7.9 mm), 2 layers |
| Magnetic gap height (top plate) | 6 mm | [PP]; [DD] 6.0 |
| Xmax | ±1 mm (16 Ω: ±0.75) | [PP] |
| VC winding / former | Copper / Kapton | [PP] |
| Gap flux density | 0.96 T | [PP] |
| Magnet type / mass | Alnico, 200 g | [PP] |
| Motor outline | ≈70 × 70 mm block, 49.5 deep | [DD-scaled]. U-yoke + slug interpretation. Same as the P8R |
| Alnico slug diameter × length | ≈30 × 38 mm | EST (same as P8R) |
| Sd | 490.9 cm² (effective r = 125 mm) | [PP] |
| Surround | Integrated paper edge, untreated. The RK replacement is "all paper, smooth" | [PP]; [RK] |
| Surround outer radius rs | ≈138 mm | EST: same 277 mm cutout as the C12N |
| Cone rim radius r_cone | ≈122 mm, so surround width ≈16 mm | EST: same nominal Sd as the C12N |
| Cone depth | ≈76 mm (±3) | [RK] replacement cone: 12" OD, 3.0" deep, 1" VC opening. The depth is measured to the outer edge plane |
| Cone apex half-angle | ≈55° | EST: atan((122 − 12.5)/76) |
| Cone material | Paper, smooth (no ribs) | [PP]; [RK] |
| Dust cap | Solid paper dome, Ø ≈46 to 55 mm | Material [PP]. Diameter range from [RK] P12PS (1.8") and C12R (2.15") kits |
| Qes (8 Ω) | 2.50 | EST/derived. Qms·Qts/(Qms − Qts) = 2.50 and 2πFs·Mms·Re/Bl² = 2.51. The listed 2.67 is the 16 Ω value |
| Qts (8 Ω) | 2.1 | [PP] |
| Vas (8 Ω) | 54 L | [PP] |
| Power | 25 W rated / 50 W musical | [PP] |
| Sensitivity | 93.7 dB | [PP] |
| Overall weight | 1.5 kg | [PP] |

## Jensen C10R (8 Ω)

| Parameter | Value | Source / estimate |
|---|---|---|
| Overall outer diameter | 259.0 mm | [DD] |
| Cutout diameter | 231.0 mm | [DD] |
| Mounting holes | 8 slots 8.4×6.5, on Ø245.0 | [DD] |
| Front gasket | 2.5 mm | [DD] |
| Flange thickness / rim step | 4.5 mm | [DD] |
| Flange-to-plate distance | 65.5 mm | [DD] |
| Motor height (top plate + magnet + back plate) | 21.8 mm | [DD] |
| Overall depth (mounting depth) | 87.3 mm | [DD] |
| Magnet OD | 86.0 mm | [DD] |
| Top-plate thickness | 5.0 mm | [DD] |
| Magnetic gap height | 6 mm | [PP]. Conflicts with the 5.0 mm plate in [DD]; the gap may include a pole-piece overhang. Use 5 to 6 mm |
| Ferrite ring height | ≈12 mm | EST. 270 g / 4.9 g/cm³ = 55 cm³; with an assumed ID ≈40 mm the area is 45.5 cm², giving 12.1 mm. Check: 5 + 12 + ~5 back plate ≈ 21.8 |
| Back plate | ≈5 mm | EST (21.8 − 5 − 12) |
| Voice-coil diameter | 25 mm, so r_neck = 12.5 mm | [PP] |
| VC winding height | 8 mm (overhung) | [PP] |
| Xmax | ±0.8 mm | [PP] |
| VC winding / former | Copper / Kapton | [PP] |
| Gap flux density | 1.0 T | [PP] |
| Magnet type / mass | Ferrite (ceramic), 270 g | [PP] |
| Sd | 330.1 cm² (effective r = 102.5 mm) | [PP] |
| Surround | Integrated paper edge, with surround treatment | [PP] |
| Surround outer radius rs | ≈115 mm | EST: cutout/2 |
| Cone rim radius r_cone | ≈99.5 mm, so surround width ≈15.5 mm | EST |
| Cone depth | ≈56.5 mm (±3) | [RK] 10" Jensen-type ribbed cone, 1" VC: 2.225" deep. The geometry matches (1" VC, same 65.5 frame depth as the P10Q) |
| Cone apex half-angle | ≈57° | EST: atan((99.5 − 12.5)/56.5) |
| Cone material | Paper. The RK equivalent is ribbed | [PP]; [RK] |
| Dust cap | Solid paper dome, Ø ≈46 to 55 mm | EST (1" VC Jensen kits) |
| Qes | 1.76 | [PP]. Consistent: Qms·Qts/(Qms − Qts) = 1.757 |
| Qts | 1.47 | [PP] |
| Vas | 23.8 L | [PP] |
| Power | 25 W rated / 50 W musical | [PP] |
| Sensitivity | 93.6 dB | [PP] |
| Overall weight | 1.2 kg | [PP] |

## Cross-driver notes

- **Cone mass (not published).** A rough bound: Mms includes coil, former, spider and edge share, plus air load. For a 12" piston the radiation mass is about 6 g per side (8/3·ρ·a³ = 6.25 g at a = 125 mm). The P12R paper cone + dust cap is therefore probably about 10 to 14 g of its 25.2 g Mms. The P8R cone is probably about 4 to 5 g of its 9.3 g Mms. Treat both as calibration targets, not data.
- **Alnico grade.** Jensen states only "Alnico". The Italian-made reissues are generally described as Alnico 5 cast slugs. No primary source states the grade.
- **No independent measurements found.** I found no Klippel-type or caliper teardown data for these four reissue models (cone mass, paper thickness, apex angle).

## Open gaps

1. **Cone geometry.** No manufacturer data on the cone rim radius, surround width or surround profile (integrated paper edge: smooth vs. corrugated, number of ribs). All are estimated from the cutout, Sd and the C12N analogy.
2. **Cone depth.** For the P12R, C10R and P10Q it comes from aftermarket replacement cones. The P10Q value is inferred from a 1" VC cone, while the P10Q has a 1.25" coil. The P8R value is a pure estimate from frame depth.
3. **Dust cap diameters.** Not published for any of the four. The values are inferred from other Jensen recone kits.
4. **Alnico motor internals** (P8R, P10Q, P12R): slug diameter and length, yoke/strap thickness, pole-piece diameter and the alnico grade are not published. The drawing gives only the outer block (≈70×70×49.5 and ≈72×81×55 mm), and my U-yoke interpretation needs a photo or hardware check.
5. **C10R ferrite ring ID and back-plate thickness** are not published (estimated 40 mm and 5 mm). There is also a gap-height conflict: 6 mm on the page vs. a 5.0 mm plate in the drawing.
6. **Cone mass, paper thickness, density and apex angle.** No independent measurement found for any of the four drivers.
7. **Spider dimensions** are not published. Only the [RK] C12R cup spider is known: 2.626" OD, 1" VC.
