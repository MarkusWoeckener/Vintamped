# Issue #66: Dynamischer Versions-String in CMakeLists.txt und GUI-Header

## Problem
In REAPER wird im Header des Plugin-UIs "v0.9.2 (Dual-Adversarial Audited) | Pure-Vector WDF" angezeigt, obwohl Version 0.9.5 aktiv und deployed ist.
Ursache:
1. `src/plugin/PluginEditor.cpp:1163` rendert den Versions-String fest als `"v0.9.2 (Dual-Adversarial Audited) | Pure-Vector WDF"`.
2. `CMakeLists.txt:214` uebergibt an `juce_add_plugin` noch hardcodiert `VERSION 0.9.1` statt `${PROJECT_VERSION}`.

## Loesung
1. In `CMakeLists.txt`: `juce_add_plugin(WDFGuitarRig ... VERSION ${PROJECT_VERSION})` verwenden.
2. In `src/plugin/PluginEditor.cpp`: Den Versionsstring dynamisch ueber `JucePlugin_VersionString` zusammensetzen (`"v" JucePlugin_VersionString " (Dual-Adversarial Audited) | Pure-Vector WDF"`).
3. Build und 4-Pfad-Deployment synchronisieren.
