# Bassman: 5881, Originalnetzteil und Gesamtabschluss
Type: task
Status: claimed
Owner: Codex

Markus1.11.2026: 5881-Endroehren, Originalnetzteil samt Power/Standby/Ground fertigstellen; fertige Schritte autonom bauen/deployen. Abschluss erst, wenn der Bassman alle Vorgaben erfuellt. Gitea-Versionierung ist nachrangig zur Fertigstellung; lokale Git-Versionierung bleibt aktiv.

## Aktive Umsetzung
- Hersteller5881 Ia/Is plus Ableitungen, zwei470R-Schirmwiderstaende.
- Originales GZ34/Choke/Filter/Bias-Netz; drei Originalschalter, Altprojektzustand spielbar.
- Vier elektrisch parallele Lautsprecher belasten den Ausgangstrafo, keine bisherige0.28-EMK-Addition.
- Gemeinsame Versorgung/NFB-Loesung; Energiespeicher genau einmal je Sample fortschreiben.
- Alle85gedruckten Positionen zuordnen; Naeherungen und unbekannte Originalparameter explizit halten.

## Belege und offene Abnahme

Aktueller verbindlicher Entwicklungsstand: `docs/bassman-candidate-status.md`.
Installiert bleibt0.9.18 mit Originaleingang undP10Q-Box,01.11.2026 14:58:18MEZ.
Der vollständige5881/Netzteil/Schalter-Kandidat ist nicht ausgeliefert.

Die kurzen Stufenprüfungen reichen nicht: Im echten PluginProcessor-Pfad treten
53/90/110/0/2037 fehlgeschlagene interne Samples in fünf10s-Fällen auf. Tatsächliche
ASIO-Callbacks überschreiten das48k/128-Budget. Aktuell begrenzte vollständige TR-Unterteilung schwieriger Intervalle
(4/16/64), mit vollständigem Rollback. BDF2, Hybrid und Direct-only lösten
den nativen Fehlerpfad nicht vollständig und bleiben isoliert. Keine Lockerung der Kennlinien oder Residualgrenzen.

Abschluss erfordert brauchbaren Gesamtpfad mit null ungelösten Samples, belegter
Genauigkeit im Audioband, tatsächlicher Echtzeitfähigkeit, Altzustandsprüfung,
vier Deployzielen und sichtbarer neuer Version/Zeit. Kein100%- oder Hörtestanspruch.

## Versionierung
Checkout hat kein Remote. Gitea-MCP get_me=codex; Suche/list_my_repos zeigtkeinWDFRepo. ServerRepositoryverzeichnisse ebenso. Repoanlage scheitert anfehlendemwrite:user; nichts angelegt. Markus vermutetprivatesAntigravityRepo und priorisiertFertigstellung. KeinAusweichenauffremdeZugangsdaten.


## Zuständigkeit

Codex entwickelt und liefert selbst. Inventory besitzt isolierte Integrator-
Header, Host prüft Gleichungen/Zustände unabhängig, Curve-Review untersucht die
Rootexistenz des eingefrorenen Fehlerschritts. Main bleibt bis zur bestandenen
Qualifikation unveröffentlicht. Aktuelle Pfade und Ergebnisse in map.md.
