# Bestandsaufnahme: Phase Inverter & Endstufen-Anschlussblock (Fender AB763 / Poweramp6V6 / Poweramp6L6)

## 1. Topologie & Anschlüsse laut Werksplan (Fender AB763)
1. **Signalausgang Preamp-Mixer**:
   - V4b-Anode (12AX7 Mixer-Triode) speist über Koppelkondensator $C_{100n} = 100\,\text{nF}$ (0,1 $\mu$F) das Ausgangsnetzwerk (Knoten X, Y, N1, Z).
   - Knoten Z führt über den Koppelzweig ($C_{c} = 1\,\text{nF} / 1000\,\text{pF}$) an das Gitter der ersten Phase-Inverter-Triode V6A (12AT7).
2. **Phase Inverter V6 (12AT7 Long-Tailed Pair)**:
   - Gitter V6A: 1 M$\Omega$ Ableitwiderstand zum LTP-Kathodenschaltungsknoten.
   - Kathoden V6A/V6B: Gemeinsamer Kathodenbias-Widerstand $R_{k,pi} = 470\,\Omega$ in Serie mit Tail-Widerstand $R_{tail} = 22\,\text{k}\Omega$ und NFB-Shunt-Widerstand $R_{shunt} = 47\,\Omega$ gegen Masse.
   - Gitter V6B: Über $100\,\text{nF}$ Kondensator AC-mäßig an den Verbindungspunkt von 1M/22k gelegt (virtuelle Masse für das invertierende Gitter).
   - NFB-Einspeisung: Von der 8-$\Omega$-Sekundärwicklung des Ausgangsübertragers über $R_{fb} = 820\,\Omega$ auf den 47-$\Omega$-Shunt-Widerstand (Spannungsteilerfaktor $\beta = \frac{47}{820 + 47} \approx 0{,}0542$).
   - Anoden V6A/V6B: Asymmetrische Arbeitswiderstände $R_{a1} = 82\,\text{k}\Omega$ (bzw. 47 k$\Omega$ im Deluxe Reverb) und $R_{a2} = 100\,\text{k}\Omega$ an B+-Schiene B (ca. 410 V).
3. **Kopplung PI zu Endröhren (V7, V8)**:
   - Zwei Koppelkondensatoren $C_{c,pwr} = 100\,\text{nF}$ (0,1 $\mu$F) führen von den PI-Anoden zu den Steuergittern der beiden Endröhren.
   - Steuergitter liegen über je einen $220\,\text{k}\Omega$ Gitterableitwiderstand an der negativen Gittervorspannung (Bias-Versorgung: typ. $-35\,\text{V}$ für 6V6GT, $-52\,\text{V}$ für 6L6GC).
4. **Endstufe & Ausgangsübertrager**:
   - 2x 6V6GT (Deluxe Reverb, 22 W) bzw. 4x 6L6GC (Twin Reverb, 85–100 W) im Gegentakt-AB-Betrieb (Push-Pull).
   - Ausgangsübertrager (Deluxe Reverb: Schumacher 6,6 k$\Omega$ Raa zu 8 $\Omega$; Twin Reverb: 2,0 k$\Omega$ Raa zu 4 $\Omega$).

---

## 2. Tatsächliche Implementierung im aktuellen Code
1. **Signalfluss in `RigManager.h`**:
   - `preampBlackface_.processSample(vGrid)` liefert Volume-Wiper-Spannung.
   - `springReverb_.processSample(vPreamp, isBf)` ruft `coupledSystem_.processSample(...)` auf und gibt `out.vPI` (Knoten Z des MNA-Systems) zurück.
   - `RigManager` übergibt diesen Wert direkt als skalierte Spannung `vPreamp` an `poweramp6V6_.processSample(vPreamp, backEMF)`.
2. **Status in `Poweramp6V6.h`**:
   - **Master-Skalierung**: `vInputMaster = vIn * master_`.
   - **NFB**: `nfb_.processSample(prevSecOut_, backEMF)` berechnet NFB-Spannung über diskrete Filterstufe.
   - **Phase Inverter**: `phaseInverter_.processSample(vInputMaster, vNfb)` nutzt die Klasse `PhaseInverterLTP` (`PowerampBase.h`).
     - Dies ist eine **phänomenologische Sigmoid-Gleichung**: Differenzverstärkung $v_{diff} \cdot A$, algebraische Sigmoid-Sättigung `headroom * (x / sqrt(1 + x^2))`, asymmetrische Gain-Faktoren (82k vs 100k) und 10-Hz-Hochpass.
     - Kein iterativer WDF-/MNA-Trioden-Solver.
   - **Endröhren**: `compute6V6Current(vDrive, vSupply)` verwendet die Koren-Gleichung für Beam-Power-Tetroden mit 45-V-Knickspannung und statischer Gitterstrombegrenzung (`vgk / (1 + vgk * 0.15)`).
   - **Netzteil-Sag**: `PowerSupplySag` bildet dynamischen B+-Spannungseinbruch (GZ34/5AR4 Röhrengleichrichter, ~8% Sag, Drop ~15–20 V) nach.
   - **Ausgangsübertrager**: `OutputTransformer` mit tanh-Kernsättigung und 1-Sample-Rückführung an die NFB-Schleife.

---

## 3. Identifizierte offene Kopplungsgrenzen & Schnittstellen
1. **Schnittstelle 1 (Preamp-Mixer Z zu PI-Gitter)**:
   - Aktuell: Reine Einweg-Spannungsübergabe (`vPI` als ideale Spannungsquelle für den Poweramp).
   - Offene Grenze: Belastung des Knotens Z durch die Eingangsimpedanz des LTP (1 M$\Omega$ Grid-Leak + dynamische Miller-Eingangskapazität der 12AT7) wirkt nicht rückwärts auf das 9x9-Preamp-MNA-System zurück.
2. **Schnittstelle 2 (PI-Modellierungsgrad)**:
   - Aktuell: Phänomenologisches Sigmoid-Modell `PhaseInverterLTP` mit getrennter NFB-Subtraktion.
   - Offene Grenze: Die echte Nichtlinearität des LTP-Tail-Knotens (Kathodenspannungsauslenkung, Tail-Strom-Abschnürung, gemeinsamer Kathoden-Arbeitspunkt) ist nicht als Schaltkreisnetzwerk gelöst.
3. **Schnittstelle 3 (PI zu Endröhre / Bias-Excursion)**:
   - Aktuell: Statische Gitterstrombegrenzung in `compute6V6Current` ohne dynamische Kondensatorladung.
   - Offene Grenze: Reales "Grid Blocking" / "Bias Excursion" (Aufladung der 100-nF-Koppelkondensatoren bei positivem Gitterstrom, Verschiebung des Arbeitspunkts in Richtung C-Betrieb bei harter Übersteuerung) ist nicht dynamisch zustandsbehaftet implementiert.
4. **Schnittstelle 4 (NFB & Speaker Back-EMF)**:
   - Aktuell: Causal 1-Sample-Delay (`prevSecOut_`), NFB-Netzwerk liefert skalierte Rückspannung an den PI.
   - Dies ist realzeittechnisch stabil und gut konditioniert.
