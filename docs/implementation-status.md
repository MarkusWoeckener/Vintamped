# Implementierungsstand0.9.11

Gleich gewichtete Arbeitspakete, keine Bauteilquote, Klangtreue oder physikalische Fehlerquote. Teilweise/offen zaehlt0. Acht Pakete je Modell; Anzeige rundet auf ganze Prozent. Die Zahl misst weder Aufwand noch Originaltreue. Rangemaster: alle neun R/C/Q-Positionen zugeordnet. Bei den Gesamtamps ist die vollstaendige Bauteilabdeckung noch nicht nachgewiesen.

1. Referenz und Variante festgelegt
2. Eingangsnetz implementiert
3. Nichtlinearer Kern implementiert
4. Klang-/Ausgangsnetz implementiert
5. Originalbedienelemente vollstaendig
6. Alle Bauteile einzeln zugeordnet
7. Produktiver Echtzeitpfad48k/128 geprueft
8. Gesamtmodell gegen Referenz und gehoert abgenommen

## Blackface Deluxe AB763: 88% (7/8)

AB763 Deluxe Reverb, beide Kanaele. Seit #13/#14 laeuft der Produktpfad (Werkspreset und Modular Routing AB763 + 6V6) ueber das gekoppelte AB763-Vorstufennetz, eine bauteiltreue 12AT7-Phasenumkehrstufe mit 820R/47R-Gegenkopplung im selben Newton-Schritt und das AB763-Netzteil (GZ34, 32 uF, 4-H-Drossel, 10k/16uF-Siebkette); Sag entsteht aus der Schaltung. Seit #30-#32 sind auch Normal-Kanal (V1a, eigene Treble/Bass/Volume, Eingang 1/2, Y-Kabel), Tremolo V5 (Phasenschieber-Oszillator, Treiber, Neon und LDR am Intensity-Poti, Fussschalter am Bias-Siebknoten) und der Original-Federhall (V3 12AT7 mit TR4 auf die 8-Ohm-Spule eines Accutronics 4AB3C1B, Ruecklauf V4a, Reverb-Poti, Hallpedal) im Produktpfad; damit sind alle Originalbedienelemente vorhanden (Paket 5). Seit Paket 8 sind auch die bisher generischen Teile ersetzt: 6V6GT an die RCA-Tabelle gefittet (Anodenspannung als echte Schaltungsgroesse, Schirmgitterstrom aus dem Gesetz), Ausgangsuebertrager nach Hammond 1750H (Drop-in fuer 125A1A: 21,4 H, 428 Ohm, Flusssaettigung) und das Biasnetz aus dem Schaltplan (470 Ohm, Diode, 25 uF, 10k-Poti, 10 k). Referenzabgleich: 25 W bei 5 % Klirr gegen Fenders 22 W (vorher ~6 W), Knoten A-D innerhalb 2 % der Spannungstabelle, Bias-Siebknoten -57 V gegen gedruckte -55 V. Alle Positionen, Datenquellen und Annahmen: `ab763-component-map.md`. Lautsprecher bleibt der Herstellerkurven-Proxy (#21); Tank und Roach sind nicht gegen ein Originalteil gemessen. Paket 7 wurde am 2026-12-08 in Reaper ueber ASIO abgenommen. Fuer Paket 8 steht nur noch Markus' Hoerabnahme aus. MASTER ist ausgeblendet, das Original hat keinen.

Erledigt: 1, 2, 3, 4, 5, 6, 7. Offen: 8 (Hoerabnahme; Referenzabgleich erledigt).

## Tweed Bassman 5F6-A: Entwicklungskandidat 75% (6/8)

Dieser Abschnitt beschreibt den nicht ausgelieferten Entwicklungszweig. Beide
V1-Kanaele, originale Ein-/Ausgangsnetze, sechs Regler und Power/Standby/Ground
sind implementiert. Alle 85 gedruckten Schaltplanpositionen sind zugeordnet;
nominale Roehrenkennlinien sowie dokumentierte Trafo-/Lautsprecher-Proxys sind
keine Originalgeraetmessung. Der vollstaendige 5881/GZ34-Pfad besteht die
numerischen Faelle, verfehlt aber die Echtzeitgrenze bei 48kHz/128 Samples.
Details und aktuelle Messung: `bassman-candidate-status.md`.

Erledigt: 1,2,3,4,5,6. Offen: 7,8. Die ausgelieferte 0.9.18/0.9.19-Linie
enthaelt diesen vollstaendigen Endroehren-/Netzteilpfad noch nicht. Ihre sechs
Originalregler ersetzen nicht die fehlenden drei Originalschalter; ihre
korrekte Lieferquote ist 63% (1,2,3,4,7), nicht die frueher angezeigten 75%.

## Bluesbreaker 1962 Tremolo: 75% (6/8)

Beide Eingangskanaele/Loudness, gemeinsame Kathode und Mixer produktiv; High/Low/Parallelwahl. Zusatz-Master entfernt. Tremolo auf Normal-Kanal samt Speed/Intensity/Fussschalter seit0.9.12 produktiv. 680k-Treiber seit0.9.13 abgeglichen; offene Alnico2x12 mit Celestion-Blue-Kurvenproxy. Originalgeraetabgleich und restliche Scanlesarten offen. Mixer-C-Wert im Originalscan schlecht lesbar, nominal500pF. Details docs/releases/0.9.11.md.

