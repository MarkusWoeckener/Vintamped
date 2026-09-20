# Issue #62: Version Bump 0.9.3, Release Build & 4-Pfad Deployment

## Kontext
Nach erfolgreicher Behebung der AC30-Kathodengleichung (Companion Model), der Präzisierung des SpringReverbDrivers (sampling-invarianter Kernfluss, Dwell-Hochpass) und der sauberen Dokumentation der bewussten Modellgrenzen (Issue #61) erfolgt der Release-Build auf Version 0.9.3 sowie das zwingende 4-Pfad-Deployment.

## Akzeptanzkriterien
- Version in `CMakeLists.txt` auf 0.9.3 angehoben.
- Release-Build von `WDFGuitarRig_All` erfolgreich kompiliert.
- Synchronisation an alle 4 Pflichtorte:
  1. `D:\Audio\VST-Plugins\` (`WDF.vst3`)
  2. `D:\Audio\VST-Plugins\VST3\` (`WDF.vst3`)
  3. `C:\Program Files\Common Files\VST3\` (`WDF.vst3`)
  4. `D:\Audio\VST-Plugins\WDF.exe`
- Hash-Prüfung aller Binaries identisch.
