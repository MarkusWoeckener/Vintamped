# Issue: TR4 (125A20B) Reverb Driver Transformer & Direkt gekoppelter Anodenport

## Kontext & Befund
- Im Fender AB763 Werksplan hängt die Anode der parallelen 12AT7 (V3) direkt an der Primärwicklung des Übertragers Fender 125A20B (TR4). B+ (Node B, ~410-420V) speist die Primärwicklung, die Anode liegt am anderen Ende der Primärwicklung.
- Bisheriger Softwarepfad (`SpringReverbDriver` / `TriodeStage`) modelliert dies mit einem fiktiven 100 nF DC-Blockkondensator und 22,8 kOhm Lastwiderstand, gefolgt von nachträglichem N=53.385 Teiler, Leaky-Integrator-Sättigung und 6,5 kHz Tiefpass.
- Der 100 nF Kondensator existiert im Original nicht. Die Übertragerlast (Magnetisierungsinduktivität Lm, Streuinduktivität Lsigma, Wicklungswiderstand Rdc, Sekundärlast Ztank ~ 8 Ohm) wirkt nicht physikalisch rückgekoppelt auf die Anode.
- In `AB763CoupledSystem.h` existiert die Hilfsmethode `getSendCapCurrent()`, die fehlerhaft Zeitschritte mischt; diese ist ungenutzt und soll entfernt werden.

## Ziele
1. `getSendCapCurrent()` aus `AB763CoupledSystem.h` entfernen.
2. Schaltungs- & Parameteranalyse für TR4 (125A20B):
   - Primär: Rdc1 ~ 1.5 kOhm, Lm (Magnetisierungsinduktivität), Lsigma1 (Streuinduktivität).
   - Sekundär: Rdc2 ~ 0.8-1.0 Ohm, Tankeingangsimpedanz R_tank = 8 Ohm (Transducer-Spule 4AB3C1B / 8 Ohm @ 1 kHz).
   - Übersetzungsverhältnis N = sqrt(22800 / 8) ~ 53.385 (oder 25000:8 -> N ~ 55.9).
   - Kopplung zwischen Anode und TR4 als dynamischer Port ohne fiktiven 100 nF Kondensator.
3. Rückwirkungsfreie Trennung des generischen Software-Halls (bleibt unverändert).
4. Konsistente Verifizierung von DC-Arbeitspunkt, AC-Übertragungsfunktion, KCL/Leistungsbilanz und 4-Pfad-Deployment.
