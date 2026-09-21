# Issue: Bauteilgetreue Anbindung des V3-Reverb-Treibergitters an den AB763-Send-Port (Review #2178)

## Ziel
1. **Send-Knoten als echter Gitter-Port**:
   - Der Send-Knoten (post-500pF von Node D2) ist das tatsächliche Gitter von V3 (12AT7 Twin-Triode parallel).
   - An diesem Knoten liegen:
     - 500 pF Koppelkondensator ($C_{\text{send}}$) von Node D2.
     - 1 M$\Omega$ Grid-Leak-Widerstand nach Masse.
     - Reales 12AT7-Gitter mit nichtlinearem Gitterstrom $I_{g3}(V_{gk3})$ beider parallel geschalteter Triodensektionen.
   - Der Gitterstrom $I_{g3}$ muss direkt in die KCL-Gleichung des Send-Knotens und damit in die Rückwirkung auf $C_{\text{send}}$, Node D2 und V2b einfließen.
2. **Eliminierung des softwareseitigen Dwell-/0,15-Faktors im historischen Blackface-Pfad**:
   - Im AB763 gibt es keinen softwareseitigen 0,15-Abschwächer; die Portspannung ist die reale Gitterspannung.
   - Für den historischen Pfad steuert die Portspannung direkt das 12AT7-Gitter.
   - Der generische Reverb-Pfad für Nicht-Blackface-Amps bleibt erhalten.
3. **Dokumentation & Grenzen**:
   - Begründung der 1-Sample-Kausalitätsverzögerung zwischen Treiber und Tank (mechanische Laufzeit der Federn > 25 ms).
   - Wiederherstellung der Kennzeichnung der unbelegten Tank-Wandlerskalierung (0,005).
   - Präzisierung der Konvergenzaussage (max 8 NR-Iterationen statt "deterministisch 2-4").
4. **Verifikation**:
   - Reale KCL-Residuen an Node Send bei Kleinsignal und Gitterleitung.
   - Vergleich Gitterspannung vs. Portspannung (identisch!).
   - Alle 6 Test-Suites PASS, 4-Pfad-Deployment.
