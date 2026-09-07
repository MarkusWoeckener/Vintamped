# Issue 32: Authentische Materialien, Vorbild-Potiknöpfe und Skalierungen für Amps & Pedale

Status: claimed
Type: feature
Priority: high

## Problem
Aktuell wirken die Amp- und Pedal-Karten trotz Farbwechseln generisch:
1. **Materialien:** 
   - Tolex (Fender Levant/Rough Black, Marshall Elephant Grain, Tweed gewebter Lackstoff, Vox Diamond Grille / Burgundy Textured Vinyl) und Pedal-Gehäuse (Gussaluminium pulverlackiert vs. Hammerschlag vs. Stahlblech) sind nur glatte Farbverläufe.
2. **Potiknöpfe:**
   - Alle Drehregler verwenden denselben Look (dunkler Kreis mit Bezel und Arc).
   - Es fehlen die echten Originalformen:
     - Fender Blackface: Witch-Hat / Skirted Knobs mit Ziffern 1-10 auf dem Kragen und Alu-Kappe.
     - Tweed Bassman: Echte cremefarbene/schwarze Chickenhead-Zeigerknöpfe oder Bakelit mit Zeiger.
     - Marshall Plexi / JCM800: Fluted Knobs mit goldener Aluminiumkappe und Kantenrändelung.
     - Vox AC30: Vintage Pointer Knobs (schwarz, länglich zulaufend mit weißer Rille).
     - Pedale:
       - TS9: Typische dunkelgraue/schwarze Ibanez-Knöpfe mit weißem Strich und Ziffernskala.
       - Boss SD-1: Klassische Boss-Knöpfe mit gelbem/weißem Indikator.
       - Marshall Bluesbreaker: Typische Mini-Marshall Goldcap Knöpfe auf schwarzem Pedalgehäuse.
       - Fuzz Face: Große gerändelte Vintage Rundknöpfe mit weißem Punkt.
       - Treble Booster: Vintage Chickenhead oder Bakelit-Knopf.
3. **Potiskalierung / Teilstriche:**
   - Skalierungsstriche / Min-Max Ziffern (0-10 oder 1-12) um die Knöpfe fehlen.

## Ziel
1. Material-Renderer für Amp-Chassis und Pedale (Tolex-Körnung, Tweed-Webmuster, gebürstetes Metall, Hammerschlag/Pulverlack).
2. LookAndFeel-Erweiterung: Spezifische KnobStyles (Chickenhead, Fender Skirted, Marshall Goldcap, Vox Pointer, Boss Style, Fuzz Face Vintage).
3. Authentische Skalierungsringe & Teilstriche um die Potis.
