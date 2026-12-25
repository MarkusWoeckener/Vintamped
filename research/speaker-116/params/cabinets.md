# Vintage cabinet geometry for FDTD (rigid walls, cone in baffle cutout, anechoic)

Research date 2026-12-14. Template already modelled: Fender Deluxe Reverb AB763 (see brief).

## Conventions and legend

- **Coordinates:** x = horizontal offset of the speaker centre from the cabinet centre line, seen **from the front** (+x = player's right when facing the amp). y = height of the speaker centre above the **outer bottom** of the cabinet. All lengths are outer dimensions unless marked "inner".
- **[P]** = published spec (manufacturer, reissue maker or repro maker data sheet), with URL.
- **[M]** = measured on an original or a plan drawn from one (forum, collector site), with URL.
- **[E]** = estimate, with reasoning. Treat every [E] as a free parameter for a sensitivity sweep.
- Speaker mounting: unless noted, all ten cabinets are **rear-loaded**: the speaker is bolted to the back of the baffle, and the cone radiates through the cutout. Cutout diameters are therefore smaller than the frame: about 9.0-9.25 in (229-235 mm) for 10 in speakers, about 10.75-11 in (273-280 mm) for 12 in speakers, and about 7 in (178 mm) for 8 in speakers [E, typical repro practice; the Marshall plan gives 11 in for 12 in speakers, see section 9].
- Grille cloth is acoustically almost transparent; model it as absent, or as a thin resistive sheet. Tweed and vintage Marshall grilles are held 1/4-1/2 in (6-13 mm) in front of the baffle by a frame or strips.

### General construction facts (all Fender tweed and blackface cabinets)

- **Shell:** 3/4 in (19 mm) finger-jointed solid pine. [P] Guitar Cabinets Direct repro listing ("3/4 in solid pine ... 1/4 in finger joints"); TTC Twin repro: pine 18 mm, https://tubetown.net/ttstore/en/ttc-combo-twin-reverb-blackface.html
- **Tweed narrow-panel baffle:** thin (about 3/8 in, 10 mm) ply or pine. It "floats": it is screwed to the top and bottom fascia rails with two screws each and is not fixed at the sides. The front is slanted: the top of the baffle sits further back than the bottom. [M] https://music-electronics-forum.com/forum/amplification/guitar-amps/build-your-amp/cabinetry/1742-tweed-cabinet-baffle (a Deluxe build: front depth 9.5 in at the base, 8.5 in at the top). The 5E3 plans call for a 3/8 in baffle and 3/8 in fascia (second-hand report): https://music-electronics-forum.com/forum/amplification/guitar-amps/build-your-amp/tweed-builders/25135-5e3-cab-speaker-clearance. For a 5F4 Super: "front sloped 3.5°" [M] https://music-electronics-forum.com/forum/amplification/guitar-amps/build-your-amp/cabinetry/11218-5f4-super-baffle-layout?p=169011
- **Blackface baffle:** about 1/2 in ply, built up with strips on the outside to hold the grille off the baffle. Particle board of about 5/8 in became common from the late blackface and silverface years. The baffle is screwed to cleats (about 1 x 3/4 in) glued along the sides. It is not floating and has no dado. [M] https://ampgarage.com/forum/viewtopic.php?p=380400 and https://be.steelguitarforum.com/viewtopic.php?p=3173186
- **Chassis:** top-mounted. It hangs upside-down from the cabinet top on straps, with the control panel at the rear top.

---

## 1. Fender Bassman 5F6-A (1958-60 narrow-panel tweed, 4x10 Jensen P10Q, open back)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 23 x 22.5 x 10.5 in = 584 x 572 x 267 mm | [P] Mojotone Fender Field Guide https://mojotone.com/blogs/fender-field-guide/fender-narrow-panel-tweed-bassman ; the same figures are given for an original on the MEF forum https://music-electronics-forum.com/forum/amplification/guitar-amps/build-your-amp/cabinetry/13663-bassman-5f6a-dimensions . Repros list H 597 x W 575 x D 267 mm (https://www.tubeampdoctor.com/en/detail/index/sArticle/745), so W and H differ by about 1 cm between sources. |
| Shell | solid pine, finger-jointed, 19 mm | [P] repro data (tubeampdoctor, above); thickness [E] from the Fender standard |
| Baffle | floating, 4x10, about 10 mm (3/8 in) ply, fixed only to the top and bottom fascia rails | "floating baffle" [P] tubeampdoctor; thickness [E] from the 5E3 plans and general tweed practice (see General). Originals were often modified later (ports drilled, braces added) [P, listing notes]. |
| Baffle tilt / set-back | slanted front, about 3.5-4.5°, top set back about 1 in (25 mm) more than the bottom | [E] from 3.5° on the 5F4 Super (MEF 11218) and the Deluxe at 9.5 in to 8.5 in (MEF 1742). Bottom-of-baffle set-back from the front edge about 0.5 in (13 mm) [E]. |
| Speakers | 4x10 in, square 2x2 grid, rear-loaded | [P] field guide |
| Speaker centres (x, y) | (±143 mm, 148 mm) and (±143 mm, 400 mm) | [E] the opening between the bottom rail and the chassis area is about 19.5 x 17 in. A 2x2 grid of 10 in frames with about 0.75 in gaps gives a horizontal pitch of about 11.25 in (286 mm) and a vertical pitch of about 10 in (254 mm). The grid sits low because the chassis occupies the top 7 in. |
| Cutout diameter | about 9.0 in (229 mm) | [E] typical 10 in cutout |
| Back panels | 2 panels (upper and lower), open middle. Upper about 7.5 in (190 mm), lower about 5 in (127 mm), 1/4 in (6 mm) ply | "two-part open" [P] tubeampdoctor; the upper panel is separate and covers the chassis [M] forum note via https://www.amplifiedparts.com/node/40246/answer/14536 ; heights and thickness [E] (proportional to the Deluxe Reverb template; tweed back panels are thin ply) |
| Open back area | about 21.5 x 9.5 in, about 0.13 m² | [E] from the panel heights above (inner height 21 in minus 12.5 in of panels) |
| Chassis | 20 W x 7 H x 9 D in = 508 x 178 x 229 mm, top-mounted, upside-down, controls at top rear | [M] chassis size https://www.amplifiedparts.com/node/40246/answer/14536 ; chassis cut-out 445 mm [P] tubeampdoctor |
| Grille | oxblood with gold stripe, floated about 1/4 in in front of the baffle | [P] field guide; offset [E] |
| Ports / vents | none original | [P] listing notes that ported baffles are later modifications |

---

## 2. Fender Champ 5F1 (1958-64 narrow-panel tweed, 1x8 Jensen P8R)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | about 13.5 x 12.5 x 8 in = 343 x 318 x 203 mm | [P] Mojotone Field Guide gives "12 1/2 x 13 1/2 x 8" https://mojotone.com/blogs/fender-field-guide/fender-narrow-panel-tweed-champ . Fender '57 Custom Champ reissue: 13.5 H x 12.5 W x 7.8 D in (axis labels conflict). Retrofret, original 1956: H 12 x W 13.5 x D 7.5 in. Original 1959: 11.75 x 13.25 x 6.5 in (https://retrofret.com/products/fender-champ-5f1-tube-amplifier-1959-8054). Width and height assignment is uncertain; 13.5 in wide is the best guess. |
| Shell | solid pine, finger-jointed, about 5/8-3/4 in (16-19 mm) | [E] a smaller box, possibly thinner stock. Repros use 3/4 in. |
| Baffle | floating, about 1/4-3/8 in (6-10 mm) ply, slanted front as other tweeds | [E] a DIY repro uses 6 mm birch https://groupdiy.com/threads/tweed-style-cabinet-for-a-5f1-champ-guitar-amp.65016/ |
| Baffle tilt | about 4°, top set back about 0.6 in (15 mm) | [E] same tweed geometry, scaled |
| Speaker centre (x, y) | (0, about 125 mm) | [E] centred horizontally, in the lower part below the chassis (inner height about 11 in, chassis about 3 in) |
| Cutout diameter | about 7 in (178 mm) | [E] typical 8 in cutout; a DIY build cites an "8 inch speaker cutout" meaning the nominal speaker size |
| Back panels | 2 panels. Upper about 4 in (100 mm), lower about 2.5 in (64 mm), 1/4 in ply | [E] |
| Chassis | about 10 W x 2.5 H x 5.5 D in (254 x 64 x 140 mm) plus transformers. Top-mounted. | [E] from typical 5F1 chassis kits; verify |
| Grille | black/white/silver (late) or oxblood | [P] field guide |
| Ports | none | [E] |

---

## 3. Fender Deluxe 5E3 (1955-60 narrow-panel tweed, 1x12 Jensen P12R)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 20 x 16.5 x 9.5 in = 508 x 419 x 241 mm | Original 1955 example 20 W x 16.5 H x 9.5 D in [M, listing] (https://reverb.com/item/77324326-fender-deluxe-tweed-5e3-small-box-1955-tweed); field guide gives 16 x 20 x 9.5 in [P] https://mojotone.com/blogs/fender-field-guide/fender-narrow-panel-tweed-deluxe |
| Shell | 3/4 in pine, finger-jointed, 1/2 in edge radius | [P] repro; the edge radius is quoted from the original drawing at https://music-electronics-forum.com/forum/amplification/guitar-amps/build-your-amp/cabinetry/181-guitar-amp-cabinet-blueprints?p=151023 |
| Baffle | floating, 3/8 in (10 mm), on 3/8 in fascia rails at top and bottom (rails about 1.5 in tall) | [M, second-hand] Scott Cole 5E3 plans via MEF 25135 and 1742 |
| Baffle tilt / set-back | depth at the bottom of the baffle about 9.5 in, at the top about 8.5 in, so the top is set back 1 in. Over about 12 in of baffle height this is about 4.5°. | [M] MEF 1742 (Deluxe-type build) |
| Speaker centre (x, y) | (0, about 165 mm) | [E] centred horizontally; vertically in the opening below the chassis |
| Cutout diameter | about 10.75 in (273 mm) | [E] |
| Back panels | 2 panels. Upper about 4.5 in (115 mm) covering the chassis, lower about 3 in (76 mm), 1/4 in ply | [E] scaled from the Deluxe Reverb template; repros use 1/4 in Baltic birch |
| Chassis | cutout 12-1/8 in wide (308 mm). Chassis about 12 W x 2.5 H x 6.5 D in (305 x 64 x 165 mm), plus transformers and tubes hanging down about 3.5 in | width [P] Mojotone repro listing; 2.5 in depth [M] forum; footprint [E] |
| Grille | oxblood or brown, floated about 1/4 in | [P] field guide |
| Ports | none | |

---

## 4. Fender Princeton Reverb AA1164 (1964-67 blackface, 1x10 Jensen C10R)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 19-7/8 x 16 x 9.5 in = 505 x 406 x 241 mm | [P] Mojotone Field Guide https://mojotone.com/blogs/fender-field-guide/fender-blackface-princeton-reverb ; tubeampdoctor repro 505 x 406 x 241 mm https://www.tubeampdoctor.com/en/cabinet-for-blackface-princeton-reverb-style?c=54 |
| Shell | 3/4 in (19 mm) finger-jointed pine | [P] repro data |
| Baffle | about 1/2 in (12 mm) ply, screwed to side cleats (fixed, not floating), flat front, with 1/4 in strips holding the grille off | [M] blackface construction (General) |
| Baffle set-back | about 1/2 in (13 mm) behind the front edge | [E] same as the Deluxe Reverb template |
| Speaker centre (x, y) | (about -40 mm, about 160 mm). Offset like the Deluxe Reverb; mirror if needed. | [E] Mojotone notes that the original baffles have an offset cutout (seen from the rear, offset to the right; from the front, to the left), while reissues are centred: https://www.mojotone.com/Blackface-Princeton-Reverb-Style-Baffle-1x12_2 . Height scaled from the template's 0.17 m. |
| Cutout diameter | about 9.0 in (229 mm) | [E] |
| Back panels | 2 panels. Upper about 0.11 m, lower about 0.075 m, 12 mm thick, open middle | "two-part open" [P] tubeampdoctor; heights [E] from the template |
| Chassis | cutout 18-3/8 in (467 mm) wide, medium straps 4-5/8 in. Chassis box about 18 W x 2.5 H x 7.5 D in (457 x 64 x 190 mm). Reverb tank (about 9 in long) on the cabinet floor. | cutout [P] tubeampdoctor; straps [P] field guide; box [E] |
| Grille | black/silver | [P] |
| Ports | none | |

---

## 5. Fender Twin Reverb AB763 (1965-67 blackface, 2x12 Jensen C12N)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 26-1/8 x 20 x 10.5 in = 664 x 508 x 267 mm | [P] Mojotone Field Guide https://mojotone.com/blogs/fender-field-guide/fender-blackface-twin-reverb ; TTC repro 663 x 508 x 265 mm, inner width about 627 mm https://tubetown.net/ttstore/en/ttc-combo-twin-reverb-blackface.html |
| Shell | 3/4 in (18-19 mm) pine; side walls about 18 mm (from inner width 627 mm) | [P] TTC |
| Baffle | about 1/2 in ply (later particle board), screwed in, flat. The 1965 original had no glued-in baffle (removable). | [M] https://music-electronics-forum.com/forum/amplification/guitar-amps/vintage-amps/10831-twin-reverb-cabinet-question |
| Baffle set-back | about 13 mm | [E] |
| Speaker centres (x, y) | (±160 mm, about 200 mm) | [E] symmetric pair: 627 mm inner width with two about 12.25 in frames and about 1 in gaps. Centre height from the opening below the chassis zone (about 0.10 m). |
| Cutout diameter | about 10.75 in (273 mm) | [E] |
| Back panels | 2 panels. Upper about 0.16 m (covers the large chassis), lower about 0.10 m, 12 mm, open middle | [E] scaled from the template |
| Chassis | large straps 5-5/8 in. Chassis box about 23.5 W x 3 H x 9 D in (597 x 76 x 229 mm), plus PT/OT about 4 in tall. Reverb tank (about 17 in) on the floor. | straps [P] field guide; box [E] |
| Grille | black/silver | [P] |
| Ports | none | |

---

## 6. Marshall 1962 "Bluesbreaker" combo (1965-66, 2x12, Celestion Alnico G12 "Blue"/T530, open back)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | Conflicting. **Series II (Clapton-spec): 32 x 23 x 10.5 in = 813 x 584 x 267 mm.** Series I: 30 x 24 x 12 in. Modern reissue: 740 x 610 x 265 mm (1990 reissue: 29.1 x 23.6 x 9.25 in, about 30% smaller in volume). | [P/M] Premier Guitar article reprinted by Mercury Magnetics https://www.mercurymagnetics.com/premier-guitar-the-bluesbreaker-revisited/ ; reissue [P] https://www.scan.co.uk/products/marshall-1962-01-bluesbreaker-combo-amp . Recommend 32 x 23 x 10.5 for the Clapton era. |
| Shell | Series I: pine planks; Series II: 3/4 in (19 mm) birch/marine ply | [P] same article |
| Baffle | multi-ply birch, about 1/2-5/8 in (12-16 mm), fixed to cleats. Grille on a frame about 1/2 in in front. | wood [P] article; thickness and mounting [E] from Marshall cab practice (section 9 plan: 1/2 in BB ply plus a 1/2 in grille frame) |
| Baffle tilt | none (straight) | [E] |
| Speaker centres (x, y) | (±185 mm, about 250 mm) | [E] wide cabinet (inner about 775 mm). Speakers spaced about 14.5 in apart, centred below the top chassis zone (about 0.15 m). |
| Cutout diameter | about 11 in (279 mm) | [E] same as Marshall 4x12 plan |
| Back panels | 2 panels (upper covering the chassis, lower), open middle. Upper about 0.18 m, lower about 0.12 m, about 12 mm ply | "open backed" [P] https://en.wikipedia.org/wiki/Marshall_Bluesbreaker ; panel split and heights [E] |
| Chassis | aluminium chassis 2.5 in deep, transformers on top, head-type chassis mounted in the top of the cab facing rear. Box about 24 W x 2.5 H x 8 D in (610 x 64 x 203 mm), plus transformers about 3.5 in. | 2.5 in depth [P] article; footprint [E] (JTM45 head chassis) |
| Vents | Series I: two rectangular top vents with metal screens; Series II: one slot vent in the top | [P] article; size [E] about 10 x 1 in each |
| Grille | "Bluesbreaker" grey/white stripe | [P] |

---

## 7. Vox AC30/6 Top Boost "Twin" (1963-65, 2x12 Celestion Alnico Blue T530, open back)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 27.25 x 20.5 x 10.25 in = 692 x 521 x 260 mm (1963 original) | [M, dealer] https://retrofret.com/products/vox-ac-306-twin-tube-amplifier-1963-8254 ; repro cutting list 27 x 20 x 10 in https://music-electronics-forum.com/filedata/fetch?id=811062 |
| Shell | birch ply, finger-jointed. Top 3/4 in (19 mm); sides 1/2 in (13 mm) with a 1/4 in strip at the front (3/4 in at the front edge); bottom 1/2 in. From mid-1962 the front edge is 3/4 in all round. | [M] https://www.voxac30.org.uk/vox_ac30_cabinets.html |
| Baffle | 3/4 in (19 mm). Birch ply up to late 1963, then chipboard (Gla-Rev, 1964-65). Fixed (one strengthening cleat at the bottom and sides). | [M] voxac30.org.uk cabinets page |
| Baffle size (repro) | 25.4 x 18.4 x 0.75 in (645 x 468 x 19 mm) | [M, repro list] MEF 811062 |
| Baffle set-back | about 1/2 in behind the grille frame | [E] |
| Speaker centres (x, y) | (±170 mm, about 230 mm) | [E] about 13.4 in spacing on a 25.4 in baffle, centred vertically on the baffle |
| Cutout diameter | about 10.75-11 in (273-280 mm) | [E]; the 1960 TV-front 1x12 baffle had a 10-5/16 in cutout [M] https://www.voxac30.org.uk/vox_ac30_serial_number_4158.html |
| Back panels | 2 boards (upper, lower), 3/8 in (10 mm) ply, 6 screws each, open middle. Upper board blank 26-3/16 x 8 in (665 x 203 mm). Lower board (repro) 25.4 x 7 in (645 x 178 mm). | [M] voxac30.org.uk cabinets; lower [M, repro] MEF 811062 |
| Open back area | about 25.4 x 3.5 in, about 0.06 m² (fairly closed) | [E] from board heights in an about 18.5 in inner height; verify |
| Chassis | on a slider board, 5.5 in (140 mm) below the underside of the top. Mounting board (repro) 25.4 x 8.1 in. Amp chassis about 24 W x 2.5 H x 8 D in plus transformers and tubes standing up into the 5.5 in space. | slider position [M] voxac30.org.uk; mounting board [M, repro]; chassis box [E] |
| Vents | 3 slots in the top panel | [M] voxac30.org.uk; slot size [E] about 5 x 1 in each |
| Grille | brown diamond (fawn) / later black diamond, on a frame | [P] |

---

## 8. Vox AC15 (1960, 1x12 Celestion Alnico Blue T530)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 20.75 x 20.75 x 10.25-10.5 in = 527 x 527 x 260-267 mm | [P] MusicRadar Classic Gear https://www.musicradar.com/news/classic-gear-vox-ac15 ; listing of a 1960 two-tone amp: 20.75 x 20.75 x 10.5 in |
| Shell | birch ply, walls just under 1/2 in (about 12 mm). Thin-edge cabinets with a front surround. | [P] https://www.premierguitar.com/reviews/amps/vox-ac15 (reissue matched to vintage); 1960 AC30 TV front: walls 5/16 in, front surround 3/8 in [M] voxac30 #4158 |
| Baffle | 3/4 in (19 mm) birch ply, fixed. TV-front (1960) or split-front (late 1960 on). | [E] from the 1960 AC30 TV-front with the same cabinet style: 18.25 x 18.75 x 0.75 in baffle [M] https://www.voxac30.org.uk/vox_ac30_serial_number_4158.html |
| Speaker centre (x, y) | (0, about 240 mm) | [E] centred; the TV-front 1x12 sits low on the baffle (#4158 notes the cutout is placed 1.25 in from the baffle bottom) |
| Cutout diameter | 10-5/16 in (262 mm) | [M] AC30 TV-front #4158 (same speaker and era) |
| Back panels | 2-piece open wooden back (1960 changed from cardboard). Upper panel straight-edged on split-front cabinets, cut-away on TV-front. Heights about 0.20 m (upper) and 0.10 m (lower). | [P] MusicRadar; [M] https://www.voxac30.org.uk/vox_ac15_third_circuit.html ; heights [E] |
| Chassis | fixed to the upper backboard by 3 screws (TV-front), top-rear, controls facing up/rear. Box about 16.5 W x 2.5 H x 6 D in (419 x 64 x 152 mm). | mounting [M] voxac30 AC15 page; control panel cutout 16.5 x 2-5/8 in, 1.5 in from the back edge (AC30 TV-front #4158) [M]; box [E] |
| Vents | slot about 12-7/8 x 5/16 in in the baffle, 3.5 in from the baffle top | [M] AC30 TV-front #4158 (probably the same on AC15; verify) |
| Grille | diamond (TV-front) | [P] |

---

## 9. Marshall 1960A (angled) / 1960B (straight) 4x12, JCM800 era (closed back, Celestion G12T-75 or Vintage 30)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D (current spec) | 770 x 755 x 365 mm (30.3 x 29.7 x 14.4 in), 1960A and 1960B | [P] https://www.marshall.com/us/en/product/1960b-4x12-base-cabinet ; Thomann 770 x 754 x 366 mm https://www.thomann.co.uk/marshall_mr1960b.htm |
| Plan dimensions (1960A) | W 29.75 in (756 mm; "Marshall lists as 30 in"). H 29.25 in (743 mm). Bottom depth 14 in (356 mm; 365 mm with hardware). Top depth 10-11/16 in (271 mm, before roundover). Slant 11°. 1 in corner radius. | [M] slant-cab plan PDF https://www.ultimate-guitar.com/static/storage/forum/attachment/6/a/98307__1960a-slant-cab_rev1.pdf (text extracted with pdftotext). The plan also lists 14-7/8 in, probably the height of the slanted or straight section. 11° over (356-271) mm implies a slant height of about 17 in (432 mm), so the slant starts about 12-14 in (305-356 mm) above the bottom. Model: slant from y ≈ 0.36 m to the top. |
| Shell | 5/8 in (16 mm) Baltic birch, 11-ply (plan). Current production 15 mm birch ply. Front edge thickened with fir strips, 1-15/32 in total incl. vinyl. | [M] plan; [P] Sweetwater 1960A (15 mm birch, MDF back) |
| Baffle | **two-piece**, 1/2 in (12-13 mm) BB ply. Top baffle 28.25 x 13-5/8 in (718 x 346 mm, angled), bottom 28.25 x 14 in (718 x 356 mm, vertical). Cut 1/8 in per edge undersize; screwed to a front frame. A 1/2 in frame around the perimeter and across the centre floats the grille. Speakers rear-loaded. | [M] plan |
| Internal brace | 5/8 in ply strip, 2 in wide x about 26 in, joining the two baffle halves. Plus a 2 x 2 in back brace from it to the back panel (early versions had a rubber "tread"), which divides the back into 4 sub-panels. | [M] plan |
| Speaker cutouts | 11 in (279 mm) diameter | [M] plan |
| Speaker centres (x, y) | x = ±180 mm (about 7.1 in from the baffle side edges, about 14.1 in pitch). y_lower ≈ 0.20 m (centre of the bottom baffle). Upper pair at about 0.56 m measured along the slanted baffle centre, tilted 11°. | [E] the plan gives a centre "6.? in from edge" (digit illegible); 7 in is consistent with an 11 in cutout and a 28.25 in baffle. Marshall hole spacing is "very inconsistent" [M] plan. |
| Back panel | single closed panel 28-3/8 x 27-7/8 in (721 x 708 mm). Jack plate centred, 4 in from the bottom. | [M] plan |
| Internal volume | 1960B about 175 L gross: (0.770-0.032) x (0.755-0.032) x (0.365-0.012 front frame-0.013 baffle-0.012 back) ≈ 0.738 x 0.723 x 0.328. 1960A about 165 L gross (minus a wedge of about 0.5 x 0.085 m x 0.43 m x 0.738 m ≈ 13 L). Net of four drivers and the brace about 155-160 L. | [E] calculation from the outer dims; current Marshall data gives no volume |
| Ports | none (sealed; leakage only through the jack plate and the gaps around the panels) | [P] closed back |
| Grille | salt-and-pepper / black (JCM800 era), on the 1/2 in float frame | [P] |

**Note:** The stock JCM800-era 1960A/B speakers were G12T-75 (G12-65 in early 1980s cabinets). Vintage 30s came in the 1960AV/BV (from 1986 on).

---

## 10. Marshall 1960 4x12 mid/late 1960s "basketweave" (closed back, 25 W G12M Greenback)

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | about 30 x 29.5 x 14 in (762 x 749 x 356 mm). Angled version: top depth about 10.75 in (273 mm), slant about 11°. | [E] the slant plan in section 9 is modelled on vintage cabinets (it shows "skinny gold piping" and the early rubber-tread brace, both 1960s features). Production dimensions have hardly changed; verify against a measured original. |
| Shell | Baltic birch ply 5/8 in (16 mm), or 1/2 in on some years. Front edge thickened, finger-jointed or dovetailed corners. | [M] plan; Baltic birch [P] https://guitarplayer.com/gear/heres-why-the-mid-60s-marshall-4x12-speaker-cabinet-is-an-essential-part-of-the-rock-equation |
| Baffle | two-piece 1/2 in BB ply on the angled cab (one piece on the straight cab), 1/2 in grille float frame. Basketweave grille cloth. | [M] plan; one piece on the straight cab [E] |
| Brace | centre strip between the baffle halves. Back brace (2 x 2 in) with a rubber tread pressed on the back panel. | [M] plan ("in early cabinets...") |
| Speaker cutouts / centres | 11 in; centres as in section 9 | [M]/[E] as above |
| Back panel | single closed panel, about 1/2 in ply, screwed around the perimeter | [M] plan, thickness [E] |
| Internal volume | about 165-175 L gross (angled vs. straight) | [E] same geometry |
| Speakers | 4 x Celestion G12M 25 W (T1221), 16 ohm cab | [P] general; GuitarPlayer article (mid-60s G12M) |

---

## 11. Fender Sidekick Reverb 25 (1985-86 made in Japan, 1x10, open back) -> "SolidState1x10"

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 16 x 15.25 x 8.25 in = 406 x 387 x 210 mm | [M] seller tape-measure report in a TDPRI "Sidekick 25R cabinet dimensions" thread (supplied by the maintainer, 2026-12-21) |
| Shell | 15 mm particle board | [E] typical for 1980s Japanese Fender combos |
| Baffle | 12 mm, flat, at the front | [E] |
| Speaker centre (x, y) | (0, 158 mm): centred, middle of the baffle below the chassis | [E] |
| Cutout diameter | 229 mm | [E] same as the Princeton Reverb |
| Back | open, upper panel 0.10 m, lower 0.07 m, 12 mm | [E]; open back assumed (as the other 1980s Sidekick combos) |
| Chassis | top-mounted front panel, about 0.07 m high, 0.15 m deep across the inner width | [E] |
| Driver | Jensen C10R, 8 ohm | stand-in: the original is a Fender-labelled 10" 8 ohm driver of Japanese manufacture ("Sidekick Special Design"), no published data |
| Inner volume | about 25 l gross (376 x 357 x 186 mm) | from the above; not used (open back) |

---

## 12. Orange 4x12 of the early 1970s (closed back, 30 W G12H) -> "BritG12H4x12"

| Parameter | Value | Source / estimate |
|---|---|---|
| Outer W x H x D | 780 x 740 x 370 mm | [P] current PPC412, https://orangeamps.com/products/ppc412/; assumed equal to the 1970s cabinet |
| Shell, baffle, back | 18 mm birch ply | [P] shell of the PPC412; baffle and back [E] same |
| Speaker cutouts / centres | 279 mm; (+-180, 200) and (+-180, 540) mm | [E] as the other 4x12 cabinets |
| Back panel | single closed panel | [P] |
| Net volume | about 158 L | [E] inner size minus four drivers |
| Speakers | 4 x Celestion G12H 30 W (T1217), series-parallel | [P] an August 1972 cabinet with its original T1217 speakers, https://vintageandrare.com (listing 70449) |

---

## Open gaps (highest impact for the FDTD model first)

1. **Speaker centre coordinates** are estimated for all cabinets. Only the Marshall 4x12 plan gives a hint ("6.? in from edge"). Measured baffle drawings would fix them: the Scott Cole 5E3 plans, the DuelTone Champ plan (on AmpGarage, attachment only), and the dimensioned MEF drawings embedded as images (filedata 813064 is an AC30 repro drawing whose numbers are bitmaps).
2. **Back-panel heights** have published values only for the AC30 (upper 8 in, repro lower 7 in). All Fender, Bluesbreaker and AC15 panel heights are scaled from the Deluxe Reverb template. They control the open-back dipole cancellation strongly, so sweep ±30%.
3. **Tweed baffle tilt:** 3.5° is measured on a 5F4 Super and about 1 in set-back on a Deluxe-type build. No direct 5F6-A or 5F1 value was found.
4. **Bluesbreaker outer size conflict** (30 x 24 x 12 vs 32 x 23 x 10.5 in). The chosen Series II value needs confirmation from a measured 1965-66 original.
5. **Champ 5F1 W/H assignment** (12.5 vs 13.5 in) is inconsistent across sources.
6. **Marshall 1960A slant start height:** the plan's 14-7/8 in label is ambiguous. Its 11° and the 271 mm/356 mm depths imply a slant height of about 17 in. Check against a photo or a measurement.
7. **Chassis box sizes:** only the Bassman 5F6-A (20 x 7 x 9 in, including tubes and transformers) and the cut-out widths (Deluxe 12-1/8 in, Princeton Reverb 18-3/8 in, Bassman 445 mm) are sourced. The rest are estimated.
8. **Vent sizes** (AC30 top slots, Bluesbreaker top vents) were not found.
9. **AC15 1960 baffle and cutout** are taken from the AC30 TV-front #4158 (same era and style), not from an AC15 itself.
10. **Baffle thickness** for tweed cabinets (3/8 in, second-hand from the plans) and for blackface cabinets (1/2 in ply vs about 5/8 in particle board, era-dependent) has no primary measurement.
11. **Mid-60s 4x12 dimensions** are assumed equal to the slant plan. No measured 1966-68 original was found online; collector measurements would close this.
