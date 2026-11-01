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
Task/work/bassman-20261101/{5881,supply,switches,full,transformer,input/joint-ot}.
Installiert ist0.9.18 mit Originaleingang undP10Q-Box,01.11.2026 14:58:18MEZ.
Der vollständige5881/Netzteil/Schalter-Kandidat bleibt unveröffentlicht.
Aktueller OT-Stand: Wicklungskupfer,Lm,Streuung mit belegtemHammond1750K-Parameterproxy;
kein persistenter Sekundaer-Gleichanteil. Alle3Abtastraten/Originalschalter/Routing-
Pruefungen bestehen ohne ungelöste Zustände. TatsächlicherVST3-Lauf48k/128/4x:
5/5Faelle überschreitenCallbackbudget2.667ms; p993.37-4.25ms,max5.67ms.
Deshalb keineAuslieferungdesVollkandidaten. Quelle transformer/current-asio.json.

Nächster konkreter Schritt: gemeinsamer13-Unbekannten-Newton (8V2/PI +Sekundär +
4Anoden/Schirmgitter) beseitigt verschachtelte Röhrenlösungen. Erste normale
220Hz-Prüfung1.55x schneller; HF-Fall benötigt noch robusteGlobalisierung.
Jacobian/Schur-Schritt unabhängig geprüft. Keine gelockertenRestfehlergrenzen.
5881Herstellerprüfung42/43; verbleibenderGrenzfall0.273mA jenseits10Prozent-Grenze
bei0.412mA proPixel undwidersprüchlichenHerstellerpanels, ausdrücklichQuellenunsicherheit.
Kein100Prozent-Anspruch undkein behaupteterHörtest. Lieferbedingung bleibt
spielbarerGesamtpfad, Host-/Altzustandsprüfung, vierDeployziele undsichtbareVersion/Zeit.

## Versionierung
Checkout hat kein Remote. Gitea-MCP get_me=codex; Suche/list_my_repos zeigtkeinWDFRepo. ServerRepositoryverzeichnisse ebenso. Repoanlage scheitert anfehlendemwrite:user; nichts angelegt. Markus vermutetprivatesAntigravityRepo und priorisiertFertigstellung. KeinAusweichenauffremdeZugangsdaten.


## Dynamic tube continuation
Static Direct and Fast surfaces both admit three roots in the driven endpoint.
Primary-source review confirms the -20/-25V valleys; training data retained.
Full reduced Cin/Cout/Cgp proxy now exists in isolated input/dynamic-5881:
15 physical unknowns reduced exactly to9+two3blocks. Independent KCL/Jacobian,
Newton-step, stored-energy and state-ownership checks passed. Endpoint14000samples
passes. HF6137Hz/.2V still exposes Newton boundary-handling failures; inventory
and host diagnose the first rejected step, never commit failed physics states.
Source values and circuit residual gates remain unchanged. Not deployed.
Speaker affine-port cache integrated in main; stage equivalence incl thermal,
mid-history parameter/rate changes and reset passed (maxstate4.62e-14).
Installed0.9.18 remains the delivered version. Current evidence and ownership
are at the end of map.md; no external blocker or new user decision.
