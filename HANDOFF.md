# HANDOFF & PROJEKT-STATUS: WDFGuitarRig

## 1. Übersicht & Kontext
* **Projektziel:** Hard-Realtime C++20/JUCE Audio-Plugin mit physikalischer Vollkopplung (Pedal <-> Röhren-Amp <-> Hybrid-Speaker) bei minimaler Latenz (< 1 ms @ 64 Samples) und < 3% CPU.
* **Projekt-Pfad:** D:\DevProjects\WDFGuitarRig
* **Git-Branch:** eature/phase1-wdf-core
* **Ursprungs-Chat:** [WDF Guitar Rig Initial Architecture Chat](conversation://4d39cd94-bfcd-4ba5-9a92-d542d600c64e)

---

## 2. Vorhandene Ressourcen & Assets auf System D:\

| Ressource | Pfad | Inhalt / Zweck |
| :--- | :--- | :--- |
| **IR-Bibliothek** | D:\audio\amplifier_IRs\ | Fender ('59 Tweed, '64 Deluxe), Marshall ('67 Greenback), Vox AC30, Hiwatt, Mesa V30, OrbitCabs. |
| **LiveSPICE (v0.15)** | D:\Audio\LiveSPICE\ | Referenz-Engine, Schaltplan-Beispiele (.schx), VST3-Bridge. |
| **ChowDSP BYOD** | D:\Audio\ChowDSP\BYOD\ | Referenz für WDF-Röhrenstufen & Amp IRs (VST3/Standalone). |
| **Architekturplan** | D:\DevProjects\WDFGuitarRig\docs\ARCHITECTURE_PLAN.md | Detaillierte mathematische & akustische Spezifikation. |

---

## 3. Verbindliche Entwicklungs-Prinzipien

1. **Kommunikation:** **caveman-lite** (Direkt, prägnant, Fakten/Aufzählungen, keine Füllwörter).
2. **Issue- & Branch-Workflow:** Jeder Task auf eigenem Branch (eature/..., ix/..., efactor/...).
3. **Engineering Standards:**
   * **YAGNI strikt:** Minimaler funktionierender C++20-Diff, keine spekulativen Features.
   * **DRY:** Wiederverwendung von WDF-Knoten und SIMD-Templates.
   * **Clean-Code:** Lesbarer, selbsterklärender Code; C++20 Bordmittel vor Zusatz-Libs.
   * **Ponytail-Skill:** Bei jeder Code-Änderung aktiv.

---

## 4. Technologie- & Architektur-Entscheidungen

* **Sprache & Framework:** **C++20 / C++23** mit **JUCE 8** (CMake Build-System).
* **Core DSP:** **Wave Digital Filters (WDF)** mit Nodal K-Method (5x–15x schneller als MNA).
* **Röhren-Engine:** 2D-Hermite-Spline LUTs mit **AVX2 SIMD** (Bilineare/Bikubische Interpolation).
* **Multi-Rate:** Röhren-Sättigung auf **4x Oversampling** (Polyphasen-Filter); lineare Stufen latenzfrei auf **1x**.
* **3-Stufen Hybrid-Speaker:**
  1. *Elektromechanik (Klippel-Modell):* (x), K_{ms}(x), L_e(x,i)$, Back-EMF Rückkopplung in Endröhren-Trafo.
  2. *Membran-Physik:* Modalsynthese für Cone-Breakup ab ~1,2 kHz.
  3. *Akustik & Mikrofon:* Zero-Latency Uniform Partitioned FFT-Convolution.

---

## 5. Nächste konkrete Schritte (Start Phase 1)

* [x] **Branch:** Bleibe auf feature/phase1-wdf-core.
* [x] **WDF Primitives implementieren (src/dsp/wdf/):**
  * WDFNode.h: Basis-Wellengrößen (a, b) und Port-Widerstand (R, G).
  * WDFLinear.h: Resistor, Capacitor, Inductor, Potentiometer, ResistiveVoltageSource, IdealVoltageSource, Ground.
  * WDFAdaptors.h: SeriesAdaptor, ParallelAdaptor, PolarityInverter.
  * WDFNonlinear.h: Nonlinear1Port, DiodePair (1N4148 / TS9) mit Newton-Raphson-Solver.
  * Triode12AX7.h: Koren 12AX7 Modell, 128x128 2D-LUT mit AVX2/SIMD Bilinear-Interpolation, Kathoden-Basisschaltung (TriodeStage).
* [x] **Unit-Tests (tests/):**
  * test_wdf_linear.cpp: RC-Lowpass, RLC-Bandpass & Primitives (18/18 Tests PASS).
  * test_wdf_nonlinear.cpp: DiodePair I-V, 2D-LUT Genauigkeit, 12AX7 Gain/Harmonics & Stabilität (7/7 Tests PASS).
  * test_wdf_adaptors.cpp: Scattering & FMV Tone Stack (13/13 Tests PASS).
  * test_speaker.cpp: Klippel Speaker & Cone Breakup (6/6 Tests PASS).
  * test_convolver.cpp: Zero-Latency Uniform Partitioned Convolver & Full Rig (4/4 Tests PASS).
* [x] **Arbeitspaket 1.5: Zero-Latency Convolver & JUCE Plugin:**
  * PartitionedConvolver.h: Zero-Latency Overlap-Save FFT Partitioning (Head FIR + Tail FFTs) mit AVX2/FMA SIMD.
  * PluginProcessor & PluginEditor: Vollständige DSP-Kette mit APVTS (Input Gain -> 12AX7 Triode -> FMV ToneStack -> Klippel Speaker -> Cone Breakup -> Partitioned Convolver -> Master).

---

## 6. Phase 2: Pedale, Preamps & Endstufen

* [x] **Arbeitspaket 2.1: Analoge & WDF Pedale (Branch: `feature/phase2-pedals`):**
  * `DiodeClipper` in `WDFNonlinear.h`: Konfigurierbare Multi-Dioden-Solver ($N_f, N_r$).
  * `MarshallBluesbreaker.h`: 4-Dioden 1.2V Soft-Clipping & aktive Tonestufe.
  * `TubeScreamerTS9.h`: 720 Hz Hochpass, antiparallele 1N4148 Dioden, aktive TS-Tonestufe.
  * `SuperOverdriveSD1.h`: Asymmetrisches 3-Dioden Clipping ($2+1$ -> $+1.2\text{V} / -0.6\text{V}$) mit $k_2$-Harmonischen.
  * `FuzzFace.h`: 2-Transistor Shunt-Feedback Modell mit Germanium/Silizium-Sättigung und dynamischem Volume-Cleanup.
  * `TrebleBooster.h`: Germanium OC44 Transistorstufe mit 5 nF Eingangskopplung (> 20 dB Treble-Boost bei 3 kHz).
  * `tests/test_pedals.cpp`: 9/9 Tests PASS (Dioden-Clipping, Frequenzselektion, Asymmetrie, Dynamik & Full Chain Integration).
* [x] **Arbeitspaket 2.2: Preamps & Kathodenfolger (Branch: `feature/phase2-preamps`):**
  * `CathodeFollower.h`: 12AX7 Kathodenfolger WDF-Treiber ($Z_{out} \approx 600\,\Omega < 1000\,\Omega$, $A_v \approx 0.95-0.98$), exakte Gitterstrom-Kompression ($I_g$ bei $V_g > V_k$).
  * `BluesbreakerPreamp.h`: Marshall JTM45 / 1962 Bluesbreaker Preamp (V1 Bright/Normal, V2a, V2b Kathodenfolger, Marshall FMV Tone Stack).
  * `JCM800Preamp.h`: Marshall JCM800 2203 Preamp (V1a, Gain-Peaker 470pF/470k, V1b Cold Clipper $10\text{ k}\Omega$ mit starker $k_2$-Asymmetrie, V2a, V2b Kathodenfolger, FMV Tone Stack).
  * `BassmanPreamp.h`: Fender 5F6-A Tweed Bassman Preamp (V1 12AY7/12AX7, Volume mit Bright-Cap, V2a, V2b Kathodenfolger, 5F6-A Tone Stack).
  * `BlackfacePreamp.h`: Fender AB763 Deluxe Reverb Preamp (V1a, AB763 100k Slope Tone Stack, Volume mit schaltbarem 120pF Bright-Cap, V1b Recovery).
  * `AC30Preamp.h`: Vox AC30 Top Boost Preamp (V1, V2a, V2b Kathodenfolger, Top Boost Tone Stack, passiver Cut-Regler).
  * `tests/test_preamps.cpp`: 9/9 Tests PASS (Zout, Av, Dynamik, Cold-Clipper Asymmetrie, Bright-Caps, Cut-Regler, Full Rig Integration).
* [x] **Arbeitspaket 2.3: Endstufen & Trafo/Sag (`src/dsp/circuits/poweramps/`):**
  * `PowerampBase.h`: Push-Pull & Single-Ended Röhren-Topologie, Phasen-Inverter, dynamic Sag & Transformer Saturation.
  * `PowerampKT66.h`, `PowerampEL34.h`, `Poweramp6L6.h`, `PowerampEL84.h`, `Poweramp6V6.h`.
  * `tests/test_poweramps.cpp`: Tests PASS (Harmonische Verzerrung, Sag-Kompression, Push-Pull Symmetrie).
* [x] **Arbeitspaket 2.4: RigManager & Test-Suiten:**
  * `RigManager.h`: Verdrahtung aller 5 Kern-Rigs mit ToneStack, Poweramp und Klippel-Speaker.
  * `tests/test_rigs.cpp` & `tests/test_vst_signal_flow.cpp`: Tests PASS.

---

## 7. Nächste Phase: JUCE 8 UI, APVTS Binding & Minimum-Phase Oversampling

Gemäß ADR 0001, ADR 0002 und ADR 0003:
* [ ] **AP 3.1: Global Block 4x Oversampling** (IIR Halfband Minimum-Phase, < 0.2 ms Latenz).
* [ ] **AP 3.2: APVTS Parameter Binding & Sub-Sampled Smoothing** (16-Sample Intervall, flache Parameter-IDs).
* [ ] **AP 3.3: JUCE 8 Single-View Rack UI** (Pure Vector Graphics, Rig-Selector, Amp-Controls, Cab-Sektion).
* [ ] **AP 3.4: Embedded Binary Reference IRs & Stereo Convolver Integration**.
