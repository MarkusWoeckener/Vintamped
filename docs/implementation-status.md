# Implementierungsstand0.9.8

Gleich gewichtete Arbeitspakete, keine Bauteilquote, Klangtreue oder physikalische Fehlerquote. Teilweise/offen zaehlt0. Acht Pakete je Modell; Anzeige rundet auf ganze Prozent. Die Zahl misst weder Aufwand noch Originaltreue. Vollstaendige Bauteilabdeckung ist derzeit bei keinem Modell nachgewiesen.

1. Referenz und Variante festgelegt
2. Eingangsnetz implementiert
3. Nichtlinearer Kern implementiert
4. Klang-/Ausgangsnetz implementiert
5. Originalbedienelemente vollstaendig
6. Alle Bauteile einzeln zugeordnet
7. Produktiver Echtzeitpfad48k/128 geprueft
8. Gesamtmodell gegen Referenz und gehoert abgenommen

## Blackface Deluxe AB763: 63% (5/8)

AB763 Deluxe: Referenz im bisherigen Audit. Ein Kanal; Tremolo und Normal-Kanal fehlen. AKG BX20 statt Originaltank. V4/PI gekoppelt; Roehrenkennlinien und Netzteil bleiben Modelle.

Erledigt: 1, 2, 3, 4, 7. Offen: 5, 6, 8.

## Tweed Bassman 5F6-A: 63% (5/8)

5F6-A Originalscan im Audit2317. Zweiter Kanal auf Null; statische Quellimpedanz im270k-Mischer. Generischer PI/6L6- und Uebertragermodell-Anteil. Zweite Lautstaerke fehlt; Zusatz-Master.

Erledigt: 1, 2, 3, 4, 7. Offen: 5, 6, 8.

## JTM45 / Bluesbreaker: 63% (5/8)

jtm45tr.gif im Audit2317. PI/KT66-Gitterkopplung implementiert. PI-Versorgung0.975*B+ ist Naeherung. Zweiter Eingangskanal und Tremolo des referenzierten Combo-Plans fehlen; Zusatz-Master.

Erledigt: 1, 2, 3, 4, 7. Offen: 5, 6, 8.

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

## Rangemaster: 75% (6/8)

GGG/JD Sleep19.04.2003 als feste Modellreferenz (Nachzeichnung, kein Werksplan). Ein BOOST-Poti. Germanium-BJT, Cin/Ce/Cout und Lastmodell vorhanden; Ausgangsimpedanz im aktiven Kleinsignal angenaehert, keine vollstaendige Rueckwirkung im Grosssignal.

Erledigt: 1, 2, 3, 4, 5, 7. Offen: 6, 8.

## Beleggrenzen

Quellstand: src/dsp/circuits; historische Teilbelege task/work/verification-2300/circuit-coverage.md und dort genannte Berichte. Aktuelle Amps: verification-3718/asio-stream-results.json. Pedale: verification-3731/pedal-stream-results.json (5/5 bestanden, null gemessene DSP-Deadline-Ueberschreitungen, groesster Callback1284.9us bei2666.7us Frist). Vorhandene Teilnetzfehler im Bereich0.00027–0.11% beschreiben nur die jeweils verglichenen mathematischen Teilmodelle, nicht die Abweichung vom Originalgeraet. Vierfaches Oversampling,16-Sample-Reglerglättung, fittierte Roehren-/Transistormodelle, vereinfachte Trafos/Versorgung und Cabinet-IRs sind methodische Naeherungen. Physikalische Gesamtfehlergrenzen sind nicht ermittelt.

## Rangemaster: konkrete Bauteilzuordnung

Quelle: JD Sleep/GGG, Rangemaster PNP Positive Ground, Revision2003-04-19, [historischer Schaltplan](https://schematicheaven.net/effects/ggg_dallas_rangemaster_pnp.pdf). Visuell abgeglichen31.10.2026. SHA2565af59099b44537e7a7538521069ebccc381ca16d6fb1491db00e09f309da3d10. Keine Vermischung mit der2014er GGG-Replica. Die Datei selbst wird nicht im Repo weiterveroeffentlicht.

| Referenz | Wert/Funktion | Produktzuordnung | Grenze |
|---|---|---|---|
| R1 |470k Bias|TrebleBooster::updateParameters,R1|vorhanden|
| R2 |68k Bias|updateParameters,R2|vorhanden|
| R3 |10k Log BOOST|Rc,getWiper,updateOutputCoupling|Poti-Taper angenaehert; jetzt ein UI-Regler|
| R4 |3.9k Emitter|updateParameters,Re|vorhanden|
| C1 |5nF Eingang|G_cin,Ieq_cin|dynamischer Companion|
| C2 |10nF Ausgang|updateOutputCoupling|belasteter Kleinsignal-Ausgang; Grosssignal-Rueckwirkung offen|
| C3 |47uF Versorgung|kein expliziter Eintrag;Vee konstant-9V|offen, nicht als umgesetzt gezaehlt|
| C4 |47uF Emitter|G_ce,Ieq_ce|dynamischer Companion|
| Q1 |Germanium PNP|Basis-/Emitter- und Kollektorloeser|festeOC44-Parameter, vereinfachte Rueckkopplung|

Damit8/9 der R/C/Q-Positionen im Modell wiedergefunden (89% Praesenz, **keine89% Genauigkeit**). B1 ist eine ideale-9V-Quelle; Buchsen sind Ein-/Ausgangsgrenzen, Sw1 ein idealer Bypass in RigManager. Kein Wert fuer Bauteilabdeckung der anderen Modelle wird ohne entsprechende vollstaendige Stueckliste erfunden. Naechste Arbeit: Versorgung und Rueckwirkung am Rangemaster abschliessen, dann pro Amp die fehlenden Kanaele/Originalregler mit eigener Bauteilliste implementieren.
