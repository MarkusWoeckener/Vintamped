# 07: CPU-Benchmark: 96 kHz ergänzen

**What to build:** Der Benchmark läuft zusätzlich bei 96 kHz (mit globalem 4×-Oversampling) und weist die Last je Modell gegen die passende Blockfrist aus.

**Blocked by:** 06 (CPU-Benchmark: Spitzen bei Reglersprüngen und Preset-Wechseln messen)

**Status:** ready-for-agent

- [ ] 96-kHz-Läufe für alle Amp-Presets und Pedal-Ketten im Job-Summary
- [ ] Frist je Puffergröße ausgewiesen (z. B. 1,333 ms bei 96k/128)
- [ ] Baseline aktualisiert; Laufzeit des CI-Jobs bleibt vertretbar (im PR genannt)
