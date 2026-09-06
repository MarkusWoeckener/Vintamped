# AGENTS.md

## Agent skills

### Issue tracker
Issues and specs are tracked as local markdown files under `.scratch/`. See `docs/agents/issue-tracker.md`.

### Triage labels
Canonical triage vocabulary (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs
Single-context layout (`CONTEXT.md` + `docs/adr/` at root). See `docs/agents/domain.md`.

## Deployment & Binary Destinations (Zwingend nach jedem Build)
Nach dem Bauen von `WDFGuitarRig_All` müssen die VST3- und Standalone-Dateien ausnahmslos an folgende 4 Zielorte synchronisiert werden:
1. `D:\Audio\VST-Plugins\` (`WDF.vst3` Bundle)
2. `D:\Audio\VST-Plugins\VST3\` (`WDF.vst3` Bundle)
3. `C:\Program Files\Common Files\VST3\` (`WDF.vst3` Bundle)
4. `D:\Audio\VST-Plugins\WDF.exe` (Standalone-Executable)

*Wichtig bei PowerShell:* `Copy-Item -Path '.../WDF.vst3' -Destination 'D:\Audio\VST-Plugins' -Recurse -Force` verwenden (Ziel ist das übergeordnete Verzeichnis, niemals der Ordnername selbst, da Windows sonst Unterordner `WDF.vst3\WDF.vst3` erzeugt).
