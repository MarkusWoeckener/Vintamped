# High-Performance Architekturplan: C++20 / WDF Hybrid Guitar Rig

## 1. Verbindliche Entwicklungsprinzipien (Engineering Standards)

* **YAGNI (You Aren't Gonna Need It) - Strikt:**
  * Keine spekulativen Abstraktionen oder "Für-die-Zukunft"-Features.
  * Minimaler funktionierender Code vor generischen Framework-Schichten.
* **DRY (Don't Repeat Yourself):**
  * Wiederverwendung von Kern-WDF-Bauteilen (Widerstand, Kondensator, Induktivität, Röhren-Port).
  * Einheitliche SIMD-LUT-Interpolations-Templates für alle Röhren- und Dioden-Typen.
* **Clean-Code & Native Mittel:**
  * C++20 Standard-Bordmittel vor externen Zusatz-Dependencies.
  * Ponytail-Standard: Die einfachste, kürzeste und lauffähige Lösung wählen.
* **Issue- & Branch-Workflow:**
  * Jeder Entwicklungsschritt erhält einen separaten Task/Branch.

---

## 2. Authentische Rig-Kombinationen (Vor- & Endstufen-Kopplung)

| Rig-Preset | Preamp (WDF) | Poweramp & Sag (WDF) | Speaker & Cab IR |
| :--- | :--- | :--- | :--- |
| **Rig 1: '62 British Bluesbreaker** | Marshall JTM45 / 1962 Bluesbreaker (12AX7 Kathodenfolger) | 30W Push-Pull KT66 + GZ34 Röhrengleichrichter-Sag & NFB | Klippel + '67 Greenback / Celestion Alnico IR |
| **Rig 2: '59 American Tweed** | Fender 5F6-A Bassman (Interaktiver EQ) | 45W Push-Pull 5881 / 6L6GC + 5AR4 Sag | Klippel + '59 Tweed 4x10 IR |
| **Rig 3: '65 American Blackface** | Fender AB763 Deluxe Reverb (Kristalline Höhen, Mid-Scoop) | 22W Push-Pull 6V6 (Deluxe) / 85W 6L6 (Twin) | Klippel + '64 Deluxe 1x12 IR |
| **Rig 4: '81 British High-Gain** | Marshall JCM800 2203 (10k Cold-Clipper) | 50W / 100W Push-Pull EL34 + straffer NFB Presence | Klippel + Celestion Vintage 30 4x12 IR |
| **Rig 5: '63 British Class-A Chime** | Vox AC30 Top Boost (Brillante Obertöne) | 30W Cathode-Biased EL84 Quartett (Zero-NFB, Class-A) | Klippel + Celestion Blue Alnico 2x12 IR |

---

## 3. Schaltungs-Bibliothek

### A. Pedale (`src/dsp/circuits/pedals/`)
* **Marshall Bluesbreaker (1991):** OpAmp + Dioden-Clipping im Gegenkopplungszweig.
* **Ibanez TS9 Tube Screamer:** Symmetrisches Dioden-Clipping, 720 Hz Hochpass.
* **Boss SD-1 Super Overdrive:** Asymmetrisches 3-Dioden Clipping.
* **Dallas-Arbiter Fuzz Face:** 2-Transistor Germanium/Silizium Fuzz.
* **Dallas Rangemaster Treble Booster:** Germanium OC44 Transistor-Stufe.

### B. Preamps (`src/dsp/circuits/preamps/`)
* **JTM45 / Bluesbreaker Preamp:** 12AX7 Kathodenfolger vor Tone Stack.
* **JCM800 2203 Preamp:** Kaskadierte High-Gain Stufen mit 10k Cold-Clipper.
* **Fender 5F6-A Bassman:** Tweed-Topologie mit Kathodenfolger.
* **Fender AB763 Blackface:** Clean Preamp mit Bright-Cap.
* **Vox AC30 Top Boost:** Brillanter Preamp mit Top-Boost EQ.

### C. Endstufen (`src/dsp/circuits/poweramps/`)
* **KT66 30W Push-Pull:** Runder Ton, GZ34 Röhrengleichrichter-Sag.
* **EL34 50W/100W Push-Pull:** Britischer Mittenbiss, Presence/Resonance NFB.
* **6L6GC 45W/100W Push-Pull:** Transparenter Headroom, straffer Tiefbass.
* **EL84 30W Class-A Quartett:** Kathodenvorspannung, Zero-NFB, frühe Sättigung.
* **6V6 5W/22W Single-Ended & Push-Pull:** Warme asymmetrische Kompression.

---

## 4. Phase 2 Ablaufplan

* **AP 2.1:** Pedale (`Bluesbreaker`, `TS9`, `SD-1`, `Fuzz Face`) + Tests (`test_pedals.cpp`).
* **AP 2.2:** Preamps (`JTM45 Bluesbreaker`, `JCM800`, `5F6-A`, `AB763`, `AC30`) + Tests (`test_preamps.cpp`).
* **AP 2.3:** Endstufen (`KT66`, `EL34`, `6L6`, `EL84`) mit Trafo & Back-EMF NFB + Tests (`test_poweramps.cpp`).
* **AP 2.4:** Die 5 Rig-Kombinationen als wählbare Presets in Plugin-Engine verdrahten.
* **AP 2.5:** UI-Preset-Browser & Signalchain-Umschaltung in JUCE-Editor.
