# Domain Glossary: WDFGuitarRig

## Core Concepts & DSP Terms

### Wave Digital Filters (WDF)
* **Wave Variables ($a, b$):** $a$ ist die einfallende Spannungswelle ($v + iR$), $b$ die reflektierte Spannungswelle ($v - iR$).
* **Port-Widerstand ($R_0$) / Port-Leitwert ($G_0$):** Impedanz an einem WDF-Knoten, bestimmt durch Bauteilwerte und Sample-Rate.
* **Scattering:** Berechnung reflektierter Wellen an Serien- und Parallel-Adaptoren basierend auf Port-Impedanzen.
* **Nonlinear Solver:** Nullstellenfindung (Newton-Raphson / Look-Up-Table mit SIMD) an Wurzelknoten zur Kopplung von Röhren und Dioden.

### Signal Chain & Oversampling
* **Amp Chain:** Signalkette bestehend aus Input-Filter, Preamp-Stufen, Tonestack, Poweramp und Sag-Netzwerk.
* **Pedal-to-Amp Impedance Coupling:** Dynamische Anpassung des Spannungsteilers $H_{div} = \frac{R_{leak}}{R_{out} + R_{leak}}$ und Tiefpass-Grenzfrequenz $\tau = (R_{stopper} + R_{out} \parallel R_{leak}) \cdot C_{in}$ zwischen der Ausgangsimpedanz des Pedals und dem Röhrengitter des Verstärkers.
* **TS9 Clean Mod Option:** Umschaltbarer Modus (`pedal_ts9_mod`). Im Werkszustand beträgt $R_3 = 51\,\text{k}\Omega$ ($A_{v,\text{min}} \approx 11.85 / +21.5\,\text{dB}$). Im Clean-Modus wird $R_3$ auf $4.7\,\text{k}\Omega$ reduziert ($A_{v,\text{min}} = 1 + \frac{4.7\,\text{k}\Omega}{4.7\,\text{k}\Omega} = 2.0 / +6\,\text{dB}$), wodurch Transienten bei $\text{Drive} = 0.0$ unterhalb der 1N4148 Diodenschwelle ($0.6\,\text{V}$) bleiben und ein unverzerrter Clean-Boost ermöglicht wird ($C_z = 47\,\text{nF}$ bleibt für den TS-typischen 720 Hz Mid-Hump unverändert).
* **Dual-Stage Potentiometer Topology:** Schaltungstopologie (z. B. Marshall BB-1), bei der ein einzelnes Potentiometer gleichzeitig die Gegenkopplung der Vorstufe (Pin 1) und den Eingangsvorwiderstand der Folgestufe (Pin 3) über den Schleifer (Pin 2) gegenläufig regelt.
* **Physical Master Volume:** Potentiometer hinter dem Phase-Inverter unmittelbar vor den Gittern der Endröhren zur physikalischen Aussteuerung von Röhrensättigung und Netzteil-Sag.
* **Modular Hybrid Routing:** Unabhängige Auswahl beliebiger Stufen (`pedal_type`, `preamp_type`, `poweramp_type`, `cab_type`) neben den 5 historischen Werks-Presets.
* **Global Block Oversampling:** 4x Oversampling der gesamten nichtlinearen Amp-Kette mittels IIR-Halfband Minimum-Phase Filtern für minimale Latenz (< 0.2 ms) bei optimalem Spielgefühl.
* **Sub-sampled Parameter Smoothing:** Glättung von Potentiometer-Werten (`juce::SmoothedValue`), wobei WDF-Portwiderstände und Streumatrizen alle 16 Samples (~0.33 ms @ 48 kHz) aktualisiert werden, um Knacken ohne hohe CPU-Last zu vermeiden.
* **Channel Routing:** Mono-in (Gitarrensignal) → Mono WDF-Amp-DSP → Stereo-out (Stereo Cab/IR Convolver mit Raumabbildung).

### Plugin Architecture & UI
* **Single-View Rack UI:** Dreiteilige Frontpanel-Bedienung: 1. Stompbox Pedal, 2. Tube Preamp & Tone Stack, 3. Poweramp & Master, kombiniert mit Circuit Topology Dropdowns.
* **Pure Vector Graphics:** Vollständig vektorbasierte GUI (JUCE `Graphics`), DPI-unabhängig und ohne externe Bitmap-Assets.
* **Smart Default Presets:** Beim Rig-Wechsel werden Regler und Cab-IRs automatisch auf authentische Sweet-Spot-Defaults initialisiert.
* **Flat APVTS Parameter Scheme:** Eindeutige, flache Parameter-IDs (`rig_preset`, `pedal_type`, `preamp_type`, `poweramp_type`, `cab_type`, `pedal_drive`, `pedal_tone`, `pedal_level`, `gain`, `bass`, `middle`, `treble`, `presence`, `sag_amount`, `master`, `cab_bypass`, `oversampling_enabled`) für DAW-Kompatibilität.

### Modellvarianten
* **JCM800 2204 / 2203:** Der JCM800 verwendet als Referenz den **2204** (50 W, zwei EL34, `PowerampType::EL34_50W`, `PowerampEL34_2204`); das Werkspreset „81 JCM800“ nutzt ihn. Der **2203** (100 W, vier EL34, `PowerampType::EL34_100W`, `PowerampEL34`) bleibt als Endstufe wählbar. Vorstufe, Phasendreher und NFB/Presence sind laut den Marshall-Zeichnungen (Vorstufe 1981 „50W & 100W“, Endstufen „2203 STD“ und „2204 STD“) für beide Modelle gleich. Quellen: docs/jcm800-2204-output-stage.md.

### Speaker & Akustik
* **Klippel Non-linear Speaker:** Physikalische Simulation von Auslenkung $x$, Membran-Nichtlinearität $K_{ms}(x)$ und Gegeninduktion (Back-EMF) zurück in den Amp.
* **Cabinet responses:** Alle sechs Werks-Boxen sind dokumentierte Herstellerkurven-Proxys (Mono, Minimalphase, Generierung zur Laufzeit in Host-Rate), keine Mikrofon-, Gehäuse- oder Raummessung. Tweed4x10 = Jensen P10Q (docs/reference-data/bassman-cabinet), Bluesbreaker2x12Alnico = Celestion Blue mit angenäherter offener Abstrahlung (docs/reference-data/bluesbreaker-source-audit.md), Deluxe1x12 = Jensen C12N 8 Ω, Greenback4x12 = Celestion G12M Greenback, BlueAlnico2x12 = Celestion Blue, Vintage30_4x12 = Celestion Vintage 30 (je docs/reference-data/{deluxe,greenback,blue-alnico,v30}-cabinet/README.md; Entscheidung #19, Umsetzung #20/#21).
* **Custom IR Loader:** Dynamische Einbindung externer WAV-Impulsantworten zur Laufzeit.

### Plugin Integration
* **APVTS (AudioProcessorValueTreeState):** JUCE-Zentralinstanz für thread-sichere Parameter-Verwaltung, Host-Automatisierung und Preset-Speicherung.
