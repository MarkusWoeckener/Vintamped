# ADR 0004: Pedal-to-Amp Impedance Coupling & Modular Routing Architecture

* **Status:** Accepted
* **Datum:** 2026-09-06

## Kontext
Die ursprüngliche Architektur (ADR 0002 und ADR 0003) sah ausschließlich fünf fest verdrahtete Verstärker-Rigs vor, wobei Stompbox-Pedale als ideale Null-Ohm-Spannungsquellen direkt in die Röhren-Vorstufen einspeisten. In der Realität interagiert die Ausgangsimpedanz eines Pedals ({out}$) jedoch signifikant mit dem Eingangsnetzwerk des Verstärkers (Gitterableitwiderstand {leak} = 1.0\,\text{M}\Omega$, Gittervorwiderstand {stopper} \in [34\,\text{k}\Omega, 68\,\text{k}\Omega]$ und Miller- plus Kabelkapazität {in} \approx 160 - 210\,\text{pF}$). Ungepufferte Vintage-Pedale (z. B. Fuzz Face mit \,\text{k}\Omega$-Poti) erleiden an .0\,\text{M}\Omega$ reale Pegeldämpfungen von ca. $-1.0\,\text{dB}$ sowie dynamische Höhenbedämpfung, während niederohmige Transistor-Puffer (TS9 mit \,\Omega$) verlustfrei durchgreifen. Zudem verlangten Benutzer nach freier Kombinierbarkeit beliebiger Pedale, Vorstufen, Endstufen und Lautsprecherboxen (Modular Hybrid Routing).

## Entscheidungen
1. **Modulare Signalfluss-Architektur (RigManager):**
   * Die fünf historischen Kern-Rigs ('62 Bluesbreaker, '59 Tweed, '65 Blackface, '81 JCM800, '63 AC30) bleiben als Master-Presets mit authentischen Sweet-Spot-Defaults erhalten.
   * Jede Stufe (PedalType, PreampType, PowerampType, CabinetType) wird in APVTS und UI modular freigeschaltet, um beliebige Hybrid-Kombinationen (z. B. SD-1 $\rightarrow$ AC30 $\rightarrow$ KT66) zuzulassen.
2. **Physikalische Ausgangsimpedanz der Pedale:**
   * Jedes Pedal exponiert seine schaltungsgetreue Ausgangsimpedanz getOutputImpedance():
     - TS9: \,\Omega$ (aktiver Emitterfolger)
     - SD-1: .0\,\text{k}\Omega$ (aktiver Emitterfolger)
     - Bluesbreaker: Dynamische Poti-Stellung \,\text{k}\Omega$ Audio ($\max \approx 25\,\text{k}\Omega$)
     - Fuzz Face: Dynamische Poti-Stellung \,\text{k}\Omega$ linear ($\max \approx 125\,\text{k}\Omega$)
     - Treble Booster: Dynamische Poti-Stellung \,\text{k}\Omega$ linear ($\max \approx 2.5\,\text{k}\Omega$)
     - Direct Guitar: .5\,\text{k}\Omega$ (passiver Single-Coil Pickup + Kabel)
3. **Echtzeit-Bilineare Impedanz- und Miller-Kopplung:**
   * Im 4x-Oversampling-Block (192 kHz) berechnet RigManager vor der ersten Röhrenstufe kontinuierlich:
     H_{div} = \frac{R_{leak}}{R_{out} + R_{leak}}
     \tau = (R_{stopper} + R_{out} \parallel R_{leak}) \cdot C_{in}
   * Umsetzung als latenzfreier Direct Form I / TDF-II 1-Pol Tiefpassfilter.
4. **Physikalische Master-Volume-Regelung:**
   * Master-Volume regelt die Signaldämpfung hinter dem Phase-Inverter unmittelbar vor den Gittern der Endröhren, wodurch Endstufenübersteuerung und GZ34/Silizium-Sag physikalisch authentisch skaliert werden.

## Konsequenzen
* **Vorteile:**
  * Realistische Höhenabrollung und Pegeldämpfung bei Vintage-Pedalen vs. moderne Transistor-Puffer.
  * Vollständige modulare Flexibilität für Sound-Tüftler bei Erhalt der 5 historischen Werks-Presets.
  * Keine Heuristiken oder künstlichen EQ-Kompensationen; rein physikalische Bauteilinteraktion.
* **Nachteile:**
  * Zusätzliche 1-Pol Filteroperation pro Audiosample im Oversampling-Block (CPU-Overhead < 0.05%, vernachlässigbar).
