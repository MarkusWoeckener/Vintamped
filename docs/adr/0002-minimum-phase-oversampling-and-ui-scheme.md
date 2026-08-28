# ADR 0002: Minimum Phase Oversampling, 16-Sample Sub-Sampling & Single-View UI

* **Status:** Accepted
* **Datum:** 2026-08-28

## Kontext
Gitarristen reagieren extrem sensibel auf Latenzen über 1.5–2 ms im Signalweg. Lineare Phase-Oversampling-Filter erzeugen 32–64 Samples Gruppenlaufzeit. Zudem erfordert die DAW-Automation ein klares, flaches Parametersystem ohne verwirrende Unterstrukturen.

## Entscheidungen
1. **Minimum-Phase IIR Halfband Oversampling:**
   * 4x Oversampling mit IIR Halfband-Filtern (Direct Form II Transposed) mit minimaler Latenz (< 0.2 ms / ~8 Samples) für maximales Realtime-Spielgefühl.
2. **16-Sample Sub-Sampling Intervall:**
   * Glättungsintervall für WDF-Portwiderstände und Adaptor-Scattering-Matrizen auf exakt 16 Samples fixiert (~0.33 ms @ 48 kHz).
3. **Single-View Rack/Amp Interface:**
   * Übersichtliche Frontpanel-Bedienung: Rig-Selector, Input/Gain, 3-Band Tone Stack (Bass, Mid, Treble), Presence, Master, Cab/IR-Wahlschalter und Oversampling-Toggle.
4. **Flache APVTS Parameter-IDs:**
   * Schema: `rig_type`, `amp_gain`, `amp_bass`, `amp_mid`, `amp_treble`, `amp_presence`, `amp_master`, `cab_bypass`, `cab_ir_select`, `oversampling_enabled`.

## Konsequenzen
* **Vorteile:**
  * Maximale Direktheit beim Anschlag (kein spürbares Latenz-Gefühl).
  * Volle DAW-Automationskompatibilität ohne Verschachtelung.
  * Klare, einfache UI-Bedienung ohne Tab-Wechsel.
