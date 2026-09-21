# Technische Analyse & Modellgrenzen: Elektrischer Tankeingang & Schnittstelle zur mechanischen Hallantwort (Fender AB763 / Accutronics 4AB3C1B)

## 1. Identifizierter Tanktyp & Nennwerte
Im Fender AB763 (Twin Reverb, Deluxe Reverb, Super Reverb) ist werksseitig ein 4-Feder-Halltank verbaut:
- **Typ**: Accutronics / Gibbs **Type 4**, spezifische Modellbezeichnung **4AB3C1B** (Fender Part 022923 / Assembly 064063).

### Typencode-Aufschlüsselung laut Accutronics-Katalog:
- **Digit 1 (`4`)**: Type 4 (Langes 16,75" Chassis, 2 gegenläufige Schraubenfederpaare = 4 Federn gesamt).
- **Digit 2 (`A`)**: **Input Impedance: 8 $\Omega$ nominal bei 1 kHz**.
- **Digit 3 (`B`)**: **Output Impedance: 2250 $\Omega$ nominal bei 1 kHz**.
- **Digit 4 (`3`)**: Decay Time: Long (2,75 bis 4,0 Sekunden).
- **Digit 5 (`C`)**: Connectors: Input isolated (Masse isoliert), Output grounded (Masse geerdet).
- **Digit 6 (`1`)**: Locking: No lock.
- **Digit 7 (`B`)**: Mounting: Horizontal, open side down.

---

## 2. Elektrische Last und TR4-Sekundärport (Modellgrenzen)
- **Idealisierte Nennlast**:
  - Am Sekundärport des Fender 125A20B ($N = 53{,}385:1$) wird die spezifizierte Nennlast von **$R_{sec} = 8{,}0\,\Omega$** rein resistiv angesetzt.
  - Reflektierte Primärlast:
    $$R_{ref} = N^2 \cdot R_{sec} = (53{,}385)^2 \cdot 8{,}0\,\Omega = 22799{,}9\,\Omega \approx 22{,}8\,\text{k}\Omega$$
- **Offene Grenze (Wandlerimpedanz)**:
  - Ein reales Wandlersystem besitzt einen Spulen-Gleichstromwiderstand sowie induktive und frequenzabhängige Eisen-/Wirbelstromanteile.
  - Ein Serien-RL-Ansatz ($R_{dc} + j\omega L$) ohne Berücksichtigung der magnetischen Kernverluste führt zu unrealistischem Impedanzanstieg ($> 16\,\Omega$ bei 1 kHz). Da herstellerseitig keine verifizierten Labormesskurven $Z(f)$ vorliegen, bleibt der rein resistive 8-$\Omega$-Abschluss als idealisierter Nennersatz und offene Modellgrenze bestehen.

---

## 3. Einordnung des 6,5-kHz-Filters
- **Status**: **Unbelegter heuristischer Modellfilter**.
- **Wirkungsweise**: 2nd-Order Butterworth-Tiefpass bei $6{,}5\,\text{kHz}$, nachgeschaltet auf der Sekundärseite.
- **Abgrenzung**: Er wirkt **nicht** elektrisch auf die Primärwicklung zurück (Einwegpfad). Er stellt keine nachgewiesene Streuinduktivität oder verifizierte akustische Bandgrenze dar, sondern dient als pragmatische Höhendämpfung des Treibersignals vor der Faltung.

---

## 4. Einordnung des Faktors 0,005 (`kTransducerScale`)
- **Status**: **Unkalibrierter heuristischer Skalierungsfaktor (Modellgrenze)**.
- **Zweck**: Der Faltungshall (`SpringTankConvolver`) arbeitet mit einer intern auf Spitzenwert 1.0 normierten Impulsantwort (`PartitionedConvolver.h:262–267`). Die Spitzenwertnormierung definiert keine physikalische Einheitsverstärkung oder Gesamteinfügedämpfung der Faltung.
- Der Multiplikator $0{,}005$ skaliert das Signal heuristisch herab, um das Arbeitsfenster am Gitter der Aufholröhre V4a (12AX7) im mV-Bereich zu halten.
- Mangels quantitativer Messungen der mechanischen Federdämpfung und der elektromechanischen Wandlerwirkungsgrade bleibt dieser Wert ausdrücklich eine unkalibrierte Heuristik.
