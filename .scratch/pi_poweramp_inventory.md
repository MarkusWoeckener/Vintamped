# Bestandsaufnahme: Phase Inverter & Endstufen-Anschlussblock (Fender AB763 / Poweramp6V6 / Poweramp6L6)

> [!WARNING]
> **Status: Historische Erstaufnahme (teilweise überholt / korrigiert)**
> Die in dieser Erstaufnahme genannten vorläufigen Schätzungen wurden in den Konzeptschritten (Gitea Issue #2, Kommentare #2198, #2201, #2204) anhand des Fender-Werksplans "DELUXE REVERB-AMP AB763", C-FD präzisiert:
> 1. **Anodenwiderstände PI**: Im AB763 Deluxe Reverb C-FD sind es **$R_{a1} = 82\,\text{k}\Omega$** (Pin 1) und **$R_{a2} = 100\,\text{k}\Omega$** (Pin 6). Die frühere Erwähnung von 47k war eine fehlerhafte Schätzung.
> 2. **Versorgung**: Der PI wird aus der **B+-Schiene C (+325 V DC)** versorgt, nicht aus Schiene B (410 V).
> 3. **Gitter 2 Bypass-Kondensator**: $C_{g2} = 0{,}1\,\mu\text{F}$ liegt zwischen **Gitter 2 ($G_2$, Pin 7) und dem NFB-Fußpunkt $F$** (gemeinsamer Knoten von 22k, 47 $\Omega$ und 820 $\Omega$), **nicht an Schaltungsmasse**.
> 4. **NFB-Rückführung**: Das 1-Sample-Delay ist eine numerische Entkopplungsannahme und kein pauschaler physikalischer Stabilitätsnachweis.

---

## 1. Topologie & Anschlüsse laut Werksplan (Fender AB763 Deluxe Reverb C-FD)
1. **Signalausgang Preamp-Mixer**:
   - V4b-Anode (12AX7 Mixer-Triode) speist über Koppelkondensator $C_{100n} = 100\,\text{nF}$ das Ausgangsnetzwerk (Knoten X, Y, N1, Z).
   - Knoten Z führt über den Koppelzweig ($C_{pi} = 1\,\text{nF}$) an das Gitter der ersten Phase-Inverter-Triode V6A (12AT7, Pin 2).
2. **Phase Inverter V6 (12AT7 Long-Tailed Pair)**:
   - Gitter V6A (Knoten Z): $1\,\text{M}\Omega$ Grid-Leak-Widerstand zum Tail-Tap-Knoten $T$ (+65,6 V DC gerechnet / +75,5 V Werksreferenz).
   - Kathoden V6A/V6B (Knoten K): Gemeinsamer Kathodenbias-Widerstand $R_{k} = 470\,\Omega$ in Serie mit Tail-Widerstand $R_{tail} = 22\,\text{k}\Omega$ und NFB-Shunt-Widerstand $R_{shunt} = 47\,\Omega$ gegen Masse.
   - Gitter V6B (Knoten G2): Über $1\,\text{M}\Omega$ an Tail-Tap-Knoten $T$ und über $C_{g2} = 0{,}1\,\mu\text{F}$ an NFB-Knoten $F$ (Verbindung 22k / 47 $\Omega$ / 820 $\Omega$).
   - NFB-Einspeisung: Von der 8-$\Omega$-Sekundärwicklung des Ausgangsübertragers über $R_{fb} = 820\,\Omega$ auf den 47-$\Omega$-Shunt-Widerstand (Knoten $F$).
   - Anoden V6A/V6B: Asymmetrische Arbeitswiderstände $R_{a1} = 82\,\text{k}\Omega$ (V6A, Pin 1) und $R_{a2} = 100\,\text{k}\Omega$ (V6B, Pin 6) an Schiene C (+325 V DC).
3. **Kopplung PI zu Endröhren (V7, V8)**:
   - Zwei Koppelkondensatoren $C_{c,pwr} = 100\,\text{nF}$ (0,1 $\mu$F) führen von den PI-Anoden zu den Steuergittern der beiden Endröhren.
   - Steuergitter liegen über je einen $220\,\text{k}\Omega$ Gitterableitwiderstand an der negativen Gittervorspannung (Bias-Versorgung: typ. $-35\,\text{V}$ für 6V6GT, $-52\,\text{V}$ für 6L6GC).
4. **Endstufe & Ausgangsübertrager**:
   - 2x 6V6GT (Deluxe Reverb, 22 W) im Gegentakt-AB-Betrieb (Push-Pull).
   - Ausgangsübertrager Schumacher 6,6 k$\Omega$ Raa zu 8 $\Omega$ (125A1A / 022640).

---

## 2. Tatsächliche Implementierung im aktuellen Code (Stand vor Kopplungsrefactoring)
1. **Signalfluss in `RigManager.h`**:
   - `preampBlackface_.processSample(vGrid)` liefert Volume-Wiper-Spannung.
   - `springReverb_.processSample(vPreamp, isBf)` ruft `coupledSystem_.processSample(...)` auf und gibt `out.vPI` (Knoten Z des MNA-Systems) zurück.
   - `RigManager` übergibt diesen Wert direkt als skalierte Spannung an `poweramp6V6_.processSample(vPreamp, backEMF)`.
2. **Status in `Poweramp6V6.h`**:
   - **Phase Inverter**: `phaseInverter_.processSample(vInputMaster, vNfb)` nutzt die phänomenologische Klasse `PhaseInverterLTP` (`PowerampBase.h`).
   - Bisher kein gekoppelter MNA/WDF-Solver über die Schnittstelle Preamp $\to$ PI.

---

## 3. Identifizierte Kopplungsanforderungen (Gitea Issue #2)
1. **Schnittstelle Preamp-Mixer Z zu PI-Gitter**:
   - Der 1-nF-Kondensator $C_{pi}$ existiert in `AB763CoupledSystem` bereits und wird nicht gedoppelt.
   - Der bisherige 1-M$\Omega$-Masseabschluss an Knoten Z wird durch den echten Zweig $Z \to T$ zum beweglichen Tail-Knoten ersetzt: $i_{Rpi} = (V_Z - V_T) / 1\,\text{M}\Omega$.
   - Rückwirkung auf das Vorstufensystem im selben Zeitschritt über gekoppelte Lösung (ohne voreiliges Fortschreiben der Kondensatorhistorien).
2. **Modellierungsgrenzen**:
   - Miller-Kapazitäten (ca. 41 pF) und verzögerte NFB bleiben zunächst offene numerische Grenzen.
