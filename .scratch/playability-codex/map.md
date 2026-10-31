# Aktueller Produktstand und nächste Arbeit

Stand31.10.2026. Eigentümer Codex, Branch codex/playability-20261031. Antigravity-Auftrag3727 zurückgezogen; Übergang in Gitea3728. Keine weiteren Agentenaufträge vergeben.

## Erledigt und unabhängig geprüft
- #3718 wurde am26.10. umgesetzt. Bericht scheiterte an Windows-Textkonvertierung bei ar-p-Binärextraktion. Korrekte ar-x-Extraktion identisch; D-Rendervergleich6Stereo-Fälle bitgleich. Das bedeutet keine Gesamtfreigabe.
- [01 Zustand](issues/01-state-and-restart.md): gespeicherte Reglerwerte bleiben beim ersten Audioblock und Audio-Neustart erhalten; expliziter Werkswechsel bleibt funktional.
- [02 Rückwirkung](issues/02-speaker-coupling.md): doppelte Back-EMF-Addition beseitigt, kein Bauteilwert geändert.
- [03 Aufnahmepegel](issues/03-recording-level.md): geglätteter globaler OUTPUT-Regler nach Amp/Cab/Hall, Default-15dB vor digitalem Limiter; physischer Drive bleibt unverändert.

## Lieferung
Version0.9.7 (ASIO-Ergänzung zu0.9.6). Eigener echter VST3-Host48kHz/128, alle fünf Rigs;57Preset-/UI- und27Rig-Tests bestanden. Laufdetails, Vorher/Nachher, negative Mutation, WAVs und Installationshashes: C:/Users/MW-Guitars/Documents/Codex/2026-09-18/s/work/verification-3718/. Maßgeblich für Installation: deployment.json, nicht allein ein erfolgreicher Build.

## Nächste konkrete Arbeit (Codex)
1. [04 ASIO](issues/04-asio-streaming.md) erledigt: native Focusrite-Unterstützung ergänzt, reales48kHz/128-Streaming mit Reglerwechseln und Audio-Neustart gemessen. Ausgang im Test stumm. Nächste technische Prüfung:96kHz/128 mit korrekt resampelter Eingangsvorlage; Hardware-Gitarreneingang und Hören bleiben eigene Abnahme.
2. Originalbedienelemente und vollständige Signalpfade pro Amp/Pedal gegen die bereits festgelegten Originalreferenzen abschließen. Aktuelle Oberfläche enthält weiterhin Modell-/Routingoptionen und teils nicht originale Regler; globale OUTPUT-Regelung ist ausdrücklich kein Amp-Regler.
3. Drei rote Baselinesuiten gezielt triagieren (wdf_nonlinear,poweramps,jcm800_pi). powerampsTest9 scheitert am Ruhestrom0.1628A außerhalb0.18..0.23, nicht an der bestandenen Sag-Grenze. Keine Tests durch reine Grenzlockerung grün machen. Beleg .scratch/baseline-red-tests-20261031/.

## Statuskorrektur
Die ältere .scratch/dsp/map.md enthält historische Abschlussbehauptungen. Sie ist kein Nachweis für vollständige aktuelle Schaltungsabnahme. Der Gesamtauftrag ist offen. Stille Antigravity-Zustellungen nicht erneut als aktive Arbeit behandeln; Codex setzt selbst fort. Nicht auf Rückmeldungen von Markus oder Antigravity warten, solange unabhängige technische Arbeit möglich ist.

## Neuester Beleg
0.9.7: docs/releases/0.9.7.md; realer ASIO-Lauf und aktuelle Lieferung in task/work/verification-3718/asio-stream-results.json und asio-deployment.json. Keine neuen Antigravity-Aufträge.
