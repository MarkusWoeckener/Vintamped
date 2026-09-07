# ADR 0006: Passive Guitar Pickup, Cable & Volume Pot Interaction with Low-Z Vintage Pedals

* **Status:** Deferred (Minimal Priority)
* **Datum:** 2026-09-07
* **Bezug:** Issue #18 (`.scratch/dsp/issues/18-research-pickup-and-volume-loading.md`)
* **Entscheidung:** Thema zurückgestellt. Vorrang haben die bereits aktiven und klanglich dominanteren Kopplungen Pedal<->Amp (ADR 0004) sowie Amp<->Speaker.

## Kontext

Die Interaktion zwischen einer passiven E-Gitarre und vintage Verzerrer- und Booster-Pedalen (Dallas-Arbiter Fuzz Face, Dallas Rangemaster Treble Booster) gehört zu den klangprägendsten Phänomenen der Rockgeschichte. Der legendäre "Clean-up"-Effekt – bei dem das Zurückdrehen des Lautstärkereglers an der Gitarre von 10 auf 7 den Sound nicht bloß leiser macht, sondern den verzerrten Fuzz schlagartig in einen perlenden, glockigen Clean-Sound verwandelt – beruht auf einer direkten elektromechanischen Wechselwirkung zwischen Tonabnehmer, Kabel, Lautstärkepotentiometer und dem ungepufferten Eingang des Pedals.

In modernen DAW-Umgebungen existiert diese physikalische Verbindung jedoch standardmäßig nicht mehr:
1. **Das physikalische Phänomen:**
   - Ein passiver Tonabnehmer ist kein idealer Spannungsgenerator, sondern ein hochohmiges RLC-Netzwerk ($L_{\text{pu}} \approx 2.2 - 5.0\,\text{H}$, $R_{\text{pu}} \approx 6.0 - 9.0\,\text{k}\Omega$, $C_{\text{pu}} + C_{\text{cable}} \approx 500 - 800\,\text{pF}$).
   - An einer modernen Audio-Interface Hi-Z-Buchse ($R_{\text{in}} \ge 1\,\text{M}\Omega$) arbeitet der Tonabnehmer nahezu im Leerlauf. Er bildet eine ausgeprägte Resonanzspitze im Präsenzbereich ($3.0 - 4.5\,\text{kHz}$) mit hoher Güte ($Q \approx 2.5 - 3.5$) aus.
   - Vintage-Pedale besitzen keinen aktiven Eingangspuffer (wie moderne Boss- oder Ibanez-Pedale mit Emitterfolger):
     - **Dallas-Arbiter Fuzz Face:** Eingangswiderstand $R_{\text{in}} \approx 8.2\,\text{k}\Omega$ bis $10\,\text{k}\Omega$.
     - **Dallas Rangemaster Treble Booster:** Eingangswiderstand $R_{\text{in}} \approx 2.4\,\text{k}\Omega$ bis $4.0\,\text{k}\Omega$.
   - Steckt die Gitarre direkt in einem solchen Pedal, bedämpft dessen niedriger Eingangswiderstand die RLC-Güte drastisch ($Q \ll 0.2$). Die Resonanzspitze bricht vollständig zusammen, wodurch der Grundsound wärmer, runder und mittiger wird.
2. **Das DAW-Dilemma:**
   - Wenn der Anwender ein DI-Signal über ein Audio-Interface aufnimmt, ist die Tonabnehmer-Resonanzspitze bereits fest in der Audiospur "eingebrannt" (Open-Circuit-Frequenzgang).
   - Speist man dieses Signal digital in ein Fuzz-Face-Plugin ein, klingt das Pedal unphysikalisch schrill und harsch, weil die reale Bedämpfung der Gitarrenspule fehlt.
   - Noch gravierender: Dreht man in der DAW den Software-Lautstärkeregler herunter, skaliert dies lediglich die Signalspannung ($V \cdot k$). In der Realität schiebt das Gitarrenpoti jedoch einen beträchtlichen Serienwiderstand ($R_1 \le 125\,\text{k}\Omega$) in den Signalpfad, welcher die Gegenkopplung des Fuzz Face verändert.

## Entscheidungen

### 1. Elektrisches Ersatzschaltbild & Thévenin-Äquivalent

Der passive Gitarren-Schaltkreis besteht aus Generator, Tonabnehmerspule, Streukapazitäten, Gitarrenkabel und Lautstärkepotentiometer:

