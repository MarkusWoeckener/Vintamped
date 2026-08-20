# WDFGuitarRig

High-Performance Real-Time Physical Circuit & Hybrid-Speaker Guitar Simulation (C++20 / JUCE).

## Architektur-Highlights
- **Core Engine:** Wave Digital Filters (WDF) mit Nodal K-Method Solver.
- **Röhren-Modelle:** 2D-Hermite-Splines (SIMD AVX2) für 12AX7, EL34, 6L6, 6V6.
- **Vollkopplung:**
  - Pedal (Miller-Feedback) <-> Amp (Preamp + Poweramp).
  - Amp (Ausgangsübertrager) <-> Speaker (Klippel-Elektromechanik & Back-EMF).
- **3-Stufen Hybrid Speaker:**
  1. Nichtlineare Schwingspulen-Physik ((x), K_{ms}(x), L_e(x,i)$, Back-EMF).
  2. Papiermembran Cone-Breakup (Modalsynthese).
  3. Latenzfreie FFT-Partitioned-Convolution (externe IRs).

## Entwicklungsprinzipien (Verbindlich)
- **YAGNI:** Minimaler funktionierender Code, keine spekulativen Abstraktionen.
- **DRY:** Wiederverwendung von WDF-Primitiven und SIMD-Templates.
- **Clean-Code:** C++20 Standard-Bordmittel vor externen Abhängigkeiten.
- **Issue/Branch:** Eigener Branch für jedes Feature.
