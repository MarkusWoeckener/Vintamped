# 03: JCM800: EL34-Arbeitspunkte in Toleranz bringen

**What to build:** Die EL34-Anoden- und Schirmgitter-Arbeitspunkte 0–4 der gewählten JCM800-Endstufe liegen innerhalb der Toleranz gegen Datenblatt bzw. Referenz, und das Werkspreset nutzt genau dieses Modell.

**Blocked by:** 02 (JCM800: Endstufen-Variante festlegen (50 W vs. 100 W / 4× EL34))

**Status:** ready-for-agent

- [ ] `jcm800_pi_tests` besteht; Eintrag in der Known-red-Liste entfernt
- [ ] Toleranzen des Tests unverändert
- [ ] Röhrenparameter mit Quelle (Datenblatt/Handbuch) belegt
- [ ] CI-CPU-Benchmark grün; ASIO-Gate 48k/128 auf Markus' Rechner bestätigt (Markus)
