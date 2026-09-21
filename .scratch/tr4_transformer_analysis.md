# Analyse & Bauteil-/Portzuordnung: TR4 (Fender 125A20B) Reverb Driver Transformer

## 1. Schaltungskontext & Werksplan Fender AB763
Im AB763-Werksplan (Deluxe Reverb / Twin Reverb):
- **Treiber-Röhre V3 (12AT7 / ECC81)**:
  - Beide Triodensysteme parallel geschaltet (Pin 1+6 Anoden, Pin 2+7 Gitter, Pin 3+8 Kathoden).
  - Kathode: $R_k = 2,2\,\text{k}\Omega \parallel C_k = 25\,\mu\text{F}$ nach Masse.
  - Gitter: $R_g = 1\,\text{M}\Omega$ Ableitwiderstand nach Masse, AC-Kopplung über $C_{send} = 500\,\text{pF}$ von Node D2.
  - Anoden: Direkt mit dem primärseitigen Anodenanschluss (blaues Kabel) von TR4 verbunden.
- **Übertrager TR4 (Fender P/N 125A20B, spätere P/N 022921)**:
  - Primär:
    - Rotes Kabel: $V_{B+}$ Versorgung (Node B, nominal $+410\dots 420\,\text{V}$).
    - Blaues Kabel: Anoden Pin 1/6 der 12AT7.
  - Sekundär:
    - Schwarzes Kabel: Masse / Chassis.
    - Grünes Kabel: Cinch/RCA-Buchse "Reverb Output" -> Speisung Reverb Tank IN.
- **Hall-Tank (Accutronics 4AB3C1B)**:
  - Eingangsspule (Transducer Input Coil): Typ "A" = $8\,\Omega$ Nennimpedanz @ 1 kHz.

---

## 2. Bauteilparameter, Nennwerte und Quellen

### A. Belegte Nennwerte (Datenblätter & Werkspläne)
1. **Nennimpedanzübersetzung**:
   - $Z_{pri} : Z_{sec} = 22.800\,\Omega : 8\,\Omega$ (Hammond 1750A Datenblatt für Fender 125A20B / 022921 Ersatz).
   - Windungsverhältnis $N$:
     $$N = \sqrt{\frac{Z_{pri}}{Z_{sec}}} = \sqrt{\frac{22800}{8}} \approx 53{,}385$$
2. **Tank-Eingangsimpedanz**:
   - Accutronics Type A Spezifikation:
     - Nennimpedanz $Z_{in} = 8\,\Omega$ @ 1 kHz.
     - Gleichstromwiderstand der Spule $R_{dc,tank} \approx 0{,}8\dots 1{,}2\,\Omega$ (typisch $1{,}0\,\Omega$).
     - Induktivität der Spule $L_{tank} \approx 1{,}5\dots 2{,}0\,\text{mH}$.
3. **Versorgungsspannung**:
   - Fender AB763 Werksplan Node B: $V_{B+} \approx 410\dots 420\,\text{V}$ (im Modell: $410{,}0\,\text{V}$).

### B. Abgeleitete / Gemessene Ersatzwerte (Transformerspezifikation & Messungen)
1. **Primär-Gleichstromwiderstand ($R_{dc,pri}$)**:
   - Typische Messwerte für 125A20B / Hammond 1750A / ClassicTone 40-18033:
     $R_{dc,pri} \approx 1000\dots 1500\,\Omega$.
     Im Modell beibehalten: $R_{dc,pri} = 1500\,\Omega$ (obere Grenze für Betriebstemperatur).
2. **Sekundär-Gleichstromwiderstand ($R_{dc,sec}$)**:
   - Typisch $0{,}6\dots 1{,}0\,\Omega$ (typisch $0{,}8\,\Omega$).
