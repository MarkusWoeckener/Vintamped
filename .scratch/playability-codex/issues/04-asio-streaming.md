# Native ASIO-Unterstützung und reales Streaming
Type: task
Status: resolved
Owner: Codex

## Reproduktion
Der aus exakt derselben SharedCode-Bibliothek wie WDF0.9.6 gelinkte Audiotreiber-Probe liefert Exit1: Windows Audio, Exclusive, Low Latency und DirectSound vorhanden, ASIO fehlt. Focusrite USB ASIO ist in der Windows-Treiberregistrierung vorhanden. JUCE7 setzt JUCE_ASIO ohne Buildoption auf0.

## Entscheidung
Hypothesen: fehlendes Backend (Enumeration zeigt keinen ASIO-Typ), fehlender Treiber (ASIO-Typ ohne Focusrite), Gerät belegt (Treiber vorhanden, open scheitert). Erster Fall ist nachgewiesen. ASIO über expliziten externen SDK-Pfad aktivieren; keine fremden Treiber ändern. Gleichen Probe neu linken und auf Focusrite USB ASIO prüfen, danach den echten VST3 mit stummgeschaltetem Geräteausgang im Hardware-Callback prüfen.

## Abnahme
ASIO-Typ mit Focusrite vorhanden; reale48kHz/128-Callbacks für alle5Rigs, endliche nichtleere DSP-Ausgabe, gemessene Bearbeitungszeiten, Reglerwechsel und Neustart. Hardware-Ausgabe bleibt für unbeaufsichtigte Tests stumm. Dies ersetzt keinen Gitarren-Hörtest. Resultate: task/work/verification-3718/.

## Answer
ASIO fehlte tatsächlich im Build.0.9.7 aktiviert das Backend über expliziten SDK-Pfad. Roter/grüner Geräte-Probe und sechs reale48k/128-Läufe bestanden; siehe docs/releases/0.9.7.md und asio-stream-results.json. Dies schließt die Backend-/Streamingprüfung ab, nicht die96k- oder Hörabnahme.