```
                  +---[ L_pu ]----[ R_pu ]---+
                  |                          |
               (~) V_gen                     +----[ R1 ]-----+-----> V_out (Wiper)
                  |                          |               |
                  +-----------+--------------+               [ R2 ]  Load: R_in
                              |              |               |       (Pedal)
                            [C_pu]        [C_cable]          |
                              |              |               |
GND --------------------------+--------------+---------------+-----> GND
```

#### Schaltungsparameter Standard-Typen:
| Parameter | Vintage Single Coil (Strat '60s) | Modern PAF Humbucker (Les Paul) | P-90 Single Coil |
|---|---|---|---|
| Induktivität $L_{\text{pu}}$ | $2.4\,\text{H}$ | $4.4\,\text{H}$ | $3.5\,\text{H}$ |
| DC-Widerstand $R_{\text{pu}}$ | $6.2\,\text{k}\Omega$ | $8.2\,\text{k}\Omega$ | $7.8\,\text{k}\Omega$ |
| Tonabnehmer-Kapazität $C_{\text{pu}}$ | $110\,\text{pF}$ | $140\,\text{pF}$ | $120\,\text{pF}$ |
| Kabelkapazität $C_{\text{cable}}$ (3m / 10ft) | $450\,\text{pF}$ | $450\,\text{pF}$ | $450\,\text{pF}$ |
| Gesamtkapazität $C_{\text{tot}}$ | $560\,\text{pF}$ | $590\,\text{pF}$ | $570\,\text{pF}$ |
| Lautstärkepotentiometer $R_{\text{pot}}$ | $250\,\text{k}\Omega$ (Audio / Log) | $500\,\text{k}\Omega$ (Audio / Log) | $500\,\text{k}\Omega$ (Audio / Log) |
| Ungeladene Resonanzfrequenz $f_0$ | $4.34\,\text{kHz}$ | $3.12\,\text{kHz}$ | $3.56\,\text{kHz}$ |
| Ungeladene Güte $Q_0$ an $1\,\text{M}\Omega$ | $3.2$ | $2.6$ | $2.8$ |

#### Potentiometer-Teilung:
Bei Poti-Stellung $\alpha \in [0.0, 1.0]$ und Audio-Taper ($\alpha_{\text{taper}} \approx \alpha^{2.5}$ bzw. 10%-Widerstand bei 50% Drehwinkel):
- Serienzweig (Hot zu Schleifer):
  $$R_1(\alpha) = (1 - \alpha_{\text{taper}}) \cdot R_{\text{pot}}$$
- Shunt-Zweig (Schleifer zu Masse):
  $$R_2(\alpha) = \alpha_{\text{taper}} \cdot R_{\text{pot}}$$

#### Thévenin-Ersatzwerte am Ausgang (Schleifer):
1. **Thévenin-Impedanz des Tonabnehmer-Netzwerks vor dem Schleifer ($Z_A(s)$):**
   $$Z_{\text{pu}}(s) = R_{\text{pu}} + s L_{\text{pu}}$$
   $$Z_A(s) = Z_{\text{pu}}(s) \parallel \frac{1}{s C_{\text{tot}}} = \frac{R_{\text{pu}} + s L_{\text{pu}}}{s^2 L_{\text{pu}} C_{\text{tot}} + s R_{\text{pu}} C_{\text{tot}} + 1}$$
2. **Thévenin-Spannung am Schleifer (Leerlauf):**
   $$V_{\text{th}}(s) = V_{\text{gen}}(s) \cdot \frac{R_2}{R_{\text{pot}} + Z_A(s)}$$
3. **Thévenin-Quellimpedanz $Z_{\text{th}}(s)$ gesehen vom Pedaleingang:**
   $$Z_{\text{th}}(s) = R_1 + (R_2 \parallel Z_A(s))$$

---

### 2. Mathematische Formulierung der De-Embedding-Entzerrung

Wenn das Audiosignal als unkorrigiertes Hi-Z DI-Signal $V_{\text{DI}}$ aus der DAW kommt:
$$V_{\text{DI}}(s) = V_{\text{gen}}(s) \cdot H_{\text{HiZ}}(s)$$
wobei
$$H_{\text{HiZ}}(s) = \frac{R_{\text{HiZ}}}{R_{\text{HiZ}} + Z_{\text{pu}}(s) \left(1 + s C_{\text{tot}} R_{\text{HiZ}}\right)} \approx \frac{1}{s^2 L_{\text{pu}} C_{\text{tot}} + s R_{\text{pu}} C_{\text{tot}} + 1}$$

Wird die Gitarre nun mit einem realen Pedal mit Eingangswiderstand $R_{\text{in}}$ belastet, lautet die reale physische Übertragungsfunktion:
$$H_{\text{loaded}}(s) = \frac{V_{\text{pedal\_in}}(s)}{V_{\text{gen}}(s)} = \frac{R_2 \parallel R_{\text{in}}}{R_1 + (R_2 \parallel R_{\text{in}}) + Z_A(s)}$$

Das De-Embedding- bzw. Konditionierungsfilter $H_{\text{condition}}(s)$, welches das neutrale DI-Signal in das physikalisch echt belastete Signal transformiert, lautet:
$$H_{\text{condition}}(s) = \frac{H_{\text{loaded}}(s)}{H_{\text{HiZ}}(s)}$$

#### Eigenschaften von $H_{\text{condition}}(s)$:
1. **Nullstellen:** Die Zählerkoeffizienten von $H_{\text{condition}}(s)$ entsprechen exakt den Nennerpolen von $H_{\text{HiZ}}(s)$. Das Filter setzt eine inverse Kerbe (Notch) genau auf die Tonabnehmer-Resonanzfrequenz $f_0$ und löscht damit die künstliche DAW-Präsenzanhebung vollständig aus.
2. **Pole:** Die Nennerkoeffizienten formen ein stark bedämpftes 2-Pol-Tiefpassnetzwerk mit $Q \approx 0.15 - 0.25$.
3. **Diskrete Realisierung:**
   Über die bilineare Transformation ($s = \frac{2}{T} \frac{1 - z^{-1}}{1 + z^{-1}}$) lässt sich $H_{\text{condition}}(s)$ als ein extrem schlankes, latenzfreies Direct-Form-II Biquad-Filter implementieren:
   $$H(z) = \frac{b_0 + b_1 z^{-1} + b_2 z^{-2}}{1 + a_1 z^{-1} + a_2 z^{-2}}$$
   Rechenzeit: $< 0.02\%$ CPU bei 48 kHz.

---

### 3. Physik des Fuzz-Face "Clean-up" Mechanismus

Warum säubert das Fuzz Face beim Zurückdrehen des Gitarrenvolumens so radikal auf?
1. **Transimpedanz-Topologie des Fuzz Face:**
   - Das Dallas-Arbiter Fuzz Face besteht aus zwei direkt gekoppelten bipolaren Transistoren (Q1 und Q2) in Emitterschaltung.
   - Ein $100\,\text{k}\Omega$-Widerstand ($R_f$) ist vom Emitter von Q2 zurück zur Basis von Q1 geführt (Shunt-Shunt-Gegenkopplung).
   - An der Basis von Q1 bildet sich dadurch ein virtueller Massepunkt (virtuelle Transimpedanz-Stufe).
2. **Auswirkung des Quellwiderstands $R_s$:**
   Die geschlossene Spannungsverstärkung $A_v$ einer Shunt-Gegenkopplungsstufe hängt primär vom Verhältnis des Rückkoppelwiderstands $R_f$ zum Quellwiderstand $R_s$ ab:
   $$A_v \approx -\frac{R_f}{R_s}$$
   - **Gitarrenvolumen auf 10:**
     $R_1 = 0\,\Omega$. Der Quellwiderstand ist lediglich der Spulenwiderstand $R_s = R_{\text{pu}} \approx 6.2\,\text{k}\Omega$.
     $$\left| A_v \right| \approx \frac{100\,\text{k}\Omega}{6.2\,\text{k}\Omega} \approx 16.1 \quad (+24.1\,\text{dB})$$
     Die Stufe übersteuert massiv in eine Rechteck-Sättigung.
   - **Gitarrenvolumen auf 7 (z. B. $500\,\text{k}\Omega$-Poti zurückgedreht):**
     Der obere Poti-Zweig schiebt $R_1 \approx 90\,\text{k}\Omega$ in Reihe zum Signal:
     $$R_s \approx R_1 + R_{\text{pu}} \approx 96.2\,\text{k}\Omega$$
     $$\left| A_v \right| \approx \frac{100\,\text{k}\Omega}{96.2\,\text{k}\Omega} \approx 1.04 \quad (+0.3\,\text{dB})$$
     Die Verstärkung bricht um fast $-24\,\text{dB}$ ein!
3. **Dynamischer Frequenzgang & "Sparkle":**
   Gleichzeitig wird durch den hohen Serienwiderstand $R_1$ die Gegenkopplung linearisiert, die Kollektor-Basis-Kapazität (Miller-Effekt) an Q1 wird entkoppelt und ein leichter Hochpass-Effekt im Zusammenspiel mit dem Eingangskondensator $C_{\text{in}} = 2.2\,\mu\text{F}$ und eventuellen Treble-Bleed-Netzwerken der Gitarre erzeugt den legendären glasklaren Höhenglanz ("Glassy Clean").

---

### 4. UI- und Workflow-Empfehlungen

Für die Integration in WDF Guitar Rig wurden drei Varianten evaluiert:

| Kriterium | Option A: Vollautomatische Hintergrund-Kompensation | Option B: Separates "Virtual Guitar" Frontpanel-Modul | Option C: Intelligenter "Rig Input Conditioner" im Header (Empfohlen) |
|---|---|---|---|
| **Sichtbarkeit** | 0% (unsichtbar im Hintergrund) | Großes eigenes Panel (benötigt viel Platz) | Kompakter Bereich in der oberen Status-/Header-Leiste |
| **Workflow für DI-Tracking** | Automatisch aktiv bei Fuzz Face / Treble Booster | Volle Kontrolle über virtuelles Poti | Volle Kontrolle (Virtual Guitar Volume, Pickup-Voicing) |
| **Gefahr von Fehlbedienung (Doppel-Dämpfung)** | Hoch (wenn Gitarrist an realer Gitarre schon auf 7 gedreht hat) | Mittel | Minimal (expliziter Schalter `Pickup Voice: Direct DI / Single Coil / Humbucker`) |
| **UI-Minimalismus** | Maximal | Schlecht (bläht Rack unnötig auf) | Sehr gut (aufgeräumte analoge Ästhetik) |

#### Empfohlene Spezifikation (Option C):
1. **Parameter in APVTS:**
   - `input_pickup_voice` (Choice: `Direct DI (Flat / High-Z)`, `Single Coil (Vintage Strat)`, `Humbucker (PAF 500k)`)
   - `input_guitar_volume` (Float: `0.0 .. 10.0`, Default: `10.0`, Audio-Taper)
   - `input_cable_length` (Choice: `Short (1.5m / 200pF)`, `Standard (3.0m / 450pF)`, `Long (6.0m / 900pF)`)
2. **Default-Verhalten:**
   - Default: `input_pickup_voice = Direct DI`, `input_guitar_volume = 10.0`.
   - Dadurch bleibt für alle bestehenden Presets und puristische DI-Spuren das Verhalten exakt 100% unverändert (Bit-identisch transparent).
   - Aktiviert der Anwender `Single Coil` oder `Humbucker`, wird das Biquad-De-Embedding-Filter vor dem Pedal aktiviert und der `input_guitar_volume`-Regler moduliert in Echtzeit $R_1$ und $R_2$ sowie das Thévenin-$Z_{\text{th}}$ in die Pedale.

## Konsequenzen

### Vorteile:
1. **Erstmalig physikalisch echter Fuzz-Face Clean-up in der Box:** Gitarristen können eine mit Volume=10 aufgenommene DI-Spur in der DAW authentisch auf Volume=7 zurücknehmen, ohne Rauschen hochzuziehen oder eine tote digitale Pegelabsenkung zu erleiden.
2. **Physikalische Korrektheit:** Das unnatürliche Vorhandensein der Audio-Interface Leerlaufresonanz an niederohmigen Vintage-Pedalen wird exakt beseitigt.
3. **Ultra-effizient:** Umsetzung als minimales 2-Pol Biquad (< 0.02% CPU), keinerlei Faltung oder Latenz.
4. **Volle Abwärtskompatibilität:** Direct DI Modus garantiert unveränderten Klang für bestehende Setups.

### Nachteile & Grenzen:
1. Wenn eine DI-Gitarrenspur bereits mit physisch an der Gitarre zurückgedrehtem Lautstärkeregler aufgenommen wurde, darf der virtuelle Conditioner nicht auf Humbucker/Single-Coil geschaltet werden, da sonst eine physikalische Doppel-Konditionierung entstünde. (Daher Default auf `Direct DI`).
