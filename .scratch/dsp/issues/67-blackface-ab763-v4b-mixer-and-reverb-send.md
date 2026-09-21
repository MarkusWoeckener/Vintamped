# Issue #67: Blackface AB763 V4b-Misch-/Aufholstufe und Reverb-Send-Netzwerk

## Kontext
Codex-Prüfung und Werksplan-Abgleich (Kommentar #2160 in Gitea Issue #2):
1. **Fehlende V4b-Stufe im Ist-Zustand**:
   - In `BlackfacePreamp.h:116` wurde die aktive Aufholtriode V4b bisher vollständig weggelassen und stattdessen ein starres Dämpfungsglied mit $-18{,}1\,\text{dB}$ (`470k / (3.3M + 470k)`) eingesetzt.
   - Reverb-Send wurde bisher hinter diesem bedämpften Signal abgegriffen.
2. **Belegte Bauteilwerte laut Original-Fender-Deluxe-Reverb-AB763-Werksplan**:
   - **V2b-Ausgangskopplung**: $C_c = 0{,}02\,\mu\text{F} = 20\,\text{nF}$ (nicht 47 nF).
   - **Reverb-Send-Abgriff**: Nach $C_c$ gemeinsamer Abzweig zu $500\,\text{pF}$ Send (an Gitter V3 12AT7) und $3{,}3\,\text{M}\Omega \parallel 10\,\text{pF}$ Dry.
   - **V2b-Kathodennetz (Kennzeichen A)**: Gemeinsame Kathode mit V1b (Normal-Kanal): $820\,\Omega \parallel 25\,\mu\text{F}$.
   - **V4a/V4b-Kathodennetz (Kennzeichen E)**: Gemeinsame Kathode von V4a und V4b: $820\,\Omega \parallel 25\,\mu\text{F}$, beschriftet mit $+1{,}3\,\text{V}$ ($I_{k,tot} \approx 1{,}585\,\text{mA}$). Kein separater $2{,}7\,\text{k}\Omega$-Widerstand.
   - **Summierknoten / V4b-Gitter**: Dry über $3{,}3\,\text{M}\Omega \parallel 10\,\text{pF}$, Reverb-Wet über $470\,\text{k}\Omega$, Gitterableitwiderstand nach Masse $220\,\text{k}\Omega$ (nicht 470 kΩ).
   - **Reverb-Regler / Recovery-Kopplung**: $100\,\text{k}\Omega\text{-L}$ (linear), davor Koppelkondensator $0{,}003\,\mu\text{F} = 3\,\text{nF}$.
   - **V4b-Ausgang**: $R_a = 100\,\text{k}\Omega$ an Knoten D ($V_b$). Koppelkondensator $C_{out} = 0{,}1\,\mu\text{F} = 100\,\text{nF}$, gefolgt von $220\,\text{k}\Omega$ zur Kanalsumme; danach $0{,}001\,\mu\text{F} = 1\,\text{nF}$ zum Phase-Inverter.
   - **Tremolo-/Summen-Last**: $50\,\text{k}\Omega\text{-RA}$ Intensity-Netzwerk mit LDR am Knoten nach $100\,\text{nF}$; Normal-Kanal hängt über $220\,\text{k}\Omega$ ebenfalls an der Kanalsumme.

## Aufgaben & Akzeptanzkriterien
1. **Schaltungs- & Netzwerkanalyse**:
   - Konsistente Berechnung des DC-Arbeitspunkts an Knoten E ($820\,\Omega$) und D ($R_a = 100\,\text{k}\Omega$) für V4b unter Berücksichtigung der gemeinsamen Kathode mit V4a.
   - Kleinsignalanalyse des belasteten Misch- und Ausgangsnetzwerks (Dry-Teiler, Wet-Teiler, V4b-Verstärkung mit Last).
2. **Architektur- & Modellentwurf**:
   - Saubere Schnittstelle zwischen `BlackfacePreamp`, `SpringReverb` und `RigManager`.
   - V4b als diskrete Triodenstufe mit belegten Bauteilwerten integrieren.
   - Offene Modellgrenzen (z. B. V4a vorerst als Recovery-Gain im SpringReverb) transparent dokumentieren.
3. **Verifikation**:
   - Isolierter Test / Benchmark des V4b-Mischstufenkandidaten.
   - Unabhängiger Kleinsignalvergleich gegen die theoretische Übertragungsfunktion.
