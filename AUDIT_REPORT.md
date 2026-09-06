# AUDIT REPORT: WDF Guitar Rig v0.5.9 (Physical Spring Reverb & Driver Modeling)

## 1. Übersicht & Scope
* **Geprüfter Scope:**
  - Authentische Schaltungsüberprüfung aller 5 Pedale (Bluesbreaker, TS-9, SD-1, Fuzz Face, Treble Booster).
  - Physikalische Eingangsimpedanz- und Miller-Kopplung (Issue #16).
  - Dual-Stage Drive-Potentiometer des Marshall BB-1 (Issue #15).
  - Physikalische Master-Volume-Regelung an den Endröhrengittern (Issue #14).
  - Physikalische Spring-Reverb-Modellierung (12AT7 Driver + Accutronics Tank Convolver, Issue #23).
* **Datum / Status:** 2026-09-06 / Verified & Deployed (v0.5.9).
* **Prüfmethodik:** Ponytail Standard (YAGNI, DRY, Clean-Code, C++20, Zero-Heap im Audiopfad).

---

## 2. Strukturierte Befunde & Analyse

### A. Pedal-Schaltungen bei Minimal-Aussteuerung (Drive = 0.00, Vin = 100 mV Peak)
* **Marshall Bluesbreaker (BB-1):**
  - Schaltung: Dual-Stage Poti (Pin 2 an IC1A-Out, Pin 1 Rfb1 0-100k, Pin 3 Rseries2 100k-0).
  - Messung: Vout = 0.20V Peak, **THD = 0.01% (100% clean)**.
  - Befund: PASS. Absolut sauberer Clean-Boost bei Min-Drive.
* **Dallas Rangemaster Treble Booster:**
  - Schaltung: Germanium OC44 Transistor, Emitter-Gegenkopplung.
  - Messung: Vout = 0.09V Peak, **THD = 0.05% (100% clean, Unity Gain)**.
  - Befund: PASS.
* **Boss SD-1 Super Overdrive:**
  - Schaltung: Asymmetrische Dioden (2 Vorwärts / 1 Rückwärts), R6 = 33k, Av_min = 8.0x.
  - Messung: Vout = 0.75V Peak, **THD = 10.39% (k2 = 8.78% dominant)**.
  - Befund: PASS. Schaltungsgetreuer Röhren-Bite durch k2-Asymmetrie.
* **Ibanez TS9 Tube Screamer:**
  - Schaltung: Symmetrische Dioden (1+1 1N4148), R3 = 51k, Av_min = 11.85x (+21.5 dB), 723 Hz Nach-Tiefpass.
  - Messung: Vout = 0.84V Peak, **THD = 6.56% (k2 = 0.00%, k3 dominant)**.
  - Befund: PASS. Reales Verhalten (kein reiner Clean-Boost bei Min-Drive; Dioden clippen Transienten > 50 mV).
* **Dallas-Arbiter Fuzz Face:**
  - Schaltung: 2-Transistor Shunt-Feedback, Germanium-Sättigung (+0.9V / -0.45V).
  - Messung: Vout = 0.86V Peak, **THD = 13.51%**.
  - Befund: PASS. Authentisch; Clean-Up erfolgt im Original über das Gitarren-Volume.

### B. Physikalische Pedal-to-Amp Impedanzkopplung
* **TS9 Gepuffert (Rout = 100 Ohm -> Rin = 1M):** Insertion Loss < 0.001 dB (Hdiv = 0.9999).
* **Fuzz Face Ungepuffert (Rout = 112k Ohm -> Rin = 1M):** Insertion Loss ~ -1.0 dB (Hdiv = 0.8996).
* **Befund:** PASS.

### C. Physikalische Spring-Reverb-Modellierung & Kalibrierung (Issues #26 & #27)
* **Rate-Decoupling:** Decoupled Spring Tank Convolver von 4x Oversampling (192 kHz) auf Basis-Samplerate (48 kHz) via 4:1 Boxcar-Downsampling & linearer Interpolation.
* **Audio-Taper & Gain-Staging (Issue #27):** 100k-A Audio-Taper ($mix^2$) und Gain-Staging ($kRecoveryGain = 0.38$) kalibriert. Reglerweg von 0.0 bis 1.0 musikalisch nutzbar; kein Übertönen des Direktsignals mehr.
* **Natürlicher Hallausklang (Issue #27):** IR auf 81.920 Samples (~1.71s) verlängert. Bounces und Diffusionsfeld klingen dank Frequenzdämpfung ($\tau_{\text{mid}} = 0.23s$, $\tau_{\text{high}} = 0.14s$) auf $<-60\text{ dB}$ ab. 6.144 Samples Hann-Fade-Out am Buffer-Ende eliminiert jeglichen hörbaren Cutoff/Klick.
* **Diffusionsfeld:** 48 statische Sinus-Moden (Flanger/Chorus-Kammfilter) eliminiert und durch physikalisches Wellenstreuungsfeld ersetzt.
* **Transienten:** Initialer 29 ms Dispersions-Chirp ("Drip/Boing") für authentischen Anschlag erhalten.

### D. Authentischer Endstufen-Sag & Entfernung des künstlichen Sag-Reglers (Issue #28)
* **Physikalische Schaltungstreue:** Vintage-Röhrenverstärker besitzen kein Frontpanel-Sag-Poti. Dynamischer B+ Spannungseinbruch ist eine feste Eigenschaft von Transformator, Gleichrichterventil (GZ34/5AR4/5U4GB bzw. 1N4007 Siliziumbrücke) und Siebelkos.
* **Maßnahmen:**
  - Künstlicher `sag_amount` APVTS-Parameter und `SAG`-Knob restlos eliminiert.
  - GUI Sektion 4 (Poweramp) sauber auf die zwei originalen Bedienelemente (`Presence` und `Master`) zentriert.
  - Alle 5 Endstufenschaltungen operieren dauerhaft und fest auf ihren exakten Schaltungswerten (100% Bauteil-Sag):
    * KT66 (JTM45): GZ34 Röhre (15% Sag, 15ms/100ms, 400V B+).
    * 6L6 (5F6-A): 5AR4 Röhre (8% Sag, 8ms/80ms, 470V B+).
    * 6V6 (AB763): 5U4GB Röhre (10% Sag, 10ms/90ms, 410V B+).
    * EL34 (2203): Silizium-Diodenbrücke (4% Sag, 5ms/50ms, 460V B+).
    * EL84 (AC30): GZ34 Röhre + Kathoden-Bias (15% Sag, 15ms/100ms, 320V B+).
* **Netto-Diff:** Deletion over addition (-48 Zeilen Dead Code & Glättungs-Overhead entfernt).

### E. Deployment & Binaries
* D:\Audio\VST-Plugins\WDF.vst3 (06.09.2026, 23:16:45)
* D:\Audio\VST-Plugins\VST3\WDF.vst3 (06.09.2026, 23:16:45)
* C:\Program Files\Common Files\VST3\WDF.vst3 (06.09.2026, 23:16:45)
* D:\Audio\VST-Plugins\WDF.exe (06.09.2026, 23:16:43)

---

## 3. Review-Urteil & Metrik
* **Bloat-Befunde:** 0 Bloat-Befunde.
* **Architektur-Konformität:** 100% WDF, analoge Schaltungstreue & C++20 Standard-Bordmittel.
* **Test-Score:** 7/7 Test-Suiten PASSED (100%):
  - pedals_tests: 18/18 PASS
  - preamps_tests: 9/9 PASS
  - poweramps_tests: 8/8 PASS
  - reverb_tests: 12/12 PASS (CPU Load = 4.23% @ 48 kHz)
  - rigs_tests: 23/23 PASS
  - ui_presets_tests: 18/18 PASS
  - cpu_throughput_tests: 3/3 PASS (Blackface '65 @ 4x OS: 18.54% CPU load)
  - denormal_rt_tests: 2/2 PASS
  - buffer_stress_tests: 3/3 PASS
