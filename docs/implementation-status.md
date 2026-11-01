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

## Blackface Deluxe AB763: 63% (5/8)

AB763 Deluxe: Referenz im bisherigen Audit. Ein Kanal; Tremolo und Normal-Kanal fehlen. AKG BX20 statt Originaltank. Produktiver Pfad: einzelne Vorstufen und generischer PI. Das vorhandene gekoppelte AB763-Netz ist noch nicht in RigManager integriert.

Erledigt: 1, 2, 3, 4, 7. Offen: 5, 6, 8.

## Tweed Bassman 5F6-A: 63% (5/8)

Beide V1-Kanaele mit gemeinsamer Kathode, beiden Volumes/Mischern, High/Low und parallelen High-Eingaengen produktiv. Sechs Originalregler; kein Zusatz-Master. Power/Standby/Ground fehlen in dieser Version. 12AY7-Herstellerkennlinien seit0.9.15 und 12AX7 seit0.9.16 kalibriert. Seit0.9.17 V1/V2/Klangregelung/PI/Presence mit gegenseitigen Laststroemen gekoppelt. 5881/Schirmgitter/Trafo/Netzteil und elektrische Vierfach-Lautsprecherlast bleiben offen. Vollstaendige85-Positionen-Inventur als Baseline im Task vorhanden. Details docs/releases/0.9.11.md.

Erledigt:1,2,3,4,7. Offen:5,6,8.

## Bluesbreaker 1962 Tremolo: 75% (6/8)

Beide Eingangskanaele/Loudness, gemeinsame Kathode und Mixer produktiv; High/Low/Parallelwahl. Zusatz-Master entfernt. Tremolo auf Normal-Kanal samt Speed/Intensity/Fussschalter seit0.9.12 produktiv. 680k-Treiber seit0.9.13 abgeglichen; offene Alnico2x12 mit Celestion-Blue-Kurvenproxy. Originalgeraetabgleich und restliche Scanlesarten offen. Mixer-C-Wert im Originalscan schlecht lesbar, nominal500pF. Details docs/releases/0.9.11.md.

Erledigt:1,2,3,4,5,7. Offen:6,8.

## AC30 Top Boost: 50% (4/8)

OS/010 wird genannt; Revision und alle Werte noch nicht abschliessend abgeglichen. Brilliant/Top-Boost-Pfad und Cut vorhanden. Weitere Kanaele/Vibrato fehlen; generischer PI, vereinfachtes Bias-/Netzteilmodell; Zusatz-Master.

Erledigt: 2, 3, 4, 7. Offen: 1, 5, 6, 8.

## JCM800 2203: 63% (5/8)

1981-2203-Referenz, vier EL34 (100W-Schaltung). PI, C18, Gitterstroeme, NFB/Presence bearbeitet. Generische/fittierte Roehrenkennlinien; drei alte Modelltests rot. Low-Input-Umschaltung und vollstaendige Originalbedienung offen.

Erledigt: 1, 2, 3, 4, 7. Offen: 5, 6, 8.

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

## Update0.9.18 � original Bassman input and documented P10Q response
Original jack network now loads the declared source directly; new source-based P10Q response replaces arbitrary narrow Tweed resonators. Bassman remains75%; full5881/supply/switch path is a separate unreleased candidate pending realtime optimization. See releases/0.9.18.md.

## Update 0.9.19 - korrigierte GE-Kennlinienraster und Statusangabe
GE12AX7/GE12AY7 verwenden innen und an der Fortsetzung dieselben Double-Koordinaten. Kleine numerische Randspruenge sind beseitigt. Bassman wird korrekt mit63% (5/8) ausgewiesen: sechs Originalregler vorhanden, Power/Standby/Ground noch nicht geliefert. Die vorige75%-Angabe zaehlte die Originalbedienung voreilig als vollstaendig; keine Funktion wurde entfernt.
