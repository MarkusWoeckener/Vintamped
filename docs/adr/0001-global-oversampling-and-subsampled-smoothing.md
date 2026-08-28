# ADR 0001: Global Block Oversampling & Sub-Sampled Parameter Smoothing

* **Status:** Accepted
* **Datum:** 2026-08-28

## Kontext
Röhren- und Dioden-Nichtlinearitäten in Wave Digital Filters erzeugen signifikanten Obertongehalt, der bei typischen Abtastraten (44.1 kHz / 48 kHz) zu hörbarem Aliasing führt. Zudem führt kontinuierliches Ändern von WDF-Potentiometerwerten bei jedem Sample zu hoher CPU-Last durch ständige Neuberechnung von Port-Widerständen ($R_0$) und Streumatrizen.

## Entscheidungen
1. **Global Block Oversampling (4x):**
   * Die gesamte Amp-Kette (Input bis Poweramp) wird als geschlossener Block mit 4x Oversampling verarbeitet (`juce::dsp::Oversampling<float>`).
   * Lineare Stufen und Speaker/Convolution bleiben auf 1x Nativrate zur Schonung der CPU.
2. **Sub-Sampled Parameter Smoothing:**
   * Parameterwerte werden mit `juce::SmoothedValue<float>` interpoliert.
   * Die zeitintensive Aktualisierung der WDF-Portwiderstände und Adaptor-Koeffizienten erfolgt sub-sampled (z. B. alle 16 Samples).
3. **Embedded Reference IRs mit Custom Loader:**
   * 5 Referenz-IRs für die Rigs werden direkt als Binary Data im Plugin eingebettet, sodass das Plugin "out of the box" ohne externe Pfadabhängigkeit funktioniert. Ein Custom IR Loader erlaubt das Laden eigener WAV-Dateien.

## Konsequenzen
* **Vorteile:**
  * Drastisch reduziertes Aliasing bei minimalem SIMD/Cache-Overhead.
  * Knackfreie Parameteränderungen bei konstant niedriger CPU-Last (< 3%).
  * Sofortige Spielbereitschaft des Plugins ohne fehlende Asset-Dateien.
* **Nachteile:**
  * Geringfügige Filterlatenz durch Oversampling-Polyphasenfilter (ca. 16–32 Samples Latenz-Kompensation).
