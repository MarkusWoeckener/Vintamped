Status: resolved
Type: task
Priority: normal
Blocked by: none

# Issue 28: Implement TS-9 Clean Mod Toggle

## Question / Objective
Implement the switchable "Clean Mod" for the Ibanez TS-9 pedal simulation decided in Issue 19:
- Allow toggling between Stock ($R_3 = 51\,\text{k}\Omega$) and Clean Mod ($R_3 = 4.7\,\text{k}\Omega$).
- Maintain the stock $C_z = 47\,\text{nF}$ (720 Hz highpass) mid-hump profile.
- Expose parameter `pedal_ts9_mod` in APVTS.
- Render a discrete mini-toggle switch on the vector TS-9 stompbox chassis in the UI.

## Acceptance Criteria
- [x] `dsp::circuits::pedals::TubeScreamerTS9` supports `setCleanMod(bool enabled)`.
- [x] At Drive = 0 with Clean Mod enabled, minimum gain is $+6\,\text{dB}$ ($A_v \approx 2$), passing $250\,\text{mV}$ pick transients with zero diode clipping (<0.5% THD).
- [x] APVTS exposes `pedal_ts9_mod` (Boolean parameter, default `false`).
- [x] `RigManager` forwards `pedal_ts9_mod` to `pedalTS9_`.
- [x] UI displays an authentic mini-toggle switch when the TS-9 pedal is selected.
- [x] Unit tests in `test_pedals.cpp` verify both Stock and Clean Mod gain and THD behaviors.
- [x] All test binaries compile and pass cleanly.

## Answer / Completion
Implemented the TS-9 Clean Mod toggle end-to-end:
1. **DSP:** `dsp::circuits::pedals::TubeScreamerTS9` switches series feedback resistance $R_3$ between $51\,\text{k}\Omega$ (Stock) and $4.7\,\text{k}\Omega$ (Clean Mod) while preserving the authentic $47\,\text{nF}$ ground leg highpass.
2. **Parameters & Rig:** Added `pedal_ts9_mod` parameter in APVTS and wired through `RigManager::setTS9CleanMod`.
3. **UI:** Added vector-rendered `TS9ModToggleSwitch` (miniature bat switch with STOCK/CLEAN markings) appearing on the TS-9 pedal chassis.
4. **Tests:** Verified 18/18 tests in `test_pedals.cpp` (Stock Drive=0 THD = 7.21% vs Clean Mod Drive=0 THD = 0.025%).
5. **Deployment:** Synced all 4 plugin and standalone target directories.
