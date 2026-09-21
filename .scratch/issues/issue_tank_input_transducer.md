# Issue: Elektrischer Tankeingang & Grenze zur mechanischen Hallantwort (Fender AB763 / Accutronics 4AB3C1B)

## Ziel
1. Bestimmung des Tanktyps (Accutronics / Gibbs 4AB3C1B) und Quellenanalyse seiner Eingangsimpedanz (8 Ohm nominal @ 1 kHz, DCR ~1,47 Ohm, L ~2,6 mH).
2. Ableitung der einfachsten belegbaren elektrischen Last (8,0 Ohm Nennabschluss an TR4-Sekundärport).
3. Bereinigung Klassenkopf & Kapselung der TR4-Zustände in `SpringReverbDriver.h`.
4. Physikalische Einordnung und Beleglage des 6,5-kHz-Filters (akustisch-mechanische Bandgrenze) und des Skalierungsfaktors 0,005 (Transducer Insertion Loss ~ -46 dB).
5. Dokumentation der verbleibenden offenen Grenzen (Reaktivanteil der Spule, absoluter mechanischer Wirkungsgrad).
