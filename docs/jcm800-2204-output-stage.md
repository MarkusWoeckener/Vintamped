# JCM800 2204 Endstufe (50 W, 2x EL34) — Quellen und Werte

Ticket #24. Markus hat am 2026-12-08 den 2204 als JCM800-Referenz gewählt. Code:
`src/dsp/circuits/poweramps/PowerampEL34_2204.h`, Tests: `tests/test_jcm800_2204.cpp`.

## Quellen

| Kürzel | Quelle | Inhalt |
|---|---|---|
| M89 | Marshall, „2204 STD Output Stage & PSU“, Ausgabe 1 19-5-88 CPV, Ausgabe 2 18-6-89 CPV (https://www.drtube.com/schematics/marshall/2204pwrm.gif), am 2026-12-08 abgelesen | Alle Bauteile der Endstufe, siehe unten; keine Spannungen, keine OT-Impedanz gedruckt |
| M81 | Marshall, Vorstufenzeichnung „JCM800 Lead Series 50W & 100W Preamp“ (Drawing 1, 24-4-81); Verzeichnis: https://www.drtube.com/marshall-jcm800/ | Vorstufe für 2203 und 2204 gleich |
| AB | ampbooks.com, „Marshall JCM800 Model 2204 Power Amp“ | 345-0-345 V PT, ~460 V Anoden-B+, ~455 V nach Drossel, 1k Schirmgitter, 3,2k Zaa (800 Ω je Röhre), ~40 mA Ruhestrom, ~60 V Sag bei Vollaussteuerung, 100 µF je Drosselseite, NFB 100k vom 4-Ω-Abgriff |
| RR | robrobinette.com, „How the Marshall Plexi, 2204 and JCM800 Amplifiers Work“ | 2204 = zwei EL34, 2203 = vier; 1k/5 W Schirmgitter; 100k NFB vom 4-Ω-Abgriff; 22k Presence, 4,7k, 0,1 µF; 220k Gitterableit |
| HM | Hammond 1750N (Ersatz für JMP/JCM800-50-W-OT), Händlerdatenblatt partsconnexion.com | 3.200 Ω CT primär, 4/8/16 Ω, 50 W, 70 Hz–15 kHz |

## Werte im Modell

| Größe | Wert | Quelle |
|---|---|---|
| Röhren je Gegentaktseite | 1 EL34 (V4, V5) | M89, RR |
| Primärimpedanz Zaa | 3.200 Ω (800 Ω je Röhre) | AB, HM (Ticket nannte „ca. 3,4k“; beide Quellen geben 3,2k) |
| B+ Anode / Schirmgitterschiene / PI | 460 V / 455 V / 400 V | AB; PI-Knoten wie 2203-Modell (gemeinsame Zeichnung) |
| Schirmgitterwiderstand | R33/R34 1 kΩ 5 W | M89, AB, RR |
| Gitterstopper, Ableit, Koppel-C, Snubber | R31/R32 5k6, R24/R25 220k, C14/C16 22 nF, C18 47 pF | M89 (gleich 2203-Zeichnung) |
| Phasendreher | R18 82k, R21 100k, R16 470, R20 10k, R17/R19 1M, C9 22 nF, C15 0,1 µF, R29 10k Vorwiderstand | M89 (gleich 2203-Zeichnung) |
| Netzteil | 4x 1N4007, C23 50+50 µF vor, C22 50+50 µF nach Drossel T3; Übertrager 789-139; Bias R26 56k / R27 15k / RV1 22k lin (einstellbar) | M89 |
| Ruhestrom | 40 mA je Röhre | AB |
| Gitterspannung | -38,71 V | aus Ruhestrom und Mullard-Tabellen-Kennlinie (#8) berechnet; AB nennt ~-40 V auf realen Kennlinien |
| NFB/Presence | R22 100k vom 4-Ω-Abgriff (Ye), R23 4,7k, C17 0,1 µF, VR6 22k | M89, AB, RR |
| Sag | 60 V bei Vollaussteuerung, tau = 333 Ω · 100 µF ≈ 33 ms | AB (Quellwiderstand = 60 V / Stromanstieg 180 mA bei 50 W) |
| Ausgangsleistung | 50 W bei Vollaussteuerung (Test: 45–60 W) | Nennleistung 50 W; AB schätzt ~57 W |

## Bewusste Abweichungen und offene Punkte

- **Bauteile gegen die 2204-Zeichnung (M89) abgeglichen:** alle Werte von PI, Gitterkopplung, Schirmgittern, NFB/Presence und Netzteiltopologie stimmen mit dem Modell überein. Die Zeichnung druckt keine Gleichspannungen und keine Übertragerimpedanz; B+, Ruhestrom, Zaa und Sag bleiben aus AB/HM belegt. Der Bias ist über RV1 einstellbar, daher legt der Ruhestrom (40 mA) die Gitterspannung fest.
- **Übertragersättigung:** Der frequenzunabhängige 420-V-Begrenzer des 2203-Modells hätte den 2204 auf ~23 W gedeckelt (weniger als die Hälfte der Nennleistung). Für den 2204 ist er deaktiviert; die Leistung begrenzt die Röhrenstufe. Derselbe Begrenzer deckelt den 2203 auf ~54 W statt ~100 W; das ist ein eigener Befund für ein Folgeticket (frequenzabhängige Kernsättigung für beide).
- Nicht belegt und vom 2203 übernommen: 16-kHz-Streuinduktivitäts-Tiefpass und der Schwingspulen-Lastfaktor `kLoadImpedance`.
- Die geschlossene Schleife hat im Modell 0,7–0,9 dB mehr Gegenkopplung als das einfache A/(1+A·H), weil der PI-Schwanzstrom in Knoten F zurückfließt. Der Test prüft dieses Band einseitig gegen die Analytik.
