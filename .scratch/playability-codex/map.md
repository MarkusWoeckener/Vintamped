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


## Lauf01.11.2026 — Bassman-Kennlinienabgleich aktiv
GE12AY7-Originaldatenblatt beschafft und visuell gelesen. Nennpunkt250V/-4V:
bisheriges Modell0.976mA statt3mA, gm0.722statt1.75mS. Zwei Kennlinienfits
untersucht; trotz besserem DC-Punkt ueber gesamte Kennlinienspanne unzureichend,
deshalb keine neue Pluginversion. 0.9.14 bleibt installiert. Exakter naechster
Schritt und Rohdaten: task/work/bassman-20261101/notes.md. Niedrigstrom-Ablesung
und Kennlinienrepraesentation weiter pruefen; Versorgung/Bauteile bleiben325V,
820R,100k. Kein externer Blocker, keine Antigravity-Auftraege.


## 0.9.15 — Bassman12AY7 calibrated and plugin validated
Original GE12AY7 plate curves now drive both V1sections through the same256x256
real-time LUT. Nominal250V/-4V:2.98503mA,1.80342mS,25.127kOhm.24independent
curve points pass; maximum9.555%. One further far-negative boundary point has
10.2403%deviation, explicitly retained. V1DC160.18V instead192.22V with original
325V/100k/shared820R unchanged. All manufacturer/mixer/preamp/rig/sideband
checks pass; actualFocusriteASIO48k128mono three cases0overruns,max959.8us.
Delivery/hash evidence: task/work/bassman-20261101/deployment.json.
Details and model bounds: docs/releases/0.9.15.md.
Next concrete own work already prepared: PhaseInverterBassman.h and independent
ten-node reference in task/work/bassman-20261101/pi. Not integrated or deployed
as part of0.9.15. Manufacturer12AX7 calibration proceeds before PI integration;
GE100V/-1V nominal0.5mA vs current0.106858mA. Bassman voltage-chart centers are
not self-consistent with KCL; do not tune rails/resistors to hide that discrepancy.
Current AB763 status corrected: coupled candidate is not in active RigManager.
Codex continues; no Antigravity assignment or user decision required.


## 0.9.16 - Bassman PI/Presence und GE12AX7
Originales PI-/Presence-/Ausgangskondensatornetz produktiv statt generischem PI,
inklusive27kNFB und gespeicherter Gitterkopplungs-Ladungen. GE12AX7 explizit in
BassmanV2/PI; andereAmps unveraendert.31Kennlinienpunkte und unabhaengige10Knoten-
DC/Transient/AC-Referenz bestanden. Ungeplanter25Hz-Zwischenfilter entfernt.
FocusriteASIO48k128mono-in/stereo-out3Faelle0Ueberschreitungen,max1208.1us.
Quellen/Grenzen docs/releases/0.9.16.md; Delivery task/work/bassman-20261101/pi/release.
Ein alter JCM800-Ruhestromtest bleibt rot, identisch im Baselinevergleich.
Naechste eigene Arbeit: BassmanV2,3Klangregel-Kondensatoren und PI gemeinsam
loesen (acht nichtlineare Knoten, passive Schur-Ports). Detaillierte KCL-Orte,
Schaltung und108AC-Lastfaelle: task/work/bassman-20261101/pi/integration-review.md.
Fehlende gegenseitige Last verursacht berechnet bis1.65dB; keine Korrektur-EQ-
Abkuerzung. Vorhandene GE-Tabellen und verifizierten V1 unveraendert wiederverwenden.
Danach V1/V2-Gitterlast,5881/Schirmgitter/Trafo und Original-Netzteilbauteile.
GesamtBassman weiterhin75%=6/8Arbeitspakete, keine vollstaendige Bauteil-/Hoerabnahme.
Keine Antigravity-Auftraege, kein externer Blocker.


