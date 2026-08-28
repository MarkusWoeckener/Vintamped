# Domain Glossary: WDFGuitarRig

## Core Concepts & DSP Terms

### Wave Digital Filters (WDF)
* **Wave Variables ($a, b$):** $a$ ist die einfallende Spannungswelle ($v + iR$), $b$ die reflektierte Spannungswelle ($v - iR$).
* **Port-Widerstand ($R_0$) / Port-Leitwert ($G_0$):** Impedanz an einem WDF-Knoten, bestimmt durch Bauteilwerte und Sample-Rate.
* **Scattering:** Berechnung reflektierter Wellen an Serien- und Parallel-Adaptoren basierend auf Port-Impedanzen.
* **Nonlinear Solver:** Nullstellenfindung (Newton-Raphson / Look-Up-Table mit SIMD) an Wurzelknoten zur Kopplung von Röhren und Dioden.

### Signal Chain & Oversampling
* **Amp Chain:** Signalkette bestehend aus Input-Filter, Preamp-Stufen, Tonestack, Poweramp und Sag-Netzwerk.
* **Global Block Oversampling:** 4x Oversampling der gesamten nichtlinearen Amp-Kette mittels IIR-Halfband Minimum-Phase Filtern für minimale Latenz (< 0.2 ms) bei optimalem Spielgefühl.
* **Sub-sampled Parameter Smoothing:** Glättung von Potentiometer-Werten (`juce::SmoothedValue`), wobei WDF-Portwiderstände und Streumatrizen alle 16 Samples (~0.33 ms @ 48 kHz) aktualisiert werden, um Knacken ohne hohe CPU-Last zu vermeiden.
* **Channel Routing:** Mono-in (Gitarrensignal) → Mono WDF-Amp-DSP → Stereo-out (Stereo Cab/IR Convolver mit Raumabbildung).

### Plugin Architecture & UI
* **Single-View Rack UI:** Kompakte Einzelfenster-Oberfläche mit Rig-Wahlschalter, Amp-Reglern (Gain, Tone Stack, Master) und Cab/IR-Sektion.
* **Pure Vector Graphics:** Vollständig vektorbasierte GUI (JUCE `Graphics`), DPI-unabhängig und ohne externe Bitmap-Assets.
* **Smart Default Presets:** Beim Rig-Wechsel werden Regler und Cab-IRs automatisch auf authentische Sweet-Spot-Defaults initialisiert.
* **Flat APVTS Parameter Scheme:** Eindeutige, flache Parameter-IDs (`rig_type`, `amp_gain`, `amp_bass`, `amp_mid`, `amp_treble`, `amp_presence`, `amp_master`, `cab_bypass`, `cab_ir_select`, `oversampling_enabled`) für DAW-Kompatibilität.

### Speaker & Akustik
* **Klippel Non-linear Speaker:** Physikalische Simulation von Auslenkung $x$, Membran-Nichtlinearität $K_{ms}(x)$ und Gegeninduktion (Back-EMF) zurück in den Amp.
* **Embedded Reference IR:** Feste, im Binary-Payload enthaltene Impulsantworten für die 5 Kern-Rigs (Greenback, Tweed 4x10, Deluxe 1x12, V30 4x12, Blue Alnico 2x12).
* **Custom IR Loader:** Dynamische Einbindung externer WAV-Impulsantworten zur Laufzeit.

### Plugin Integration
* **APVTS (AudioProcessorValueTreeState):** JUCE-Zentralinstanz für thread-sichere Parameter-Verwaltung, Host-Automatisierung und Preset-Speicherung.
