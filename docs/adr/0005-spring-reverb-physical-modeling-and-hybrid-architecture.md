# ADR 0005: Physical Spring Reverb Modeling & Hybrid Architecture for Tube Amplifiers

* **Status:** Accepted (Implemented in v0.9.4/v0.9.5)
* **Datum:** 2026-09-06 (Aktualisiert: 2026-09-20)
* **Bezug:** Issue #21, Issue #63, Issue #64

## Kontext
Klassische Röhrenverstärker – allen voran der Fender AB763 Blackface (Deluxe Reverb, Twin Reverb, Super Reverb) – verdanken ihren legendären Klangcharakter zu einem wesentlichen Teil dem integrierten Federhall (Spring Reverb).
Die physikalische Realität dieser Baugruppe ist hochgradig nichtlinear und elektromechanisch gekoppelt:
1. **12AT7 Röhrentreiber & Reverb-Übertrager:**
   - Signalabgriff nach der 2. Vorstufenröhre (V2B) hinter dem Tonestack.
   - Parallelschaltung beider Triodensysteme einer 12AT7 (ECC81) mit gemeinsamer Kathode ($R_k \approx 2.2\,\text{k}\Omega \parallel 22\,\mu\text{F}$ bzw. $470\,\Omega$) und verbundenen Anoden.
   - Kleiner Audio-Übertrager (Fender Part 022921 / 125A20B, Übersetzung ca. 22.8 k$\Omega$ Primär auf 8 $\Omega$ Sekundär).
   - Der Treiber wird bei perkussiven Anschlägen bewusst in die Triodensättigung gefahren; der Übertragereisenkern sättigt im Bassbereich ($< 150\,\text{Hz}$).
2. **Elektromechanische Federn (Accutronics Type 4 / 4AB3C1B):**
   - 2 gegenläufig gewickelte zylindrische Schraubenfedern mit unterschiedlichen Längen / Resonanzen.
   - Dispersive Wellenausbreitung: Hohe Frequenzen breiten sich mit anderer Phasengeschwindigkeit aus als tiefe Frequenzen. Dies erzeugt das charakteristische "Chirp / Boing / Drip"-Geräusch bei Transienten.
   - Nachklingzeit: 2.75 bis 4.0 Sekunden.
3. **12AX7 Recovery-Stufe & 3.3M/10pF Dry-Wet Summation:**
   - Empfindliche Kapselspule (2250 $\Omega$) speist V4A (12AX7 Aufholverstärker).
   - Lautstärkeregelung über 100k Reverb-Potentiometer, Entkopplungswiderstand 470k.
   - Phasenkorrekte Summation mit dem Dry-Pfad über einen $3.3\,\text{M}\Omega$-Widerstand, gebrückt mit einem $10\,\text{pF}$-Peaking-Kondensator (erhält die Blackface-typischen silbrigen Obertöne).

### Ursprüngliche Entwurfsziele (Research / Evaluation)
Für die digitale Emulation in WDF Guitar Rig sollte eine praxistaugliche Lösung gefunden werden, die:
- Das charakteristische Ansprechverhalten (Chirp, Dwell-Kompression, Frequenzgang) akustisch überzeugend abbildet.
- Latenzfrei (0 Samples) im Signalpfad arbeitet.
- Das strenge CPU-Budget bei 48 kHz Kernabtastrate einhält.

## Entscheidungen

### 1. Modellierungs-Vergleich: Dispersives FDN-Waveguide vs. Partitionierte Faltung

| Kriterium | A: Dispersives Waveguide / FDN | B: Reines Uniform IR-Convolver | C: Hybrides WDF-Treiber + Multi-Stage Convolver (Gewählt) |
|---|---|---|---|
| **Klangtreue ("Drip/Boing")** | Gut, aber neigt zu synthetisch-metallischem Nachhall ("Ringiness") | Hohe Qualität für linearen Nachhall | Hohe Qualität + dynamische Röhrensättigung |
| **Nichtlineare Röhrensättigung** | Nein (müsste separat davor geschaltet werden) | Nein (rein linear) | Ja (12AT7 WDF-Stufe + Übertrager) |
| **Echtzeit-CPU (48 kHz)** | Sehr gering (~0.25%) | Hoch (~2.1% bei 144k Samples / 64-Block) | Gering (~0.45% mit 3-Stufen Partitionierung) |
| **Latenz** | 0 Samples | 0 Samples | 0 Samples |
| **Speicherbedarf** | Minimal (< 50 KB) | Moderat (~1.2 MB) | Moderat (~1.2 MB) |
| **Codebase-Wiederverwendung** | Eigenbau (neue FDN-Klassen) | `PartitionedConvolver.h` (vorhanden) | `PartitionedConvolver.h` + Vorstufen-WDF |