## 0.9.17 - Bassman V1/V2/Klangregelung/PI elektrisch gekoppelt
Der komplette Bassman-Vorstufenpfad bis zu den Endroehren-Gittern ist produktiv
gekoppelt. Originale3Klangregel-C und8Knoten-Nichtlinearitaet, V1-Grid-Last ueber
exakten Differentialport; alle14C-Zustaende nur einmal/Sample. AndereAmpmodelle
und benutzerdefinierte Hybridpfade bleiben unveraendert. Herstellerkurvenreused.
Unabhaengige19Knoten-Referenz,81DC/27Endpunkt/18AC-Faelle,576000integrierte
Samples bis12VEingang und ASIO bestanden. Vier reale48k128mono-in/stereo-out
Faelle inkl.allerKlangregler undPreset1->0->1:0Ueberschreitungen,max1682.4us.
Belege task/work/bassman-20261101/v2pi/release/, docs/releases/0.9.17.md.
Naechste eigene Arbeit aktiv: Tung-Sol5881 Anoden-/Schirmstrommodell, Original470R,
Netzteil und Trafo/4Parallelsprecher-Last. Subagentcurve_review arbeitet nur an
neuem TungSol5881.h, docs/reference-data/tungsol5881 und eigenemTest; kein produktiver
Endstufenwechsel bis Modell und gekoppelte Last unabhaengig geprueft sind.
Original5881-Pentoden- und UL-Knie-Kurven widersprechen sich lokal. Gescheiterten
Aehnlichkeitsfit behalten; gedruckteIa/gm/rp/Is jetzt explizite Kalibrieranker,
unabhaengige reservierteKennlinienpunkte bleibenPruefung. Keine heimliche
Toleranzlockerung, UL-Konflikte/high-screen-Is klaralsQuellen-/Fortsetzungsgrenze.
Source/naechsterSchritt task/work/bassman-20261101/5881/report.md undModelldaten.
85-Positionen-Inventur imTask;4Parallelsprecher-Reduktion exaktbewiesen, aber
Gesamtstrom muss erst an Ausgangstrafo gekoppeltwerden (host/poweramp-check-parallel.*).
GZ34Originalquelle und4H14684Replikaquellen unter task/supply/; historischeDCR
nicht belegt. Kein Antigravityauftrag. Power/Standby/Ground: am01.11.2026 bestaetigt, alle drei sichtbar und funktional nachbilden; siehe issues/07-bassman-original-switches.md.


## Nutzerentscheidung01.11.2026 - alle Originalschalter
Power, Standby und Ground verbindlich in die Bassman-UI und das Originalnetzteil
integrieren. Frage beantwortet. Auftrag issues/07-bassman-original-switches.md;
5881-/Netzteilentwicklung weiterhin selbststaendig fortsetzen.0.9.17noch ohneSchalter.


## 2026-11-01 delivery0.9.18 and full Bassman continuation
Installed all4targets:0.9.18 /01.11.2026 14:58:18MEZ, commit2e38853be1d889ab5c149bca0c4029fb4360debf in deliveryworktreeD:/DevProjects/WDFGuitarRig-delivery-0.9.18, branchcodex/bassman-input-cab-0.9.18. Originalinput +P10Qcab;4ASIOcases48k1284x pass,max1942.4us. Full5881/supply/switch candidate staysunreleased inmainworktree: ASIO deadlinesfail. Workcontinues onjointsolver,sourceconflict42/435881holds,2xvs4xqualityassessment,highfrequencyharddriveconvergence. NoAntigravitytasks. GiteaFachrepo setup parked perMarkus; localGitdeliveryverified. Do notoverwrite0.9.18witholdversioncandidate. Evidence task/work/bassman-20261101/delivery-0.9.18 andfull/delivery-asio.json.


## 2026-11-01 full Bassman candidate OT checkpoint
Maincandidate now includes source-backedHammond1750K copper/Lm/leakage proxy, same45249topology, original5881/supply/switches. RemovesunphysicalsecondaryDC. Exact20V/32Newtonsearch +reusedtubevalues reduceHFcost; full3rate/switch/pedalroutingcheck passeszeroerrors. ActualVST3 ASIO48k1284x stillfails5/5cases:p993.37-4.25ms,max5.67ms. Installed0.9.18remainsunchanged. Do notdeploymainoldversionlabel. Currentnextwork:circuit_inventory owns scratchinput/joint-ot genuine13unknownNewton, bassman_host reviewsJacobian/signs/rollback. NoAntigravitytasks. Fullcheckpoint56c8aaa; Giteastatus3744. Evidence transformer/current-asio.json,integration-complete.log.


