# Aktueller Produktstand und nÃ¤chste Arbeit

Stand31.10.2026, aktuelle Version0.9.14. EigentÃ¼mer Codex, Branch codex/playability-20261031. Antigravity-Auftrag3727 zurÃ¼ckgezogen; Ãœbergang in Gitea3728. Keine weiteren AgentenauftrÃ¤ge vergeben.

## Erledigt und unabhÃ¤ngig geprÃ¼ft
- #3718 wurde am26.10. umgesetzt. Bericht scheiterte an Windows-Textkonvertierung bei ar-p-BinÃ¤rextraktion. Korrekte ar-x-Extraktion identisch; D-Rendervergleich6Stereo-FÃ¤lle bitgleich. Das bedeutet keine Gesamtfreigabe.
- [01 Zustand](issues/01-state-and-restart.md): gespeicherte Reglerwerte bleiben beim ersten Audioblock und Audio-Neustart erhalten; expliziter Werkswechsel bleibt funktional.
- [02 RÃ¼ckwirkung](issues/02-speaker-coupling.md): doppelte Back-EMF-Addition beseitigt, kein Bauteilwert geÃ¤ndert.
- [03 Aufnahmepegel](issues/03-recording-level.md): geglÃ¤tteter globaler OUTPUT-Regler nach Amp/Cab/Hall, Default-15dB vor digitalem Limiter; physischer Drive bleibt unverÃ¤ndert.

## Lieferung
Version0.9.7 (ASIO-ErgÃ¤nzung zu0.9.6). Eigener echter VST3-Host48kHz/128, alle fÃ¼nf Rigs;57Preset-/UI- und27Rig-Tests bestanden. Laufdetails, Vorher/Nachher, negative Mutation, WAVs und Installationshashes: C:/Users/MW-Guitars/Documents/Codex/2026-09-18/s/work/verification-3718/. MaÃŸgeblich fÃ¼r Installation: deployment.json, nicht allein ein erfolgreicher Build.

## Naechste konkrete Arbeit â€” Codex
1. Bassman5F6-A: Originalscan erneut gelesen. V1-Versorgung325V ist eingezeichnet; Zielplattenpunkt150V mit +/-20%-Hinweis, Modell bisher193V. Versorgung nicht zum Kaschieren umstimmen. Nominale12AY7-Kennlinie anhand Herstellerkurven ueber mehrere Punkte abgleichen; danach Gesamt-BOM vervollstaendigen und spielbar liefern.
2. Bluesbreaker1962-Combo bleibt gewaehlt, Variantenfrage beantwortet. Rest: schlecht lesbare Tremolo-/Mixerwerte verifizieren, Audio-Rueckwirkung auf die Germaniumbasis verbessern, originale2x12-Cabinet-Abbildung. Umgesetztes Tremolo nicht als vollstaendige Originalgeraeteabnahme werten.
3. Danach weitere fehlende Originalkanaele/-regler (AB763, AC30, JCM800) und Schaltungszuordnung. Eigene technische Arbeit fortsetzen; keine neuen Antigravity-Auftraege. Jeden fertigen Schritt mit Version/Releasezeit an die vier bekannten Ziele liefern.

## Statuskorrektur
Die Ã¤ltere .scratch/dsp/map.md enthÃ¤lt historische Abschlussbehauptungen. Sie ist kein Nachweis fÃ¼r vollstÃ¤ndige aktuelle Schaltungsabnahme. Der Gesamtauftrag ist offen. Stille Antigravity-Zustellungen nicht erneut als aktive Arbeit behandeln; Codex setzt selbst fort. Nicht auf RÃ¼ckmeldungen von Markus oder Antigravity warten, solange unabhÃ¤ngige technische Arbeit mÃ¶glich ist.

## Neuester Beleg
0.9.7: docs/releases/0.9.7.md; realer ASIO-Lauf und aktuelle Lieferung in task/work/verification-3718/asio-stream-results.json und asio-deployment.json. Keine neuen Antigravity-AuftrÃ¤ge.

## Aktuelle Lieferung0.9.8
[05 Originalregler/Status](issues/05-original-controls-status.md) erledigt. Massgeblich task/work/verification-3731/deployment.json; vorherige Versionen historisch. Die UI nennt ihren eingebetteten Versions-/Releasezeitstand.10Modelle:50â€“75% erledigte Arbeitspakete, keine Klangtreuequote.

