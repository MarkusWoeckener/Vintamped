# High-Performance Architekturplan: C++20 / WDF Hybrid Guitar Rig

## 1. Verbindliche Entwicklungsprinzipien (Engineering Standards)

* **YAGNI (You Aren't Gonna Need It) - Strikt:**
  * Keine spekulativen Abstraktionen oder "Für-die-Zukunft"-Features.
  * Nur exakt die Bauteile und Schaltungen implementieren, die für den aktiven Signalweg benötigt werden.
  * Minimaler funktionierender Code vor generischen Framework-Schichten.
* **DRY (Don't Repeat Yourself):**
  * Wiederverwendung von Kern-WDF-Bauteilen (Widerstand, Kondensator, Induktivität, Röhren-Port) statt redundanter Schaltungslogik.
  * Einheitliche SIMD-LUT-Interpolations-Templates für alle Röhren- und Dioden-Typen.
* **Clean-Code & Native Mittel:**
  * Selbst-erklärender, modularer C++20-Code mit klarer Benennung und kleinen, fokussierten Klassen.
  * Standard-Bordmittel (C++20 `<numbers>`, `<concepts>`, `<simd>`/Intrinsics, JUCE DSP) vor externen Zusatz-Dependencies.
  * Ponytail-Standard: Die einfachste, kürzeste und lauffähige Lösung wählen.
* **Issue- & Branch-Workflow:**
  * Jeder Entwicklungsschritt (z.B. `feature/wdf-core`, `feature/speaker-physics`, `feature/vst3-gui`) erhält einen separaten Task/Branch.

---

## 2. Technologie-Stack (Hard-Realtime Optimum)

| Bereich | Vorgabe | Zweck / Vorteil |
| :--- | :--- | :--- |
| **Sprache** | **C++20 / C++23** | Zero-GC, deterministische Microsekunden-Latenz, bare-metal CPU-Performance. |
| **Framework** | **JUCE 8 (C++)** | Industrie-Standard für VST3/CLAP/Standalone, latenzfreie Audio-Pipeline. |
| **Vektorisierung** | **AVX2 / FMA3 (SIMD)** | 4 bis 8 Samples oder Solver-Iterationen parallel pro CPU-Takt. |
| **Speicher-Management** | **Zero-Heap-Allocation** | Alle Ringpuffer, LUTs und Solver-Matrizen fix im L1/L2-Cache vorallokiert. |

---

## 3. Mathematisch-Physikalische Core-Engine

### A. Wave Digital Filters (WDF) + Nodal K-Method
* **Lineare Bauteile (R, C, L):** Werden in Wellengrößen ($a, b$) gerechnet -> 1-Sample-Delays ohne Matrix-Invertierung.
* **Nichtlineare Röhren/Dioden:** Werden an Root-Ports isoliert; Newton-Raphson löst nur noch minimale $1\times 1$ oder $2\times 2$ Gleichungen.
* **Speedup:** **5x bis 15x schneller als LiveSPICE MNA** bei exakt gleicher Schaltungsphysik.

### B. Multi-Rate Processing & 2D-SIMD-LUTs
* **Multi-Rate:** Röhren-Clipping läuft auf **4x Oversampling** (latenzarme Polyphasen-Filter); lineare Tone Stacks und Speaker-Filter laufen latenzfrei auf **1x Basisrate**.
* **2D-Hermite-Splines:** Röhrenkennlinien ($I_a(V_g, V_a)$) als $128 \times 128$ Float-Tabellen -> 1 AVX2-Interpolationsbefehl ersetzt teure `pow()`/`exp()` Operationen.

---

## 4. Voll gekoppeltes Rig mit 3-Stufen Hybrid-Speaker-Physik

```
┌────────────────────────────────────────────────────────────────────────────────────────┐
│                               GEKOPPELTES WDF-NETZWERK                                 │
│                                                                                        │
│   ┌─────────────────────┐   Z_out -> Z_in    ┌─────────────────────┐   Z_out -> Z_load │
│   │   PEDAL (WDF)       │ ═════════════════► │   RÖHREN-AMP (WDF)  │ ════════════════► │
│   │ (Dioden/OpAmp/Tone) │ ◄═════════════════ │ (Preamp + Poweramp) │ ◄════════════════ │
│   └─────────────────────┘   Miller-Feedback  └─────────────────────┘     Back-EMF      │
└──────────────────────────────────────────────────────────┬─────────────────────────────┘
                                                           │
                                                           ▼ (Spannung / Strom an Schwingspule)
┌────────────────────────────────────────────────────────────────────────────────────────┐
│                        3-STUFEN HYBRID-SPEAKER-SIMULATION                              │
│                                                                                        │
│  [STUFE 1: Elektromechanik (Klippel-Modell)]                                           │
│  • Nichtlinearer Kraftfaktor Bl(x) & Aufhängungssteifigkeit Kms(x)                     │
│  • Schwingspulen-Induktivität Le(x, i) & Thermische Kompression (Re)                   │
│  • Rückkopplung: Speist Gegeninduktion (Back-EMF) zurück in Endröhren/Trafo           │
│                                                                                        │
│  [STUFE 2: Membran-Physik (Cone Breakup)]                                              │
│  • Biegewellen der Papiermembran ab ~1,2 kHz via Modalsynthese (Resonanz-Filterbank)  │
│  • Erzeugt den authentischen britischen/amerikanischen Mittenbiss bei hoher Last       │
│                                                                                        │
│  [STUFE 3: Akustik, Gehäuse & Mikrofon (Zero-Latency FFT-Convolution)]                 │
│  • Uniform Partitioned Convolution mit externen WAV-IRs (z.B. aus D:\audio\amplifier_IRs\)│
│  • Exakte lineare Raum- und Mikrofonabbildung bei 0 Samples Latenz                     │
└────────────────────────────────────────────────────────────────────────────────────────┘
```

---

## 5. Detaillierter Umsetzungsplan

### Phase 1: WDF & Klippel DSP Core (C++20)
* [ ] WDF-Bauteilklassen implementieren: Resistor, Capacitor, Inductor, Potentiometer, Transformer.
* [ ] Nichtlineare Röhrenmodelle (12AX7, EL34, 6L6, 6V6) mit 2D-SIMD-LUTs.
* [ ] Klippel-Elektromechanik-Modul für Schwingspule ($Bl(x), K_{ms}(x), L_e(x, i)$) mit Back-EMF-Ausgang.
* [ ] Modal-Synthese für Cone-Breakup (Polyphasen-Filterbank).

### Phase 2: Signal-Kopplung & Rig-Zusammenstellung
* [ ] Interaktive Pedal-Kopplung (Miller-Kapazitäts-Rückwirkung auf Pedal-Ausgang).
* [ ] Endstufen-Kopplung an Ausgangsübertrager mit Gegenkopplungsschleife (NFB).
* [ ] Vordefinierte Schaltungen:
  * **Pedale:** TS9, SD-1, Treble Booster, Fuzz Face.
  * **Preamps:** Fender 5F6-A Bassman, Fender Blackface Deluxe, Marshall JCM800 2203, Vox AC30.
  * **Endstufen:** 50W Push-Pull EL34, 100W 6L6, 5W Single-Ended 6V6.

### Phase 3: Zero-Latency IR Engine & JUCE 8 VST3 Plugin
* [ ] Uniform Partitioned Convolution Engine (FFT) für die WAV-IRs aus `D:\audio\amplifier_IRs\`.
* [ ] JUCE AudioProcessor mit VST3/CLAP/Standalone Export.
* [ ] Drag & Drop GUI: Pedal -> Amp -> Hybrid-Speaker interaktiv konfigurierbar.

### Phase 4: Benchmarking & Feinabstimmung
* [ ] Latenz- & Buffer-Messung (Ziel: < 1 ms bei 64 Samples Buffer, < 3% CPU).
* [ ] Oszilloskop- & Spektralanalyse der physikalischen Sättigung.
