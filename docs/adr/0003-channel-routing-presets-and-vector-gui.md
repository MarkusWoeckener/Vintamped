# ADR 0003: Channel Routing, Smart Presets & Pure Vector GUI

* **Status:** Accepted
* **Datum:** 2026-08-28

## Kontext
Gitarren-Signale treffen als Mono-Eingänge ein, benötigen jedoch für realistische Raum- und Lautsprecher-Akustik einen Stereo-Ausgang. Zudem soll das Umschalten von Verstärker-Rigs sofort authentisch klingen, und das UI soll ohne Bild-Dateien ressourcenschonend und skalierbar sein.

## Entscheidungen
1. **Mono-in → Stereo-out Routing:**
   * Mono WDF-Amp-Verarbeitung (spart 50% CPU gegenüber True-Stereo).
   * Nachgeschaltete Stereo-Speaker/IR-Sektion mit Klippel- & Convolution-Breite.
2. **Smart Default Preset Load:**
   * Bei Rig-Wechsel (z. B. '62 Bluesbreaker → '81 JCM800) werden Gain, Tone-Stack-Werte und zugehörige Standard-Cab-IRs auf den jeweiligen Verstärker-Sweet-Spot initialisiert.
3. **Pure Vector Rendering (JUCE Graphics):**
   * Vollständiges Zeichnen aller Regler, Skalen und Frontplatten per C++20 Vektoren (`juce::Path`, Gradients).
   * Keine Bitmap-Abhängigkeiten, gestochen scharf auf allen Monitor-Skalierungen (HiDPI / Retina).

## Konsequenzen
* **Vorteile:**
  * Minimale CPU-Last bei maximaler räumlicher Klangtiefe.
  * Sofort spielfertiger Sound ohne manuelles EQ-Nachjustieren nach Rig-Wechsel.
  * Schlankes Binary ohne Bilddateien, 100% skalierbar.
