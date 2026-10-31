# Aktueller Produktstand und nächste Arbeit

Stand31.10.2026. Eigentümer Codex, Branch codex/playability-20261031. Antigravity-Auftrag3727 zurückgezogen; Übergang in Gitea3728. Keine weiteren Agentenaufträge vergeben.

## Erledigt und unabhängig geprüft
- #3718 wurde am26.10. umgesetzt. Bericht scheiterte an Windows-Textkonvertierung bei ar-p-Binärextraktion. Korrekte ar-x-Extraktion identisch; D-Rendervergleich6Stereo-Fälle bitgleich. Das bedeutet keine Gesamtfreigabe.
- [01 Zustand](issues/01-state-and-restart.md): gespeicherte Reglerwerte bleiben beim ersten Audioblock und Audio-Neustart erhalten; expliziter Werkswechsel bleibt funktional.
- [02 Rückwirkung](issues/02-speaker-coupling.md): doppelte Back-EMF-Addition beseitigt, kein Bauteilwert geändert.
- [03 Aufnahmepegel](issues/03-recording-level.md): geglätteter globaler OUTPUT-Regler nach Amp/Cab/Hall, Default-15dB vor digitalem Limiter; physischer Drive bleibt unverändert.

## Lieferung
Version0.9.7 (ASIO-Ergänzung zu0.9.6). Eigener echter VST3-Host48kHz/128, alle fünf Rigs;57Preset-/UI- und27Rig-Tests bestanden. Laufdetails, Vorher/Nachher, negative Mutation, WAVs und Installationshashes: C:/Users/MW-Guitars/Documents/Codex/2026-09-18/s/work/verification-3718/. Maßgeblich für Installation: deployment.json, nicht allein ein erfolgreicher Build.

## Nächste konkrete Arbeit (Codex, Nutzerpriorität31.10.)
1. Originalschaltungen und Bedienelemente weiter vervollstaendigen. Rangemaster: C3-Versorgung und Grosssignal-Rueckwirkung anhand fester GGG2003-Referenz; genaue8/9-R/C/Q-Zuordnung in docs/implementation-status.md. Danach fehlender zweiter Kanal/Volume bei Bassman5F6-A und JTM45; deren Schaltplan-/Variantenkonflikte zuerst aufloesen. Keine zusätzlichen Tests als Ersatz fuer Produktfortschritt.
2. Jede abgeschlossene Aenderung bauen, an alle4bekannten Orte liefern, Versionsnummer und eingebettete Releasezeit aktualisieren. Fuer Prozentanzeige nur belegte Pakete in src/plugin/ImplementationStatus.h setzen und docs/implementation-status.md abgleichen. Keine Genauigkeitsprozente erfinden.
3.96kHz/128 und die3roten Modellreferenzsuiten gezielt neben der Produktarbeit weiterbearbeiten. Reale48k/128-Amps und Pedale sind begrenzt gemessen; Hoer-/physische Gitarreneingangsabnahme nicht behaupten.

## Statuskorrektur
Die ältere .scratch/dsp/map.md enthält historische Abschlussbehauptungen. Sie ist kein Nachweis für vollständige aktuelle Schaltungsabnahme. Der Gesamtauftrag ist offen. Stille Antigravity-Zustellungen nicht erneut als aktive Arbeit behandeln; Codex setzt selbst fort. Nicht auf Rückmeldungen von Markus oder Antigravity warten, solange unabhängige technische Arbeit möglich ist.

## Neuester Beleg
0.9.7: docs/releases/0.9.7.md; realer ASIO-Lauf und aktuelle Lieferung in task/work/verification-3718/asio-stream-results.json und asio-deployment.json. Keine neuen Antigravity-Aufträge.

## Aktuelle Lieferung0.9.8
[05 Originalregler/Status](issues/05-original-controls-status.md) erledigt. Massgeblich task/work/verification-3731/deployment.json; vorherige Versionen historisch. Die UI nennt ihren eingebetteten Versions-/Releasezeitstand.10Modelle:50–75% erledigte Arbeitspakete, keine Klangtreuequote.

## Aktuelle Lieferung 0.9.9
Sampleweise Lautsprecherkopplung beseitigt fs/16-Seitenbaender; Belege task/work/verification-3732. Naechste Arbeit aktiv: vollstaendiger Rangemaster-Knotensolver und danach Bassman/JTM45-Kanaele. Nutzer31.10. bestaetigt Stoerton nur bei Eingang/Ausklingen.

## Aktuelle Lieferung0.9.10
Rangemaster nominales Netz inklusive aller9R/C/Q und beider Transistoruebergaenge/Last gekoppelt; Referenz und Grenzen docs/releases/0.9.10.md. Menschliches Hoeren offen. Naechste eigene Produktarbeit: Bassman/JTM45 zwei Kanaele und Originalvolumes, geteilte Kathode und Lastwechsel erhalten.

## Aktuelle Arbeit0.9.11
Bassman/JTM45 zweikanaliges V1-Netz, zweite Originallautstaerke und High/Low/Y-Eingangsauswahl integriert. docs/releases/0.9.11.md und task/work/verification-3734. Abschlusslieferung nach ASIO/Manifest. Offen: Marshall-Zielvariante (bisheriger Combo-Plan enthaelt Tremolo, UI/JTM45-Bezeichnung gemischt), Tremolo Speed/Intensity; Bassman12AY7-Arbeitspunktkalibrierung und Gesamtbauteilabgleich. Nicht als Gesamtprojektabschluss melden.
