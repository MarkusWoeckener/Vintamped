# JCM800 2204 Endstufe (50 W, 2x EL34) — Quellen und Werte

Ticket #24. Markus hat am 2026-12-08 den 2204 als JCM800-Referenz gewählt. Code:
`src/dsp/circuits/poweramps/PowerampEL34_2204.h`, Tests: `tests/test_brit_lead_2204.cpp`.

## Quellen

| Kürzel | Quelle | Inhalt |
|---|---|---|
| M89 | Marshall, „2204 STD Output Stage & PSU“, Ausgabe 1 19-5-88 CPV, Ausgabe 2 18-6-89 CPV (https://www.drtube.com/schematics/marshall/2204pwrm.gif), am 2026-12-08 abgelesen | Alle Bauteile der Endstufe, siehe unten; keine Spannungen, keine OT-Impedanz gedruckt |
| M81 | Marshall, Vorstufenzeichnung „JCM800 Lead Series 50W & 100W Preamp“ (Drawing 1, 24-4-81); Verzeichnis: https://www.drtube.com/marshall-jcm800/ | Vorstufe für 2203 und 2204 gleich |
| AB | ampbooks.com, „Marshall JCM800 Model 2204 Power Amp“ | 345-0-345 V PT, ~460 V Anoden-B+, ~455 V nach Drossel, 1k Schirmgitter, 3,2k Zaa (800 Ω je Röhre), ~40 mA Ruhestrom, ~60 V Sag bei Vollaussteuerung, 100 µF je Drosselseite, NFB 100k vom 4-Ω-Abgriff |
| RR | robrobinette.com, „How the Marshall Plexi, 2204 and JCM800 Amplifiers Work“ | 2204 = zwei EL34, 2203 = vier; 1k/5 W Schirmgitter; 100k NFB vom 4-Ω-Abgriff; 22k Presence, 4,7k, 0,1 µF; 220k Gitterableit |
| HM | Hammond 1750N (Ersatz für JMP/JCM800-50-W-OT), Händlerdatenblatt partsconnexion.com; Hammond-Zeichnung 1750N (farnell.com/datasheets/4011683.pdf) | 3.200 Ω CT primär, 4/8/16 Ω, 50 W, 70 Hz–15 kHz, Primärinduktivität 18,3 H (1 kHz, 1 V), Verzerrung < 1 % bei 70 Hz |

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
- **Übertragersättigung (#29):** Der frühere frequenzunabhängige 420-V-Begrenzer hätte den 2204 auf ~23 W und den 2203 auf ~54 W gedeckelt. Er ist durch eine flussabhängige Kernsättigung ersetzt (siehe Abschnitt unten); für den 2204 gilt Hammond 1750N mit 18,3 H.
- Nicht belegt und vom 2203 übernommen: 16-kHz-Streuinduktivitäts-Tiefpass und der Schwingspulen-Lastfaktor `kLoadImpedance`.
- Die geschlossene Schleife hat im Modell 0,7–0,9 dB mehr Gegenkopplung als das einfache A/(1+A·H), weil der PI-Schwanzstrom in Knoten F zurückfließt. Der Test prüft dieses Band einseitig gegen die Analytik.

## Übertragerkern beider JCM800-Endstufen (#29)

Ein Übertragerkern sättigt bei einem festen magnetischen Fluss, nicht bei einer festen Spannung. Der Fluss ist das Zeitintegral der Anode-Anode-Spannung; bei gleicher Leistung halbiert er sich mit jeder Oktave nach oben. Code: `src/dsp/circuits/poweramps/OutputTransformerFluxCore.h`, Tests: `tests/test_brit_lead_ot_core.cpp`.

Modell: Die Röhren speisen einen Differenzstrom in Zaa; parallel dazu liegt der Magnetisierungszweig iM(λ) = λ/Lp · (1 + (λ/λKnie)^8). Er wird je Sample mit der Trapezregel und dem Newton-Verfahren gelöst. Der 16-kHz-Tiefpass bleibt wie bisher.

| | 2203 (`PowerampEL34`) | 2204 (`PowerampEL34_2204`) |
|---|---|---|
| Ersatzübertrager | Hammond 1750U „OUTPUT 100W JMP & JCM 800“, 1700 Ω CT (hammfg.com/part/1750U; Zeichnung farnell.com/datasheets/4011642.pdf) | Hammond 1750N, 3200 Ω CT |
| Nennleistung, Band | 100 W, 50 Hz–12 kHz | 50 W, 70 Hz–15 kHz |
| Primärinduktivität Lp (1 kHz, 1 V) | 8,85 H | 18,3 H |
| Verzerrung | < 1 % bei 70 Hz | < 1 % bei 70 Hz |
| Zaa im Modell | 1750 Ω (bisheriger Wert) | 3200 Ω |
| Knie-Fluss λKnie | 1,902 Vs | 1,791 Vs |
| Untere Eckfrequenz Zaa/(2π·Lp) | 31,5 Hz | 27,8 Hz |

**Annahmen (nicht belegt):**
- λKnie liegt so, dass der Kern allein bei Nennleistung und 70 Hz genau 1 % Klirr erzeugt. Das ist die Grenze des Datenblatts, also der ungünstigste Übertrager, der die Angabe noch erfüllt. Gegenprobe: Der 2203-Kern verliert bei 100 W und 50 Hz 0,65 dB (Datenblatt: volle Leistung ab 50 Hz, 0/−1 dB).
- Die Kniekurve folgt H ~ B^9, eine typische Kennlinie für Siliziumstahl.
- Lp ist bei 1 V gemessen. Bei höherem Fluss steigt die Permeabilität, das echte Lp ist dann eher größer. Das Modell ist im Bass deshalb eher zu weich als zu hart.
- Nicht modelliert: Hysterese, Wirbelströme, Wicklungswiderstand (Primär-DCR etwa 2 % von Zaa).

**Folgen:**
- Der 2203 liefert bei Vollaussteuerung im Mittenbereich jetzt 112–120 W statt 46–52 W.
- Der Kern sperrt Gleichanteile. Unsymmetrische Röhrenströme erscheinen nicht mehr als Gleichspannung am Lautsprecher. Deshalb misst der 2204-Test bei 440 Hz 48,1 W statt 50,0 W: Die 1,9 W waren Gleichanteil.
- Bei tiefen Tönen und voller Aussteuerung sättigt der Kern (2203 bei 41 Hz: ~62 W, bei 82 Hz: ~100 W; 2204 bei 82 Hz: ~42 W).
- Der 2203 lief bis #43 auf einem unbelegten 4-%-Sag-Netzteil (bis 120 W). Seit #43 ist sein Netzteil nach der Marshall-Zeichnung aufgebaut, siehe `docs/jcm800-2203-power-supply.md` (116 W bei Vollaussteuerung, Marshall-Angabe 115 W).
