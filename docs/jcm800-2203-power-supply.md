# JCM800 2203 Netzteil (100 W) — Quellen und Werte

Ticket #43. Code: `src/dsp/circuits/poweramps/BritLeadPowerSupply.h`, eingebunden in
`PowerampEL34` (2203). Tests: `tests/test_brit_lead_supply.cpp`, `tests/test_poweramps.cpp` (Test 9).
Der 2204 (`PowerampEL34_2204`) ist unverändert.

Vorher: eine Hüllkurve mit 4 % Sag (5 ms / 50 ms) ohne Quelle, B+ fest 460 V, PI-Knoten und
Schirmgitterschiene als feste Bruchteile davon.

## Quellen

| Kürzel | Quelle | Inhalt |
|---|---|---|
| M88 | Marshall, „2203 STD Output Stage & PSU“, Ausgabe 6, 7-12-88 (https://www.drtube.com/schematics/marshall/2203pwrm.gif), am 2026-12-08 abgelesen | Netztrafo T4145, HT-Wicklung mit Mittelanzapfung „Ye – C.T. unused“, Brücke D2–D5 4x 1N4007 über die ganze Wicklung, Standby S2, C23 50+50 µF parallel, HT-Sicherung T1A, Übertrager-Mittelanzapfung, T3 Drossel, C22 50+50 µF parallel, R35–R38 1k 5 W, R29 10k 1 W → X. Keine Spannungen gedruckt |
| M88P | Marshall, „2203 STD Preamp“, Ausgabe 4, 19-5-88 (…/2203prem.gif) | Knoten X: C21 50 µF, V2a (R12 100k), V2b-Anode; R8 10k 1 W → C21 50 µF: V1a (R4 100k), V1b (R7 100k) |
| MS | Marshall, Spezifikationsblatt 2203/2103, 11/81 (…/2203specs.gif) | „115 W RMS typical power at clipping“, 4 % Klirr; 170 W bei 10 % an 4 Ω; max. 375 W Aufnahme; HT-Sicherung T1A |
| H290 | Hammond 290HX, Ersatz-Netztrafo „JCM 800 & JMP 100 watt“, Zeichnung https://www.hammfg.com/files/parts/pdf/290HX.pdf | 175-0-175 V @ 420 mA; Leerlauf GRY–BLU 370,3 V und ORG–VIO 241,6 V bei 120 V an ORG–RED; DCR sekundär 21,08 Ω, DCR ORG–VIO 4,830 Ω |
| H194 | Hammond 194F, Ersatzdrossel JCM 800 100 W (Digi-Key-Zusammenstellung; Werte octopart.com) | 5 H @ 120 mA, 115 Ω |
| FOR | Forenberichte serienmäßiger 2203 (rig-talk.com, „What's the plate voltage on your Marshall 2203“) | Anodenspannung im Leerlauf ~480–500 V (JMP 450–485 V) |

## Werte im Modell

| Größe | Wert | Quelle |
|---|---|---|
| Netz | 240 V, 50 Hz am 240-V-Abgriff | M88 (SEL1), UK |
| Leerlaufspannung HT (ganze Wicklung) | 370,3 · 240 / 241,6 = 367,8 V eff. | H290 |
| Quellwiderstand | 21,08 + 4,830 · (370,3/241,6)² = 32,43 Ω | H290 (Gegenprobe: 370,3 − 0,42 A · 32,43 Ω = 356,7 V ≈ Nennwert 356 V) |
| Gleichrichter | Brücke, 2 Dioden leiten in Reihe, 1N4007 IS 7,03 nA, N 1,808, RS 34 mΩ | M88; SPICE-Modell aus LTspice `standard.dio` (0,91 V bei 1 A, Datenblatt max. 1,1 V) |
| C23 / C22 | je 100 µF (50+50 µF parallel) | M88 |
| Drossel T3 | 5 H, 115 Ω | H194 |
| R29 / C21 (X) | 10 kΩ / 50 µF | M88, M88P |
| R8 / C21 (V1) | 10 kΩ / 50 µF | M88P |
| Lasten | Anodenströme → C23, Schirmgitterströme → C22, PI-Strom aus dem Modell + 3,50 mA (V2a, V2b) → X, 1,16 mA (V1a, V1b) → V1-Knoten | Röhrenströme des Modells; Vorstufenströme aus dem Arbeitspunkt des `BritLeadPreamp` |
| Ruhestrom | 44,77 mA je EL34 (Bias-Poti RV1 nachgestellt, −39,64 V statt −38 V) | Ruhestrom des bisherigen 2203-Modells beibehalten, damit #43 nur das Netzteil ändert |

## Ergebnisse

| | vorher | jetzt |
|---|---|---|
| B+ Anoden im Leerlauf | 460 V (fest) | 476,9 V (Mittel), 16 V Brummspannung (Spitze-Spitze, 100 Hz, Gleichtakt) |
| Schirmgitterschiene / Knoten X im Leerlauf | 455 / 400 V | 473,0 / 397,4 V |
| Vollaussteuerung 440 Hz (16 V Eingang) | 119,1 W, B+ 441,8 V | 116,2 W, B+ 436,4 V (Marshall: 115 W typisch bei Clipping) |
| Sag bei Vollaussteuerung | 18 V (4 %) | 40,5 V (8,5 %), Erholung über die Zeitkonstanten von Trafo, C23, Drossel und C22 |
| Rechenzeit Endstufe 2203 (192 kHz, Linux, GCC -O3) | ~360 ns/Sample | ~390 ns/Sample |

## Annahmen (nicht belegt)

- Netztrafo als ideale Spannungsquelle mit Wicklungswiderstand; Streuinduktivität und Magnetisierungsstrom sind nicht angegeben und fehlen. Netzspannung konstant.
- Hammond-Ersatzteile statt der Originale (Drake T4145, Originaldrossel); für die Originale sind keine Daten veröffentlicht. Ältere Marshall-Drosseln hatten 3 H / 110 Ω.
- Die Vorstufe läuft weiter auf ihrer festen 350-V-Schiene; nur ihre Gleichströme belasten das Netzteil.
- Die Bias-Spannung kommt aus einer eigenen Wicklung (D1, R30 27k, C19/C20) und bleibt ideal.
- Der Ausgangsübertrager hat keinen Wicklungswiderstand; die Anode sieht weiterhin B+ minus Ia · 875 Ω wie bisher.
