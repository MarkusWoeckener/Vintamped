# Technische Analyse: Elektrischer Tankeingang & Schnittstelle zur mechanischen Hallantwort (Fender AB763 / Accutronics 4AB3C1B)

## 1. Identifizierter Tanktyp
Im Fender AB763 (Twin Reverb, Deluxe Reverb, Super Reverb) ist werksseitig ein 4-Feder-Halltank verbaut:
- **Hersteller / Typ**: Gibbs Reverb Tank (historisch) bzw. Accutronics **Type 4**, spezifische Modellbezeichnung **4AB3C1B** (Fender Part 022923 / Assembly 064063).

### Aufschlüsselung des Typencodes nach Accutronics-Spezifikation:
- **Digit 1 (`4`)**: Type 4 (Langes 16,75" Chassis, 2 gegenläufige Schraubenfederpaare = 4 Federn gesamt).
- **Digit 2 (`A`)**: **Input Impedance: 8 $\Omega$ nominal bei 1 kHz**.
  - Gleichstromwiderstand (DCR): **$1{,}47\,\Omega \pm 10\%$**.
  - Spuleninduktivität: **$L_{in} \approx 2{,}5\dots 2{,}8\,\text{mH}$** (typisch $2{,}6\,\text{mH}$).
  - Scheinwiderstand: Spezifiziert als $8\,\Omega$ Nennabschluss bei $1\,\text{kHz}$ zur Anpassung an Röhrentreiberübertrager mit ca. 22,8 k$\Omega$ Primärlast (z.B. Fender 125A20B).
- **Digit 3 (`B`)**: **Output Impedance: 2250 $\Omega$ nominal bei 1 kHz**.
  - Gleichstromwiderstand (DCR): $\approx 200\,\Omega \pm 10\%$.
  - Spuleninduktivität: $\approx 200\,\text{mH}$.
  - Angepasst an hochohmige Triodengitter (V4a 12AX7).
- **Digit 4 (`3`)**: Decay Time: Long (2,75 bis 4,0 Sekunden).
- **Digit 5 (`C`)**: Connectors: Input isolated (Masse isoliert), Output grounded (Masse geerdet zum Schutz vor Masseschleifen).
- **Digit 6 (`1`)**: Locking: No lock (keine Transportsperre).
- **Digit 7 (`B`)**: Mounting: Horizontal, open side down (Boden nach unten montiert).

---

## 2. Elektrische Last und Kopplung an TR4 (125A20B)
- **Einfachste belegbare elektrische Last**:
  - Der Sekundärport des Fender 125A20B (Turns Ratio $N = 53{,}385:1$) wird mit der spezifizierten Nennimpedanz von **$R_{sec} = 8{,}0\,\Omega$** abgeschlossen.
  - Hieraus resultiert die reflektierte Primärlast:
    $$R_{ref} = N^2 \cdot R_{sec} = (53{,}385)^2 \cdot 8{,}0\,\Omega = 22799{,}9\,\Omega \approx 22{,}8\,\text{k}\Omega$$
  - Dies entspricht exakt der von Fender und Hammond (1750A) genannten Nenn-Primärlast von $22{,}8\,\text{k}\Omega$.
- **Offene Modellgrenze (Reaktivanteil der Wandlerspule)**:
  - Zwar besitzt die Wandlerspule isoliert gemessen einen DCR von $\approx 1{,}47\,\Omega$ und $L \approx 2{,}6\,\text{mH}$; im magnetischen Kreis des Transducers treten jedoch erhebliche Wirbelstrom- und Eisenkernverluste auf, die den Scheinwiderstand bei höheren Frequenzen dämpfen.
  - Da keine verifizierten Labormessdaten über den Frequenzgang $Z(f)$ des historischen Schumacher-/Gibbs-Systems vorliegen, ist der lineare $8{,}0\,\Omega$ Nennwiderstand die physikalisch sauberste, belegbare Ersatzlast.

---

## 3. Rolle und Einordnung des 6,5-kHz-Filters
- **Keine elektrische Streuinduktivität**:
  - Der im Treiberpfad nachgeschaltete Butterworth-Tiefpass 2. Ordnung bei $6{,}5\,\text{kHz}$ wirkt **nicht** auf die Primärwicklung zurück.
- **Tatsächliche Rolle**:
  - Phänomenologische Approximation der **akustisch-mechanischen Übertragungsgrenze** der Wandleranker und Schraubenfedern.
  - Mechanische Torsionswellen im Federstahl sowie die Massenträgheit der an den Federn angebrachten kleinen Magnetanker dämpfen Frequenzen oberhalb von 5–7 kHz drastisch.
  - Das Filter beschneidet das Anregungssignal vor der Faltung, um unphysikalisch hochfrequentes Scheppern im Modell zu unterbinden.

---

## 4. Rolle und Einordnung des Faktors 0,005 (`kTransducerScale`)
- **Normierung der Faltung**:
  - `PartitionedConvolver` normiert die synthetisierte Impulsantwort intern auf den Spitzenwert $1{,}0$.
  - Die Convolution liefert somit ein Ausgangssignal in derselben Größenordnung wie die Treiberspannung ($\approx 1\dots 3\,\text{V}$).
- **Physikalischer Transducer Insertion Loss**:
  - Reale Accutronics Typ 4 Tanks weisen durch die elektromechanische Doppelwandlung (Spule $\to$ Magnetanker $\to$ Torsionsfeder $\to$ Ausgangsanker $\to$ Recovery-Spule) eine Gesamtdämpfung von **$-46\,\text{dB}$ bis $-52\,\text{dB}$** auf.
  - $1\dots 3\,\text{V}$ RMS am Eingang erzeugen typischerweise **$5\dots 15\,\text{mV}$ RMS** an der hochohmigen $2250\,\Omega$-Ausgangsspule.
  - Ein Faktor von **$0{,}005$ entspricht genau $-46{,}02\,\text{dB}$** ($20 \log_{10}(0{,}005) = -46{,}02$).
  - Der Faktor skaliert das normierte Faltungssignal exakt in das reale Arbeitsfenster des Gitters von V4a (12AX7 Recovery-Stufe).
- **Offene Modellgrenze**:
  - Der absolute mechanische Wirkungsgrad wird als kalibrierte Konstante $0{,}005$ dokumentiert, da herstellerseitig keine isolierten mechanischen Dämpfungsprotokolle für die Gibbs-Federn existieren.
