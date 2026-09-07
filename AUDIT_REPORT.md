# AUDIT REPORT: Amp <-> Speaker Physical Coupling & Damping Factor

* **Datum:** 2026-09-07
* **Gegenstand:** Software-Audit der elektrodynamischen Kopplung zwischen allen 5 Röhrenendstufen und dem nichtlinearen Klippel-Lautsprechermodell
* **Bezug:** Issue #29 (`.scratch/dsp/issues/29-audit-amp-speaker-coupling-and-damping-factor.md`)
* **Messwerkzeug:** `tests/audit_amp_speaker_coupling.cpp` (C++20 Standalone-Prüfprogramm, 48 kHz Abtastrate)

---

## 1. Zusammenfassung der Messergebnisse

| Röhrentyp / Schaltung | Topologie | $e_{\text{back}}$ Peak (75 Hz) | $\Delta\text{dB}$ bei $f_s$ ($75\,\text{Hz}$) | $\Delta\text{dB}$ bei $5\,\text{kHz}$ | Soll-Korridor ($75\,\text{Hz}$) | Befund / Status |
|---|---|---|---|---|---|---|
| **Vox AC30 (EL84)** | Class-A Zero-NFB | $9.23\,\text{V}$ | **$0.00\,\text{dB}$** | **$0.00\,\text{dB}$** | $+5.0$ bis $+7.0\,\text{dB}$ | **Entkoppelt** (`backEMF` in Code ignoriert) |
| **Marshall JCM800 (EL34)** | Moderate NFB | $4.01\,\text{V}$ | **$-0.70\,\text{dB}$** | $+0.01\,\text{dB}$ | $+2.0$ bis $+3.5\,\text{dB}$ | **Invertiert** (Gegen-EMK bedämpft statt hebt) |
| **Fender Bassman (6L6)** | High NFB | $3.80\,\text{V}$ | **$-0.94\,\text{dB}$** | $+0.01\,\text{dB}$ | $+1.0$ bis $+1.8\,\text{dB}$ | **Invertiert** (Gegen-EMK bedämpft statt hebt) |
| **Marshall Bluesbreaker (KT66)** | Moderate NFB | $4.73\,\text{V}$ | **$-1.05\,\text{dB}$** | $+0.01\,\text{dB}$ | $+2.0$ bis $+3.5\,\text{dB}$ | **Invertiert** (Gegen-EMK bedämpft statt hebt) |
| **Fender Blackface (6V6)** | High NFB | $1.75\,\text{V}$ | **$-1.08\,\text{dB}$** | $+0.01\,\text{dB}$ | $+1.0$ bis $+1.8\,\text{dB}$ | **Invertiert** (Gegen-EMK bedämpft statt hebt) |

---

## 2. Detaillierte Analyse der Befunde

### Befund 1: Vox AC30 (Zero-NFB) ist komplett lastunabhängig ($\Delta = 0.00\,\text{dB}$)
- **Ursache im Code:** In [`PowerampEL84.h`](file:///d:/DevProjects/WDFGuitarRig/src/dsp/circuits/poweramps/PowerampEL84.h#L95) ist der Parameter als `[[maybe_unused]] float backEMF = 0.0f` deklariert und wird in der Berechnung nicht verwendet.
- **Reale Physik:** Ein AC30 besitzt keine Gegenkopplung und hat den geringsten Dämpfungsfaktor aller Gitarrenamps ($DF \approx 0.8$, $R_{\text{out}} \approx 10\,\Omega$). Die Lautsprecherimpedanz schlägt über die Primärwicklung direkt auf die Anodenlastlinie der EL84 durch.
- **Folge im Plugin:** Der AC30 verhält sich gegenüber dem Lautsprecher wie eine ideale, niederohmige Spannungsquelle. Der typische, gewaltige $+6\,\text{dB}$ Bass-Resonanzschub an der Gitarrenbox fehlt im aktuellen Modell.

### Befund 2: Gegen-EMK Vorzeichen im NFB-Zweig ist invertiert ($\Delta = -0.7$ bis $-1.0\,\text{dB}$)
- **Ursache im Code:** In [`PowerampBase.h`](file:///d:/DevProjects/WDFGuitarRig/src/dsp/circuits/poweramps/PowerampBase.h#L358) wird berechnet:
  $$V_{\text{total\_sec}} = V_{\text{sec}} + k_{\text{emf}} \cdot e_{\text{back}}$$
  Dieses Summensignal wird anschließend durch das Presence/Resonance-Filter geschickt und als **Gegenkopplung** ($V_{\text{NFB}}$) an das Gitter des Long-Tailed-Pair Phaseninverters angelegt.
- **Physikalischer Mechanismus:**
  1. Bei der Lautsprecher-Resonanzfrequenz ($75\,\text{Hz}$) schwingt die Membran maximal aus $\rightarrow$ $e_{\text{back}}$ ist maximal und phasengleich mit $V_{\text{sec}}$.
  2. Durch die Addition von $e_{\text{back}}$ steigt $V_{\text{total\_sec}}$ an.
  3. Die Gegenkopplung wird **stärker**.
  4. Eine stärkere Gegenkopplung senkt die Verstärkung der Endstufe $\rightarrow$ $V_{\text{sec}}$ sinkt um ca. $-1.0\,\text{dB}$.
- **Reale Physik:** An einem echten Verstärker steigt die Klemmenspannung bei Resonanz an, weil die Lautsprecherimpedanz von $8\,\Omega$ auf $90\,\Omega$ steigt und daher weniger Spannung über dem Innenwiderstand $R_{\text{out}}$ abfällt. Die Gegenkopplung bremst diesen Anstieg zwar ab, kann ihn aber nie ins Negative umkehren.

### Befund 3: Schleifenstabilität bei 1-Sample Verzögerung ($z^{-1}$)
- **Messung:** 10V Dirac-Impuls und HF-Bursts bei Master=1.0, Presence=1.0, Resonance=1.0.
- **Ergebnis:** Alle 5 Endstufen klingen nach 100 ms vollständig ab (Restenergie $< 8 \cdot 10^{-4}\,\text{V}$). Keine parasitären Nyquist-Grenzzyklen oder numerischen Instabilitäten.

---

## 3. Handlungsempfehlungen für spätere Korrekturen

1. **AC30 Primärseiten-Kopplung nachrüsten:**
   In `PowerampEL84.h` die effektive Anodenlast $R_{aa}$ dynamisch über die Lautsprecherimpedanz $Z_L(t)$ bzw. $e_{\text{back}}$ modulieren, um den legendären $+6\,\text{dB}$ Resonanz-Schub zu realisieren.
2. **Vorzeichen & Koppelmechanismus in `PowerampBase.h` kalibrieren:**
   Die Endstufenausgangsspannung muss sich aus dem realen Spannungsteiler zwischen Endstufen-Innenwiderstand $R_{\text{out}}$ und Lautsprecher-Gegen-EMK ergeben ($V_{\text{term}} = V_{\text{thev}} - R_{\text{out}} \cdot i_L$), sodass bei Resonanz der reale Pegelanstieg von $+2.0$ bis $+3.5\,\text{dB}$ entsteht.