## Aktuelle Lieferung 0.9.9
Sampleweise Lautsprecherkopplung beseitigt fs/16-Seitenbaender; Belege task/work/verification-3732. Naechste Arbeit aktiv: vollstaendiger Rangemaster-Knotensolver und danach Bassman/JTM45-Kanaele. Nutzer31.10. bestaetigt Stoerton nur bei Eingang/Ausklingen.

## Aktuelle Lieferung0.9.10
Rangemaster nominales Netz inklusive aller9R/C/Q und beider Transistoruebergaenge/Last gekoppelt; Referenz und Grenzen docs/releases/0.9.10.md. Menschliches Hoeren offen. Naechste eigene Produktarbeit: Bassman/JTM45 zwei Kanaele und Originalvolumes, geteilte Kathode und Lastwechsel erhalten.

## Aktuelle Arbeit0.9.11
Bassman/JTM45 zweikanaliges V1-Netz, zweite Originallautstaerke und High/Low/Y-Eingangsauswahl integriert. docs/releases/0.9.11.md und task/work/verification-3734. Abschlusslieferung nach ASIO/Manifest. Offen: Marshall-Zielvariante (bisheriger Combo-Plan enthaelt Tremolo, UI/JTM45-Bezeichnung gemischt), Tremolo Speed/Intensity; Bassman12AY7-Arbeitspunktkalibrierung und Gesamtbauteilabgleich. Nicht als Gesamtprojektabschluss melden.


## Lieferung 0.9.12
Markus hat den Bluesbreaker-Combo einschliesslich Tremolo bestaetigt; die Variantenfrage ist beantwortet. Speed/Intensity/Fussschalter und Normal-Kanal-Tremolopfad implementiert. 0.9.12: Mono-/Stereo-ASIO48k/128 ohne Deadline-Ueberschreitung. Vier-Orte-Lieferung wird durch task/work/verification-3735/deployment.json nachgewiesen. Release-/Modellgrenzen: docs/releases/0.9.12.md; Task work/verification-3735. Noch keine Gesamtabnahme. Nach Lieferung: Scanwerte/Transistor-Basisrueckwirkung und Combo2x12 offen; daneben Bassman12AY7-Arbeitspunktkalibrierung und Gesamt-BOM weiterbearbeiten. Codex bleibt alleiniger Entwickler.


## Lieferung0.9.13 â€” Schaltplanabgleich und Alnico-Combo
680k-Tremolotreiber korrigiert. Offene2x12Alnico als Bluesbreaker-Default geliefert;
Celestion-Blue-Frequenzkurvenproxy, keine historische Boxenmessung. Details/4offene
Scanlesarten: docs/reference-data/bluesbreaker-source-audit.md. Abgleich und
Lieferbelege task/work/verification-3736. Mono-in/Stereo-out48k/128:3ASIO-Faelle0
Ueberschreitungen,max1830.4us. Unabhaengiges Stereo-in48k/128 und256: rote Laeufe,
auch alte0.9.12im128er Vergleich rot. Nicht als vollstaendige Stereo-Echtzeitfreigabe
werten. Naechste eigene Arbeit: Stereo-CPU-Reserve profilieren/verbessern und
Bassman12AY7-Kalibrierung; vier Scanlesarten brauchen sauberere gleiche Revision.
Neue Cabinetwahl in alten Projektstaenden explizit waehlen; gespeicherte individuelle
Cabinetwerte werden nicht ueberschrieben. Keine Antigravity-Auftraege.


## Lieferung0.9.14 — Eingangsnetz effizienter
Unveraenderte Loesung nach Newton-Konvergenz wird wiederverwendet; keine
Bauteil-/Toleranzreduktion. 240Faelle/2.88MioSamples bitgleich, auch erzwungener
Iterationslimitpfad. Drei alternierende Stereo-Rig-Laeufe: Median15.9% weniger
Rechenzeit. Mono-ASIO48k/128 in3Faellen0Ueberschreitungen, max1685.2us.
Stereo weiter offen: zwei Laeufe mit je2Ueberschreitungen; zeitgestempelte
Langsamstellen liegen nicht an den programmierten Reglerwechseln. Belege:
task/work/cpu-20261031/, docs/releases/0.9.14.md. Naechste konkrete Schaltungsarbeit:
Bassman12AY7-Kennlinie/DC; verbleibende Stereo-Spitzen gezielt nach Faltungsbursts
und Unterbrechungen trennen. Keine neuen Antigravity-Auftraege.
