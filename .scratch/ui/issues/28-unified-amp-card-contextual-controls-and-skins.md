Status: closed
Type: feature
Priority: high
Blocked by: none

# Issue 28: Unified Amplifier Card, Contextual Controls & Authentic Amp Skins

## Problem
1. Preamp, Spring Reverb, and Poweramp controls are fragmented into 3 separate narrow cards, rather than feeling like a cohesive guitar amplifier head/combo chassis.
2. Controls not physically present on a given amplifier (e.g. Middle/Presence on Blackface Deluxe Reverb, Reverb on Tweed/Marshall/AC30, Middle/Presence on AC30) are displayed or awkwardly placed.
3. The chassis design should instantly visually communicate the selected amplifier identity (Blackface panel, Tweed chrome/lacquer, Marshall Plexi gold, Vox maroon/diamond, JCM800 gold/black).

## Proposed Changes
1. **Unified Amplifier Chassis Card:**
   - Merge Lower Cards 2, 3, and 4 into a single wide Amplifier Chassis Card (spanning ~74% of the lower layout, alongside the 26% Stompbox Pedal card).
2. **Contextual Controls & Layout per Amp:**
   - **'65 Blackface Deluxe:** VOLUME, TREBLE, BASS, REVERB (Mix, Dwell, Tank Model), MASTER. (Middle and Presence hidden).
   - **'59 Tweed Bassman:** VOLUME, BASS, MIDDLE, TREBLE, PRESENCE, MASTER. (Reverb hidden).
   - **'62 Bluesbreaker / JTM45:** VOLUME/GAIN, BASS, MIDDLE, TREBLE, PRESENCE, MASTER. (Reverb hidden).
   - **'63 AC30 Top Boost:** TOP BOOST (Volume), BASS, TREBLE, CUT, MASTER. (Middle, Presence, Reverb hidden).
   - **'81 JCM800 2203:** PRE-AMP, MASTER, TREBLE, MIDDLE, BASS, PRESENCE. (Reverb hidden).
   - **Custom:** Dynamically display active modules based on preamp and poweramp selection.
3. **Authentic Amplifier Skins & Styling:**
   - **'65 Blackface:** Deep matte black textured chassis, silver/white block lettering, polished silver/chrome border and hardware rivets, silver badge styling.
   - **'59 Tweed:** Golden lacquered tweed gradient background with amber border, bakelite typography.
   - **'62 Bluesbreaker:** Iconic Marshall brushed champagne gold plexi faceplate with vintage gold accents.
   - **'63 AC30:** Deep Vox Oxblood / maroon chassis gradient with gold piping accent and diamond grille aesthetic.
   - **'81 JCM800:** Anodized brushed bronze/gold Marshall aluminum faceplate with high-contrast black/white styling.
   - **Custom:** High-tech gunmetal titanium rack chassis.
4. **Verification:**
   - Verify UI rendering, test suite (`ui_presets_tests`), build plugin targets, deploy.

## Acceptance Criteria
- [x] Single cohesive amplifier card replaces fragmented Preamp/Reverb/Poweramp cards.
- [x] Only physically relevant knobs/selectors are visible for each amp model.
- [x] Amp chassis visually and instantly distinguishes each model by faceplate color, border, and badge.
- [x] All tests pass and binaries deployed cleanly.