**Beschluss:**
Ansatz C (Hybride Architektur):
1. **Eingangsstufe (WDF):** 12AT7 WDF-Treiberstufe mit getrenntem DC-Ruhepunkt ($R_{dc} = 1500\,\Omega$, $V_{p0} \approx 402\,\text{V}$) und dynamischer AC-Lastlinie ($R_{ac} = 22.8\,\text{k}\Omega$) sowie Übertrager-Gleichstromsättigung und HF-Roll-off ($6.5\,\text{kHz}$).
2. **Federhall-Kern (DSP):** Zero-Latency Non-Uniform / Multi-Stage Partitioned Convolution kalibrierter Accutronics 4AB3C1B / 9AB3C1B Impulsantworten.
3. **Summierstufe (Analog Filter):** $3.3\,\text{M}\Omega \parallel 10\,\text{pF}$ RC-Netzwerk zur Rekonstruktion des originalen Blackface-Höhenpeaking-Frequenzgangs.

### 2. Signalpfad-Platzierung im RigManager
- Der Federhall wird als modulare Stufe zwischen Vorstufe (Preamp) und Endstufe (Poweramp) positioniert.
- **Preset-Defaults:**
  - Im Master-Preset `'65 Blackface Deluxe` ist der Federhall per Default aktiviert (`reverb_mix = 0.25`, `reverb_dwell = 0.50`).
  - In allen übrigen historischen Rigs (Bluesbreaker, Tweed, JCM800, AC30) ist der Federhall standardmäßig deaktiviert (`reverb_mix = 0.0`), kann aber modular frei zugeschaltet werden.
- **Bypass-Verhalten:**
  - Bei `reverb_mix == 0.0f` wird der Faltungszweig vollständig rechenschonend übersprungen (Zero-CPU-Bypass).

### 3. Parameter-Layout (APVTS & UI)
- `reverb_mix` (Float, 0.0 .. 1.0, Default: 0.0 bzw. 0.25 bei Blackface):
  Regelt das historische 100k Reverb-Poti (Wet-Signalpegel an V4A).
- `reverb_dwell` (Float, 0.0 .. 1.0, Default: 0.50):
  Regelt den Treiberaussteuerungsgrad in die 12AT7/Feder-Kombination (Software-Erweiterung, angelehnt an Standalone Fender 6G15 Reverb Unit).
- `reverb_type` (Choice: `Accutronics 4AB3C1B (Vintage 2-Spring)`, `Accutronics 9AB3C1B (Lush 3-Spring)`).

## Dokumentierte Modellgrenzen & Schaltungsdifferenzen (Audit v0.9.5)

Die gewählte hybride Architektur ist eine pragmatische Echtzeit-Approximation und keine lückenlose bauteilgetreue Gesamtsimulation des AB763-Reverbsystems:
1. **Treiber-Kathodennetzwerk:**
   - Im Code: $R_k = 1.1\,\text{k}\Omega \parallel C_k = 44\,\mu\text{F}$.
   - AB763-Werksplan: Gemeinsamer $2.2\,\text{k}\Omega$-Widerstand mit $25\,\mu\text{F}$-Kondensator für beide Kathodensysteme.
2. **Gitter-Beschaltung & Dwell:**
   - Im Code: $1\,\text{M}\Omega$ Serien-Gitterwiderstand $R_g$ vor der Gitterdiode, Dwell-Poti als linearer Spannungsteiler nach festem 500 pF Koppelkondensator.
   - AB763-Werksplan: Fester $1\,\text{M}\Omega$-Gitterableitwiderstand nach Masse, kein Serien-Gitterwiderstand, kein Dwell-Poti.
3. **Ausgangskopplung & Übertrager:**
   - Im Code: Kaskadierte Teilnetze; $100\,\text{nF}$ DC-Blockfilter in `driverStage_` vor separatem Übertrager-Sättigungs- und Filterzweig.
   - Realer Übertrager: Primärwicklung liegt galvanisch direkt zwischen $V_b$ und Anode ohne zwischengeschalteten Koppelkondensator.
4. **Mischstufe & Aufholtriode V4b:**
   - Die im Original nachfolgende aktive Triodenstufe V4b vor dem Phasenumkehrer ist im Vorstufenmodell nicht diskret als Röhrenstufe ausgeführt, sondern über Filter- und Pegelskalierung im RigManager angebunden.

## Konsequenzen

### Vorteile:
1. **Überzeugende Klangcharakteristik:** Der Faltungskern reproduziert die komplexe Dispersion und mechanische Dämpfung des Originaltanks zuverlässig ohne FDN-Eigenresonanzen.
2. **Röhrendynamik:** Die nichtlineare WDF-12AT7-Modellierung bildet das Anschlags- und Kompressionsverhalten der Treiberstufe bei Übersteuerung ab.
3. **Hohe Wiederverwendung (DRY / Ponytail):** Nutzt den bestehenden AVX2-optimierten `PartitionedConvolver` und das WDF-Trioden-Modell.
4. **Ressourceneffizient:** CPU-Belastung bleibt stabil unter Budget bei 48 kHz.

### Nachteile & Risiken:
1. Impulsantwort-Speicher: Ca. 1.2 MB komprimierte WAV/C++-Array-Daten für 3.0s Impulsantwort bei 48 kHz.
2. Keine physikalische Wandler-Rückwirkung oder kontinuierliche mechanische Federdynamik (z.B. Erschütterung/"Kicken des Tanks" nur sample-basiert möglich).
