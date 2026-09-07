# Issue 36: Textueberschneidungen in Routing-Header und Pedal-Header beheben

Status: completed
Type: bugfix
Priority: high

## Problem
1. **Top-Card (Topology and Modular Routing):**
   - Labels der Comboboxen ("RIG PRESET", "PEDAL TYPE", etc.) wurden auf topCardY + 12px positioniert.
   - Der Tab-Header "CIRCUIT TOPOLOGY & MODULAR ROUTING" liegt auf topCardY (Hoehe 24px).
   - Folge: "RIG PRESET" und "PEDAL TYPE" kollidieren direkt vertikal mit "CIRCUIT TOPOLOGY & MODULAR ROUTING".
2. **Pedal-Card Header Pill:**
   - Titel ("1. PEDAL: '91 BLUESBREAKER") und Subtitle ("VINTAGE OVERDRIVE") wurden nebeneinander in die schmale Pedal-Pill (~230px) gequetscht.
   - Folge: Der Titel wird zu "'91 BLUESBRE." abgeschnitten und stoesst direkt an "VINTAGE OVERDRIVE".
3. **Amp-Card Header Pill:**
   - Bounding-Boxes von Title (52% Breite) und Subtitle (startet bei 40%) ueberlappten potentiell.

## Loesung
1. **Top-Card vertikales Schichtmodell:**
   - Tab-Header (y: 56..76, h: 20px): "CIRCUIT TOPOLOGY & MODULAR ROUTING" hat eine eigene Zeile.
   - Combo-Labels (y: 79..92, h: 13px): Sauber unter dem Tab-Header, zentriert ueber den Comboboxen.
   - Comboboxen & Buttons (y: 94..120, h: 26px): Einheitliche Zeile.
   - Kein Ueberlappen moeglich.
2. **Pedal-Header Bereinigung:**
   - Titel ("1. PEDAL: ...") erhaelt die volle Pill-Breite (cardPedalW - 24px).
   - Redundante Subtitle-Badge in der schmalen Pedal-Headerleiste entfernt.
   - Titel wird nie abgeschnitten, null Kollisionen.
3. **Amp-Header Bounding-Box:**
   - Titel in [18px .. 52% Breite], Subtitle in [52% Breite .. Breite - 18px].
