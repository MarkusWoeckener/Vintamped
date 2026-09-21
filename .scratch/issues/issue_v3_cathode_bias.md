# Issue: V3 Kathoden-Bauteilkorrektur AB763 (2.2k / 25uF)

## Problembeschreibung
Im Fender AB763 Werksplan hängen beide Hälften der 12AT7 (V3 Halltreiber) parallel an einem gemeinsamen Kathodenwiderstand von 2.2 kOhm und einem Kathoden-Bypass-Kondensator von 25 uF.
Bisher wurden fälschlicherweise 1.1 kOhm / 44 uF verwendet (irrtümliche Parallelhalbierung, obwohl `make12AT7ParallelParams()` die beiden Systeme bereits parallel modelliert).

## Ziel
1. Historischer Treiber (`AB763CoupledSystem` Default-Treiber und historischer Reverb-Treiber): Umstellung auf R_k = 2200 Ohm, C_k = 25 uF.
2. Generischer Software-Hall (`SpringReverbDriver` ohne Blackface-Kopplung bzw. `isBlackface == false`) bleibt unberührt bei R_k = 1100 Ohm, C_k = 44 uF (identisch zu Legacy / OldDriver).
3. Obsolete 4-Argument-Überladung `processSample(vNormIn, vVibIn, vTankIn, float vk3)` in `AB763CoupledSystem.h` entfernen.
4. Prüfschnittstelle sauber über Accessors/Getter bereitstellen statt Solver- und Hall-Interna unnötig `public` zu exponieren.
5. Kommentar „Zero approximations“ präzisieren.
6. Tests, DC-Arbeitspunkt (Vp0 ~ 405.5V, Vk0 ~ 6.61V, Ia0 ~ 3.00mA) und 4-Pfad-Deployment verifizieren.