Erledigt:1,2,3,4,5,7. Offen:6,8.

## AC30 Top Boost: 75% (6/8)

Referenz: JMI OS/065 issue 4 (11-9-64) plus Top Boost OS/010 issue 3 (15-2-65), Werte und Abweichungen in `docs/ac30-reference.md`. Top-Boost-Netz, Mischer, ECC83-Phasendreher, Cut und EL84-Gitterkopplung als ein Knotennetz; 4x EL84 nach Mullard-Tabellenwerten (`docs/reference-data/el84-mullard/`), Kathodenbias 50 R || 250 uF, GZ34-Netzteil mit Drossel und Siebkette, Sag nur aus diesen Bauteilen. Ruhespannungen innerhalb 10 % der gedruckten Werte, 34 W bei 5 % THD, 11,9 V Kathode bei Nennleistung (gedruckt 12,5 V bei 30 W). Kein Master, wie im Original; Bedienung Top Boost, Bass, Treble, Cut. Grenzen: idealer Ausgangsuebertrager mit angenommener Wicklungskapazitaet 200 pF, Normal-/Vib-Kanal fehlen. Hoerabnahme und ASIO-Messung durch Markus offen.

Erledigt: 1, 2, 3, 4, 6, 7. Offen: 5 (Normal-/Vib-Kanal fehlen), 8.

## JCM800 2204: 50% (4/8)

