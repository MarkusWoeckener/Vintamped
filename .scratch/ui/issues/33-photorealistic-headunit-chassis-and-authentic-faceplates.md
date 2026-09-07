# Issue 33: Fotorealistische Amp-Headunit, Gehäusestruktur und Vorbild-Frontblenden

Status: completed
Type: feature
Priority: high

## Problem
Aktuell wirken die Amp-Sektionen wie flache 2D-Karten im Dark-Mode-Plugin-Design.
Die Referenz-Plugins zeigen hingegen echte, plastische Verstärker-Topteile:
1. Dicke Tolex-/Tweed-Gehäusekante mit Innen-Schatten (eingelassenes Faceplate).
2. Verchromte Schutzecken (Corner Protectors), Klinkenbuchsen, Juwelen-Pilotlampen und echte Metall-Kippschalter.
3. Potiknöpfe mit fotorealistischer 3D-Geometrie, Schlagschatten und konzentrischem Glanz (Fender Witch-Hat Skirted, Tweed Chickenhead, Marshall Goldcap, Vox Pointer).
4. Originalgetreue Siebdruck-Skalenkränze (0-10 oder 1-12) um die Knöpfe direkt auf dem Faceplate.
5. Farbgebung, Material und Potiknöpfe exakt abgestimmt auf das jeweilige Original:
   - '59 Tweed Bassman: Gehäuse aus lackiertem diagonalem Tweedstoff, Chrom-Spiegelblende, schwarze/braune Chickenhead-Knöpfe mit 1-12 Skala, runde rote Jewel Lamp.
   - '65 Blackface: Tiefschwarzer Rough Levant Tolex-Rahmen, Chrom-Ecken, schwarze Frontblende mit silberner Umrandung, Witch-Hat Knöpfe mit silbernem Deckel und 1-10 Zahlen auf dem Skirt.
   - '62 Bluesbreaker: Tiefschwarzer Elephant-Tolex-Rahmen, gebürstetes Plexi-Champagnergold-Panel, fluted Bakelit-Knöpfe mit Goldkappe, 0-10 Skalierungsstriche.
   - '63 AC30: Vintage Tolex, burgunderrote Diamantgitter-Frontblende mit doppelter Goldlitze, Vox Pointer Knöpfe.
   - '81 JCM800: Robustes schwarzes Marshall-Tolex, eloxierte gebürstete Messing/Gold-Blende, Marshall Knöpfe, Kippschalter und weiße Block-Typografie.

## Ziel
1. Umbau des Renderers in PluginEditor.cpp:
   - Plastischer Gehäuserahmen mit Tolex/Tweed-Struktur, Gehäuseschatten und verchromten Schutzecken.
   - Faceplate-Design mit fotorealistischem Tiefenglanz, Vintage-Schaltern und Siebdruck-Skalen.
   - Potiknöpfe mit 3D-Lichtreflexen und Schatten.
