# Issue #63: SpringReverbDriver Rdc/Rac Lasttrennung und authentisches Dwell-Eingangsnetzwerk

## Kontext
Codex-Prüfung (Kommentar #2136 zu Issue #2):
1. **Rdc / Rac Lasttrennung**:
   Im Fender AB763 Reverb-Treiber ist die Primärwicklung des Übertragers 125A20B induktiv an die Sekundärseite gekoppelt.
   - DC-Kupferwiderstand: $R_{dc} \approx 1.5\text{ k}\Omega$ (nur der ohmsche Spulenwiderstand; im DC fällt fast die gesamte $V_b = 410\text{V}$ an der Anode ab, $V_p \approx 400\text{V}$).
   - AC-Last: Reflektierte Last der Sekundärseite ($8\,\Omega \times 53.385^2 \approx 22.8\text{ k}\Omega$).
   Bisher lief `driverStage_` vollständig über ein einziges $R_a = 22.8\text{ k}\Omega$, wodurch der DC-Ruhepunkt unrealistisch weit absank ($V_p \approx 200\text{V}$).
2. **Dwell-Netzwerk**:
   Im Fender AB763 Vibrato-Kanal ist vor dem Gitter der 12AT7 ein festes Kopplungsnetzwerk: 500 pF Koppelkondensator gefolgt vom 1M Dwell-Potentiometer (als Lautstärkesteller gegen Masse) und 1M Gitterableitwiderstand.
   Die Grenzfrequenz des Hochpasses ist durch $C = 500\text{ pF}$ und die Gesamtimpedanz zum Gitter bestimmt, während der Schleifer die Pegelhöhe (Gain) steuert.

## Akzeptanzkriterien
- `TriodeStage` bzw. `SpringReverbDriver` trennt den DC-Ruhepunkt ($R_{dc} = 1500\,\Omega$, $V_b = 410\text{V}$) von der dynamischen AC-Anodenlast ($R_{ac} = 22800\,\Omega$).
- Das Dwell-Eingangsnetzwerk trennt den Hochpass (500 pF / 1 M $\implies f_c \approx 318\text{ Hz}$) von der Schleifer-Dämpfung.
- Alle internen Tests (`test_preamps`, `test_reverb`, `test_pedals`, `test_poweramps`) laufen erfolgreich durch.
