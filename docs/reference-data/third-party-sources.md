# Third-party source documents: why the files are not in the repo

The tube, transformer and loudspeaker models are fitted to manufacturer data sheets and
web pages. The repo keeps everything that was **derived** from them (digitized points,
axis calibration, fits, validation results, own plots) and, for every original document,
its URL, size and SHA-256. The original PDFs, page renders/crops and saved web pages are
not kept. Those documents are copyrighted by their publishers or by the
archives that scanned them; redistributing them with a public repo or a released plugin
is not covered by any licence we have. Values read off a chart are facts used for
measurement, so the derived data stays. The same rule applies to the Celestion
charts (`celestion-charts.md`).

## How to verify a source locally

Download the URL in a browser, keep the file outside git (or under the same file name in
its folder: `.gitignore` excludes these names) and compare its SHA-256 with the table.
Scripts that sample an image (`ge12ax7/sample-ge12ax7.py`) need the local copy and stop
with a pointer to this file when it is missing. Tests and the plugin build never need it.

## Source documents

| Local file name | Source URL | Bytes | SHA-256 |
|---|---|---:|---|
| `bassman-cabinet/p10q.html` | https://www.jensentone.com/vintage-alnico/p10q | 78185 | `88f84f1c1179ada1b0213072c6abd44260f1dd15b8943e65254d4b555eb7c458` |
| `bassman-cabinet/p10q-specification.html` | https://www.jensentone.com/specification-sheet/35 | 46340 | `d1d67f6a26e4810cb2f057b8ead45a8cca171a3603cf41c5c577a9cd77a5a556` |
| `bassman-transformer/1750K.pdf` | https://www.hammfg.com/files/parts/pdf/1750K.pdf | 276242 | `2336197d5a936ca3eb22a94481a1136c012600e42810c402352e4222202e84ae` |
| `bassman-supply/gz34-mullard.pdf` | https://frank.pocnet.net/sheets/129/g/GZ34_Mullard.pdf | 1212124 | `7a4fbc1e7658b9210eb97cb844de56a50119a0c93b4d3573e4fd25213fccc918` |
| `ge12ax7/ge-12ax7.pdf` | https://www.r-type.org/pdfs/12ax7.pdf | 298923 | `ae9eb5dd074f32684a711df996322553e4697a40083d04c5a77aabdbbc5c1f60` |
| `ge12ax7/ge12ax7-3.png` | render of page 3 of `ge-12ax7.pdf` | 173456 | `25c344184c7da228d7662ea6fbbb278b14d8cce427d12ca347923ea271b8f3e2` |
| `tungsol5881/tung-sol-5881-archive.pdf` | https://frank.pocnet.net/sheets/127/5/5881.pdf | 352929 | `b9fdc643bb11b52ccc2fae074f36eec73a0ce7f7e5ecc22d666ec170bfda7e3c` |
| `tungsol5881/archive-4.png` | render of page 4 of the 5881 PDF | 119901 | `6e3d432a8197ac7a6f866a83c5c7a161dfd534a656959f0d2f8c566a0235d267` |
| `tungsol5881/archive-6.png` | render of page 6 of the 5881 PDF | 105225 | `088901165b6aa260d9247df990f608add468517c0a544e4c2e2b331e9f9561da` |
| `tungsol5881/fixed-knee.png` | crop of the 5881 PDF plate curves | 160198 | `2c69eb01691c2f8852cf4067be9232eb3a06978c9d58a36cfc870dd55513ca31` |
| `tungsol5881/ul-knee.png` | crop of the 5881 PDF plate curves | 163171 | `45efab1a16a42d108d91729654c5e3581885fd010c05cc1af2e3641b792bbc9d` |
| `tungsol5881/capacitance/tung-sol-6l6-6l6g.pdf` | https://archives.doctsf.com/documents/afficher_document.php?num_doc=85528&num_fic=1 | 311542 | `4eaea173b8718b3c7eea60f9d116cbdc5083d72fc5a17b71719380a15e4eec49` |
| `tungsol5881/capacitance/page1.png` | render of page 1 of `tung-sol-6l6-6l6g.pdf` | 162030 | `40872f5b7ad4cc14dace4cf4853b16317733017b64e2540c670ed002fe0b47a3` |
| `tungsol5881/capacitance/tung-sol-capacitance-definitions-page19.pdf` | page 19 of https://w140.com/tekwiki/images/8/85/Technical_Data_of_Tung-Sol_Electron_Tubes_%281948%29.pdf | 30418 | `e0154fc2ffa8290768a35dbfaecb70be7b44fbeb61651667e03dfccdbc14344e` |
| `tungsol5881/capacitance/manual-symbols-19.png` | render of that page 19 | 122512 | `83155af1f84e4a58160d688a816873b36d3f7c698f1119969a9f021c57afa2b8` |
| `tweed-1x8-cabinet/p8r.html` | https://www.jensentone.com/vintage-alnico/p8r | 79143 | `d61fc9ddef4dbfcdb76a97dbafbaeba4dc9c2b18f9539211c7aff0ede48cdfcf` |
| `tweed-1x8-cabinet/p8r-chart.html` | https://www.jensentone.com/frequency-response-chart/44/0 | 52152 | `8083125835136342ae6a4c9d1a3cb3c7751120dcb16bc0aae97f782ff7c6c75d` |
| `tweed-1x8/5f1-schematic.png` | https://robrobinette.com/images/Guitar/HowAmpsWork/5F1_Schematic_Fender.png (factory drawing "Model 5F1") | 203078 | `4834837e1d051e6cfefcc9cbe728168c6f8c2292a994987db1abb7fd9653ce6b` |
| `tweed-1x8/1750C.pdf` | https://www.hammfg.com/files/parts/pdf/1750C.pdf | 832793 | `0b746ca926ba47aa5b82a00faa2bf93660784341757e5d95ce85e77009fa990c` |
| `class-a15/oa31.jpg` (JMI OA/031, 29-4-60) | https://www.voxac30.org.uk/images/schematics/closeups/oa31.jpg | 11287130 | `9669bbe172ca2c9d3ce9fc907cee2bc453bee817b3d13050c94eab623db1763c` |
| `blackface-1x10-cabinet/c10r.html` | https://www.jensentone.com/vintage-ceramic/c10r | 68267 | `94157ec2cd1b8c30f8ae45314b150bf2a63c218417039151f77f9d9d7d73e347` |
| `blackface-1x10-cabinet/c10r-chart.html` | https://www.jensentone.com/frequency-response-chart/14/0 | 40293 | `bb866fa2c16b4d34e4c943dbb870aa694f44854f2bf2c196b546f1e3e6234db0` |
| `tweed-5e3/5e3-schematic-annotated.gif` | https://robrobinette.com/images/Guitar/5E3P_Build/5E3_Schematic_Annotated.gif (factory 5E3 drawing, annotated) | 184985 | `67e56603b7ce3293721fa60c99aadf717b0505e7be4b0f749f86e57d9a1e7f79` |
| `blackface-1x10/aa1164-schematic-annotated.png` | https://robrobinette.com/images/Guitar/AA1164/AA1164_Princeton_Reverb_Annotated_Schematic.png (factory AA1164 drawing, annotated; not stored in the repository) | 922070 | `989951beb50022ba7e75be2227937752e5d81e1d71b819c645b2966794c53099` |
| `tweed-5e3/1750E.pdf` | https://www.hammfg.com/files/parts/pdf/1750E.pdf | 791752 | `d692e5f0e98224fa3c82c93e35f72c131996ef26d0ac980ad356a2a194e03512` |
| `blackface-2x12/ab763-2x12-schematic.jpg` | https://robrobinette.com/images/Guitar/Deluxe_Models/AB763_Twin_Reverb_Schematic.jpg (factory AB763 2x12 drawing, annotated; not stored in the repository) | 320874 | `43df0a8504af80db03092a1b160d7d5849f81f536b62c40da8223122f45ca4bd` |
| `blackface-2x12/1750W.pdf` | https://www.hammfg.com/files/parts/pdf/1750W.pdf (not stored) | 331850 | `1acd7a09a32fbe4c74c2c8d4eef9f5948fed4b91448fea37b71cf41499926fd4` |
| `solid-state-25/sidekick-25-reverb-schematic.pdf` (drawing "SCHEMATIC-SIDEKICK-25-REVERB", JUN 1985; inside `Sidekick Series amp.zip`) | https://music-electronics-forum.com/attachment.php?attachmentid=50314 (not stored) | 146913 | `2afe056c68961644406851877df47173a88604a167c856f24c12538080efc328` |
| `solid-state-25/sidekick-series-amp.zip` | https://music-electronics-forum.com/attachment.php?attachmentid=50314 (not stored) | 1422548 | `5d4462a9e2d909f2141c239f72daec53c787b3ffc708b956954b3f18c9fe7be4` |
| `solid-state-25/sidekick-15-25r-35r-65r.pdf` (parts list June 1985, dealer letter 12 Jul 1985) | https://music-electronics-forum.com/attachment.php?attachmentid=5377 (not stored) | 1648947 | `e712e62c554072f250e8871966d817c1671e6de20fa8068e770a6003474282aa` |
| `blackface-2x12/290FX.pdf` | https://www.hammfg.com/files/parts/pdf/290FX.pdf (not stored) | 340731 | `387abdaba72c440ac648d55c3aff1400cdbfa2ffc22dd135c0b63c28936f4050` |
| `blackface-2x12/194B.pdf` | https://www.hammfg.com/files/parts/pdf/194B.pdf (not stored) | 185238 | `a070b0b255a44e8d2603439efbe64b79923ccb174795b6cd3a04e169a38d47a3` |
| `6l6gc-sylvania/data.json` | https://www.qsl.net/wd4nka/TOOLS/Manual/6l6gc.html (Sylvania 1959 rows transcribed; page not stored) | - | - |
| `ef86-philips/EF86.pdf` | https://frank.pocnet.net/sheets/030/e/EF86.pdf | 325248 | `592ad4ce9298e12412813114dc69aae1aff768c1a907ca38b310ed3afd07c705` |
| `ez81-philips/EZ81.pdf` | https://frank.pocnet.net/sheets/030/e/EZ81.pdf | 652247 | `5bbb887c98ea58ecc2e8f5c77256d10d606456438bd01209b6b59454d4112711` |
| `brit-el34/1959u.gif` (Unicord 70-6-11, July 70) | https://www.drtube.com/schematics/marshall/1959u.gif | 83690 | `a38f7e6fe68e87ff7f1f5c043cd9aa301a6afb106dc6de3e835992f95b57964b` |
| `brit-el34/1987u.gif` (Unicord 70-19-11, July 70) | https://www.drtube.com/schematics/marshall/1987u.gif | 76363 | `b31b70c9e9e572d312bb696102ee83c139c6cca76d6b7ebfe85ffa13d5a7444a` |
| `brit-kt66-head/jtm45tr.gif` (JTM 45 / trem amps 1961, 1962, 1987/T) | https://www.drtube.com/schematics/marshall/jtm45tr.gif | 74192 | `c27eff2376373c6d3dfb98de0ce6b3212f4b5c5f67928b73e19c8a5bdf9d322f` |
| `kt66-gec/KT66_GEC.pdf` (GEC KT66 issue 4, April 1963) | https://frank.pocnet.net/sheets/084/k/KT66_GEC.pdf | 6406803 | `1b2f2ca8433aee5cfc6bcdcfebfa0bdb4f35cfa50fa528f742ca295032e6ebee` |
| `orange-dist/dual-opamp-drawing.png` | https://thermionic-studios.com/wiki/images/5/50/Boss_DS-1Schematic2.png (netlist of the Orange Dist 1) | 536689 | `3ca9f56ba901d6b924a24070bf9f90c12cf8045ff64342f0a7eec513b7b73c2f` |
| `brit-fuzz-mk2/mkIIschematic.gif` | https://fuzzcentral.ssguitar.com/mkII/mkIIschematic.gif (netlist of the Brit Fuzz MkII) | 6569 | `bebe0ab7753a9040dadb0da208285b6147e58e1e260d48cd8ec79c438b46839f` |
| `sustain-fuzz/big-muff-pi-v3-circuit-stages.png` | https://electrosmash.com/posts/big-muff-pi-analysis/images/big-muff-pi-v3-circuit-stages.png (netlist of the Sustain Fuzz '77) | 234373 | `8b01ada743fada0e1e585433b63ab8430c802081fd5458d64682a7833baab053` |
| `sustain-fuzz/KR_1973_V2_Big_Muff_FS36999_schem.jpg` | https://www.bigmuffpage.com/images/schematics/KR_1973_V2_Big_Muff_FS36999_schem.jpg (values of the Sustain Fuzz '73) | 104727 | `b0c01980a80ddd506f0da28222a5566d3c5010a9fdf697aea03ca926468cbea9` |
| `brit-blues-od/ggg_mbb_orig_sc.pdf` | https://generalguitargadgets.com/pdf/ggg_mbb_orig_sc.pdf (reference drawing of the Brit Blues OD) | 240461 | `6c1a1c02abc9061bf24228f45bc52c31926123af92cb6fd5621c5e9bc6238109` |
| `brit-blues-od/EMS_kit_Marshall_Blues_Breaker.pdf` | https://www.mikrocontroller.net/attachment/267490/EMS_kit_Marshall_Blues_Breaker.pdf (cross-check, first-run values) | 2704209 | `ee2f95066a7e118167c72a61a2cdb1d5d10e4082c2a668b98f129771fae62c9d` |
| `green-od9/09_336_02_Ibanez_Tube_Screamer_TS9_Schematic.png` | https://kanengomibako.github.io/pages/img/09_336_02_Ibanez_Tube_Screamer_TS9_Schematic.png (reference drawing of the Green OD 9) | 268212 | `9d4e207aa57453096fd4116c82d765507d86e02bf39dcc4a5c5d2f57b155b456` |
| `green-od9/ggg_its8_sc.pdf` | https://generalguitargadgets.com/pdf/ggg_its8_sc.pdf (cross-check, TS808 replica) | 85776 | `db30f4e3473782acdfead628243f1de33e3d67946805462d482ab4d9c96d6636` |
| `brit-drive/Marshall+Drive+Master.png` | https://blogger.googleusercontent.com/img/b/R29vZ2xl/AVvXsEi-YfQFgwdIdb3sjbN5tPB8DAo8TCSuCG3Ex_viVGIykGVKGksoilKGYn5XXkJaqLXKeIRxiQ8EhE7DE7D8-Upwn2uUFRmHaP3wv7Bv8lCdndodPryexbNglW7DkHiTQGLejURl3ziIWY0/s1600/Marshall+Drive+Master.png (reference layout of the Brit Drive) | 75456 | `0c2c204cb7592c02fafd59b784dc07ed41c812eca4332e220a02b28a94fc3fe1` |
| `brit-drive/handmakers-drive-master.png` | https://imgv2-1-f.scribdassets.com/img/document/680600633/original/116431d799/1?v=1 (cross-check, Handmakers Brasil 2009) | 199581 | `f67b28e4c44a1e5d7d891e4bc5e1dce9c9bdf4d4c76dfae1715da486e57a663c` |
| `brit-drive/marshall-guvnor-schematic-parts.png` | https://electrosmash.com/posts/marshall-guvnor-analysis/images/marshall-guvnor-schematic-parts.png (cross-check, same circuit with effects loop) | 673014 | `37aa3c836d7a0ea8da77ba0ed4a01cb510e134ccecd7e4e91cf9607e7f2cdf61` |
| `round-fuzz/fuzzfacepnpschematic.gif` | https://fuzzcentral.ssguitar.com/fuzzface/fuzzfacepnpschematic.gif (reference drawing of the Round Fuzz GE) | 5130 | `d50bb72791cd949f71e317170f9179671320368310a2a15df6769cb23d78f6ef` |
| `round-fuzz/fuzzfacenpnschematic.gif` | https://fuzzcentral.ssguitar.com/fuzzface/fuzzfacenpnschematic.gif (reference drawing of the Round Fuzz SI) | 5358 | `57e73e15c047075eef0570e254b507f47b7a62bc5237efd1a0b278992c9de660` |
| `orange-phase/ggg_p90_sc.pdf` | https://generalguitargadgets.com/pdf/ggg_p90_sc.pdf (netlist and values of the Orange Phase) | 181005 | `40053df3549d07a0ba7bfa09aef80f78752b044af4f0175390878d9c8efbd447` |
| `blue-chorus/BossCE-2.gif` | https://generalguitargadgets.com/wp-content/uploads/BossCE-2.gif (factory schematic, netlist and values of the Blue Chorus) | 262953 | `bb8f1825f8413de811ce07552c55d326b181b00bea49a49e7db27df351e3b648` |
| `blue-chorus/boss-ce-2-schematic-parts.png` | https://www.electrosmash.com/posts/boss-ce2-analysis/images/boss-ce-2-schematic-parts.png (cross-check, redrawn with part list) | 337526 | `bef65b3667ab00b37e0b9d48df34506416371e67a38c4a6515b611c7cbdabac3` |
| `analog-echo/BossDM-2v1.gif` | https://generalguitargadgets.com/wp-content/uploads/BossDM-2v1.gif (factory schematic with MN3005, netlist and values of the Analog Echo) | 239152 | `daa47ef169edb095eac990a6f784925dafe85de9c1e3c4fc88b037d467933852` |
| `analog-echo/BossDM-2v2.gif` | https://generalguitargadgets.com/wp-content/uploads/BossDM-2v2.gif (cross-check, later version with MN3205) | 316823 | `f85a172d7879cdc3ccadc9ad2df4dc9d9a28f5bc4f34c0192bac3fd7c96d8881` |
| `red-comp/mxr-dyna-comp-schematic-parts.png` | https://www.electrosmash.com/posts/mxr-dyna-comp-analysis/images/mxr-dyna-comp-schematic-parts.png (netlist and values of the Red Comp) | 786918 | `4cc6a9f7d5c13b4ee0db727f8ef7b41be1606a90196020092b6174695d97a696` |
| `red-comp/ggg_dnr_dc_sc-1.png` | https://generalguitargadgets.com/wp-content/uploads/ggcp/mxr-dynacomp/ggg_dnr_dc_sc-1.png (cross-check of the netlist) | 116102 | `e16ad0c26ed0346dc48c36de78dc44e958c1a5f8466fab1c1d2ffaebce69f5ff` |
| `red-comp/ggg_dnr_dc_bom.pdf` | https://generalguitargadgets.com/pdf/ggg_dnr_dc_bom.pdf (pot tapers) | 140024 | `ceb7a26691279f30afbd6828d96127f14099d202e0a485edb8832bd67c3f88b8` |
| `photo-vibe/univibeschm.pdf` | https://generalguitargadgets.com/pdf/univibeschm.pdf (netlist, values and voltages of the Photo Vibe) | 1272010 | `e4921d9dd72b31d32f450f302cb4c8f05ef9c904ac6590aba737900bec2fa79b` |
| `photo-vibe/univibeupdate.pdf` | https://generalguitargadgets.com/pdf/univibeupdate.pdf (part list and notes) | 139469 | `ad36aa1ed981bd5395a12cdea457a9e712d0c749deb1a6a1e81a8583640c1d86` |

The photocell and splitter measurements of the Photo Vibe come from table 1 of DAFx 2019 paper 31
(https://ccrma.stanford.edu/~champ/files/DAFx2019_paper_31.pdf), read online without a local copy.

The manifests (`bassman-cabinet/manifest.json`, `bassman-supply/manifest.json`,
`tungsol5881/manifest.json`) and `source.json` files carry the same hashes and identify the
exact document each fit was made from.

`bassman-cabinet/p10q-source-response.png` is an own plot of the digitized data, not a copy
of a manufacturer graphic.