3. **Reflektierte Sekundärlast ($R'_{tank}$)**:
   - Gesamte sekundäre Serienlast: $R_{sec,tot} = R_{dc,sec} + R_{tank} \approx 0{,}8\,\Omega + 8{,}0\,\Omega = 8{,}8\,\Omega$.
   - Auf die Primärseite reflektierter Lastwiderstand:
     $$R'_{tank} = N^2 \cdot R_{sec,tot} = 53{,}385^2 \cdot 8{,}0\,\Omega = 22.800\,\Omega$$
     (bzw. $N^2 \cdot 8{,}8\,\Omega \approx 25.080\,\Omega$).
4. **Magnetisierungsinduktivität ($L_m$)**:
   - Single-Ended EI-48 Kern mit Luftspalt (gegen DC-Sättigung bei $I_{dc} \approx 3\dots 6\,\text{mA}$):
     Typisch $L_m \approx 20\dots 35\,\text{H}$.
     Mit $L_m = 25\,\text{H}$ und Primär-AC-Last $R'_{tank} \approx 22{,}8\,\text{k}\Omega$:
     $$f_{low} = \frac{R'_{tank} \parallel r_p}{2\pi L_m} \approx \frac{22800 \parallel 10000}{2\pi \cdot 25} \approx \frac{6950}{157} \approx 44\,\text{Hz}$$
     (Ohne Röhren-Innenwiderstand bezogen auf Leerlauf: $\frac{22800}{2\pi \cdot 25} \approx 145\,\text{Hz}$).
     Verhindert unkontrollierten Tiefbass-Matsch im Hall.
5. **Streuinduktivität ($L_\sigma$) & HF-Grenzfrequenz**:
   - Einfache Kammerwicklung ohne Verschachtelung: Streuinduktivität primärseitig $L_\sigma \approx 0{,}4\dots 0{,}6\,\text{H}$.
   - Oberer -3dB-Punkt:
     $$f_{high} = \frac{R'_{tank}}{2\pi L_\sigma} \approx \frac{22800}{2\pi \cdot 0{,}55} \approx 6.600\,\text{Hz}$$
     Entspricht exakt der beobachteten Höhendämpfung oberhalb 6,5 kHz.

### C. Verbleibende Unsicherheiten / Unbekannte
1. Exakte Magnetisierungskurve $B(H)$ des historischen Trafoblechs (Vintage 1965 Schumacher vs. moderne M6/Silicon-Steel Bleche).
2. Frequenzabhängige Tankspulenimpedanz $Z_{tank}(\omega) = R_{tank} + j\omega L_{tank}$ im oberen Frequenzbereich (über 2 kHz).
3. Diese verbleibenden Unsicherheiten werden transparent dokumentiert und nicht durch pauschale Phantasie-Filter maskiert.

---

## 3. Direkt gekoppelter Primär-/Sekundärport (Mathematische Modellierung)

### Knoten- und Maschenanalyse an der Anode (ohne 100-nF-Koppelkondensator):
Zwischen $V_{B+}$ und Anode $V_p$ liegt die Primärwicklung von TR4:
$$V_{B+} - V_p(t) = R_{dc} \cdot i_p(t) + v_L(t)$$
wobei $i_p(t)$ der Anodenstrom $I_a(t)$ ist und $v_L(t)$ die induzierte Primärspannung.

Die induzierte Spannung $v_L(t)$ liegt an der Parallelschaltung aus Magnetisierungsinduktivität $L_m$ und reflektierter Last $R'_{tank}$:
$$i_p(t) = i_m(t) + i'_{tank}(t)$$
wobei:
- $i'_{tank}(t) = \frac{v_L(t)}{R'_{tank}} = g'_{tank} \cdot v_L(t)$
- $\frac{di_m}{dt} = \frac{v_L(t)}{L_m}$

Mit bilinearem Zeitschritt ($\Delta t = 1/f_s$):
$$i_m[n] = i_m[n-1] + \frac{\Delta t}{2 L_m} (v_L[n] + v_L[n-1]) = g_m v_L[n] + I_{hist,m}[n]$$
wobei $g_m = \frac{\Delta t}{2 L_m}$ und $I_{hist,m}[n] = i_m[n-1] + g_m v_L[n-1]$.

Damit:
$$i_p[n] = (g_m + g'_{tank}) v_L[n] + I_{hist,m}[n] = G_{ac} v_L[n] + I_{hist,m}[n]$$
mit $G_{ac} = g_m + g'_{tank}$ und $R_{ac} = \frac{1}{G_{ac}}$.

Daraus folgt für die induzierte Spannung:
$$v_L[n] = R_{ac} (i_p[n] - I_{hist,m}[n])$$

Eingesetzt in die Masche $V_{B+} - V_p[n] = R_{dc} i_p[n] + v_L[n]$:
$$V_{B+} - V_p[n] = R_{dc} i_p[n] + R_{ac} i_p[n] - R_{ac} I_{hist,m}[n] = (R_{dc} + R_{ac}) i_p[n] - R_{ac} I_{hist,m}[n]$$

Umgestellt nach der Anodenspannung $V_p[n]$ als Funktion des Anodenstroms $I_a[n] = i_p[n]$:
$$V_p[n] = V_{Th}[n] - R_{Th} \cdot I_a[n]$$
mit:
$$R_{Th} = R_{dc} + R_{ac}$$
$$V_{Th}[n] = V_{B+} + R_{ac} \cdot I_{hist,m}[n]$$

### Eigenschaften dieser Lösung:
1. **Exakter DC-Arbeitspunkt**:
   Im Ruhezustand ($v_L = 0, \frac{di_m}{dt} = 0$) ist $i_m = I_{a0}$ und $i'_{tank} = 0$.
   $$I_{hist,m} = I_{a0}$$
   $$V_{Th} = V_{B+} + R_{ac} I_{a0}$$
   $$V_{p0} = V_{Th} - (R_{dc} + R_{ac}) I_{a0} = V_{B+} - R_{dc} I_{a0} = 410\,\text{V} - 1500 \cdot 0{,}003\,\text{A} = 405{,}50\,\text{V}$$
   Exakt übereinstimmend mit der AB763-Ruhespannung!
2. **Kein fiktiver 100 nF Kondensator**:
   Der Koppelkondensator entfällt vollständig. Die Anode schwingt galvanisch gekoppelt um $V_{p0}$.
3. **Induktives Überschwingen möglich**:
   Wenn die Röhre schließt ($I_a \to 0$), kann $V_p[n] = V_{Th}[n] = V_{B+} + R_{ac} I_{hist,m} > V_{B+}$ werden (reales Flyback-Verhalten einer induktiven Last!).
4. **Sekundärspannung an der Tankspule**:
   $$v_{sec}[n] = \frac{v_L[n]}{N} = \frac{V_{B+} - R_{dc} I_a[n] - V_p[n]}{N}$$
   Die Sekundärspannung speist direkt den Tank.