Referenz seit 2026-12-08 (Markus): Modell 2204, 50 W, zwei EL34 (#24). Endstufe `PowerampEL34_2204`: eine EL34 je Gegentaktseite, 3,2-kOhm-Uebertrager (800 Ohm je Roehre), 40 mA Ruhestrom (Gitterspannung -38,71 V mit der Mullard-Tabellen-Kennlinie aus #8), B+ 460 V / Schirmgitterschiene 455 V, Netzteil mit ~60 V Sag bei Vollaussteuerung (tau = R_Quelle * 100 uF). PI, NFB/Presence (100k vom 4-Ohm-Abgriff, 4,7k, 0,1 uF, 22k) und Vorstufe stammen aus der gemeinsamen 1981-Zeichnung fuer 50 W und 100 W. Alle Bauteile gegen die Marshall-Zeichnung "2204 STD Output Stage & PSU" (18-6-89) abgeglichen; Spannungen, Ruhestrom und Uebertragerimpedanz (dort nicht gedruckt) aus Sekundaerquellen (docs/jcm800-2204-output-stage.md). jcm800_2204_tests gruen. ASIO-Gate 48k/128 und Hoerabnahme durch Markus offen, daher Paket 7 offen. Der 2203 (vier EL34, 1,75k) bleibt als Endstufe waehlbar. Seit #29 saettigen beide Uebertrager flussabhaengig (Hammond 1750U/1750N: Lp, Nennleistung, < 1 % Klirr bei 70 Hz); der fruehere 420-V-Begrenzer, der den 2203 auf ~54 W deckelte, ist entfernt (2203 jetzt 112-120 W bei Vollaussteuerung). Hoerabnahme dazu offen. Low-Input-Umschaltung und vollstaendige Originalbedienung offen.

Erledigt: 1, 2, 3, 4. Offen: 5, 6, 7, 8.

## Bluesbreaker BB-1: 63% (5/8)

Zwei verknuepfte Gain-Stufen, Dioden, Tone/Lastnetz modelliert;162 Teilnetzpruefungen. Op-Amp als idealer Verstaerker mit begrenzter Aussteuerung, vereinfachte Ausgangsimpedanz. Vollstaendige Referenzrevision/Bauteilzuordnung offen.

Erledigt: 2, 3, 4, 5, 7. Offen: 1, 6, 8.

## Tube Screamer TS9: 50% (4/8)

288 passive Stock/Clean-Teilnetzfaelle geprueft.22nF im Modell gegen27nF in Orman-Trace noch abzugleichen. Ideale Buffer/vereinfachter Op-Amp, Clean-Mod zusaetzlich zum Original. Keine Gesamtgenauigkeitsquote.

Erledigt: 2, 3, 4, 7. Offen: 1, 5, 6, 8.

## BOSS SD-1: 75% (6/8)

Roland Service Notes03.03.1981 Blatt2. Kopplung, asymmetrische Dioden, Tone und Lastnetz vorhanden.144 passive Referenzfaelle; Buffer/Op-Amp idealisiert, Bias-/Schaltstufen nicht vollstaendig bauteilweise nachgewiesen.

Erledigt: 1, 2, 3, 4, 5, 7. Offen: 6, 8.

## Fuzz Face Ge: 63% (5/8)

Gekoppelte Q1/Q2-KCL, Fuzz, Volume und belasteter Ausgang vorhanden.54 passive Faelle und18 lokale KCL-Punkte. Feste8.2k-Quellimpedanz statt vollstaendig dynamischem Pickup; Germaniumparameter ohne Exemplar-/Temperaturstreuung.

Erledigt: 2, 3, 4, 5, 7. Offen: 1, 6, 8.

## Rangemaster: 88% (7/8)

Alle neun R/C/Q-Positionen der festen GGG2003-Referenz zugeordnet; gekoppelter Transistor-/BOOST-/Ausgangs-/Lastsolver produktiv. C3 liegt explizit an idealer Batterie. Nominale Germaniumparameter, Potikennlinie und ideale Versorgung bleiben deklarierte Naeherungen. Erledigt:1,2,3,4,5,6,7. Offen:8 (Originalgeraet-/Hoerabnahme). Details docs/releases/0.9.10.md.

## Beleggrenzen

Quellstand: src/dsp/circuits; historische Teilbelege task/work/verification-2300/circuit-coverage.md und dort genannte Berichte. Aktuelle Amps: verification-3718/asio-stream-results.json. Pedale: verification-3731/pedal-stream-results.json (5/5 bestanden, null gemessene DSP-Deadline-Ueberschreitungen, groesster Callback1284.9us bei2666.7us Frist). Vorhandene Teilnetzfehler im Bereich0.00027–0.11% beschreiben nur die jeweils verglichenen mathematischen Teilmodelle, nicht die Abweichung vom Originalgeraet. Vierfaches Oversampling,16-Sample-Reglerglättung, fittierte Roehren-/Transistormodelle, vereinfachte Trafos/Versorgung und Cabinet-IRs sind methodische Naeherungen. Physikalische Gesamtfehlergrenzen sind nicht ermittelt.

## Rangemaster 0.9.10 — complete nominal schematic network

Pinned source: JD Sleep/GGG Rangemaster PNP Positive Ground 2003-04-19 (task/work/verification-3731/rangemaster-reference.pdf). R1 470k rail/base, R2 68k base/ground, R3 10k log collector/rail with output wiper, R4 3.9k emitter/ground, C1 5nF input/base, C2 10nF wiper/output, C3 47uF rail/ground, C4 47uF emitter/ground, Q1 PNP. All nine R/C/Q positions accounted for without relocation. J1/J2 are input/output boundaries, Sw1 ideal bypass. B1 ideal -9V battery is an explicit boundary approximation.

C3 is directly across ideal B1: voltage is clamped and current zero at constant voltage. Its companion is explicit; no invented battery series resistor. Q1 uses reciprocal Ebers-Moll currents: alphaF*IsF=alphaR*IsR, IsF20nA, IsR2uA, betaF85, Vt27.1425mV. These inherited nominal germanium parameters are NOT measured OC44 device data. Both junctions feed base, emitter and collector KCL together; the old one-way collector clamp and erroneous fixed base-leakage injection are replaced. C2, physical pot and connected amp Rleak/Rstopper/Cin are solved in the same network; RigManager no longer double-counts the passive load. Trapezoidal integration, double precision, damped Newton, 1pA node-residual target, bounded64 iterations (normal convergence early).

Boundaries: ideal battery/source, ideal bypass/jacks, inherited polynomial log-pot approximation, fixed transistor parameters without temperature/unit spread, no transistor junction charge/Early-effect calibration. Exact accuracy against real hardware remains unknown. Technical nominal-network completion is not human hearing acceptance; UI88% keeps final hearing/reference-hardware package open.

Independent six-node numerical finite-difference solution vs reduced product solver: 2000 samples,0.8V/997Hz, BOOST0.8,10k load +34k stopper +120pF; max node deviation0.228microV, reference max KCL0.199pA.48 stress cases:4rates44.1/48/96/192k,3loads1k/10k/1M,4wiper positions,2V/997Hz, all converged, finite, C3 current0. Output mute at fixed zero wiper. Instant wiper jumps correctly preserve C2 charge rather than erase it; UI parameter smoothing remains enabled.

Model reference: https://ngspice.sourceforge.io/docs/ngspice-manual.pdf (BJT/Ebers-Moll). This is a mathematical network comparison, not SPICE device calibration. Raw evidence: task/work/verification-3733 and work/check_rm_reference.py.


## Update 0.9.12 — Bluesbreaker combo selected
Markus confirmed the combo including tremolo. Speed, Intensity and footswitch now
control the reference-routed Normal-channel network; eight amp knobs. 6/8 work
packages (75%), with full component mapping and original-reference acceptance open.
See [release 0.9.12](releases/0.9.12.md) for nominal device curves, scan uncertainties,
multirate/base-feedback approximation and the still-open original 2x12 cabinet.


## Update 0.9.13 — original cabinet configuration, source correction

Bluesbreaker remains75% (6/8). Tremolo driver corrected180k to680k from the pinned drawing. Four damaged scan labels remain open. Factory cabinet is now open2x12Alnico, using a documented modern-Blue proxy and nominal open-back radiation. No exact historical cabinet measurement or nonlinear-device validation is claimed. Source audit: docs/reference-data/bluesbreaker-source-audit.md; delivery: docs/releases/0.9.13.md.
