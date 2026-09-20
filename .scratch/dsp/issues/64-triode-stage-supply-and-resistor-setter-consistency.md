# Issue #64: TriodeStage Setter-Konsistenz fuer Versorgungsspannung und Widerstaende

## Kontext
Codex-Pruefung (Kommentar #2138 zu Issue #2):
In `TriodeStage` wurde durch Issue #63 `ap_` eingefuehrt, um bei $R_{dc} \ne R_a$ den verschobenen Lastlinien-Achsenabschnitt $V_{p0} + R_{ac} \cdot I_{a0}$ abzubilden.
`processSample()` las `ap_`, welches jedoch nur in `reset()` initialisiert wurde.
Dadurch blieben Aufrufe von `setSupplyVoltage(Vb)` wirkungslos, da `Vb_` geaendert wurde, `ap_` jedoch auf dem alten Wert verharrte.
Ebenso aktualisierten `setPlateResistor()` und `setDCPlateResistor()` weder den DC-Ruhepunkt noch `ap_`.

## Akzeptanzkriterien
1. `TriodeStage::setSupplyVoltage()`, `setPlateResistor()`, `setDCPlateResistor()` und `setCathodeResistor()` halten den Ruhepunkt und `ap_` stets synchron.
2. Fuer Standard-Triodenstufen ($R_{dc} \le 0$) verhaelt sich `processSample()` exakt wie vor Commit 953c79e (`ap = Vb_`).
3. `reverb-check.cpp` von Codex laeuft fehlerfrei (Exit 0, 0 Driver-Fehler, 0 Supply-Setter-Fehler).
4. Alle internen Testsuiten (`preamps_tests`, `poweramps_tests`, `pedals_tests`, `reverb_tests`, `wdf_tests`) laufen ohne Fehler durch.
