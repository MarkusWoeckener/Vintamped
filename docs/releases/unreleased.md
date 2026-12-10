# Unreleased (main after 0.9.21)

Changes merged into `main` since 0.9.21 (PRs #42 to #90, 2026-12-08 to 2026-12-10). The
version number in the plugin is still 0.9.21; the header shows the commit. Sound-changing
items were checked by ear in a DAW before merging.

## Product name and licence

- The plugin is now called **Vintamped** - *Vintage Amp & Pedal Simulation* (#73, #77, PR #86):
  bundle `Vintamped.vst3`, standalone `Vintamped.exe`, CMake project and target `Vintamped_All`
  (#80, PR #90). The VST3 class ID is unchanged, so hosts keep finding saved instances.
- Licence GPLv3 (#74, #78, PR #88): `LICENSE`, `THIRD_PARTY_NOTICES.md`, trademark notice in the
  README and an INFO button in the plugin with licence and notices. JUCE splash screen off.
- Neutral model names instead of manufacturer and model trademarks in the UI and parameter
  display names (#75, PR #84), no manufacturer logos or look-alike trade dress (#76, PR #87),
  neutral identifiers and file names in code, tests and tools (#80, PR #90). Parameter IDs
  are unchanged, so saved projects load as before. `tools/check_trademarks.py` guards this and
  runs first in the accuracy suite.
- Third-party data sheets and saved web pages removed from `docs/reference-data`; they are
  referenced by URL and SHA-256 instead (#79, PR #83).
- Documentation translated to English and cleaned for publication; internal notes removed
  from the repository (#81, PR #91).
- All plugin texts in English (tooltips, licence dialog, switch labels such as POWER ON/OFF,
  STANDBY PLAY, MODEL, INPUT / CABLE); the studio reverb is labelled "REVERB (STUDIO)" /
  "Studio Spring" instead of a manufacturer name. Saved projects are unaffected: only display
  texts changed, no parameter IDs or choice indices.

## Amps

- **Blackface '65 Reverb** (AB763): package 8 (PR #49): 6V6GT fitted to the RCA table, output
  transformer after the Hammond 1750H, bias network from the schematic; 25 W at 5 % distortion
  against 22 W specified. C1-continuous triode law for all AB763 triodes (#48, PR #50).
- **Tweed '59 4x10** (5F6-A): estimated output-transformer winding capacitance and core loss
  against kilovolt flyback and dropouts at full drive (#66, PR #71).
- **Brit KT66 Tremolo '62**: real ~31 W through a flux-saturating output transformer instead of
  ~10 W behind a 380 V limiter (#57, PR #58).
- **Class-A 30 Treble '63**: EL84 grid current and OT shunt checked against data sheets (#44,
  PR #45); EL84 refit with Philips push-pull tables, current near cut-off corrected (#46,
  PR #52); DC load of the Vib/Trem section at C40, PI tail back within 10 % (#53, PR #54).
- **Brit Lead '81**, 2203 variant: power supply after the manufacturer drawing instead of a 4 %
  sag envelope; 116 W at full drive against 115 W specified (#43, PR #47).
- **All amps**: C1-continuous tube evaluation (#51, PR #55), removing supply-dependent
  distortion caused by kinks in bilinear tube tables.
- **Output level** follows radiated power instead of speaker voltage (#56, PR #58); the Tweed
  4x10 is no longer 10-16 dB too quiet.

## Pedals

- Pot tapers as in the originals (#60) and the Brit Blues OD after the schematic with a version
  switch (production / first run) (#61), PR #62.

## Plugin

- The amp menu changes only the amp (its controls, original cabinet and reverb), never the
  pedal; factory values are applied on the message thread (#67, PR #69).
- Settings are remembered per amp and per pedal; RESET buttons per amp and pedal (#68, PR #70).
- Status windows removed; `docs/implementation-status.md` is the only status source (PR #89).

## Build and performance

- Windows builds use clang-cl instead of MSVC, about 15 % faster with the same strict
  floating-point semantics (#66, PR #72).
- Profile-guided optimisation for the plugin build (`tools/pgo/build_pgo.ps1`, PR #85); output
  bit-identical to the plain build, full-drive scenarios 8-14 % faster.
- CPU bench kind `hot`: full-drive scenarios with every pedal (#66, PR #71).
- Deploying after a build is opt-in via `VINTAMPED_DEPLOY_*` instead of fixed local folders
  (#81).