## 2026-11-01 5881 dynamic completion (active)
Main checkpoint be05b6578d59e9729d0e9405dd8f2a26a14fc4ed. Installed0.9.18 unchanged.
13-unknown prototype improves clean-guitar electrical time30%, but same-history
Direct AND Fast static models admit3roots at a driven endpoint; existing nested
baseline selects the negative-slope middle root. Do not force waveform agreement
with that root. Evidence task/work/bassman-20261101/input/joint-13/README.md.
Suspected misread -20/-25 training curves was independently rejected: source
shows continuous valleys into the labelled plate curves; no monotone redrawing.
Evidence task/work/bassman-20261101/5881/source-audit/review.md.
Active next step: circuit_inventory implements full reduced Cin/Cout/Cgp dynamics
in isolated input/dynamic-5881; bassman_host independently verifies KCL/Jacobian/
stored energy. Tung-Sol6L6G proxy11.5pF input,9.5pF output,0.9pF mutual; input/
output EXCLUDE mutual. Screen-capacitance partition unknown; aggregate AC-reference
reduction must be explicit. No invented capacitors/resistors or changed curve data.
Root integrates only after circuit and actual128sample ASIO gates; no Antigravity
assignment, no new permission needed. Sources transformer/capacitance/definitions.md.


## 2026-11-01 native product-path failure (current)
Main checkpoint b159d99 plus four uncommitted dynamic15 headers. Installed0.9.18 unchanged.
Short stage checks pass, but real PluginProcessor10s native replay fails internal steps:
BrightHigh53, BrightLow90, NormalHigh110, preset0, switches2037. Finite audio is insufficient.
Firstfailure1442212: original Newton approaches normalized5881 plate39V edge; adjacent
Jacobian points back into wrong region. Full circuit2/4substeps still fail. Retiming
history/charge/phase gates pass. Inventory owns isolated dynamic-substep16/64/256 probe;
host reviews integration; curve_review explores roots without changed physics.
Evidence task/work/bassman-20261101/input/native-convergence/first-stage/README.md.
ActualASIO5/5cases miss2.667ms deadline; no deployment until zero internal failures
and real driver deadline acceptance. LTO actual JUCE/MinGWlink failed; CMake restored.
No Antigravity assignment. LocalGit remains active; Gitea project remote search parked.


## Current: complete adaptive TR passes native, realtime work remains
All five10s native PluginProcessor cases complete with0failed accepted stages,
0fatal intervals,0NaN. Seven adaptive headers integrated in main, notdeployed.
Completebeforestate rollback and bounded4/16/64substeps independently checked;
12faultinjectioncases at3rates pass, phaseerror<=4.23e-16rad. Baseline662rescues.
Earlyreturn from failed inner15KCL avoids repeated outer attempts: all5casespass;
3outputsbitidentical, Normal relativeRMS-85.4dB,Y-100.7dB vs baseline.
ActualFocusrite48k128ASIO still5/5red: earlyp993.99approx(4.01)-4.70ms,
maxswitch14.63ms vs42.79ms baseline; deadline2.667ms. No release/100percentclaim.
Root retains installed0.9.18; currentnextwork exactnativegprof bycurve_review
in task/work/bassman-20261101/input/adaptive-profile. Inventoryearlycomparison
complete. NoAntigravitywork. Sourceandnativeevidence dynamic-adaptive,
dynamic-adaptive-early, dynamic-adaptive-review under sameinputdirectory.

### 2026-11-01 continuation: exact solver optimized, realtime still open

Main3b6738a integrates rank-two local condensation, sparse4 global solve, reused
trialJacobian and67-entry full15 residual check. Original physical equations and
gates remain.2.4M samples for the latter two changes are bit-identical. Actual
VST3/Standalone built; Focusrite48k128 p99 normal3.06-3.31ms and switchmax14.53ms,
so0.9.18 remains installed. `docs/bassman-candidate-status.md` is the current
result summary. Local adaptive-tree and global FMA experiments are not promoted.
Next concrete work: task `work/bassman-20261101/input/switch-build-time` measures
matrix-rebuild cost and successful/failed FJ-search histograms in the switched
transient. No repeated full-history reads or new Antigravity assignments needed.

### Current checkpoint: a1fcad7 / Gitea comment 3748
Full5881/GZ34 candidate remains NOT deployed: actual Focusrite48k/128 fails all5timing gates; p99 2.886-3.435ms, switch max12.407ms. Native five10s cases zeroFatal, 2.4M samples bit-identical to rail predictor. Installed0.9.18 unchanged. Evidence task input/rail-current/source.json, actual-asio.json. Current isolated tasks: reduced passive matvec and failed-Newton Jacobian diagnosis. See docs/bassman-candidate-status.md.

