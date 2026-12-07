# 05: CPU-Benchmark: Pedal-plus-Amp-Ketten messen

**What to build:** Der CPU-Benchmark pro Modell misst neben den fünf Amp-Presets auch Ketten aus aktivem Pedal und Amp, mindestens jedes der fünf Pedale vor dem teuersten Amp, und meldet mean/p99/max je Kette.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] Neue Ketten erscheinen im CI-Job-Summary mit mean/p99/max
- [ ] Baseline um die neuen Ketten ergänzt; Vergleich mit +25-%-Gate läuft auch für sie
- [ ] Worst-Case-Kette gegen die Frist 2,667 ms (48k/128) ausgewiesen
