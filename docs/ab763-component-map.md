# Fender AB763 Deluxe Reverb: Schaltplanposition -> Modell

Stand: 2026-12-08, Issues #13 (gekoppeltes Netz im Produktpfad), #14 (Netzteil),
#15 (diese Tabelle). Fender-Schaltplaene tragen keine Bauteilnummern; die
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
| Reverb-Poti, Nasszweig | 100 k, 470 k | Poti auf 0 (Tank stumm, s. offen) |
| V4b Gitterableitung | 220 k | im Netz |
| V4a / V4b gemeinsame Kathode | 820 Ohm \|\| 25 uF | Knoten E |
| V4b Anode, Auskopplung | 100 k, 0.1 uF | Knoten X |
| Tremolo-Intensity als Last | 50 k | Knoten X nach Masse |
| Mischwiderstaende | 220 k (Vibrato), 220 k (Normal) | Knoten Y |
| Normal-Kanal V1b Auskopplung | 0.047 uF | C47n, Knoten N1 |
| PI-Eingangskondensator | 0.001 uF | Cpi, Knoten Z |
| Anodenwiderstaende V1b, V2b, V4a, V4b | 100 k an Knoten D | `getSupplyCurrent()` speist Knoten D |

Knoten Z ist im Komplettpfad nicht mehr mit 1 M nach Masse abgeschlossen: der
PI loest sein Eingangsgitter mit dem Thevenin-Ersatz des Netzes
(`getVzOpen`, `getZDrivingPointResistance`) und gibt den Strom ueber die
1-M-Rueckfuehrung zum Tail sowie Gitterstrom zurueck (`commitOutputNetwork`).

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
| Hallreverb-Treiber V3 12AT7 + Trafo | an Knoten B | Ruhestrom aus `getDriverSupplyCurrent()` |

## Offen (nicht oder nur ersatzweise modelliert)

- **Bedienelemente**: Volume, Treble, Bass und Reverb (Reverb steuert den
  Plugin-Hall, nicht den Originaltank) sind vorhanden; Speed, Intensity und
  Vibrato-Fussschalter fehlen mit dem Tremolo. Einen Master hat der AB763
  nicht: der MASTER-Regler des Plugins ist fuer diese Vorstufe ausgeblendet
  und wirkungslos (wie bei Bassman und JTM45).

- **Normal-Kanal**: V1a (Eingang) und Klangregelung/Volume des Normal-Kanals
  fehlen als Signalpfad. V1a geht nur mit seinem Ruhestrom in Knoten D ein;
  V1b ist im gekoppelten Netz ohne Eingangssignal.
- **Tremolo V5 12AX7** (Oszillator, Speed/Intensity, Fussschalter, Optokoppler
  -/Biasmodulation): fehlt. Das Intensity-Poti wirkt nur als 50-k-Last.
- **Original-Federhall** (Accutronics 4AB3C1B, Treiber V3, Ruecklauf zu V4a):
  Tank fehlt; Reverb-Poti des Netzes steht auf 0. Der Plugin-Hall bleibt das
  AKG BX20 nach der Box.
- **Biasnetz**: ideale -35-V-Quelle statt Biasgleichrichter mit Siebung und
  Balance-/Bias-Poti.
- **6V6GT-Kennlinie, Ausgangstrafo, Lautsprecher**: bestehende generische
  Modelle; Schirmgitterstrom ueber festes Verhaeltnis statt Tetrodengesetz.
- **Netztrafo**: Wicklungswiderstand gefittet, keine Streuinduktivitaet;
  Heizwicklung und Netzschalter/Standby nicht modelliert.
- **Kopplung Netzteil**: Laststroeme gehen mit einem Sample (5.2 us bei 192 kHz)
  Verzoegerung in die Siebkette ein.
- **Originalgeraetabgleich und Hoerabnahme** stehen aus (Arbeitspaket 8).
