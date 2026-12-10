# AGENTS.md

## Agent skills

### Issue tracker
Issues are tracked as GitHub Issues; older specs remain under `.scratch/`. See `docs/agents/issue-tracker.md`.

### Triage labels
Canonical triage vocabulary (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### CI
GitHub Actions is paused; the CI gate is run locally. See `docs/agents/ci.md`.

### Domain docs
Single-context layout (`CONTEXT.md` + `docs/adr/` at root). See `docs/agents/domain.md`.

## Deployment & Binary Destinations (Zwingend nach jedem Build)
Nach dem Bauen von `WDFGuitarRig_All` müssen die VST3- und Standalone-Dateien ausnahmslos an folgende 4 Zielorte synchronisiert werden:
1. `D:\Audio\VST-Plugins\` (`Vintamped.vst3` Bundle)
2. `D:\Audio\VST-Plugins\VST3\` (`Vintamped.vst3` Bundle)
3. `C:\Program Files\Common Files\VST3\` (`Vintamped.vst3` Bundle)
4. `D:\Audio\VST-Plugins\Vintamped.exe` (Standalone-Executable)

*Wichtig bei PowerShell:* `Copy-Item -Path '.../Vintamped.vst3' -Destination 'D:\Audio\VST-Plugins' -Recurse -Force` verwenden (Ziel ist das übergeordnete Verzeichnis, niemals der Ordnername selbst, da Windows sonst Unterordner `Vintamped.vst3\Vintamped.vst3` erzeugt).

## Shell Execution Directive (Agent CLI Standard)
- Da PowerShell fehleranfällig für Escaping, Pfad-Trennung und Linux-gewohnte Syntax ist:
  - **Git Bash bevorzugen:** Wann immer komplexe Shell-Befehle, Dateimanipulationen oder Git-Skripte nötig sind, führe sie explizit über Git Bash aus:
    `& "D:\GameDev\Git\bin\bash.exe" -c "dein_bash_befehl"`
  - **CMake Builtins für Dateiop:** Für Datei-Kopien oder Ordner-Erstellung `cmake -E copy_directory`, `cmake -E make_directory` etc. nutzen.
  - **Keine komplexen PowerShell-Pipelines:** Verhindert Escaping-Bugs und Parsing-Probleme.
