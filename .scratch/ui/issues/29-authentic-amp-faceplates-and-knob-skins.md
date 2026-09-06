Status: closed
Type: feature
Priority: high
Blocked by: none

# Issue 29: Full Authentic Faceplate & Control Panel Styling for Historical Guitar Amplifiers

## Problem
Currently, when switching between amplifier models, only subtle border colors, pill header tags, and label text change. The faceplate body remains dark/black, meaning:
1. '59 Tweed Bassman does not look like the iconic polished chrome chassis with vintage chicken-head/pointer styling.
2. '62 Bluesbreaker does not look like the legendary Marshall brushed champagne-gold plexiglass faceplate.
3. '63 AC30 Top Boost does not look like the iconic Vox dark burgundy / maroon faceplate with gold borders and diamond accents.
4. '81 JCM800 2203 does not look like the anodized Marshall brushed brass/gold faceplate with high-contrast vintage rocker/pointer aesthetic.
5. '65 Blackface Deluxe Reverb should have the unmistakable Fender blackface panel with silver sparkle trim.

## Scope & Target Designs
1. **Full Authentic Faceplate Backgrounds & Textures:**
   - **'65 Blackface:** Matte deep-black chassis with fine horizontal grain, bright polished silver-chrome upper and lower bezel molding. Crisp white typography.
   - **'59 Tweed:** Mirrored chrome chassis faceplate (bright silver-chrome gradient with metallic reflections) and golden lacquered tweed outer trim, rich black lettering.
   - **'62 Bluesbreaker:** Iconic Marshall brushed champagne-gold plexiglass panel, warm amber-gold specular gradient, classic vintage serif typography.
   - **'63 AC30:** Deep Vox Oxblood / maroon / burgundy panel, thin double-gold piping border, cream/gold typography.
   - **'81 JCM800:** Anodized brushed bronze/gold aluminum faceplate, industrial Marshall high-contrast bold white/black typography.
   - **Custom Modular:** High-tech dark titanium/slate rack chassis with cyan/electric accents.

2. **Contextual Rotary Knob / Potentiometer Styling:**
   - Adapt knob face colors, center caps, and pointer colors dynamically per amp faceplate:
     - Blackface: Fender-style black fluted skirted knobs with silver center cap and white pointer.
     - Tweed: Classic chicken-head or vintage bakelite pointer dials.
     - Marshall ('62 & '81): Classic gold-capped fluted knobs with white indicator tick.
     - AC30: Classic Vox pointer / vintage ribbed black knobs.

3. **Verification:**
   - Test build ui_presets_tests, everb_tests, igs_tests.
   - Build full targets (WDFGuitarRig_All) and deploy cleanly to all 4 destinations.
