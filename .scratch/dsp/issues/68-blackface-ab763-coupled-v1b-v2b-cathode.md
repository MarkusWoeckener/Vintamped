# Issue #68: Blackface AB763 Coupled V1b/V2b Cathode Stage (Node A)

## Kontext
Im AB763-Werksplan (Fender Deluxe Reverb / Twin Reverb) teilen sich die zweiten Verstärkerstufen beider Kanäle eine gemeinsame Kathode:
- **V1b** (Normal Channel Recovery): Pin 8
- **V2b** (Vibrato Channel Recovery): Pin 8
- **Gemeinsames Kathodennetzwerk (Knoten A)**: $R_k = 820\,\Omega \parallel C_k = 25\,\mu\text{F}$ nach Masse.
- **Anodenspeisung**: Beide Anoden liegen über $R_a = 100\,\text{k}\Omega$ an Knoten D ($V_b = 270\,\text{V}$).

### Problem im bisherigen Code
1. `BlackfacePreamp.h` modellierte bisher nur eine einzelne Triode V2b.
2. In Review #2170/2171 führte ein naiver Tausch von $1{,}5\,\text{k}\Omega \to 820\,\Omega$ für eine Einzelröhre zu einem falschen Arbeitspunkt ($V_p \approx 158{,}5\,\text{V}, V_k \approx 0{,}91\,\text{V}, I_a \approx 1{,}115\,\text{mA}$).
3. Ein starrer Ersatzwiderstand von $1640\,\Omega$ gilt ausschließlich im symmetrischen DC-Grenzfall und bildet die dynamische Kathodenkopplung und Belastung bei Großaussteuerung nicht ab.
4. Codex forderte in Review #2173:
   - Umsetzung einer tatsächlich gekoppelten V1b/V2b-Stufe an Knoten A.
   - Einbeziehung des Ruhestroms der zweiten Röhre (V1b bei unbenutztem Normal-Kanal mit Gitter an Masse).
   - Nachweis der gemeinsamen DC-Strombilanz ($V_p \approx 186{,}928\,\text{V}, V_k \approx 1{,}36239\,\text{V}, I_a \approx 0{,}83072\,\text{mA}$).
   - Dynamische KCL- und Signalverifikation.
   - Transparente Benennung der Normal-Kanal- und Lastgrenzen.

## Aufgaben & Akzeptanzkriterien
1. **Entwurf & Implementierung `AB763CoupledCathodeA`**:
   - MNA/Newton-Raphson-Solver für das gekoppelte System (Knoten $V_{p1}, V_k, V_{p2}$).
   - Trapezoidal Companion Model für $C_k = 25\,\mu\text{F}$.
   - Unabhängige Anodenkreise $R_{a1} = 100\,\text{k}\Omega$, $R_{a2} = 100\,\text{k}\Omega$ an $V_b = 270\,\text{V}$.
   - Ausgangsankopplung über $C_{out} = 20\,\text{nF}$ an Vibrato-Last.
2. **DC- & Dynamische Verifikation**:
   - Exakte DC-Strombilanz: $\frac{V_k}{820} - (I_{a1} + I_{a2}) = 0$.
   - KCL-Residualtest bei jedem Zeitschritt ($< 10^{-5}$).
   - Dynamischer Test bei Vollaussteuerung (Bias-Shift / Sag an $C_k$).
3. **Produktintegration in `BlackfacePreamp.h`**:
   - Ersatz der isolierten `v1bRecoveryStage_` durch die gekoppelte Stufe.
   - Build aller Targets & Suites 100% grün.
   - 4-Pfad-Deployment nach Vorgabe.
