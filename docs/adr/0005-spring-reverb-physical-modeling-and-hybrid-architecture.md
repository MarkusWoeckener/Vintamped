# ADR 0005: Physical Spring Reverb Modeling & Hybrid Architecture for Tube Amplifiers

* **Status:** Proposed (Research / Evaluation)
* **Datum:** 2026-09-06
* **Bezug:** Issue #21 (`.scratch/dsp/issues/21-research-spring-reverb-physical-model.md`)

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

Für die digitale Emulation in WDF Guitar Rig muss eine Lösung gefunden werden, die:
- Das physikalische Ansprechverhalten (Chirp, Dwell-Kompression, Frequenzgang) 100% schemagetreu nachbildet.
- Latenzfrei (0 Samples) im Signalpfad arbeitet.
- Den strengen CPU-Budget-Rahmen von $< 0.8\%$ bei 48 kHz Kernabtastrate einhält.

## Entscheidungen

### 1. Modellierungs-Vergleich: Dispersives FDN-Waveguide vs. Partitionierte Faltung

| Kriterium | A: Dispersives Waveguide / FDN | B: Reines Uniform IR-Convolver | C: Hybrides WDF-Treiber + Multi-Stage Convolver (Empfohlen) |
|---|---|---|---|
| **Klangtreue ("Drip/Boing")** | Gut, aber neigt zu synthetisch-metallischem Nachhall ("Ringiness") | 100% fotorealistisch für linearen Nachhall | 100% fotorealistisch + echte Röhrendynamik |
| **Nichtlineare Röhrensättigung** | Nein (müsste separat davor geschaltet werden) | Nein (rein linear) | Ja (12AT7 WDF-Stufe + Übertrager) |
| **Echtzeit-CPU (48 kHz)** | Sehr gering (~0.25%) | Hoch (~2.1% bei 144k Samples / 64-Block) | Gering (~0.45% mit 3-Stufen Partitionierung) |
| **Latenz** | 0 Samples | 0 Samples | 0 Samples |
| **Speicherbedarf** | Minimal (< 50 KB) | Moderat (~1.2 MB) | Moderat (~1.2 MB) |
| **Codebase-Wiederverwendung** | Eigenbau (neue FDN-Klassen) | `PartitionedConvolver.h` (vorhanden) | `PartitionedConvolver.h` + Vorstufen-WDF |

**Beschluss:**
Ansatz C (Hybride Architektur):
1. **Eingangsstufe (WDF):** 12AT7 Push-Stufe mit 2D-Trioden-LUT und Übertrager-Gleichstromsättigung im 4x-Oversampling-Pfad.
2. **Federhall-Kern (DSP):** Zero-Latency Non-Uniform / Multi-Stage Partitioned Convolution eines kalibrierten 4AB3C1B Impulsantwort-Datensatzes.
3. **Summierstufe (WDF / Analog Filter):** $3.3\,\text{M}\Omega \parallel 10\,\text{pF}$ RC-Netzwerk zur phasengetreuen Rekonstruktion des originalen Blackface-Frequenzgangs.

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
  Regelt den Treiberaussteuerungsgrad in die 12AT7/Feder-Kombination (bekannt aus der legendären Standalone Fender 6G15 Reverb Unit).
- `reverb_type` (Choice: `Accutronics 4AB3C1B (Vintage 2-Spring)`, `Accutronics 9AB3C1B (Lush 3-Spring)`).

## Konsequenzen

### Vorteile:
1. **Absolute Authentizität:** Kein künstliches FDN-Scheppern; der Faltungskern reproduziert die komplexe Dispersion und mechanische Dämpfung des Originaltanks exakt.
2. **Schaltungsgetreue Dynamik:** Durch die nichtlineare WDF-12AT7-Modellierung komprimiert und sättigt der Hall bei hartem Gitarrenanschlag exakt wie das Original.
3. **Hohe Wiederverwendung (DRY / Ponytail):** Nutzt den bestehenden, AVX2-optimierten `PartitionedConvolver` und das bestehende WDF-Trioden-Modell. Keine spekulativen Neuentwicklungen.
4. **Resourceneffizient:** CPU-Belastung bleibt stabil unter $0.5\%$ bei 48 kHz.

### Nachteile & Risiken:
1. Impulsantwort-Speicher: Ca. 1.2 MB komprimierte WAV/C++-Array-Daten für 3.0s Impulsantwort bei 48 kHz.
2. Interaktives "Kicken des Verstärkers" (mechanisches Federscheppern bei Erschütterung) ist im Faltungsansatz nur über getriggerte Samples möglich, nicht über kontinuierliche mechanische Weggleichungen. Für Studioanwendungen jedoch irrelevant.
