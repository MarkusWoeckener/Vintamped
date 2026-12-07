# 01: JCM800: Störspitzen bei 2–2,4 kHz im High-Gain beseitigen

**What to build:** Im JCM800-Preset High Gain entstehen parasitäre Spektrallinien oberhalb von −75 dB im Bereich 2–2,4 kHz. Ursache im Modell finden (z. B. Solver-Konvergenz, Grenzzyklus, Aliasing, Reglerglättung) und beheben, sodass der Amp ohne Störspitzen klingt.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] Ursache der Störspitzen ist dokumentiert (Ticket-Kommentar oder Release-Notiz)
- [ ] `spectral_purity_tests` besteht mit aktivierten Assertions; Eintrag in der Known-red-Liste der CI entfernt
- [ ] Kein Genauigkeits-Gate eines anderen Tests gelockert
- [ ] CI-CPU-Benchmark grün; ASIO-Gate 48k/128 auf Markus' Rechner bestätigt (Markus)
