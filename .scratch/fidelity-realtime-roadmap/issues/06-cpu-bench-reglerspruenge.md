# 06: CPU-Benchmark: Spitzen bei Reglersprüngen und Preset-Wechseln messen

**What to build:** Der Benchmark erzeugt während der Messung harte Reglersprünge (Gain, Tonestack, Master, Sag) und Preset-/Topologiewechsel und weist die Blockzeit-Spitzen dieser Ereignisse getrennt vom stationären Betrieb aus.

**Blocked by:** 05 (CPU-Benchmark: Pedal-plus-Amp-Ketten messen)

**Status:** ready-for-agent

- [ ] Szenarien für Reglersprünge und Preset-Wechsel sind deterministisch
- [ ] Max-Blockzeit je Ereignistyp im Job-Summary, mit Abstand zur Frist 2,667 ms
- [ ] Baseline aktualisiert
