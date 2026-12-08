# Fender AB763 Deluxe Reverb: Schaltplanposition -> Modell

Stand: 2026-12-08, Issues #13 (gekoppeltes Netz im Produktpfad), #14 (Netzteil),
#15 (diese Tabelle), #30 (Normal-Kanal), #31 (Tremolo), #32 (Original-Federhall). Fender-Schaltplaene tragen keine Bauteilnummern; die
Positionen sind daher als Roehrenstufe plus Funktion und gedruckter Wert
angegeben.

## Referenzen

- **[S]** Fender Deluxe Reverb AB763, Schaltplan, mit Spannungsangaben
  (Annotation R. Robinette, robrobinette.com, "Fender Deluxe Reverb AB763").
  Bezugsspannungen dort: A ~420 V, B 415 V, C 325 V, D 280 V, Bias -35 V.
  Fender-Spannungstabellen haben +-20 % Toleranz.
- **[H]** Hoffman Amps, AB763 Deluxe Reverb Layout/Stueckliste
  (Netzteilkondensatoren 2x16 uF an A, 16 uF an B/C/D, 10k-Siebwiderstaende).
- **[L]** sluckey.com AB763-Layout (Zweitquelle fuer PI- und Netzteilwerte).
- **[D]** Hammond 194A (Ersatz fuer Fender 125C3A): 4 H, 167 Ohm, 60 mA DC.
- **[R]** RCA 6V6GT-Datenblatt, Klasse AB1 Gegentakt, Ruhewerte (Schirmgitter-
  zu Anodenstrom 4 mA : 70 mA fuer das Paar).
- **[K]** Koren-Parameter 12AT7 (mu 60, Kp 300, Kvb 300, Kg1 460, Ex 1.35).
- **[A]** Accutronics Teilenummern- und Spulentabellen (amplifiedparts.com "Accutronics
  Products and Specifications", "Spring Reverb Tanks Explained and Compared"; sound-au.com
  "Care and Feeding of Spring Reverb Tanks", Tabellen 1, 3, 4): 4AB3C1B = Typ 4, Eingang A
  8 Ohm @ 1 kHz (0.81 Ohm DC, 1.27 mH, 28 mA RMS Nennstrom), Ausgang B 2250 Ohm (200 Ohm DC,
  270 mH, typ. 6.5 mV RMS), Abklingcode 3 = lang 2.75-4.0 s, Federlaufzeiten 33/37/41 ms,
  10 dB Aussteuerreserve ueber Nennstrom.
- **[V]** Valimaki, Parker, Abel, "Parametric spring reverberation effect", JAES 58 (7/8), 2010
  (gestreckte Allpasskaskade als Dispersionsmodell).
- **[N]** Neon-Glimmlampen NE-2-Klasse (Herstellerdaten, z. B. NE-2U: Zuenden 75-135 V,
  Brennspannung 60-105 V bei 2 mA); CdS-Optokoppler Vactrol VTL5C1/C3/C4 (Ansprech-/Abfallzeiten).

## Netzteil (`poweramps/AB763PowerSupply.h`)

| Schaltplanposition | Wert | Modell | Quelle |
|---|---|---|---|
| Netztrafo 125P1A, Hochspannung | 330-0-330 VAC (117 VAC Netz) | `highVoltageRms`, `mainsRms` | [S] |
| Netztrafo, Wicklungswiderstand | nicht gedruckt | `windingResistance` = 75 Ohm, **gefittet** auf Knoten A = 420 V | [S] |
| Gleichrichter V7 GZ34 | Roehre | `BassmanPowerSupply::gz34Anode` (beide Anoden) | Bassman-Modell |
| Knoten A, Siebelko | 2 x 16 uF parallel | 32 uF, trapezoidal | [H] |
| Drossel 125C3A | 4 H, 167 Ohm | `chokeHenries`, `chokeResistance` | [D] |
| Knoten B (Schirmgitter, V3-Treibertrafo) | 16 uF | Ladder-Knoten B | [H] |
| Widerstand B -> C | 10 k | Ladder | [S][H] |
| Knoten C (PI) | 16 uF | Ladder-Knoten C | [H] |
| Widerstand C -> D | 10 k | Ladder | [S][H] |
| Knoten D (Vorstufen) | 16 uF | Ladder-Knoten D | [H] |
| Biasnetz (Bias-Gleichrichter, Balance-/Bias-Poti, Siebung) | -35 V | ideale Quelle `biasVoltage` | [S] |

