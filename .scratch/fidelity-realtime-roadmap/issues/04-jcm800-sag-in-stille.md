# 04: JCM800: Sag in Stille unabhängig machen

**What to build:** Bei Stille am Eingang bleibt die Versorgungsspannung der gewählten JCM800-Endstufe unabhängig von der Sag-Einstellung stabil, wie es ein reales Netzteil ohne Signalstrom tut.

**Blocked by:** 02 (JCM800: Endstufen-Variante festlegen (50 W vs. 100 W / 4× EL34))

**Status:** ready-for-agent

- [ ] `poweramps_tests` besteht (Silence-Sag-Invarianz); Eintrag in der Known-red-Liste entfernt
- [ ] Sag unter Last verhält sich weiterhin wie vorher spezifiziert (bestehende Tests grün)
- [ ] CI-CPU-Benchmark grün; ASIO-Gate 48k/128 auf Markus' Rechner bestätigt (Markus)
