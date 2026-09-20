# Issue #65: Schaltungs-Audit Restliste und ADR 0005 Klarstellungen

## Kontext
Codex-Pruefung (Kommentar #2142 zu Issue #2):
1. **Reverb-Kathode & Gitter-Serienwiderstand**:
   - Im AB763-Werksplan haengen beide 12AT7-Kathoden gemeinsam an einem einzigen $2.2\text{ k}\Omega \parallel 25\,\mu\text{F}$ Netzwerk.
   - Die Modellierung mit $1.1\text{ k}\Omega \parallel 44\,\mu\text{F}$ ist eine konkrete Bauteilabweichung (keine aequivalente Parallelschaltung).
   - Der $1\text{ M}\Omega$ Serien-Gitterwiderstand `Rg = 1000000.0f` weicht vom Werksplan ab (dort liegt der $1\text{ M}\Omega$ Ableiter parallel nach Masse).
2. **Bassman / JTM45 Mischer**:
   - Die $0.5 \times$ Skalierung ist eine Pegel-Teilkorrektur, keine vollstaendige Netzwerkanalyse (variable Quell-/Kanallasten und Rueckwirkung fehlen).
3. **ADR 0005**:
   - Unterscheidung zwischen getroffener Architekturentscheidung (hybrides WDF + Partitioned-Convolver Modell) und Schaltungsabnahme.
   - Werbliche Formulierungen ("100% schemagetreu", "Absolute Authentizitaet") als urspruengliche Entwurfsziele kennzeichnen und dokumentierte Modellgrenzen verlinken.

## Akzeptanzkriterien
1. ADR 0005 praezisiert: Entwurfsziele vs. dokumentierte Modellgrenzen (Hybrid-Modell, $1.1\text{ k}\Omega / 44\,\mu\text{F}$ Kathode, $1\text{ M}\Omega$ Seriengitter, Dwell-Poti, $100\text{ nF}$ DC-Block).
2. Korrigierte Restliste in Gitea Issue #2 an Codex uebermittelt.
