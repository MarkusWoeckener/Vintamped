# Implementierungsstand 0.9.21

Stand: `main` am 2026-12-08 (nach PR #41). Gleich gewichtete Arbeitspakete, keine
Bauteilquote, Klangtreue oder physikalische Fehlerquote. Teilweise/offen zaehlt 0.
Acht Pakete je Modell; Anzeige rundet auf ganze Prozent. Die Zahl misst weder
Aufwand noch Originaltreue. Dieses Dokument ist die einzige Statusquelle; das
Plugin zeigt keinen Modellstatus an.

1. Referenz und Variante festgelegt
2. Eingangsnetz implementiert
3. Nichtlinearer Kern implementiert
4. Klang-/Ausgangsnetz implementiert
5. Originalbedienelemente vollstaendig
6. Alle Bauteile einzeln zugeordnet
7. Produktiver Echtzeitpfad 48k/128 geprueft
8. Gesamtmodell gegen Referenz und gehoert abgenommen

Paket 7 gilt als erledigt, wenn Markus das Modell im Produktpfad ueber ASIO
(Focusrite, 48 kHz/128 Samples) abgenommen hat; ein positiver Hoertest in Reaper
zaehlt als ASIO-Abnahme (Markus, 2026-12-08). Paket 8 verlangt zusaetzlich den
Abgleich mit einem Originalgeraet; ein Hoertest allein schliesst es nicht.

| Modell | Stand | Erledigt | Offen |
| :--- | :--- | :--- | :--- |
| Blackface Deluxe AB763 | 100 % (8/8) | 1-8 | - |
| Tweed Bassman 5F6-A | 88 % (7/8) | 1-7 | 8 |
| Bluesbreaker 1962 Tremolo | 75 % (6/8) | 1-5, 7 | 6, 8 |
| AC30 Top Boost | 75 % (6/8) | 1-4, 6, 7 | 5, 8 |
| JCM800 2204 | 63 % (5/8) | 1-4, 7 | 5, 6, 8 |
| Bluesbreaker BB-1 | 63 % (5/8) | 2-5, 7 | 1, 6, 8 |
| Tube Screamer TS9 | 50 % (4/8) | 2-4, 7 | 1, 5, 6, 8 |
| BOSS SD-1 | 75 % (6/8) | 1-5, 7 | 6, 8 |
| Fuzz Face Ge | 63 % (5/8) | 2-5, 7 | 1, 6, 8 |
| Rangemaster | 88 % (7/8) | 1-7 | 8 |

Kein Modell hat Paket 8. Kein Amp ist gegen ein Originalgeraet gemessen.

## Amp-Auswahl im Plugin

Seit #39/PR #40 ist jeder Amp eine Originalschaltung mit festem Vor- und
Endstufenpfad (`src/plugin/AmpModels.h`). Es gibt kein "Custom"-Rig und keine
freien Preamp-/Poweramp-Dropdowns mehr. Amps mit mehreren Werksvarianten waehlen
sie im eigenen Panel; derzeit nur der JCM800 (Schalter MODELL: 2204 = Referenz und
Default, 2203). Pedal- und Box-Auswahl bleiben frei. Alte Sessions werden beim
Laden migriert. Das Plugin zeigt in Kopf- und Fusszeile Version, Branch, Commit,
lokale Aenderungen und Build-Zeit (PR #38).

## Blackface Deluxe AB763: 100 % (8/8)

AB763 Deluxe Reverb, beide Kanaele. Werkspreset '65 Blackface laeuft ueber das
gekoppelte AB763-Vorstufennetz, eine bauteiltreue 12AT7-Phasenumkehrstufe mit
820R/47R-Gegenkopplung im selben Newton-Schritt und das AB763-Netzteil (GZ34,
32 uF, 4-H-Drossel, 10k/16uF-Siebkette); Sag entsteht aus der Schaltung
(#13-#15, PR #26). Seit #30-#32 (PR #36) sind auch Normal-Kanal (V1a, eigene
Treble/Bass/Volume, Eingang 1/2, Y-Kabel), Tremolo V5 (Phasenschieber-Oszillator,
Treiber, Neon und LDR am Intensity-Poti, Fussschalter am Bias-Siebknoten) und der
Original-Federhall (V3 12AT7 mit TR4 auf die 8-Ohm-Spule eines Accutronics
4AB3C1B, dispersives Zweifedermodell auf Datenblattwerte kalibriert, Ruecklauf
V4a, Reverb-Poti, Hallpedal) im Produktpfad. Damit sind alle Originalbedienelemente
vorhanden. Der REVERB-Regler steuert beim AB763 den Originalhall, das AKG BX20 ist
dort aus. Kein Master, wie im Original. Box: Jensen C12N aus Herstellerkurve (#21).

Abnahmen durch Markus: ASIO/Reaper am 2026-12-08 fuer PR #26 (Paket 7), Hoertest
der Erweiterung #30-#32 am 2026-12-08 (PR #36).

Paket 8, Bauteile und Referenzabgleich (PR #49, Hoerabnahme Markus 2026-12-09 auf e961dff): 6V6GT an
die RCA-Tabelle gefittet (Anodenspannung als echte Schaltungsgroesse, Schirmgitterstrom
aus dem Gesetz), Ausgangsuebertrager nach Hammond 1750H (Drop-in fuer 125A1A: 21,4 H,
428 Ohm, Flusssaettigung), Biasnetz aus dem Schaltplan (470 Ohm, Diode, 25 uF, 10k-Poti,
10 k). Abgleich gegen Fender-Angaben: 25 W bei 5 % Klirr gegen 22 W (vorher ~6 W),
Knoten A-D innerhalb 2 % der Spannungstabelle, Bias-Siebknoten -57 V gegen -55 V.

Markus hat am 2026-12-09 entschieden, dass fuer den AB763 der Abgleich gegen die
Fender-Angaben als Referenzabgleich fuer Paket 8 zaehlt (kein Originalgeraet
verfuegbar). Mit seiner Hoerabnahme ist Paket 8 erledigt.

Grenzen: Lautsprecherlast ist der Herstellerkurven-Proxy; Tank und Roach sind nicht
gegen ein Originalteil gemessen.
Positionen, Quellen und Annahmen: `ab763-component-map.md`.

Erledigt: 1, 2, 3, 4, 5, 6, 7, 8.

## Tweed Bassman 5F6-A: 88 % (7/8)

Seit 0.9.20 laeuft der vollstaendige Pfad im Werkspreset: beide V1-Kanaele,
originale Ein-/Ausgangsnetze, sechs Regler und Power/Standby/Ground, gekoppeltes
5881-Paar, GZ34-Netzteil mit Drossel/Sieb-/Biasnetz, Ausgangsuebertrager an vier
parallelen Lautsprechern. Alle 85 gedruckten Schaltplanpositionen sind
zugeordnet. Markus hat 0.9.20 am 2026-11-23 nach der Echtzeitqualifikation des
5F6-A-Pfads freigegeben (Commit `d2951fe`); damit ist Paket 7 erledigt.

Grenzen: nominale Tung-Sol-5881-Kennlinie (ein Holdout-Punkt ausserhalb der
Grenze, `tetrode_5881_tests` bekannt rot), Hammond-1750K- und Jensen-P10Q-Proxys,
keine Originalgeraetmessung. Entwicklungsgeschichte: `bassman-candidate-status.md`
(Stand 2026-11, vor der Qualifikation).

Erledigt: 1, 2, 3, 4, 5, 6, 7. Offen: 8.

## Bluesbreaker 1962 Tremolo: 75 % (6/8)

Beide Eingangskanaele/Loudness, gemeinsame Kathode und Mixer produktiv;
High/Low/Parallelwahl. Zusatz-Master entfernt. Tremolo auf dem Normal-Kanal samt
Speed/Intensity/Fussschalter seit 0.9.12, 680k-Treiber seit 0.9.13 abgeglichen;
offene Alnico-2x12 mit Celestion-Blue-Kurvenproxy. Originalgeraetabgleich und
vier schlecht lesbare Scanwerte offen (Mixer-C nominal 500 pF). Seit #57
Ausgangsuebertrager mit flussabhaengiger Kernsaettigung (Drake 784-103, 8 k;
Kerndaten des Drop-in-Ersatzes Hammond 1750Q): ~31 W an 8 Ohm statt ~10 W hinter
dem frueheren 380-V-Begrenzer. KT66-Endstufe selbst bleibt das Verhaltensmodell.
Details: `releases/0.9.12.md`, `releases/0.9.13.md`,
`reference-data/bluesbreaker-source-audit.md`.

Erledigt: 1, 2, 3, 4, 5, 7. Offen: 6, 8.

## AC30 Top Boost: 75 % (6/8)

Referenz: JMI OS/065 issue 4 (11-9-64) plus Top Boost OS/010 issue 3 (15-2-65),
Werte und Abweichungen in `ac30-reference.md` (#16-#18, PR #27). Top-Boost-Netz,
Mischer, ECC83-Phasendreher, Cut und EL84-Gitterkopplung als ein Knotennetz;
4x EL84 nach Mullard-Tabellenwerten (`reference-data/el84-mullard/`),
Kathodenbias 50 R || 250 uF, GZ34-Netzteil mit Drossel und Siebkette, Sag nur aus
diesen Bauteilen. Ruhespannungen innerhalb 10 % der gedruckten Werte, 34 W bei
5 % THD, 11,9 V Kathode bei Nennleistung (gedruckt 12,5 V bei 30 W). Kein Master,
wie im Original; Bedienung Volume, Treble, Bass, Cut. Box: Celestion Blue aus
Herstellerkurve (#21). Endstufe und PI gegen ngspice mit denselben Gesetzen
gegengeprueft (`reference-data/ac30-spice/`).

Markus hat den AC30 am 2026-12-08 in Reaper abgehoert und abgenommen (Paket 7).

Grenzen: idealer Ausgangsuebertrager mit angenommener Wicklungskapazitaet
200 pF (nicht aus den AC30-Unterlagen), generisches EL84-Gitterstromgesetz,
Normal-/Vib-Kanal fehlen.

Erledigt: 1, 2, 3, 4, 6, 7. Offen: 5 (Normal-/Vib-Kanal), 8.

## JCM800 2204: 63 % (5/8)

Referenz seit 2026-12-08 (Markus): Modell 2204, 50 W, zwei EL34 (#24, PR #25).
Endstufe `PowerampEL34_2204`: eine EL34 je Gegentaktseite, 3,2-kOhm-Uebertrager,
40 mA Ruhestrom (Gitterspannung -38,71 V mit der Mullard-Tabellen-Kennlinie aus
#8), B+ 460 V / Schirmgitterschiene 455 V, Netzteil mit ~60 V Sag bei
Vollaussteuerung. PI, NFB/Presence und Vorstufe aus der gemeinsamen 1981-Zeichnung
fuer 50 W und 100 W; Bauteile gegen Marshall "2204 STD Output Stage & PSU"
(18-6-89) abgeglichen, Spannungen, Ruhestrom und Uebertragerimpedanz aus
Sekundaerquellen (`jcm800-2204-output-stage.md`). Der 2203 (vier EL34, 1,75k)
ist ueber den Schalter MODELL im JCM800-Panel waehlbar.

Seit #29 (PR #34) saettigen beide Uebertrager flussabhaengig (Hammond
1750U/1750N: Lp, Nennleistung, < 1 % Klirr bei 70 Hz); der fruehere 420-V-Begrenzer
ist entfernt (2203 jetzt 102-120 W bei Vollaussteuerung). Die Stoerspitzen bei
2-2,4 kHz im High-Gain (#6) sind beseitigt. Box: Celestion Vintage 30 aus
Herstellerkurve (#20).

Markus hat den 2204 am 2026-12-08 in Reaper abgenommen (Commit `350dc4f`,
Paket 7) und die Kernsaettigung (PR #34) abgehoert.

Grenzen: Netzteil-Sag des 2203 (~4 %) ohne Quelle; Low-Input-Umschaltung fehlt;
Bauteilzuordnung der Vorstufe nicht einzeln dokumentiert.

Erledigt: 1, 2, 3, 4, 7. Offen: 5, 6, 8.

## Bluesbreaker BB-1: 63 % (5/8)

Zwei verknuepfte Gain-Stufen, Dioden, Tone/Lastnetz modelliert; 162
Teilnetzpruefungen. Topologie nach EMS-Bausatzplan (Stand Marshall 1992):
Eingang 10n/1M, Stufe-2-Eingang 2x 220n + 2x 4k7, 47 pF Rueckkopplung (#61).
Versionsschalter auf dem Pedal: Serie (4k7/3k3, 47 pF) oder allererste Version
(27k/33k, 10 pF). Op-Amp als idealer Verstaerker mit begrenzter Aussteuerung,
vereinfachte Ausgangsimpedanz. Marshall-Originalplan liegt nicht vor.

Erledigt: 2, 3, 4, 5, 7. Offen: 1, 6, 8.

## Tube Screamer TS9: 50 % (4/8)

288 passive Stock/Clean-Teilnetzfaelle geprueft. 22 nF im Modell gegen 27 nF in
Orman-Trace noch abzugleichen. Ideale Buffer/vereinfachter Op-Amp, Clean-Mod
zusaetzlich zum Original (von Markus gewollt). Drive 500k A und Level 100k A mit
Audio-Kennlinie (10 % in Mittelstellung, #60). Keine Gesamtgenauigkeitsquote.

Erledigt: 2, 3, 4, 7. Offen: 1, 5, 6, 8.

## BOSS SD-1: 75 % (6/8)

Roland Service Notes 03.03.1981 Blatt 2. Kopplung, asymmetrische Dioden, Tone und
Lastnetz vorhanden. Drive 1M A, Tone 20k W (#60). 144 passive Referenzfaelle; Buffer/Op-Amp idealisiert,
Bias-/Schaltstufen nicht vollstaendig bauteilweise nachgewiesen.

Erledigt: 1, 2, 3, 4, 5, 7. Offen: 6, 8.

## Fuzz Face Ge: 63 % (5/8)

Gekoppelte Q1/Q2-KCL, Fuzz, Volume (500k A, #60) und belasteter Ausgang vorhanden. 54 passive
Faelle und 18 lokale KCL-Punkte. Feste 8,2k-Quellimpedanz statt vollstaendig
dynamischem Pickup; Germaniumparameter ohne Exemplar-/Temperaturstreuung.

Erledigt: 2, 3, 4, 5, 7. Offen: 1, 6, 8.

## Rangemaster: 88 % (7/8)

Alle neun R/C/Q-Positionen der festen GGG-Referenz (JD Sleep, 2003-04-19)
zugeordnet; gekoppelter Transistor-/BOOST-/Ausgangs-/Lastsolver produktiv. C3
liegt explizit an idealer Batterie. Nominale Germaniumparameter, Potikennlinie
und ideale Versorgung bleiben deklarierte Naeherungen. Details:
`releases/0.9.10.md`.

Erledigt: 1, 2, 3, 4, 5, 6, 7. Offen: 8.

## Boxen

Alle Werksboxen sind Proxys aus Herstellerkurven, keine gemessenen oder
lizenzierten IRs (Entscheidung #19): Jensen P10Q (Bassman 4x10), Celestion Blue
(Bluesbreaker 2x12, AC30), Jensen C12N (Deluxe), Celestion G12M Greenback und
Vintage 30 (PR #33). 8-Ohm-Frequenzkurve, Minimalphase, mono, beim `prepare` in
Host-Rate erzeugt. Keine Mikrofon-, Gehaeuse- oder Raummessung; offene Rueckwand
nicht nachgebildet. Quellen: `reference-data/*-cabinet/`. Die Celestion-Grafiken
selbst bleiben aus Lizenzgruenden ausserhalb des Repos; URL und SHA-256 stehen in
`source.json` (`reference-data/celestion-charts.md`, PR #41).

Ausgangspegel (#56): Die Line-Ausgabe folgt der abgestrahlten Leistung, nicht der
Lautsprecherspannung: Pegel ~ U / sqrt(Z_Last) * 10^((S_1kHz + 10 lg N) / 20) mit
dem 1-kHz-Kennschalldruck der Herstellerkurve, N Treibern der Originalbox und der
Nennlast der Endstufe (Bassman 4x 8 Ohm parallel = 2 Ohm, sonst 8 Ohm). Ersetzt die
frueheren Uebernahmefaktoren der alten synthetischen IRs. Nur relative Pegel,
kein absoluter Schalldruck (`tests/test_output_calibration.cpp`).

## Oversampling und Echtzeit

Bei 44,1/48 kHz laeuft der Amp-Kern mit 4x, bei 88,2/96 kHz seit PR #35 mit 2x,
also in beiden Faellen mit 176,4/192 kHz. Latenz 3,44 Samples (4x) bzw. 2,29
Samples (2x); der 4x-Decimator ist seit PR #23 ein echter Halbband-Tiefpass
(> 70 dB Sperrdaempfung ab 30 kHz). Markus hat den 96-kHz-Betrieb am 2026-12-08
abgehoert. Auf Stereospuren laeuft ein Rig fuer den Gitarreneingang (PR #27).

CPU-Richtwerte: `tools/ci/cpu-baseline-windows.json` (GitHub-Runner, kein ASIO).
Die Messung auf Markus' Rechner ueber ASIO bleibt der Massstab.

## Beleggrenzen

Vorhandene Teilnetzfehler beschreiben nur die jeweils verglichenen mathematischen
Teilmodelle, nicht die Abweichung vom Originalgeraet. Oversampling,
16-Sample-Reglerglaettung, fittierte Roehren-/Transistormodelle, vereinfachte
Trafos/Versorgung und Box-Proxys sind methodische Naeherungen. Physikalische
Gesamtfehlergrenzen sind nicht ermittelt. Bekannt rote Tests stehen mit Grund in
`tools/ci/test_suites.json` (`known_red`). Aeltere Einzelbelege (task/work/...)
liegen ausserhalb des Repos.