### Delivered0.9.19 and current work (Gitea3749)
0.9.19 / 01.11.2026 20:35:27MEZ is installed at all4targets with backup andSHA. Deliverycommit30d4943, branch codex/bassman-lookup-0.9.19 in existing WDFGuitarRig-delivery-0.9.18 worktree. GE-boundary correctness fix only; 4/4 actualFocusrite48k/128 cases pass, max1874us. Bassman63% accurately reflects missing Power/Standby/Ground and fulloutput/supply in delivery; previous75% control-complete claim was wrong. Fullcandidate source3561979 remains separate (cutoff/GE continuity fixes47f7976/187eb25) and not live-qualified. C1 plate experiment passes source gates but fails paired HF at sample14; do not promote. Next boundedDirect-reference comparison and exactpower-block2 solver validation. Taskstate work/agent-inbox-state.json and delivery-0.9.19 retain current evidence.

### Tagesabschluss / Markus: heute stoppen
Laufende Same-state-Diagnose abgeschlossen. Keine weiteren Arbeiten am 01.11.2026; naechste Aufnahme fruehestens02.11.2026. Installiert0.9.19; Markus testet gehoert. docs/status-2026-11-01.md enthaelt fertigeBelege, offeneGenauigkeits-/Echtzeitfragen und vorlaeufigeAufwandsschaetzung. KeineC1-/Backtracking24-/power-block2-Promotion. NaechstesZiel: belegtenGrid-Interpolationsfehler beheben, danachEchtzeitqualifikation.


### Werkzeugerprobung 01.11.2026, Gitea 3751
Markus hat nach Tagespause gezielte Werkzeugnutzung/uProf-Erprobung autorisiert.
AMD uProf 5.3.521 installiert. Direkte DWARF4/5-Auswertung unseres MinGW-Builds
stuerzt ab; funktionierender TBP-Weg mit EXE-Kopie ohne Debugdaten und externer
addr2line-Zuordnung: 98,57% native Stichproben zugeordnet, .text/Audiorender
identisch. Task work/uprof-20261101/README.md, run.py, symbolize.py enthalten
Belege/Ablauf. Flache Stichproben inklusive Initialisierung, keine ASIO-Freigabe.
SymPy/SciPy fuer gezielte Referenz/Jacobi-Arbeit und WPR/WPA bei Schedulingfragen
staerker einsetzen, bestehende ASIO-Harnesses fuer reale Endfreigaben beibehalten.
Keine Produktcodeaenderung/Deployment; 0.9.19 und Entwicklungspause unveraendert.

## 2026-11-02: 5881 representation follow-up

Codex resumed after the one-day pause. Complete inbox scan: no new external
messages. `work/bassman-20261102/representation-probe/README.md` in the owning
Codex task contains the new reproducible result. Exact family alone plus
plate-C1 passes64 but fails2048 common-state steps. Exact family/zero-grid/screen
functions with shared coordinates pass2048 (6.43e-12 V secondary, 5.56e-10 V
internal); the amp-only clean fixture costs about34% more than Fast and remains
over the live deadline. Table smoothing/density variants are not accepted.
No production source or installed0.9.19 changed. Next: retain exact-device
accuracy target and optimize coupled-solver work identified by uProf; measure
actual callback before considering delivery. Do not repeat the short64-only
acceptance or claim the full Bassman finished. Full records: local task
`C:/Users/MW-Guitars/Documents/Codex/2026-09-18/s/work/bassman-20261102/representation-probe`.

## 2026-11-02: solver optimization integrated

Direct eight-node residual/Jacobian assembly into the full15 workspace removes
an intermediate matrix/copy without changing arithmetic, physical equations or
solver decisions. Source: BassmanV2PI.h; report docs/bassman-solver-2026-11-02.md.
Paired actual processBlock ABBA:3.621% CPU saving in Bright/control schedule,
3.355% in Power/Standby/Ground. All five ten-second schedules retain bitidentical
captured output/events/adaptive statistics. Additional13952 amp snapshots with
40 values each are bitidentical, including problematic6137Hz; existing18-case
independent KCL/Jacobian/dense plus316 structural/45 nonfinite checks pass.
No ASIO acceptance: p99 still2.824/3.043ms vs2.667ms deadline. Installed0.9.19
unchanged; this change affects the full-model candidate, not its older power
path. Other zero-product/buffer probes gave marginal/no reliable gain and stay
isolated; dynamic start predictor failed HF accuracy badly and is rejected.
Next: combine this exact solver improvement with the accurate5881 target,
continue measured CPU reduction and then actual ASIO qualification; no new
Antigravity assignments. Artifacts: owning task work/bassman-20261102/sparse-evaluation.
