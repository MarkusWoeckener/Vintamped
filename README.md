# Vintamped

*Vintage Amp & Pedal Simulation* (VST3 `Vintamped.vst3`, Standalone `Vintamped.exe`)

**High-Performance Real-Time Physical Circuit & Hybrid-Speaker Guitar Simulation**  
*Developed in Modern C++20 with AVX2/FMA SIMD Acceleration, Zero-Latency Convolution, and JUCE 7 Plugin Integration.*

---

## Inhaltsverzeichnis
1. [Projektübersicht](#projektübersicht)
2. [Architektur & Kerntechnologien](#architektur--kerntechnologien)
3. [Die 5 Amps](#die-5-amps)
4. [Rechenzeit](#rechenzeit)
5. [Projektstruktur](#projektstruktur)
6. [Bauanleitung & Testausführung](#bauanleitung--testausführung)
7. [Audio-Demo-Renderer Tool](#audio-demo-renderer-tool)
8. [Vorbilder](#vorbilder)
9. [Lizenz, Marken & Entwicklungsprinzipien](#lizenz-marken--entwicklungsprinzipien)

---

## Projektübersicht

Vintamped ist eine vollintegrierte, echtzeitfähige Gitarrenverstärker- und Lautsprechersimulation. Kern des Projekts ist die physikalisch akkurate Modellierung historischer Röhrenschaltungen und Lautsprecher ohne statistische Black-Box-Neuronalnetze, sondern durch exakte Zustandsraum- und Wave-Digital-Filter-Methoden.

### Highlights
- **C++20 Audio-Engine:** Vollständig echtzeitsicher (`noexcept`, Zero-Heap-Allocations im Audio-Thread).
- **Wave Digital Filters (WDF):** Nodal K-Method Solver für komplexe nichtlineare Schaltkreise mit Multiport-Adaptoren.
- **C1-stetige Triodenkennlinien (#48, #51):** Koren-Trioden (12AX7, 12AT7) über das exakte Gesetz aus kubischen Hermite-Tabellen, GE-Herstellerkennfelder (12AX7, 12AY7) bikubisch (Hermite, PCHIP-Steigungen) statt bilinear; Ia, gm und gp ohne Knicke im Tabellenraster.
- **AVX2 SIMD 2D-LUTs:** Vektorisierte bilineare Interpolation für Pentoden-Kennfelder (EL34, 6L6GC, 6V6GT, KT66, EL84).
- **Röhren-Netzteildynamik:** Modellierung von GZ34 Röhren- und Halbleiter-Gleichrichtern mit dynamischem B+ Sag und Siebkettendynamik.
- **3-Stufen Hybrid-Speaker:**
  1. Nichtlineare Klippel-Elektromechanik ($Bl(x), K_{ms}(x), L_e(x,i)$, Schwingspulenhub, thermische Kompression, Gegen-EMK).
  2. Modale Papiermembran-Resonanzsynthese (Cone Breakup).
  3. Latenzfreier Partitioned FFT-Convolver (Head FIR + Tail Overlap-Save FFT mit AVX2/FMA).
- **Bidirektionale Kopplung:** Rückführung der Lautsprecher-Gegen-EMK (Back-EMF) in die Gegenkopplungsschleife (NFB) der Endstufe.
- **JUCE 7 APVTS:** VST3 und Standalone; das Plugin zeigt Version, Commit und Build-Zeit des geladenen Builds.

---

## Architektur & Kerntechnologien

```
[Guitar Input] ──► [Pedal WDF] ──► [Preamp + Tone Stack WDF] ──► [Poweramp + Sag WDF]
                                                                        │ ▲
                                                     (Drive Voltage)    │ │ (Back-EMF Feedback)
                                                                        ▼ │
[Audio Output] ◄── [Partitioned Convolver] ◄── [Cone Breakup] ◄── [Klippel Speaker]
```

### 1. Wave Digital Filters (WDF)
- **Lineare Elemente:** Widerstände, Kondensatoren, Spulen, ideale Übertrager, Potentiometer mit logarithmischer Kennlinie.
- **Nichtlineare Elemente:** Diodenpaare (Lambert-W / Wright Omega Iteration), Triodenstufen mit Miller-Effekt und Kathoden-Bypass-Dynamik.
- **Adaptoren:** Parallel- und Serien-3-Port-Adaptoren mit reflexionsfreiem Port für modulare Schachtelung.

### 2. AVX2 Vektor-Beschleunigung
- 2D Look-Up Tables mit 256x256 Stützstellen für Gitterstrom- und Anodenstrom-Gleichungen ($V_{gk}, V_{pk} \to I_a, I_g$).
- SIMD-Vektorisierung der Convolver-Frequenzmultiplikationen und Head-Partition-FIR-Filterung.

### 3. Zero-Latency Partitioned Convolver
- **Head Partition ($B = 64$ Samples):** Direkte Zeitbereichs-FIR-Faltung für deterministisch **0 Samples Latenz**.
- **Tail Partitions ($B = 64$ Samples, FFT-Größe $N = 128$):** Parallele Overlap-Save FFT-Faltung im Frequenzbereich.

---

## Die 5 Amps

Jeder Amp ist eine Originalschaltung mit festem Vor- und Endstufenpfad. Es gibt keine
freien Preamp/Poweramp-Kombinationen und kein "Custom"-Rig; Werksvarianten waehlt der
Amp im eigenen Panel (Brit Lead '81: Schalter MODELL 2204/2203). Pedal und Box sind frei
waehlbar. Stand je Modell (8 Arbeitspakete): [docs/implementation-status.md](docs/implementation-status.md).

| Amp | Schaltung | Endstufe / Netzteil | Werksbox (Herstellerkurven-Proxy) | Stand |
| :--- | :--- | :--- | :--- | :--- |
| **Blackface '65 Reverb** | AB763, beide Kanaele, Tremolo V5, Federhall Typ 4AB3C1B | 2x 6V6, 12AT7-PI, GZ34-Netzteil | Blackface 1x12 | 7/8 |
| **Tweed '59 4x10** | 5F6-A, beide Kanaele, Power/Standby/Ground | 2x 5881, GZ34-Netzteil, Ersatztrafo-Proxy | Tweed 4x10 | 7/8 |
| **Brit KT66 Tremolo '62** | 1962-Combo mit Tremolo | 2x KT66, GZ34 | 2x12 Alnico offen | 6/8 |
| **Class-A 30 Treble '63** | Werkszeichnungen OS/065 iss. 4 + Treble-Boost OS/010 iss. 3 | 4x EL84 Kathodenbias, GZ34-Netzteil | Brit Alnico 2x12 | 6/8 |
| **Brit Lead '81** | 2204 (Referenz) oder 2203 | 2x EL34 / 4x EL34, flussabhaengige Kernsaettigung | Brit 60W 4x12 | 5/8 |

Kein Amp ist gegen ein Originalgeraet gemessen. Pedale: Brit Blues OD, Green OD 9,
Yellow Asym OD, Round Fuzz Ge, Treble Booster. Welche Originalschaltungen untersucht
wurden, steht unter [Vorbilder](#vorbilder).

---

## Rechenzeit

Massstab ist die Abnahme ueber ASIO auf Markus' Rechner (Focusrite, 48 kHz/128 Samples,
Frist 2,667 ms; bei 96 kHz 1,333 ms). Alle fuenf Amps sind so abgenommen.

Richtwerte des CPU-Benchmarks (`bench_cpu_models`, GitHub-Runner `windows-2022`, MSVC,
ohne ASIO; Baseline `tools/ci/cpu-baseline-windows.json`, erstellt vor PR #34/#36, die
Brit Lead '81 bzw. Blackface '65 um einige Prozent verteuern), Block 128:

| Szenario | 48 kHz, 4x OS: mean / p99 | 96 kHz, 2x OS: mean / p99 |
| :--- | :--- | :--- |
| Teuerster Amp allein | Class-A 30 628 / 814 us, Tweed 4x10 533 / 897 us | Class-A 30 316 / 416 us, Tweed 4x10 254 / 443 us |
| Guenstigster Amp | Brit Lead '81 (2204) 315 / 414 us | Brit Lead '81 (2204) 162 / 226 us |
| Schlechteste Pedal+Tweed-4x10-Kette | Treble Booster 735 / 1365 us | SD-1 362 / 628 us |
| Groesste Spitze nach Regler-/Preset-/Pedalwechsel | 1645 us (Pedalwechsel, Tweed 4x10) | 968 us (Pedalwechsel, Tweed 4x10) |

Latenz durch Oversampling: 3,44 Samples bei 4x (44,1/48 kHz), 2,29 Samples bei 2x
(88,2/96 kHz). Die Faltung der Box ist latenzfrei.

---

## Projektstruktur

```
WDFGuitarRig/
├── CMakeLists.txt              # Build: Tests, Benchmark, Demo-Tool, JUCE-Plugin (VST3/Standalone)
├── src/
│   ├── dsp/
│   │   ├── circuits/           # RigManager und Amp-Gesamtschaltungen
│   │   │   ├── pedals/         # Overdrive-, Fuzz- und Treble-Booster-Schaltungen
│   │   │   ├── preamps/        # Vorstufen (AB763, 5F6-A, 1962, OS/065, 2203/2204), Tremolos
│   │   │   ├── poweramps/      # 6V6, 5881/6L6, KT66, EL84, EL34 (2203/2204), PIs, Netzteile
│   │   │   └── reverb/         # Federhall (Typ 4AB3C1B/9AB3C1B), Hall-IRs
│   │   ├── convolver/          # Partitionierte Faltung, Box-Proxys aus Herstellerkurven
│   │   ├── speaker/            # Lautsprecherlast, Cone Breakup
│   │   └── wdf/                # WDF-Primitive, Roehren, Dioden, Adaptoren
│   └── plugin/                 # JUCE Processor/Editor, Amp-Auswahl, Umsetzungsstand, Build-Info
├── tests/                      # Test-Programme (Suiten in tools/ci/test_suites.json), CPU-Benchmark
├── tools/                      # Demo-Renderer, Kurven-Digitalisierer, CI-Skripte
└── docs/                       # Status, Referenzen, ADRs, Release-Notes (docs/releases)
```

---

## Bauanleitung & Testausführung

GitHub Actions ist derzeit abgeschaltet; Tests laufen lokal. Befehle fuer die
Accuracy- und Plugin-Suite sowie den CPU-Benchmark: [docs/agents/ci.md](docs/agents/ci.md).

```bash
# Nur DSP und Tests (ohne Plugin)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_PLUGIN=OFF
cmake --build build -j
python tools/ci/run_tests.py --suite accuracy --build-dir build --log-dir ci-logs/accuracy
```

Bekannt rote Tests stehen mit Begruendung in `tools/ci/test_suites.json` (`known_red`).
Genauigkeitsgrenzen werden nie gelockert, um einen Test gruen zu bekommen.

---

## Audio-Demo-Renderer Tool

Das Tool `tools/render_demo.cpp` (CMake-Target `render_demo`) generiert ein 5-Sekunden langes, dynamisches Gitarrensignal (Powerchord E2-A2-D3-G3 mit Saitenobertönen und Sustain-Decay) und rendert es verlustfrei in 24-Bit PCM WAV-Dateien für alle 5 Rig-Presets:

```bash
cmake --build build --target render_demo
./build/render_demo
```

### Erzeugte Audio-Dateien
1. `output_brit_kt66_62.wav` – Brit KT66 Tremolo '62 (KT66 + GZ34)
2. `output_tweed59.wav` – Tweed '59 4x10 (5F6-A + 5881)
3. `output_blackface65.wav` – Blackface '65 Reverb (AB763, 6V6 + Bright-Cap)
4. `output_brit_lead.wav` – Brit Lead '81 (Werkspreset)
5. `output_class_a30.wav` – Class-A 30 Treble '63 (Class-A EL84, ohne Gegenkopplung)

Die Dateinamen folgen noch den internen Codenamen (Umbenennung: Issue #80).

---

## Vorbilder

Die Modelle simulieren die Schaltungen folgender Originalgeraete. Die Herstellernamen
stehen hier nur, um zu beschreiben, welche Schaltung untersucht wurde (siehe
[Markenhinweis](#markenhinweis)).

| Name im Plugin | Originalschaltung (Vorbild) |
| :--- | :--- |
| Blackface '65 Reverb | Fender Deluxe Reverb, Schaltung AB763 |
| Tweed '59 4x10 | Fender Bassman, Schaltung 5F6-A |
| Brit KT66 Tremolo '62 | Marshall 1962 "Bluesbreaker"-Combo |
| Class-A 30 Treble '63 | Vox AC30 (JMI) mit Top-Boost, Zeichnungen OS/065 + OS/010 |
| Brit Lead '81 (2204 / 2203) | Marshall JCM800 2204 (50 W) bzw. 2203 (100 W) |
| Brit Blues OD | Marshall Bluesbreaker-Pedal (BB-1) |
| Green OD 9 | Ibanez Tube Screamer TS9 |
| Yellow Asym OD | Boss SD-1 Super OverDrive |
| Round Fuzz Ge | Arbiter/Dallas Fuzz Face (Germanium) |
| Treble Booster | Dallas Rangemaster Treble Booster (OC44) |
| Box Blackface 1x12 | 1x12 mit Jensen C12N |
| Box Tweed 4x10 | 4x10 mit Jensen P10Q |
| Box Brit 25W 4x12 | 4x12 mit Celestion G12M "Greenback" |
| Box Brit Alnico 2x12 | 2x12 mit Celestion Alnico Blue |
| Box Brit 60W 4x12 | 4x12 mit Celestion Vintage 30 |
| Box 2x12 Alnico offen | offene 2x12 mit Celestion Alnico Blue (1962-Combo) |
| Hall Typ 4AB3C1B / 9AB3C1B | Accutronics-Federhallspiralen dieser Typen |

Die Boxen sind Proxys aus veroeffentlichten Herstellerkurven, keine gemessenen
Impulsantworten der Originale.

---

## Lizenz, Marken & Entwicklungsprinzipien

### Lizenz

Copyright (C) 2026 Markus Woeckener.

Dieses Programm ist freie Software: Es darf unter den Bedingungen der GNU General
Public License Version 3, wie von der Free Software Foundation veroeffentlicht,
weitergegeben und/oder veraendert werden. Es wird OHNE JEDE GEWAEHRLEISTUNG
bereitgestellt, sogar ohne die implizite Gewaehrleistung der MARKTFAEHIGKEIT oder der
EIGNUNG FUER EINEN BESTIMMTEN ZWECK. Den vollstaendigen Lizenztext enthaelt
[LICENSE](LICENSE).

Verwendete Fremdsoftware (JUCE, VST3-SDK, optional ASIO-SDK) und deren Lizenzen:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

### Markenhinweis

Alle genannten Produkt- und Herstellernamen sind Marken ihrer jeweiligen Inhaber. Es
besteht keine Verbindung zu diesen Herstellern und keine Billigung durch sie. Die Namen
dienen nur zur Beschreibung der Schaltungen, deren Klang untersucht wurde.

VST ist eine Marke der Steinberg Media Technologies GmbH, eingetragen in Europa und
anderen Laendern. ASIO ist eine Marke der Steinberg Media Technologies GmbH.

### Entwicklungsprinzipien

- **YAGNI:** Minimaler, hochoptimierter Diff ohne spekulative Abstraktionen.
- **DRY:** Wiederverwendung von WDF-Primitiven und SIMD-Kerneln.
- **Clean-Code:** C++20 Standard-Bordmittel vor externen Abhaengigkeiten.