Vorhergesagt (nicht gefittet), gemessen im Test `ab763_tests`:
B 417.1 V, C 332.0 V, D 279.5 V gegen 415 / 325 / 280 V aus [S].

## Vorstufe Vibrato-Kanal (`preamps/BlackfacePreamp.h`, `preamps/AB763CoupledSystem.h`)

| Schaltplanposition | Wert | Modell |
|---|---|---|
| Input 1, Gitterwiderstaende | 2 x 68 k (parallel 34 k), 1 M Gitterableitung | `AB763TriodeStage` V2a, Rg 34 k |
| V2a 12AX7 Anode / Kathode | 100 k / 1.5 k \|\| 25 uF | `AB763TriodeStage` (Newton, double) |
| Klangregelung | 100 k Slope, 250 pF, 0.1 uF, 0.047 uF, Treble 250 k, Bass 250 k, Mitte fest 6.8 k (kein Middle-Poti) | `ToneStack` Blackface |
| Volume + Bright | 1 M, 47 pF | Volume-Teiler mit Bright-Kondensator |
| V2b 12AX7 Anode | 100 k | `AB763CoupledSystem` |
| V1b / V2b gemeinsame Kathode | 820 Ohm \|\| 25 uF | Knoten A im gekoppelten Netz |
| V2b Auskopplung | 0.02 uF | C20n |
| Hallsendung zu V3 | 500 pF, 1 M | Csend / Rsend (V3-Gitter belastet Netz) |
| Trockenzweig zu V4b | 3.3 M \|\| 10 pF | Rdry / Cdry |
| V4a Anode, Auskopplung | 100 k, 0.003 uF | Crev |
| Reverb-Poti, Nasszweig | 100 k, 470 k | REVERB-Regler, Tank auf V4a (#32) |
| V4b Gitterableitung | 220 k | im Netz |
| V4a / V4b gemeinsame Kathode | 820 Ohm \|\| 25 uF | Knoten E |
| V4b Anode, Auskopplung | 100 k, 0.1 uF | Knoten X |
| Tremolo-Intensity mit LDR | 50k-RA, LDR am Schleifer | Knoten X nach Masse (#31) |
| Mischwiderstaende | 220 k (Vibrato), 220 k (Normal) | Knoten Y |
| Normal-Kanal V1b Auskopplung | 0.047 uF | C47n, Knoten N1 |
| PI-Eingangskondensator | 0.001 uF | Cpi, Knoten Z |
| Anodenwiderstaende V1b, V2b, V4a, V4b | 100 k an Knoten D | `getSupplyCurrent()` speist Knoten D |

Knoten Z ist im Komplettpfad nicht mehr mit 1 M nach Masse abgeschlossen: der
PI loest sein Eingangsgitter mit dem Thevenin-Ersatz des Netzes
(`getVzOpen`, `getZDrivingPointResistance`) und gibt den Strom ueber die
1-M-Rueckfuehrung zum Tail sowie Gitterstrom zurueck (`commitOutputNetwork`).

## Normal-Kanal (`preamps/BlackfacePreamp.h`, #30)

| Schaltplanposition | Wert | Modell |
|---|---|---|
| Input 1 / Input 2 | 2 x 68 k, 1 M | Eingang 1: 34 k, 1 M; Eingang 2: Teiler V/2, 136 k (`setInputChannel`, RigManager-Eingangsnetz) |
| V1a 12AX7 Anode / Kathode | 100 k / 1.5 k \|\| 25 uF | `AB763TriodeStage` (wie V2a), Knoten D |
| Klangregelung | 100 k Slope, 250 pF, 0.1 uF, 0.047 uF, 6.8 k, Treble/Bass 250k-A | eigener `ToneStack` Blackface (NORMAL TREBLE/BASS) |
| Volume | 1M-A, **kein** Bright-Kondensator | Teiler volume^2 auf das V1b-Gitter |
| V1b, 0.047 uF, 220 k | siehe Vorstufe Vibrato-Kanal | bestehend im gekoppelten Netz |

Eingangswahl im Plugin: Vibrato 1, Normal 1, beide (Y-Kabel), Vibrato 2, Normal 2. Normal
(V1a, V1b) und Vibrato (V2a, V2b, V4b) kommen gegenphasig an den Mischwiderstaenden an; mit
Y-Kabel loeschen sie sich teilweise aus (Test `ab763_channels_tests`).

## Tremolo V5 12AX7 (`preamps/AB763Tremolo.h`, #31)

| Schaltplanposition | Wert | Modell |
|---|---|---|
| V5a Oszillator Anode / Kathode | 220 k an Knoten B / 2.7 k \|\| 25 uF | Newton, 9 Knoten, ~12 kHz Unterrate |
| Phasenschieberkette | 0.02 uF, 0.01 uF, 0.01 uF (Anode -> Gitter) | trapezoidal |
| SPEED | 3M-RA + 100 k nach Masse am 0.02/0.01-Knoten | Reverse-Audio 10 %/90 % |
| Gitterableitungen | 2 x 1 M zum Fussschalterknoten | |
| Vibrato-Pedal | geschlossen = an; offen: 2.2 M an -55 V | -55 V als ideale Quelle (Biasabgriff vor dem Bias-Poti) |
| V5b Treiber | Gitter am 0.02/0.01-Knoten, Kathode 100 k \|\| 25 uF, 10 M an B | |
| Neonlampe + 100 k Last an B | Roach | Zuenden 70 V, Brennen 55 V + 5 k (Annahme, NE-2-Klasse [N]) |
| LDR | Roach | 10 k bei 1 mA Neonstrom, Exponent 0.8, 5 M dunkel, 5 ms / 40 ms (Annahme [N]) |
| INTENSITY | 50k-RA ueber Knoten X, LDR am Schleifer nach Masse | Rang-1-Update der Netzmatrix je Sample |

Ergebnis aus der Schaltung: 4.2 Hz (SPEED 0) bis 11.5 Hz (SPEED 10), 7.8 Hz in Mittelstellung;
Modulationstiefe bei INTENSITY 10 etwa 10 dB, bei 5 etwa 6 dB. Gegenprobe zur Neonannahme:
Robinettes Tabelle 345 V Treiberanode, 17 V Kathode (0.17 mA): 415 - 17 - 55 = 343 V. Fuer die
Fender-Roach gibt es kein Datenblatt; Neon- und LDR-Werte sind die groesste Unsicherheit.

## Federhall (`preamps/AB763CoupledSystem.h`, `reverb/SpringTank4AB3C1B.h`, #32)

| Schaltplanposition | Wert | Modell | Quelle |
|---|---|---|---|
| V3 12AT7, beide Haelften parallel | 2.2 k \|\| 25 uF, 1 M Gitter, 500 pF | bestehender Treiber im Netz, Anode jetzt an Knoten B | [S] |
| TR4 125A20B | 53.385 : 1, 1.5 k Primaer-DC, 25 H | wie bisher (Ersatzwerte) | Code |
| Tank-Eingangsspule (Sekundaerlast) | 8 Ohm @ 1 kHz | 0.81 Ohm + 1.27 mH, auf die Primaerseite gespiegelt (R-L-Zweig) | [A] |
| Tank 4AB3C1B | 2 Federn, lang | Wellenleiter je Feder, 33 ms und 41 ms (Annahme: welche zwei der drei Laufzeiten), 40 gestreckte Allpaesse a = 0.6, Uebergang 4.4 kHz, T60 3.4 s (tief) / 1.7 s (4.4 kHz) | [A][V] |
| Uebertragung | 6.5 mV typ. bei 28 mA | 0.232 V/A, RMS-Mittel bei 1 kHz | [A] |
| Saettigung Eingangswandler | 10 dB Reserve | tanh bei 125 mA Spitze (Form angenommen) | [A] |
| Ausgangsspule -> V4a-Gitter | 2250 Ohm, 220 k Ableitung | Spannungsquelle (220 k >> Spulenimpedanz), 200 Hz Hochpass | [A][S] |
| Reverb-Poti, 470 k | 100k-L | REVERB-Regler des Plugins (beim AB763 ist das AKG BX20 aus) | [S] |
| Reverb-Pedal | offen = an, geschlossen erdet V4a-Gitter | `setReverbFootswitch` | [S] |

Der Tank laeuft mit hoechstens 48 kHz (bei 4x: Anti-Alias-Tiefpass 6 kHz, Mittelwert, lineare
Interpolation, Tiefpass). Der Fender-Treiber treibt 100-600 mA in die Spule, weit ueber den
Nennstrom; der Wet-Anteil haengt daher an der Saettigungsannahme. Auch bei REVERB 0 laeuft der
Tank und koppelt schwach ueber die gemeinsame V4a/V4b-Kathode ein (wie im Original).

## Phasenumkehrstufe V6 12AT7 (`poweramps/PhaseInverterAB763.h`)

| Schaltplanposition | Wert | Modell | Quelle |
|---|---|---|---|
| Anodenwiderstaende | 82 k / 100 k an Knoten C | `kR82k`, `kR100k` | [S][L] |
| Gemeinsame Kathode | 470 Ohm | `kRk` | [S][L] |
| Tail | 22 k zum Gegenkopplungsknoten | `kRtail` | [S][L] |
| Gitterableitungen beider Gitter | 1 M zum Tail-Knoten | `kRgrid` (Bootstrap) | [S][L] |
| Gitter 2 nach Gegenkopplungsknoten | 0.1 uF | `kCgrid2` | [S][L] |
| Gegenkopplungsknoten nach Masse | 47 Ohm | `kRshunt` | [S][L] |
| Gegenkopplung vom 8-Ohm-Abgriff | 820 Ohm | `kRfb`, im Newton ohne Einheitsverzoegerung | [S][L] |
| Auskopplung zu den 6V6 | 2 x 0.1 uF | `kCout` | [S][L] |
| Gitterableitung 6V6 zum Bias | 2 x 220 k | `kRpower` | [S][L] |
| Gitterstopper 6V6 | 2 x 1.5 k | `kRstopper`, Gitterstrom quadratisch 1 k | [S][L] |
| Roehre 12AT7 | beide Haelften | Koren-LUT, Parameter [K] | [K] |

## Endstufe (`AB763Amplifier.h`, `poweramps/Poweramp6V6.h`)

| Schaltplanposition | Wert | Modell |
|---|---|---|
| V8/V9 6V6GT Anoden | Knoten A | `compute6V6CurrentAtGridExact` (bestehendes generisches 6V6-Gesetz) |
| 6V6-Schirmgitter | Knoten B | Strom = 4/70 des Anodenstroms [R] |
| Ausgangstrafo 125A1A | 6.6 k : 8 Ohm | `OutputTransformer` (generisch, Saettigung 320 V) |
| Lautsprecher 1 x 12" | 8 Ohm | bestehende Lautsprecher-/Boxenkette des Plugins |
| Hallreverb-Treiber V3 12AT7 + Trafo, Tremolo V5 | an Knoten B | Strom aus `getDriverSupplyCurrent()` (V3 und V5) |

## Offen (nicht oder nur ersatzweise modelliert)

- **Tank und Roach**: nicht gegen ein Originalteil gemessen. Federlaufzeiten (welche zwei),
  Dispersion, Hochtonabklingen, Saettigungsform, Neon- und LDR-Kennwerte sind Annahmen auf
  Datenblattbasis (siehe oben). TR4 Primaer-DC 1.5 k und 25 H bleiben Ersatzwerte.
- **Biasnetz**: ideale -35-V-Quelle statt Biasgleichrichter mit Siebung und
  Balance-/Bias-Poti; der -55-V-Abgriff fuer das Tremolo ist ebenfalls ideal.
- **6V6GT-Kennlinie, Ausgangstrafo, Lautsprecher**: bestehende generische
  Modelle; Schirmgitterstrom ueber festes Verhaeltnis statt Tetrodengesetz.
- **Netztrafo**: Wicklungswiderstand gefittet, keine Streuinduktivitaet;
  Heizwicklung und Netzschalter/Standby nicht modelliert.
- **Kopplung Netzteil**: Laststroeme gehen mit einem Sample (5.2 us bei 192 kHz)
  Verzoegerung in die Siebkette ein.
- **Originalgeraetabgleich und Hoerabnahme** stehen aus (Arbeitspaket 8).
