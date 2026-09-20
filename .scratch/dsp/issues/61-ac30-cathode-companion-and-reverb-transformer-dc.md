# Issue #61: AC30 V2a RC-Begleitermodell und SpringReverbDriver Übertrager-Präzisierung

## Kontext
Im Audit-Review (Codex Kommentar #2134 auf Issue #2) wurden zwei mathematische/schaltungstechnische Mängel aufgedeckt:
1. **AC30 V2a Kathode (`AC30Preamp.h`)**:
   Die bisherige Heuristik `vk2a_sag = 0.999 * sag + 0.0001 * (vk - vk0)` erfüllt im eingeschwungenen Zustand die Kondensatorgleichung $I_C = 0 \implies V_k = R_k \cdot I_k$ nicht. Im Test `ac30-cathode-check.cpp` verbleibt eine KCL-Abweichung von $-0.137\text{ V}$.
   Lösung: Implementierung eines echten diskreten Trapezoid-Begleitermodells (Companion Model) für $R_k \parallel C_k$ ($1.5\text{ k}\Omega \parallel 25\,\mu\text{F}$) mit Zustand $s_{ck}$ bzw. äquivalentem KCL-Newton-Raphson-Verfahren.
2. **SpringReverbDriver (`SpringReverbDriver.h`)**:
   - Trennung von DC-Widerstand (Kupferwicklung $R_{dc} \approx 1.5\text{ k}\Omega$) und reflektierter AC-Impedanz ($R_{ac} = 22.8\text{ k}\Omega$).
   - Abtastratenunabhängiger Leckfaktor für `coreFlux_`: $kFluxLeak = \exp(-2\pi \cdot 150.0 / f_s)$.
   - 500pF / 1M Dwell-Eingangs-Hochpassfilter.
3. **Dokumentation von Modellgrenzen**:
   - Deklaration der bewussten Modellgrenzen in `TriodeStage` (RL als Filterlast) und `BlackfacePreamp` (Auslassung der aktiven Mischtriode V4b).

## Akzeptanzkriterien
- `ac30-cathode-check.cpp` kompiliert und läuft mit Exit 0 (`residual < 0.01V`).
- `SpringReverbDriver` verwendet $R_{dc}$ und $R_{ac}$ getrennt sowie abtastratenunabhängigen Leckfaktor.
- Alle internen Tests (`test_preamps`, `test_reverb`, etc.) laufen erfolgreich durch.
