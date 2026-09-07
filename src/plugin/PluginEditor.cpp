#include "PluginEditor.h"

// =============================================================================
// VintageChassisLookAndFeel Implementation (Pure-Vector High-DPI Rendering)
// =============================================================================

VintageChassisLookAndFeel::VintageChassisLookAndFeel() {
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0x33454a54));
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff101114));
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe6e8eb));
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff181a1f));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xfff0f2f5));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3a3f4a));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xffe5a83b));
}

void VintageChassisLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                                int x, int y, int width, int height,
                                                float sliderPosProportional,
                                                float rotaryStartAngle,
                                                float rotaryEndAngle,
                                                juce::Slider& slider) {
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(2.0f);
    const auto radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    if (radius <= 2.0f) return;

    const auto centreX = bounds.getCentreX();
    const auto centreY = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // Contextual Dynamic Colours from Slider properties
    const juce::Colour bezelCol = slider.findColour(juce::Slider::rotarySliderOutlineColourId);
    const juce::Colour capCol = slider.findColour(juce::Slider::thumbColourId);
    const juce::Colour arcCol = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const juce::Colour pointerCol = slider.findColour(juce::Slider::trackColourId);

    const int styleInt = slider.getProperties().getWithDefault("knob_style", static_cast<int>(KnobStyle::Standard));
    const KnobStyle style = static_cast<KnobStyle>(styleInt);

    const float sinA = std::sin(angle);
    const float cosA = -std::cos(angle);

    // =========================================================================
    // STYLE 1: Fender Silver Skirted "Witch Hat" Knob (Blackface '65)
    // =========================================================================
    if (style == KnobStyle::FenderSilver) {
        // 1. Wide Skirt Flange (Base plate) with 1..10 scale markings
        const float skirtR = radius * 0.96f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff22252a), centreX, centreY - skirtR,
            juce::Colour(0xff121316), centreX, centreY + skirtR, false));
        g.fillEllipse(centreX - skirtR, centreY - skirtR, skirtR * 2.0f, skirtR * 2.0f);
        g.setColour(juce::Colour(0xff687080));
        g.drawEllipse(centreX - skirtR, centreY - skirtR, skirtR * 2.0f, skirtR * 2.0f, 1.2f);

        // Skirt Ticks & Number indicators around the flange
        const int numTicks = 10;
        for (int i = 0; i <= numTicks; ++i) {
            const float tProp = static_cast<float>(i) / static_cast<float>(numTicks);
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float tSin = std::sin(tickA);
            const float tCos = -std::cos(tickA);
            const float tickInner = skirtR * 0.78f;
            const float tickOuter = skirtR * 0.92f;
            g.setColour(juce::Colour(0xdde8edf5));
            g.drawLine(centreX + tickInner * tSin, centreY + tickInner * tCos,
                       centreX + tickOuter * tSin, centreY + tickOuter * tCos, 1.0f);
        }

        // Active sweep arc around skirt
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, skirtR * 0.94f, skirtR * 0.94f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol.withAlpha(0.70f));
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 2. Raised Cylindrical Fluted Barrel
        const float barrelR = radius * 0.68f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff2a2d34), centreX, centreY - barrelR,
            juce::Colour(0xff0e0f12), centreX, centreY + barrelR, false));
        g.fillEllipse(centreX - barrelR, centreY - barrelR, barrelR * 2.0f, barrelR * 2.0f);
        g.setColour(juce::Colour(0xff18191d));
        g.drawEllipse(centreX - barrelR, centreY - barrelR, barrelR * 2.0f, barrelR * 2.0f, 1.0f);

        // 3. Spun Aluminum Center Cap with Sunburst concentric grain
        const float capR = barrelR * 0.65f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xffe8edf5), centreX, centreY - capR,
            juce::Colour(0xff8c96a6), centreX, centreY + capR, false));
        g.fillEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f);
        g.setColour(juce::Colour(0x33000000));
        g.drawEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f, 0.8f);

        // 4. White Indicator Line across Cap & Barrel
        juce::Path pointer;
        pointer.startNewSubPath(centreX + (capR * 0.2f) * sinA, centreY + (capR * 0.2f) * cosA);
        pointer.lineTo(centreX + (barrelR * 0.96f) * sinA, centreY + (barrelR * 0.96f) * cosA);
        g.setColour(juce::Colour(0xffffffff));
        g.strokePath(pointer, juce::PathStrokeType(std::max(1.8f, radius * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    // =========================================================================
    // STYLE 2: Vintage Chicken-Head Pointer Knob (Tweed Bassman '59)
    // =========================================================================
    if (style == KnobStyle::TweedBakelite) {
        // Dial Scale Ring on Chrome Chassis (Ticks 1..12)
        const float dialR = radius * 0.96f;
        const int numTicks = 11;
        for (int i = 0; i <= numTicks; ++i) {
            const float tProp = static_cast<float>(i) / static_cast<float>(numTicks);
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float tSin = std::sin(tickA);
            const float tCos = -std::cos(tickA);
            const float tickInner = dialR * 0.88f;
            const float tickOuter = dialR;
            g.setColour(juce::Colour(0xaa181a1f));
            g.drawLine(centreX + tickInner * tSin, centreY + tickInner * tCos,
                       centreX + tickOuter * tSin, centreY + tickOuter * tCos, 1.2f);
        }

        // Active amber sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, dialR * 0.98f, dialR * 0.98f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Circular Bakelite Base
        const float baseR = radius * 0.58f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff36383e), centreX, centreY - baseR,
            juce::Colour(0xff121316), centreX, centreY + baseR, false));
        g.fillEllipse(centreX - baseR, centreY - baseR, baseR * 2.0f, baseR * 2.0f);

        // Chickenhead Pointer Body: Asymmetrical droplet/ridge pointing along `angle`
        juce::Path chPath;
        const float headLength = radius * 0.94f;
        const float tailLength = radius * 0.44f;
        const float bodyWidth = radius * 0.36f;
        const float perpX = -cosA;
        const float perpY = sinA;

        // Head tip (pointer)
        const float tipX = centreX + headLength * sinA;
        const float tipY = centreY + headLength * cosA;
        // Tail back
        const float tailX = centreX - tailLength * sinA;
        const float tailY = centreY - tailLength * cosA;
        // Side bulges
        const float leftX = centreX + bodyWidth * perpX - (tailLength * 0.1f) * sinA;
        const float leftY = centreY + bodyWidth * perpY - (tailLength * 0.1f) * cosA;
        const float rightX = centreX - bodyWidth * perpX - (tailLength * 0.1f) * sinA;
        const float rightY = centreY - bodyWidth * perpY - (tailLength * 0.1f) * cosA;

        chPath.startNewSubPath(tipX, tipY);
        chPath.lineTo(leftX, leftY);
        chPath.lineTo(tailX, tailY);
        chPath.lineTo(rightX, rightY);
        chPath.closeSubPath();

        // 3D Bevel fill
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff2d3036), tipX, tipY,
            juce::Colour(0xff0e0f11), tailX, tailY, false));
        g.fillPath(chPath);
        g.setColour(juce::Colour(0xff4a4e57));
        g.strokePath(chPath, juce::PathStrokeType(1.2f));

        // Center Ridge Highlight Line
        juce::Path ridge;
        ridge.startNewSubPath(tipX, tipY);
        ridge.lineTo(tailX, tailY);
        g.setColour(juce::Colour(0xdde8edf5));
        g.strokePath(ridge, juce::PathStrokeType(std::max(1.8f, radius * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Center screw rivet
        g.setColour(juce::Colour(0xff18191d));
        g.fillEllipse(centreX - 3.0f, centreY - 3.0f, 6.0f, 6.0f);
        return;
    }

    // =========================================================================
    // STYLE 3: Vox AC30 Pointer Knob with Raised Arrow Fin
    // =========================================================================
    if (style == KnobStyle::VoxPointer) {
        // Outer Vox Gold Scale Ring
        const float voxR = radius * 0.95f;
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, voxR, voxR, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Dial dots around perimeter
        for (int i = 0; i <= 8; ++i) {
            const float tProp = static_cast<float>(i) / 8.0f;
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float dotR = voxR * 0.94f;
            g.setColour(juce::Colour(0xbba82b35));
            g.fillEllipse(centreX + dotR * std::sin(tickA) - 1.5f, centreY - dotR * std::cos(tickA) - 1.5f, 3.0f, 3.0f);
        }

        // Ribbed Bakelite Cone Base
        const float baseR = radius * 0.74f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff2d3036), centreX, centreY - baseR,
            juce::Colour(0xff0e0f11), centreX, centreY + baseR, false));
        g.fillEllipse(centreX - baseR, centreY - baseR, baseR * 2.0f, baseR * 2.0f);
        g.setColour(juce::Colour(0xff4a505b));
        g.drawEllipse(centreX - baseR, centreY - baseR, baseR * 2.0f, baseR * 2.0f, 1.2f);

        // Vox Pointer Nose (Teardrop pointing along angle)
        const float noseLength = radius * 0.92f;
        const float perpX = -cosA;
        const float perpY = sinA;
        const float noseW = radius * 0.22f;

        juce::Path nosePath;
        nosePath.startNewSubPath(centreX + noseLength * sinA, centreY + noseLength * cosA);
        nosePath.lineTo(centreX + (baseR * 0.6f) * sinA + noseW * perpX, centreY + (baseR * 0.6f) * cosA + noseW * perpY);
        nosePath.lineTo(centreX + (baseR * 0.6f) * sinA - noseW * perpX, centreY + (baseR * 0.6f) * cosA - noseW * perpY);
        nosePath.closeSubPath();

        g.setColour(juce::Colour(0xff181a1d));
        g.fillPath(nosePath);
        g.setColour(juce::Colour(0xff3f4550));
        g.strokePath(nosePath, juce::PathStrokeType(1.0f));

        // Cream/Vintage White Indicator Groove Line
        juce::Path groove;
        groove.startNewSubPath(centreX + (baseR * 0.2f) * sinA, centreY + (baseR * 0.2f) * cosA);
        groove.lineTo(centreX + (noseLength * 0.95f) * sinA, centreY + (noseLength * 0.95f) * cosA);
        g.setColour(juce::Colour(0xfff5e6b8));
        g.strokePath(groove, juce::PathStrokeType(std::max(2.0f, radius * 0.09f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Center Cap with brass tint
        const float capR = baseR * 0.35f;
        g.setColour(juce::Colour(0xff1f2126));
        g.fillEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f);
        return;
    }

    // =========================================================================
    // STYLE 4: Boss Compact Pedal Knob (SD-1 Super Overdrive)
    // =========================================================================
    if (style == KnobStyle::PedalSD1) {
        // Boss Ribbed Outer Collar
        const float collarR = radius * 0.92f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff2b2d32), centreX, centreY - collarR,
            juce::Colour(0xff101113), centreX, centreY + collarR, false));
        g.fillEllipse(centreX - collarR, centreY - collarR, collarR * 2.0f, collarR * 2.0f);

        // Boss Cylindrical Center Body with Recessed Top
        const float bodyR = radius * 0.72f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff1e2024), centreX, centreY - bodyR,
            juce::Colour(0xff090a0c), centreX, centreY + bodyR, false));
        g.fillEllipse(centreX - bodyR, centreY - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour(juce::Colour(0xff444952));
        g.drawEllipse(centreX - bodyR, centreY - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);

        // Active yellow sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, radius * 0.96f, radius * 0.96f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Characteristic Boss Yellow-Orange Recessed Indicator Bar
        juce::Path pointer;
        pointer.startNewSubPath(centreX + (bodyR * 0.25f) * sinA, centreY + (bodyR * 0.25f) * cosA);
        pointer.lineTo(centreX + (bodyR * 0.92f) * sinA, centreY + (bodyR * 0.92f) * cosA);
        g.setColour(juce::Colour(0xfff5c024)); // Boss SD-1 Yellow
        g.strokePath(pointer, juce::PathStrokeType(std::max(2.4f, radius * 0.11f), juce::PathStrokeType::beveled, juce::PathStrokeType::square));
        return;
    }

    // =========================================================================
    // STYLE 5: Ibanez TS9 Pedal Knob (Tube Screamer Green Body)
    // =========================================================================
    if (style == KnobStyle::PedalTS9) {
        // Dark Charcoal Fluted Skirt
        const float skirtR = radius * 0.92f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff32363d), centreX, centreY - skirtR,
            juce::Colour(0xff15171a), centreX, centreY + skirtR, false));
        g.fillEllipse(centreX - skirtR, centreY - skirtR, skirtR * 2.0f, skirtR * 2.0f);
        g.setColour(juce::Colour(0xff4e7855)); // TS9 Green bezel accent
        g.drawEllipse(centreX - skirtR, centreY - skirtR, skirtR * 2.0f, skirtR * 2.0f, 1.4f);

        // Active TS9 emerald green sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, radius * 0.96f, radius * 0.96f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Center Knob Barrel
        const float barrelR = radius * 0.70f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff22252a), centreX, centreY - barrelR,
            juce::Colour(0xff0d0e10), centreX, centreY + barrelR, false));
        g.fillEllipse(centreX - barrelR, centreY - barrelR, barrelR * 2.0f, barrelR * 2.0f);

        // White Marker Tick on rim & face
        juce::Path pointer;
        pointer.startNewSubPath(centreX + (barrelR * 0.35f) * sinA, centreY + (barrelR * 0.35f) * cosA);
        pointer.lineTo(centreX + (skirtR * 0.95f) * sinA, centreY + (skirtR * 0.95f) * cosA);
        g.setColour(juce::Colour(0xffffffff));
        g.strokePath(pointer, juce::PathStrokeType(std::max(2.0f, radius * 0.09f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    // =========================================================================
    // STYLE 6: Vintage Fuzz Face / Treble Booster Massive Round Knob
    // =========================================================================
    if (style == KnobStyle::PedalFuzzFace || style == KnobStyle::PedalTrebleBooster) {
        // Coarse Heavy Fluted Outer Rim
        const float outerR = radius * 0.94f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff33363d), centreX, centreY - outerR,
            juce::Colour(0xff121316), centreX, centreY + outerR, false));
        g.fillEllipse(centreX - outerR, centreY - outerR, outerR * 2.0f, outerR * 2.0f);
        g.setColour(juce::Colour(0xff555b66));
        g.drawEllipse(centreX - outerR, centreY - outerR, outerR * 2.0f, outerR * 2.0f, 1.5f);

        // Active sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, radius * 0.96f, radius * 0.96f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Deep Machined Inset Disc
        const float discR = radius * 0.74f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff1d1f24), centreX, centreY - discR,
            juce::Colour(0xff090a0c), centreX, centreY + discR, false));
        g.fillEllipse(centreX - discR, centreY - discR, discR * 2.0f, discR * 2.0f);

        // Concentric lathe grooves
        g.setColour(juce::Colour(0x22ffffff));
        g.drawEllipse(centreX - discR * 0.65f, centreY - discR * 0.65f, discR * 1.3f, discR * 1.3f, 0.8f);

        // High-contrast indicator dot or line
        const float dotDistance = discR * 0.75f;
        const float dotX = centreX + dotDistance * sinA;
        const float dotY = centreY + dotDistance * cosA;
        g.setColour(juce::Colour(0xffffffff));
        g.fillEllipse(dotX - 3.0f, dotY - 3.0f, 6.0f, 6.0f);
        return;
    }

    // =========================================================================
    // STYLE 7: Classic Marshall Gold Cap Fluted Knob (Plexi '62, JCM800 '81, Bluesbreaker)
    // =========================================================================
    // 1. Outer Metallic Bezel Ring with Chamfer
    const auto rx = centreX - radius;
    const auto ry = centreY - radius;
    const auto rw = radius * 2.0f;

    g.setGradientFill(juce::ColourGradient(
        bezelCol.brighter(0.25f), centreX, ry,
        bezelCol.darker(0.40f), centreX, ry + rw, false));
    g.fillEllipse(rx, ry, rw, rw);
    g.setColour(bezelCol.darker(0.55f));
    g.drawEllipse(rx, ry, rw, rw, 1.5f);

    // 2. Dark Fluted Bakelite Body
    const auto innerRadius = radius * 0.82f;
    const auto irx = centreX - innerRadius;
    const auto iry = centreY - innerRadius;
    const auto irw = innerRadius * 2.0f;

    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xff33363e), centreX, iry,
        juce::Colour(0xff0d0e10), centreX, iry + irw, false));
    g.fillEllipse(irx, iry, irw, irw);

    // 3. Concentric Machined Texture Grooves
    g.setColour(juce::Colour(0x1fffffff));
    g.drawEllipse(centreX - innerRadius * 0.70f, centreY - innerRadius * 0.70f, innerRadius * 1.40f, innerRadius * 1.40f, 0.8f);

    // 4. Active Sweep Arc
    juce::Path arcPath;
    const auto arcRadius = radius * 0.93f;
    arcPath.addCentredArc(centreX, centreY, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
    g.setColour(arcCol);
    g.strokePath(arcPath, juce::PathStrokeType(std::max(1.5f, radius * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 5. Spun Gold Anodized Metal Cap
    const float capR = innerRadius * 0.52f;
    g.setGradientFill(juce::ColourGradient(
        capCol.brighter(0.30f), centreX, centreY - capR,
        capCol.darker(0.35f), centreX, centreY + capR, false));
    g.fillEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(capCol.darker(0.50f));
    g.drawEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f, 0.8f);

    // 6. Glowing / Crisp White Pointer Line extending to rim
    const auto notchStartRadius = capR * 0.35f;
    const auto notchEndRadius = innerRadius * 0.95f;

    juce::Path pointer;
    pointer.startNewSubPath(centreX + notchStartRadius * sinA, centreY + notchStartRadius * cosA);
    pointer.lineTo(centreX + notchEndRadius * sinA, centreY + notchEndRadius * cosA);

    g.setColour(pointerCol);
    g.strokePath(pointer, juce::PathStrokeType(std::max(1.8f, radius * 0.09f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}


void VintageChassisLookAndFeel::drawComboBox(juce::Graphics& g,
                                            int width, int height,
                                            bool /*isButtonDown*/,
                                            int buttonX, int buttonY, int buttonW, int buttonH,
                                            juce::ComboBox& box) {
    const auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(1.0f);

    // Background
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, 4.0f);

    // Outline
    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

    // Dropdown Arrow
    const auto arrowX = static_cast<float>(buttonX + buttonW * 0.5f);
    const auto arrowY = static_cast<float>(buttonY + buttonH * 0.5f);
    juce::Path arrow;
    arrow.addTriangle(arrowX - 4.0f, arrowY - 2.0f,
                      arrowX + 4.0f, arrowY - 2.0f,
                      arrowX, arrowY + 3.0f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId));
    g.fillPath(arrow);
}

void VintageChassisLookAndFeel::drawToggleButton(juce::Graphics& g,
                                                juce::ToggleButton& button,
                                                bool /*shouldDrawButtonAsHighlighted*/,
                                                bool /*shouldDrawButtonAsDown*/) {
    const auto bounds = button.getLocalBounds().toFloat().reduced(2.0f);
    const float toggleHeight = std::min(bounds.getHeight(), 22.0f);
    const float toggleWidth = toggleHeight * 1.8f;
    const float toggleY = bounds.getCentreY() - toggleHeight * 0.5f;
    const auto toggleRect = juce::Rectangle<float>(bounds.getX(), toggleY, toggleWidth, toggleHeight);

    const bool isOn = button.getToggleState();

    // Toggle Slot Background
    g.setColour(isOn ? juce::Colour(0xff2d2010) : juce::Colour(0xff16171a));
    g.fillRoundedRectangle(toggleRect, toggleRect.getHeight() * 0.5f);
    g.setColour(isOn ? juce::Colour(0xffd48b28) : juce::Colour(0xff3f454f));
    g.drawRoundedRectangle(toggleRect, toggleRect.getHeight() * 0.5f, 1.2f);

    // Rocker Switch Knob / LED Lamp
    const float knobRadius = toggleRect.getHeight() * 0.38f;
    const float knobX = isOn ? (toggleRect.getRight() - knobRadius - 3.0f) : (toggleRect.getX() + knobRadius + 3.0f);
    const float knobY = toggleRect.getCentreY();

    g.setGradientFill(juce::ColourGradient(
        isOn ? juce::Colour(0xfff5c063) : juce::Colour(0xff777c87), knobX, knobY - knobRadius,
        isOn ? juce::Colour(0xffd48b28) : juce::Colour(0xff383b42), knobX, knobY + knobRadius, false));
    g.fillEllipse(knobX - knobRadius, knobY - knobRadius, knobRadius * 2.0f, knobRadius * 2.0f);

    // Text Label with scalable font
    g.setColour(button.findColour(juce::ToggleButton::textColourId));
    g.setFont(juce::Font(std::clamp(bounds.getHeight() * 0.45f, 10.0f, 13.0f), juce::Font::bold));
    g.drawText(button.getButtonText(),
               static_cast<int>(toggleRect.getRight() + 8.0f),
               0,
               static_cast<int>(bounds.getWidth() - toggleWidth - 8.0f),
               button.getHeight(),
               juce::Justification::centredLeft);
}

// =============================================================================
// StompboxFootswitchButton Implementation (Authentic 3PDT Footswitch & Jewel LED)
// =============================================================================

StompboxFootswitchButton::StompboxFootswitchButton()
    : juce::ToggleButton("PEDAL BYPASS") {
    setClickingTogglesState(true);
    setTooltip("Pedal Bypass Footswitch (Click to toggle Active / Bypass)");
}

void StompboxFootswitchButton::paintButton(juce::Graphics& g,
                                          bool shouldDrawButtonAsHighlighted,
                                          bool shouldDrawButtonAsDown) {
    const auto bounds = getLocalBounds().toFloat();
    const float w = bounds.getWidth();
    const float h = bounds.getHeight();
    const float scale = std::clamp(h / 70.0f, 0.7f, 1.6f);

    // Bypassed = toggleState true (pedal_bypass == true)
    // Active   = toggleState false (pedal_bypass == false)
    const bool isBypassed = getToggleState();
    const bool isActive = !isBypassed;

    // Layout: Jewel LED on left, 3PDT Heavy-Duty Metal Footswitch on right
    const float ledCenterX = bounds.getX() + w * 0.22f;
    const float ledCenterY = bounds.getCentreY();
    const float ledRadius = 10.0f * scale;

    const float switchCenterX = bounds.getX() + w * 0.65f;
    const float switchCenterY = bounds.getCentreY();
    const float switchOuterR = 24.0f * scale;

    // -------------------------------------------------------------------------
    // 1. Jewel Status LED (Faceted bezel + glowing lens)
    // -------------------------------------------------------------------------
    // Outer metal bezel
    g.setColour(juce::Colour(0xff181a1e));
    g.fillEllipse(ledCenterX - ledRadius - 3.0f * scale, ledCenterY - ledRadius - 3.0f * scale,
                   (ledRadius + 3.0f * scale) * 2.0f, (ledRadius + 3.0f * scale) * 2.0f);
    g.setColour(juce::Colour(0xff7a828e));
    g.drawEllipse(ledCenterX - ledRadius - 3.0f * scale, ledCenterY - ledRadius - 3.0f * scale,
                   (ledRadius + 3.0f * scale) * 2.0f, (ledRadius + 3.0f * scale) * 2.0f, 1.5f * scale);

    if (isActive) {
        // Active: Radiant Red/Amber Jewel Glow & Bloom
        g.setColour(juce::Colour(0x55ff3311));
        g.fillEllipse(ledCenterX - ledRadius * 1.8f, ledCenterY - ledRadius * 1.8f,
                       ledRadius * 3.6f, ledRadius * 3.6f);

        juce::ColourGradient ledGrad(juce::Colour(0xffff9966), ledCenterX - 2.0f * scale, ledCenterY - 2.0f * scale,
                                     juce::Colour(0xffdd1a05), ledCenterX, ledCenterY + ledRadius, true);
        g.setGradientFill(ledGrad);
        g.fillEllipse(ledCenterX - ledRadius, ledCenterY - ledRadius, ledRadius * 2.0f, ledRadius * 2.0f);

        // Glass highlight
        g.setColour(juce::Colour(0xaaffffff));
        g.fillEllipse(ledCenterX - ledRadius * 0.5f, ledCenterY - ledRadius * 0.5f, ledRadius * 0.5f, ledRadius * 0.35f);
    } else {
        // Bypassed: Dark / Smoked Ruby Glass (Off)
        juce::ColourGradient darkGrad(juce::Colour(0xff3a100d), ledCenterX, ledCenterY - ledRadius,
                                      juce::Colour(0xff180504), ledCenterX, ledCenterY + ledRadius, false);
        g.setGradientFill(darkGrad);
        g.fillEllipse(ledCenterX - ledRadius, ledCenterY - ledRadius, ledRadius * 2.0f, ledRadius * 2.0f);

        g.setColour(juce::Colour(0x33ffffff));
        g.fillEllipse(ledCenterX - ledRadius * 0.4f, ledCenterY - ledRadius * 0.4f, ledRadius * 0.4f, ledRadius * 0.25f);
    }

    // LED State Subtext
    g.setFont(juce::Font(std::clamp(9.0f * scale, 8.0f, 11.0f), juce::Font::bold));
    g.setColour(isActive ? juce::Colour(0xffff6644) : juce::Colour(0xff60646c));
    g.drawText(isActive ? "ACTIVE" : "BYPASS",
               static_cast<int>(ledCenterX - 30.0f * scale),
               static_cast<int>(ledCenterY + ledRadius + 3.0f * scale),
               static_cast<int>(60.0f * scale),
               static_cast<int>(12.0f * scale),
               juce::Justification::centred);

    // -------------------------------------------------------------------------
    // 2. Heavy-Duty 3PDT Stomp Footswitch (Hex nut, ribbed washer, plunger)
    // -------------------------------------------------------------------------
    // Hex nut base (approximated circular hex bezel)
    g.setColour(juce::Colour(0xff22252a));
    g.fillEllipse(switchCenterX - switchOuterR, switchCenterY - switchOuterR,
                   switchOuterR * 2.0f, switchOuterR * 2.0f);
    g.setColour(juce::Colour(0xff555c69));
    g.drawEllipse(switchCenterX - switchOuterR, switchCenterY - switchOuterR,
                   switchOuterR * 2.0f, switchOuterR * 2.0f, 1.8f * scale);

    // Metallic Collar Washer
    const float collarR = switchOuterR * 0.78f;
    juce::ColourGradient collarGrad(
        shouldDrawButtonAsHighlighted ? juce::Colour(0xff9aa0a6) : juce::Colour(0xff757b85),
        switchCenterX - collarR, switchCenterY - collarR,
        juce::Colour(0xff2d3036), switchCenterX + collarR, switchCenterY + collarR, false);
    g.setGradientFill(collarGrad);
    g.fillEllipse(switchCenterX - collarR, switchCenterY - collarR, collarR * 2.0f, collarR * 2.0f);

    // Tactile Switch Plunger
    const float plungerR = collarR * (shouldDrawButtonAsDown ? 0.65f : 0.72f);
    const float plungerOffY = shouldDrawButtonAsDown ? (1.5f * scale) : 0.0f;
    juce::ColourGradient plungerGrad(
        juce::Colour(0xffd0d4dc), switchCenterX - plungerR * 0.4f, switchCenterY - plungerR * 0.4f + plungerOffY,
        juce::Colour(0xff454a52), switchCenterX + plungerR * 0.6f, switchCenterY + plungerR * 0.6f + plungerOffY, false);
    g.setGradientFill(plungerGrad);
    g.fillEllipse(switchCenterX - plungerR, switchCenterY - plungerR + plungerOffY,
                   plungerR * 2.0f, plungerR * 2.0f);

    // Plunger grip ring / concentric circle
    g.setColour(juce::Colour(0x66ffffff));
    g.drawEllipse(switchCenterX - plungerR * 0.55f, switchCenterY - plungerR * 0.55f + plungerOffY,
                   plungerR * 1.1f, plungerR * 1.1f, 1.0f * scale);
}

// =============================================================================
// WDFGuitarRigAudioProcessorEditor Implementation
// =============================================================================

WDFGuitarRigAudioProcessorEditor::WDFGuitarRigAudioProcessorEditor(WDFGuitarRigAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p)
{
    setLookAndFeel(&lookAndFeel_);

    // Setup Model and Preset Selectors
    setupComboBox(rigPresetBox_, "rig_preset", "RIG PRESET",
                  { "65 Blackface", "59 Tweed", "62 Bluesbreaker", "63 AC30", "81 JCM800", "Custom" });
    setupComboBox(pedalTypeBox_, "pedal_type", "PEDAL TYPE",
                  { "None", "Bluesbreaker", "TS9", "SD1", "FuzzFace", "TrebleBooster" });
    setupComboBox(preampTypeBox_, "preamp_type", "PREAMP TYPE",
                  { "Blackface AB763", "Bassman 5F6-A", "JTM45", "AC30 Top Boost", "JCM800 2203" });
    setupComboBox(powerampTypeBox_, "poweramp_type", "POWERAMP TYPE",
                  { "6V6 22W", "6L6 45W", "KT66 30W", "EL84 30W", "EL34 50W" });
    setupComboBox(cabTypeBox_, "cab_type", "CABINET TYPE",
                  { "Deluxe 1x12", "Tweed 4x10", "Greenback 4x12", "Blue Alnico 2x12", "Vintage30 4x12" });

    // Setup Rotary Knobs
    setupKnob(pedalDriveKnob_, "pedal_drive", "DRIVE");
    setupKnob(pedalToneKnob_, "pedal_tone", "TONE");
    setupKnob(pedalLevelKnob_, "pedal_level", "LEVEL");

    setupKnob(gainKnob_, "gain", "GAIN");
    setupKnob(bassKnob_, "bass", "BASS");
    setupKnob(middleKnob_, "middle", "MIDDLE");
    setupKnob(trebleKnob_, "treble", "TREBLE");

    setupKnob(presenceKnob_, "presence", "PRESENCE");
    setupKnob(sagKnob_, "sag_amount", "SAG");
    setupKnob(masterKnob_, "master", "MASTER");

    // Setup Spring Reverb Controls
    setupKnob(reverbDwellKnob_, "reverb_dwell", "DWELL");
    setupKnob(reverbMixKnob_, "reverb_mix", "REVERB");
    setupComboBox(reverbTypeBox_, "reverb_type", "TANK MODEL",
                  { "4AB3C1B 2-Spring", "9AB3C1B 3-Spring" });

    // Setup Cab Bypass Toggle Button
    cabBypassButton_.setButtonText("CAB BYPASS");
    cabBypassButton_.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe6e8eb));
    addAndMakeVisible(cabBypassButton_);
    cabBypassAttachment_ = std::make_unique<ButtonAttachment>(
        processor_.getAPVTS(), "cab_bypass", cabBypassButton_);

    // Setup 4x Oversampling Toggle Button
    oversamplingButton_.setButtonText("4x OVERSAMPLING");
    oversamplingButton_.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe6e8eb));
    addAndMakeVisible(oversamplingButton_);
    oversamplingAttachment_ = std::make_unique<ButtonAttachment>(
        processor_.getAPVTS(), "oversampling_enabled", oversamplingButton_);

    // Setup Stompbox Pedal Bypass Footswitch & Jewel LED Button
    addAndMakeVisible(pedalBypassButton_);
    pedalBypassAttachment_ = std::make_unique<ButtonAttachment>(
        processor_.getAPVTS(), "pedal_bypass", pedalBypassButton_);

    // Register APVTS listener for bypass state updates and contextual styling
    processor_.getAPVTS().addParameterListener("pedal_bypass", this);
    processor_.getAPVTS().addParameterListener("pedal_type", this);
    processor_.getAPVTS().addParameterListener("preamp_type", this);
    processor_.getAPVTS().addParameterListener("poweramp_type", this);
    processor_.getAPVTS().addParameterListener("rig_preset", this);

    if (auto* bypassParam = processor_.getAPVTS().getRawParameterValue("pedal_bypass")) {
        updatePedalKnobDimming(bypassParam->load() > 0.5f);
    }
    updateContextualUI();

    // Preset selection change listener
    rigPresetBox_.comboBox.onChange = [this] {
        const int idx = rigPresetBox_.comboBox.getSelectedItemIndex();
        if (idx >= 0 && idx < 5) {
            processor_.applySmartPresetDefaults(static_cast<dsp::circuits::RigPreset>(idx));
        }
        updateContextualUI();
    };

    // ComboBox change listeners for immediate responsive UI feedback
    pedalTypeBox_.comboBox.onChange = [this] { updateContextualUI(); };
    preampTypeBox_.comboBox.onChange = [this] { updateContextualUI(); };
    powerampTypeBox_.comboBox.onChange = [this] { updateContextualUI(); };

    // Enable Resizability and constrain aspect ratio (980 x 520 base canvas, high-accessibility default 1350 x 716)
    setResizable(true, true);
    setResizeLimits(900, 477, 2800, 1485);
    getConstrainer()->setFixedAspectRatio(980.0 / 520.0);
    setSize(1350, 716);
}

WDFGuitarRigAudioProcessorEditor::~WDFGuitarRigAudioProcessorEditor() {
    processor_.getAPVTS().removeParameterListener("pedal_bypass", this);
    processor_.getAPVTS().removeParameterListener("pedal_type", this);
    processor_.getAPVTS().removeParameterListener("preamp_type", this);
    processor_.getAPVTS().removeParameterListener("poweramp_type", this);
    processor_.getAPVTS().removeParameterListener("rig_preset", this);
    setLookAndFeel(nullptr);
}

void WDFGuitarRigAudioProcessorEditor::parameterChanged(const juce::String& parameterID, float newValue) {
    if (parameterID == "pedal_bypass") {
        const bool isBypassed = (newValue > 0.5f);
        juce::Component::SafePointer<WDFGuitarRigAudioProcessorEditor> safeThis(this);
        juce::MessageManager::callAsync([safeThis, isBypassed] {
            if (safeThis != nullptr) {
                safeThis->updatePedalKnobDimming(isBypassed);
                safeThis->pedalBypassButton_.repaint();
            }
        });
    } else if (parameterID == "pedal_type" || parameterID == "preamp_type" || parameterID == "poweramp_type" || parameterID == "rig_preset") {
        juce::Component::SafePointer<WDFGuitarRigAudioProcessorEditor> safeThis(this);
        juce::MessageManager::callAsync([safeThis] {
            if (safeThis != nullptr) {
                safeThis->updateContextualUI();
            }
        });
    }
}

void WDFGuitarRigAudioProcessorEditor::updatePedalKnobDimming(bool isBypassed) {
    const float alpha = isBypassed ? 0.38f : 1.0f;
    pedalDriveKnob_.slider.setAlpha(alpha);
    pedalDriveKnob_.label.setAlpha(alpha);
    pedalToneKnob_.slider.setAlpha(alpha);
    pedalToneKnob_.label.setAlpha(alpha);
    pedalLevelKnob_.slider.setAlpha(alpha);
    pedalLevelKnob_.label.setAlpha(alpha);
}

void WDFGuitarRigAudioProcessorEditor::setupComboBox(ComboBoxControl& combo,
                                                    const juce::String& paramId,
                                                    const juce::String& labelText,
                                                    const juce::StringArray& items)
{
    for (int i = 0; i < items.size(); ++i) {
        combo.comboBox.addItem(items[i], i + 1);
    }
    combo.comboBox.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(combo.comboBox);

    combo.label.setText(labelText, juce::dontSendNotification);
    combo.label.setFont(juce::Font(10.0f, juce::Font::bold));
    combo.label.setJustificationType(juce::Justification::centred);
    combo.label.setColour(juce::Label::textColourId, juce::Colour(0xffb8bac0));
    addAndMakeVisible(combo.label);

    combo.attachment = std::make_unique<ComboBoxAttachment>(
        processor_.getAPVTS(), paramId, combo.comboBox);
}

void WDFGuitarRigAudioProcessorEditor::setupKnob(KnobControl& knob,
                                                const juce::String& paramId,
                                                const juce::String& labelText,
                                                const juce::String& suffix)
{
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 55, 18);
    knob.slider.setTextValueSuffix(suffix);
    knob.slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff4a505b)); // Bezel
    knob.slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xffd4af37)); // Cap
    knob.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffd48b28)); // Arc
    knob.slider.setColour(juce::Slider::trackColourId, juce::Colour(0xfff5c063)); // Pointer
    addAndMakeVisible(knob.slider);

    knob.label.setText(labelText, juce::dontSendNotification);
    knob.label.setFont(juce::Font(11.0f, juce::Font::bold));
    knob.label.setJustificationType(juce::Justification::centred);
    knob.label.setColour(juce::Label::textColourId, juce::Colour(0xffd4af37));
    addAndMakeVisible(knob.label);

    knob.attachment = std::make_unique<SliderAttachment>(
        processor_.getAPVTS(), paramId, knob.slider);
}

void WDFGuitarRigAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const float scale = w / 980.0f;

    // Background metal chassis
    g.fillAll(juce::Colour(0xff121316));

    // Top Header Banner with Brushed Faceplate Gradient
    const float headerH = 48.0f * scale;
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xff22252c), 0.0f, 0.0f,
        juce::Colour(0xff16171b), 0.0f, headerH, false));
    g.fillRect(0.0f, 0.0f, w, headerH);

    // Header Gold/Amber Trim Accent Line
    g.setColour(juce::Colour(0xffd4af37));
    g.fillRect(0.0f, headerH - 2.0f * scale, w, 2.0f * scale);

    // Vintage Jewel Pilot Lamp (Glowing Amber Glass Gem)
    const float jewelX = 22.0f * scale;
    const float jewelY = 14.0f * scale;
    const float jewelSize = 20.0f * scale;

    // Outer Glow
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0x66f5a623), jewelX + jewelSize * 0.5f, jewelY + jewelSize * 0.5f,
        juce::Colour(0x00f5a623), jewelX + jewelSize * 1.2f, jewelY + jewelSize * 1.2f, true));
    g.fillEllipse(jewelX - jewelSize * 0.3f, jewelY - jewelSize * 0.3f, jewelSize * 1.6f, jewelSize * 1.6f);

    // Bezel & Gem
    g.setColour(juce::Colour(0xff3a3d45));
    g.fillEllipse(jewelX - 2.0f * scale, jewelY - 2.0f * scale, jewelSize + 4.0f * scale, jewelSize + 4.0f * scale);

    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xfffff0a0), jewelX + jewelSize * 0.35f, jewelY + jewelSize * 0.35f,
        juce::Colour(0xffc4720e), jewelX + jewelSize * 0.75f, jewelY + jewelSize * 0.75f, false));
    g.fillEllipse(jewelX, jewelY, jewelSize, jewelSize);

    // Header Title & Version Label
    g.setColour(juce::Colour(0xffd4af37));
    g.setFont(juce::Font(std::clamp(18.0f * scale, 14.0f, 26.0f), juce::Font::bold));
    g.drawText("WDF GUITAR RIG", static_cast<int>(50.0f * scale), 0, static_cast<int>(350.0f * scale), static_cast<int>(headerH), juce::Justification::centredLeft);

    g.setFont(juce::Font(std::clamp(11.0f * scale, 9.0f, 15.0f), juce::Font::bold));
    g.setColour(juce::Colour(0xff8a8f99));
    g.drawText("v0.5.9 (Physical Spring Reverb) | Pure-Vector WDF", static_cast<int>(w - 390.0f * scale), 0, static_cast<int>(370.0f * scale), static_cast<int>(headerH), juce::Justification::centredRight);

    // Section Card Renderer Helper with Contextual Materials & Styling (Issue 22 & 28)
    auto drawSectionCard = [&](float x, float y, float cw, float ch,
                               const juce::String& title,
                               juce::Colour accent,
                               juce::Colour bgTop,
                               juce::Colour bgBottom,
                               juce::Colour pillTop,
                               juce::Colour pillBottom,
                               juce::Colour borderColour,
                               const juce::String& subtitle = "") {
        // Outer Card Shadow / Background Gradient
        g.setGradientFill(juce::ColourGradient(bgTop, x, y, bgBottom, x, y + ch, false));
        g.fillRoundedRectangle(x, y, cw, ch, 6.0f * scale);

        // Machined / Chassis Border
        g.setColour(borderColour);
        g.drawRoundedRectangle(x, y, cw, ch, 6.0f * scale, 1.3f * scale);

        // Header Tab Pill
        const float tabH = 24.0f * scale;
        g.setGradientFill(juce::ColourGradient(pillTop, x, y, pillBottom, x, y + tabH, false));
        g.fillRoundedRectangle(x + 1.0f, y + 1.0f, cw - 2.0f, tabH, 5.0f * scale);

        // Card Accent Tag
        g.setColour(accent);
        g.fillRoundedRectangle(x + 10.0f * scale, y + 6.0f * scale, 4.0f * scale, tabH - 12.0f * scale, 2.0f * scale);

        // Title
        g.setFont(juce::Font(std::clamp(11.0f * scale, 9.0f, 15.0f), juce::Font::bold));
        g.setColour(juce::Colour(0xffe2e6ed));
        g.drawText(title, static_cast<int>(x + 20.0f * scale), static_cast<int>(y), static_cast<int>(cw * 0.52f), static_cast<int>(tabH), juce::Justification::centredLeft);

        // Subtitle / Authentic Chassis Badge on right side
        if (subtitle.isNotEmpty()) {
            g.setFont(juce::Font(std::clamp(9.5f * scale, 7.5f, 12.5f), juce::Font::bold));
            g.setColour(accent.withAlpha(0.90f));
            g.drawText(subtitle, static_cast<int>(x + cw * 0.40f), static_cast<int>(y), static_cast<int>(cw * 0.60f - 16.0f * scale), static_cast<int>(tabH), juce::Justification::centredRight);
        }

        // Vintage Corner Screw Rivets
        auto drawRivet = [&](float rx, float ry) {
            g.setColour(juce::Colour(0xff333740));
            g.fillEllipse(rx - 3.0f * scale, ry - 3.0f * scale, 6.0f * scale, 6.0f * scale);
            g.setColour(juce::Colour(0xff151619));
            g.drawLine(rx - 2.0f * scale, ry, rx + 2.0f * scale, ry, 0.8f * scale);
        };
        drawRivet(x + 8.0f * scale, y + 8.0f * scale);
        drawRivet(x + cw - 8.0f * scale, y + 8.0f * scale);
        drawRivet(x + 8.0f * scale, y + ch - 8.0f * scale);
        drawRivet(x + cw - 8.0f * scale, y + ch - 8.0f * scale);
    };

    // 1. Top Routing Section Card
    const float topCardX = 14.0f * scale;
    const float topCardY = 56.0f * scale;
    const float topCardW = w - 28.0f * scale;
    const float topCardH = 76.0f * scale;
    drawSectionCard(topCardX, topCardY, topCardW, topCardH,
                    "CIRCUIT TOPOLOGY & MODULAR ROUTING",
                    juce::Colour(0xffd4af37),
                    juce::Colour(0xff181a1f), juce::Colour(0xff121316),
                    juce::Colour(0xff1f2229), juce::Colour(0xff16171b),
                    juce::Colour(0xff2c303a));

    // 2. Lower 2 Sections: Stompbox Pedal (left) + Unified Amplifier Chassis (right) (Issue 28)
    const float lowerCardY = 140.0f * scale;
    const float lowerCardH = h - lowerCardY - 14.0f * scale;

    const float cardPedalW = std::clamp((topCardW - 14.0f * scale) * 0.25f, 210.0f * scale, 310.0f * scale);
    const float cardAmpW = topCardW - cardPedalW - 14.0f * scale;

    const float cardPedalX = topCardX;
    const float cardAmpX = cardPedalX + cardPedalW + 14.0f * scale;

    drawSectionCard(cardPedalX, lowerCardY, cardPedalW, lowerCardH,
                    getPedalSectionTitle(),
                    getPedalSectionAccent(),
                    getPedalBgTop(), getPedalBgBottom(),
                    getPedalPillTop(), getPedalPillBottom(),
                    getPedalBorderColour(),
                    getPedalSectionSubtitle());

    drawSectionCard(cardAmpX, lowerCardY, cardAmpW, lowerCardH,
                    getAmpSectionTitle(),
                    getAmpChassisAccent(),
                    getAmpBgTop(), getAmpBgBottom(),
                    getAmpPillTop(), getAmpPillBottom(),
                    getAmpBorderColour(),
                    getAmpSectionSubtitle());

    // Authentic faceplate trim line below header tab pill for amplifier chassis
    const float tabH = 24.0f * scale;
    g.setColour(getAmpChassisAccent().withAlpha(0.40f));
    g.drawLine(cardAmpX + 6.0f * scale, lowerCardY + tabH, cardAmpX + cardAmpW - 6.0f * scale, lowerCardY + tabH, 1.2f * scale);

    // =========================================================================
    // Authentic Material Textures & Realistic Historical Finishes (Issue 32)
    // =========================================================================
    const auto currentPreset = getCurrentRigPreset();
    const auto currentPedal = getCurrentPedalType();

    // -------------------------------------------------------------------------
    // A. PEDAL CASING TEXTURES (Cast Aluminum, Hammertone, Stompbox Finish)
    // -------------------------------------------------------------------------
    if (currentPedal == dsp::circuits::PedalType::TS9) {
        // Ibanez TS9: Die-cast Zinc Stomp plate groove & subtle metallic stippling
        g.setColour(juce::Colour(0x22ffffff));
        for (float py = lowerCardY + tabH + 6.0f * scale; py < lowerCardY + lowerCardH - 12.0f * scale; py += 14.0f * scale) {
            g.drawHorizontalLine(static_cast<int>(py), cardPedalX + 8.0f * scale, cardPedalX + cardPedalW - 8.0f * scale);
        }
        // Foot tread rubber inset border
        g.setColour(juce::Colour(0x6618261c));
        g.drawRoundedRectangle(cardPedalX + 8.0f * scale, lowerCardY + lowerCardH - 85.0f * scale, cardPedalW - 16.0f * scale, 75.0f * scale, 4.0f * scale, 1.5f * scale);
    } else if (currentPedal == dsp::circuits::PedalType::SD1) {
        // Boss SD-1: Famous black rubber tread battery hatch at bottom
        g.setColour(juce::Colour(0xdd161719));
        g.fillRoundedRectangle(cardPedalX + 10.0f * scale, lowerCardY + lowerCardH - 80.0f * scale, cardPedalW - 20.0f * scale, 70.0f * scale, 4.0f * scale);
        // Boss tread grip ribs
        g.setColour(juce::Colour(0x4433363f));
        for (float ry = lowerCardY + lowerCardH - 74.0f * scale; ry < lowerCardY + lowerCardH - 18.0f * scale; ry += 8.0f * scale) {
            g.fillRoundedRectangle(cardPedalX + 16.0f * scale, ry, cardPedalW - 32.0f * scale, 4.0f * scale, 2.0f * scale);
        }
        // Boss thumb screw indicator
        g.setColour(juce::Colour(0xff222428));
        g.fillEllipse(cardPedalX + cardPedalW * 0.5f - 4.0f * scale, lowerCardY + lowerCardH - 8.0f * scale, 8.0f * scale, 8.0f * scale);
    } else if (currentPedal == dsp::circuits::PedalType::Bluesbreaker) {
        // Bluesbreaker '91: Black powder-coated sheet metal with classic gold Marshall pinstripes
        g.setColour(juce::Colour(0x77d4af37));
        g.drawRoundedRectangle(cardPedalX + 6.0f * scale, lowerCardY + tabH + 4.0f * scale, cardPedalW - 12.0f * scale, lowerCardH - tabH - 10.0f * scale, 3.0f * scale, 1.0f * scale);
    } else if (currentPedal == dsp::circuits::PedalType::FuzzFace || currentPedal == dsp::circuits::PedalType::TrebleBooster) {
        // Dallas-Arbiter / Dallas Rangemaster: Vintage hammered enamel / speckled industrial casting
        g.setColour(juce::Colour(0x18ffffff));
        for (float hx = cardPedalX + 12.0f * scale; hx < cardPedalX + cardPedalW - 12.0f * scale; hx += 16.0f * scale) {
            for (float hy = lowerCardY + tabH + 8.0f * scale; hy < lowerCardY + lowerCardH - 12.0f * scale; hy += 16.0f * scale) {
                g.fillEllipse(hx, hy, 2.0f * scale, 2.0f * scale);
            }
        }
    }

    // -------------------------------------------------------------------------
    // B. AMPLIFIER CHASSIS MATERIALS & TEXTURES
    // -------------------------------------------------------------------------
    const float ampBodyX = cardAmpX + 2.0f * scale;
    const float ampBodyY = lowerCardY + tabH + 1.0f * scale;
    const float ampBodyW = cardAmpW - 4.0f * scale;
    const float ampBodyH = lowerCardH - tabH - 3.0f * scale;

    if (currentPreset == dsp::circuits::RigPreset::Tweed59) {
        // 1. '59 Tweed: Amber Lacquered Tweed Woven Cloth (Cross-hatch twill weave texture)
        g.saveState();
        g.reduceClipRegion(static_cast<int>(ampBodyX), static_cast<int>(ampBodyY), static_cast<int>(ampBodyW), static_cast<int>(ampBodyH));
        // Tweed Twill Diagonal Weave Pattern
        g.setColour(juce::Colour(0x1a332008));
        const float weaveStep = 10.0f * scale;
        for (float diag = -ampBodyH; diag < ampBodyW + ampBodyH; diag += weaveStep) {
            g.drawLine(ampBodyX + diag, ampBodyY, ampBodyX + diag + ampBodyH, ampBodyY + ampBodyH, 1.2f * scale);
        }
        g.setColour(juce::Colour(0x12ffffff));
        for (float diag = -ampBodyH; diag < ampBodyW + ampBodyH; diag += weaveStep) {
            g.drawLine(ampBodyX + diag + ampBodyH, ampBodyY, ampBodyX + diag, ampBodyY + ampBodyH, 0.8f * scale);
        }
        g.restoreState();

        // Mirrored Chrome Mirror Faceplate across upper potentiometer section
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0x99ffffff), cardAmpX, ampBodyY,
            juce::Colour(0x11ffffff), cardAmpX, ampBodyY + 42.0f * scale, false));
        g.fillRect(ampBodyX, ampBodyY, ampBodyW, 40.0f * scale);
        g.setColour(juce::Colour(0xaa9a7830));
        g.drawHorizontalLine(static_cast<int>(ampBodyY + 41.0f * scale), ampBodyX, ampBodyX + ampBodyW);
    } else if (currentPreset == dsp::circuits::RigPreset::Blackface65) {
        // 2. '65 Blackface: Fender Rough Levant Tolex grain & Brushed Aluminum bottom trim
        g.saveState();
        g.reduceClipRegion(static_cast<int>(ampBodyX), static_cast<int>(ampBodyY), static_cast<int>(ampBodyW), static_cast<int>(ampBodyH));
        g.setColour(juce::Colour(0x0fffffff));
        for (float ty = ampBodyY; ty < ampBodyY + ampBodyH; ty += 5.0f * scale) {
            g.drawHorizontalLine(static_cast<int>(ty), ampBodyX, ampBodyX + ampBodyW);
        }
        g.restoreState();

        // Brushed Silver bottom chassis molding strip
        const float moldingH = 8.0f * scale;
        const float moldingY = lowerCardY + lowerCardH - moldingH - 4.0f * scale;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xffccd5e2), cardAmpX, moldingY,
            juce::Colour(0xff758092), cardAmpX, moldingY + moldingH, false));
        g.fillRoundedRectangle(cardAmpX + 6.0f * scale, moldingY, cardAmpW - 12.0f * scale, moldingH, 2.0f * scale);
        g.setColour(juce::Colour(0xff3f4754));
        g.drawRoundedRectangle(cardAmpX + 6.0f * scale, moldingY, cardAmpW - 12.0f * scale, moldingH, 2.0f * scale, 1.0f * scale);
    } else if (currentPreset == dsp::circuits::RigPreset::Bluesbreaker62 || currentPreset == dsp::circuits::RigPreset::JCM800HighGain) {
        // 3. Marshall: Gold Plexiglas ('62) / Anodized Brushed Brass ('81) with Elephant Grain Frame
        g.saveState();
        g.reduceClipRegion(static_cast<int>(ampBodyX), static_cast<int>(ampBodyY), static_cast<int>(ampBodyW), static_cast<int>(ampBodyH));
        // Brushed metallic vertical grain lines
        g.setColour(juce::Colour(0x14ffffff));
        for (float bx = ampBodyX; bx < ampBodyX + ampBodyW; bx += 4.0f * scale) {
            g.drawVerticalLine(static_cast<int>(bx), ampBodyY, ampBodyY + ampBodyH);
        }
        // Specular gold highlight sheen
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0x44fff3b8), cardAmpX, ampBodyY,
            juce::Colour(0x00d4af37), cardAmpX, ampBodyY + 32.0f * scale, false));
        g.fillRect(ampBodyX, ampBodyY, ampBodyW, 32.0f * scale);
        g.restoreState();

        // Marshall Gold Edge Trim Pinstripes
        g.setColour(juce::Colour(0x88e0ba55));
        g.drawHorizontalLine(static_cast<int>(ampBodyY + 2.0f * scale), ampBodyX + 8.0f * scale, ampBodyX + ampBodyW - 8.0f * scale);
        g.drawHorizontalLine(static_cast<int>(lowerCardY + lowerCardH - 8.0f * scale), ampBodyX + 8.0f * scale, ampBodyX + ampBodyW - 8.0f * scale);
    } else if (currentPreset == dsp::circuits::RigPreset::AC30Chime) {
        // 4. '63 AC30: Iconic Burgundy / Deep Oxblood Diamond pattern & Double Gold Piping
        g.saveState();
        g.reduceClipRegion(static_cast<int>(ampBodyX), static_cast<int>(ampBodyY), static_cast<int>(ampBodyW), static_cast<int>(ampBodyH));
        // Vox Diamond Grille / Embossed Cloth Rhombus Pattern
        g.setColour(juce::Colour(0x18cfb53b));
        const float diamondStep = 18.0f * scale;
        for (float dx = -ampBodyH; dx < ampBodyW + ampBodyH; dx += diamondStep) {
            g.drawLine(ampBodyX + dx, ampBodyY, ampBodyX + dx + ampBodyH * 0.5f, ampBodyY + ampBodyH, 1.0f * scale);
            g.drawLine(ampBodyX + dx + ampBodyH * 0.5f, ampBodyY, ampBodyX + dx, ampBodyY + ampBodyH, 1.0f * scale);
        }
        g.restoreState();

        // Double Gold Piping
        g.setColour(juce::Colour(0xddcfb53b));
        g.drawHorizontalLine(static_cast<int>(ampBodyY + 4.0f * scale), ampBodyX + 10.0f * scale, ampBodyX + ampBodyW - 10.0f * scale);
        g.drawHorizontalLine(static_cast<int>(ampBodyY + 7.0f * scale), ampBodyX + 10.0f * scale, ampBodyX + ampBodyW - 10.0f * scale);
        g.drawHorizontalLine(static_cast<int>(lowerCardY + lowerCardH - 8.0f * scale), ampBodyX + 10.0f * scale, ampBodyX + ampBodyW - 10.0f * scale);
        g.drawHorizontalLine(static_cast<int>(lowerCardY + lowerCardH - 11.0f * scale), ampBodyX + 10.0f * scale, ampBodyX + ampBodyW - 10.0f * scale);
    }
}

void WDFGuitarRigAudioProcessorEditor::resized()
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const float scale = w / 980.0f;

    // 1. Section Top: Rig Preset & Topology Routing
    const float topCardX = 14.0f * scale;
    const float topCardY = 56.0f * scale;
    const float topCardW = w - 28.0f * scale;
    const float elemY = topCardY + 28.0f * scale;
    const float elemH = 26.0f * scale;
    const float labelY = topCardY + 12.0f * scale;
    const float labelH = 14.0f * scale;

    const float boxW = (topCardW - 320.0f * scale) / 5.0f;

    rigPresetBox_.label.setBounds(static_cast<int>(topCardX + 15.0f * scale), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    rigPresetBox_.comboBox.setBounds(static_cast<int>(topCardX + 15.0f * scale), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    pedalTypeBox_.label.setBounds(static_cast<int>(topCardX + 20.0f * scale + boxW), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    pedalTypeBox_.comboBox.setBounds(static_cast<int>(topCardX + 20.0f * scale + boxW), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    preampTypeBox_.label.setBounds(static_cast<int>(topCardX + 25.0f * scale + boxW * 2.0f), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    preampTypeBox_.comboBox.setBounds(static_cast<int>(topCardX + 25.0f * scale + boxW * 2.0f), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    powerampTypeBox_.label.setBounds(static_cast<int>(topCardX + 30.0f * scale + boxW * 3.0f), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    powerampTypeBox_.comboBox.setBounds(static_cast<int>(topCardX + 30.0f * scale + boxW * 3.0f), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    cabTypeBox_.label.setBounds(static_cast<int>(topCardX + 35.0f * scale + boxW * 4.0f), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    cabTypeBox_.comboBox.setBounds(static_cast<int>(topCardX + 35.0f * scale + boxW * 4.0f), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    // Toggle Switches (Generous width to prevent any text clipping)
    cabBypassButton_.setBounds(static_cast<int>(topCardX + topCardW - 275.0f * scale), static_cast<int>(elemY), static_cast<int>(115.0f * scale), static_cast<int>(elemH));
    oversamplingButton_.setBounds(static_cast<int>(topCardX + topCardW - 155.0f * scale), static_cast<int>(elemY), static_cast<int>(150.0f * scale), static_cast<int>(elemH));

    // 2. Lower 2 Sections: Stompbox Pedal (left) + Unified Amplifier Chassis (right) (Issue 28)
    const float lowerCardY = 140.0f * scale;
    const float lowerCardH = h - lowerCardY - 14.0f * scale;

    const float cardPedalW = std::clamp((topCardW - 14.0f * scale) * 0.25f, 210.0f * scale, 310.0f * scale);
    const float cardPedalX = topCardX;

    const float knobAreaY = lowerCardY + 28.0f * scale;
    const float knobAreaH = lowerCardH - 35.0f * scale;
    const float knobLabelH = 18.0f * scale;
    const float knobSliderH = knobAreaH - knobLabelH - 6.0f * scale;

    // Section 1: Stompbox Pedal (Drive, Tone, Level Knobs + Heavy-Duty Footswitch & Jewel LED)
    const float pedalSwitchH = std::min(80.0f * scale, knobAreaH * 0.38f);
    const float pedalKnobAreaH = knobAreaH - pedalSwitchH - 8.0f * scale;
    const float pedalKnobSliderH = pedalKnobAreaH - knobLabelH - 4.0f * scale;

    auto layoutPedalKnob = [&](KnobControl& knob, float kx, float kw) {
        knob.label.setBounds(static_cast<int>(kx), static_cast<int>(knobAreaY), static_cast<int>(kw), static_cast<int>(knobLabelH));
        knob.slider.setBounds(static_cast<int>(kx), static_cast<int>(knobAreaY + knobLabelH), static_cast<int>(kw), static_cast<int>(pedalKnobSliderH));
    };

    const auto pedalType = getCurrentPedalType();
    const bool isTwoKnob = (pedalType == dsp::circuits::PedalType::FuzzFace ||
                            pedalType == dsp::circuits::PedalType::TrebleBooster);

    if (isTwoKnob) {
        // Centered 2-knob layout: Drive (Left) and Level (Right)
        const float k2KnobW = (cardPedalW - 28.0f * scale) / 2.0f;
        layoutPedalKnob(pedalDriveKnob_, cardPedalX + 10.0f * scale, k2KnobW);
        layoutPedalKnob(pedalLevelKnob_, cardPedalX + 18.0f * scale + k2KnobW, k2KnobW);
        pedalToneKnob_.slider.setBounds(0, 0, 0, 0);
        pedalToneKnob_.label.setBounds(0, 0, 0, 0);
    } else {
        // 3-knob layout: Drive, Tone, Level
        const float k1W = (cardPedalW - 20.0f * scale) / 3.0f;
        layoutPedalKnob(pedalDriveKnob_, cardPedalX + 10.0f * scale, k1W);
        layoutPedalKnob(pedalToneKnob_, cardPedalX + 10.0f * scale + k1W, k1W);
        layoutPedalKnob(pedalLevelKnob_, cardPedalX + 10.0f * scale + k1W * 2.0f, k1W);
    }

    const float pedalSwitchY = knobAreaY + pedalKnobAreaH + 6.0f * scale;
    pedalBypassButton_.setBounds(static_cast<int>(cardPedalX + 12.0f * scale),
                                static_cast<int>(pedalSwitchY),
                                static_cast<int>(cardPedalW - 24.0f * scale),
                                static_cast<int>(pedalSwitchH));

    // Section 2: Unified Amplifier Chassis (Dynamic contextual controls per amp model)
    const float cardAmpW = topCardW - cardPedalW - 14.0f * scale;
    const float cardAmpX = cardPedalX + cardPedalW + 14.0f * scale;

    const auto preamp = getCurrentPreampType();
    const auto rigPreset = getCurrentRigPreset();

    // Determine if this amp model has an onboard spring reverb
    const bool hasReverb = (preamp == dsp::circuits::PreampType::BlackfaceAB763) ||
                           (rigPreset == dsp::circuits::RigPreset::Blackface65);

    // Helper to completely disable and hide a knob
    auto hideKnob = [](KnobControl& knob) {
        knob.slider.setVisible(false);
        knob.slider.setEnabled(false);
        knob.label.setVisible(false);
        knob.slider.setBounds(0, 0, 0, 0);
        knob.label.setBounds(0, 0, 0, 0);
    };

    // Helper to activate and position a knob
    auto showAndLayoutKnob = [&](KnobControl& knob, float kx, float kw) {
        knob.slider.setVisible(true);
        knob.slider.setEnabled(true);
        knob.label.setVisible(true);
        knob.label.setBounds(static_cast<int>(kx), static_cast<int>(knobAreaY), static_cast<int>(kw), static_cast<int>(knobLabelH));
        knob.slider.setBounds(static_cast<int>(kx), static_cast<int>(knobAreaY + knobLabelH), static_cast<int>(kw), static_cast<int>(knobSliderH));
    };

    // Always hide Sag from the main vintage faceplate (kept in DSP)
    hideKnob(sagKnob_);

    if (hasReverb) {
        // --- 7-Slot Layout: Blackface '65 Deluxe Reverb ---
        // Slots: [GAIN (Volume)] [TREBLE] [BASS] [REVERB TANK BOX] [DWELL] [REVERB (Mix)] [MASTER]
        hideKnob(middleKnob_);
        hideKnob(presenceKnob_);

        const float colSpacing = 8.0f * scale;
        const float totalColWidth = cardAmpW - 24.0f * scale;
        const float colW = (totalColWidth - 6.0f * colSpacing) / 7.0f;
        const float startX = cardAmpX + 12.0f * scale;

        showAndLayoutKnob(gainKnob_, startX, colW);
        showAndLayoutKnob(trebleKnob_, startX + (colW + colSpacing), colW);
        showAndLayoutKnob(bassKnob_, startX + (colW + colSpacing) * 2.0f, colW);

        // Reverb Tank Box (Slot 4)
        const float rBoxX = startX + (colW + colSpacing) * 3.0f;
        reverbTypeBox_.comboBox.setVisible(true);
        reverbTypeBox_.comboBox.setEnabled(true);
        reverbTypeBox_.label.setVisible(true);
        reverbTypeBox_.label.setText("TANK", juce::dontSendNotification);
        reverbTypeBox_.label.setBounds(static_cast<int>(rBoxX), static_cast<int>(knobAreaY), static_cast<int>(colW), static_cast<int>(knobLabelH));
        reverbTypeBox_.comboBox.setBounds(static_cast<int>(rBoxX), static_cast<int>(knobAreaY + knobLabelH + 4.0f * scale), static_cast<int>(colW), static_cast<int>(26.0f * scale));

        showAndLayoutKnob(reverbDwellKnob_, startX + (colW + colSpacing) * 4.0f, colW);
        showAndLayoutKnob(reverbMixKnob_, startX + (colW + colSpacing) * 5.0f, colW);
        showAndLayoutKnob(masterKnob_, startX + (colW + colSpacing) * 6.0f, colW);
    } else {
        // Amps without onboard spring reverb: hide reverb controls
        reverbTypeBox_.comboBox.setVisible(false);
        reverbTypeBox_.comboBox.setEnabled(false);
        reverbTypeBox_.label.setVisible(false);
        reverbTypeBox_.comboBox.setBounds(0, 0, 0, 0);
        reverbTypeBox_.label.setBounds(0, 0, 0, 0);
        hideKnob(reverbDwellKnob_);
        hideKnob(reverbMixKnob_);

        if (preamp == dsp::circuits::PreampType::AC30TopBoost) {
            // --- 5-Slot Layout: AC30 Top Boost ---
            // Slots: [TOP BOOST (Gain)] [BASS] [TREBLE] [CUT (Tone Cut)] [MASTER]
            hideKnob(presenceKnob_);

            const float colSpacing = 12.0f * scale;
            const float totalColWidth = cardAmpW - 32.0f * scale;
            const float colW = (totalColWidth - 4.0f * colSpacing) / 5.0f;
            const float startX = cardAmpX + 16.0f * scale;

            showAndLayoutKnob(gainKnob_, startX, colW);
            showAndLayoutKnob(bassKnob_, startX + (colW + colSpacing), colW);
            showAndLayoutKnob(trebleKnob_, startX + (colW + colSpacing) * 2.0f, colW);
            showAndLayoutKnob(middleKnob_, startX + (colW + colSpacing) * 3.0f, colW);
            showAndLayoutKnob(masterKnob_, startX + (colW + colSpacing) * 4.0f, colW);
        } else {
            // --- 6-Slot Layout: Tweed '59, JTM45 '62, JCM800 '81, Modular Custom ---
            // Slots: [GAIN / PRE-AMP] [BASS] [MIDDLE] [TREBLE] [PRESENCE] [MASTER]
            const float colSpacing = 10.0f * scale;
            const float totalColWidth = cardAmpW - 28.0f * scale;
            const float colW = (totalColWidth - 5.0f * colSpacing) / 6.0f;
            const float startX = cardAmpX + 14.0f * scale;

            showAndLayoutKnob(gainKnob_, startX, colW);
            showAndLayoutKnob(bassKnob_, startX + (colW + colSpacing), colW);
            showAndLayoutKnob(middleKnob_, startX + (colW + colSpacing) * 2.0f, colW);
            showAndLayoutKnob(trebleKnob_, startX + (colW + colSpacing) * 3.0f, colW);
            showAndLayoutKnob(presenceKnob_, startX + (colW + colSpacing) * 4.0f, colW);
            showAndLayoutKnob(masterKnob_, startX + (colW + colSpacing) * 5.0f, colW);
        }
    }
}

// =============================================================================
// Contextual Potentiometers, Authentic Colors & Dynamic Labels (Issue 22)
// =============================================================================

dsp::circuits::PedalType WDFGuitarRigAudioProcessorEditor::getCurrentPedalType() const noexcept {
    const int idx = pedalTypeBox_.comboBox.getSelectedItemIndex();
    if (idx >= 0 && idx <= 5) {
        return static_cast<dsp::circuits::PedalType>(idx);
    }
    return dsp::circuits::PedalType::None;
}

dsp::circuits::PreampType WDFGuitarRigAudioProcessorEditor::getCurrentPreampType() const noexcept {
    const int idx = preampTypeBox_.comboBox.getSelectedItemIndex();
    switch (idx) {
        case 0: return dsp::circuits::PreampType::BlackfaceAB763;
        case 1: return dsp::circuits::PreampType::Tweed5F6A;
        case 2: return dsp::circuits::PreampType::JTM45;
        case 3: return dsp::circuits::PreampType::AC30TopBoost;
        case 4: return dsp::circuits::PreampType::JCM800_2203;
        default: return dsp::circuits::PreampType::BlackfaceAB763;
    }
}

dsp::circuits::PowerampType WDFGuitarRigAudioProcessorEditor::getCurrentPowerampType() const noexcept {
    const int idx = powerampTypeBox_.comboBox.getSelectedItemIndex();
    switch (idx) {
        case 0: return dsp::circuits::PowerampType::_6V6_22W;
        case 1: return dsp::circuits::PowerampType::_6L6_45W;
        case 2: return dsp::circuits::PowerampType::KT66_30W;
        case 3: return dsp::circuits::PowerampType::EL84_30W_ClassA;
        case 4: return dsp::circuits::PowerampType::EL34_50W;
        default: return dsp::circuits::PowerampType::_6V6_22W;
    }
}

void WDFGuitarRigAudioProcessorEditor::updateContextualUI() {
    // 1. Contextual Potentiometer Labels
    pedalDriveKnob_.label.setText(getDriveKnobLabel(), juce::dontSendNotification);
    pedalToneKnob_.label.setText(getToneKnobLabel(), juce::dontSendNotification);
    pedalLevelKnob_.label.setText(getLevelKnobLabel(), juce::dontSendNotification);

    gainKnob_.label.setText(getGainKnobLabel(), juce::dontSendNotification);
    bassKnob_.label.setText(getBassKnobLabel(), juce::dontSendNotification);
    middleKnob_.label.setText(getMiddleKnobLabel(), juce::dontSendNotification);
    trebleKnob_.label.setText(getTrebleKnobLabel(), juce::dontSendNotification);

    // 2. Contextual Dynamic Styling for Amp Faceplate Knobs, Value Boxes & Labels
    const auto ampLabelCol = getAmpLabelColour();
    const auto ampBoxBg = getAmpValueBoxBg();
    const auto ampBoxText = getAmpValueBoxText();
    const auto ampBoxOutline = getAmpValueBoxOutline();
    const auto ampKnobBezel = getAmpKnobBezel();
    const auto ampKnobCap = getAmpKnobCap();
    const auto ampKnobPointer = getAmpKnobPointer();
    const auto ampKnobArc = getAmpKnobArc();

    const auto ampKnobStyle = getAmpKnobStyle();
    auto styleAmpKnob = [&](KnobControl& k) {
        k.label.setColour(juce::Label::textColourId, ampLabelCol);
        k.slider.setColour(juce::Slider::textBoxBackgroundColourId, ampBoxBg);
        k.slider.setColour(juce::Slider::textBoxTextColourId, ampBoxText);
        k.slider.setColour(juce::Slider::textBoxOutlineColourId, ampBoxOutline);
        k.slider.setColour(juce::Slider::rotarySliderOutlineColourId, ampKnobBezel);
        k.slider.setColour(juce::Slider::thumbColourId, ampKnobCap);
        k.slider.setColour(juce::Slider::trackColourId, ampKnobPointer);
        k.slider.setColour(juce::Slider::rotarySliderFillColourId, ampKnobArc);
        k.slider.getProperties().set("knob_style", static_cast<int>(ampKnobStyle));
    };

    styleAmpKnob(gainKnob_);
    styleAmpKnob(bassKnob_);
    styleAmpKnob(middleKnob_);
    styleAmpKnob(trebleKnob_);
    styleAmpKnob(presenceKnob_);
    styleAmpKnob(sagKnob_);
    styleAmpKnob(masterKnob_);
    styleAmpKnob(reverbDwellKnob_);
    styleAmpKnob(reverbMixKnob_);

    reverbTypeBox_.label.setColour(juce::Label::textColourId, ampLabelCol);

    // 3. Pedal Knobs Styling
    const auto pedalKnobStyle = getPedalKnobStyle();
    const auto pedalAccent = getPedalSectionAccent();
    auto stylePedalKnob = [&](KnobControl& k) {
        k.label.setColour(juce::Label::textColourId, pedalAccent);
        k.slider.setColour(juce::Slider::rotarySliderFillColourId, pedalAccent);
        k.slider.getProperties().set("knob_style", static_cast<int>(pedalKnobStyle));
    };
    stylePedalKnob(pedalDriveKnob_);
    stylePedalKnob(pedalToneKnob_);
    stylePedalKnob(pedalLevelKnob_);

    // 4. Hide / Dim middle knob for 2-knob pedals (Fuzz Face, Treble Booster)
    const auto pedalType = getCurrentPedalType();
    const bool isTwoKnobPedal = (pedalType == dsp::circuits::PedalType::FuzzFace ||
                                 pedalType == dsp::circuits::PedalType::TrebleBooster);

    if (isTwoKnobPedal) {
        pedalToneKnob_.slider.setEnabled(false);
        pedalToneKnob_.slider.setVisible(false);
        pedalToneKnob_.label.setVisible(false);
    } else {
        pedalToneKnob_.slider.setEnabled(true);
        pedalToneKnob_.slider.setVisible(true);
        pedalToneKnob_.label.setVisible(true);
    }

    resized();
    repaint();
}

juce::String WDFGuitarRigAudioProcessorEditor::getDriveKnobLabel() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return "GAIN";
        case dsp::circuits::PedalType::TS9: return "DRIVE";
        case dsp::circuits::PedalType::SD1: return "DRIVE";
        case dsp::circuits::PedalType::FuzzFace: return "FUZZ";
        case dsp::circuits::PedalType::TrebleBooster: return "BOOST";
        case dsp::circuits::PedalType::None:
        default: return "DRIVE";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getToneKnobLabel() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return "TONE";
        case dsp::circuits::PedalType::TS9: return "TONE";
        case dsp::circuits::PedalType::SD1: return "TONE";
        case dsp::circuits::PedalType::FuzzFace: return "-";
        case dsp::circuits::PedalType::TrebleBooster: return "-";
        case dsp::circuits::PedalType::None:
        default: return "TONE";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getLevelKnobLabel() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return "VOLUME";
        case dsp::circuits::PedalType::TS9: return "LEVEL";
        case dsp::circuits::PedalType::SD1: return "LEVEL";
        case dsp::circuits::PedalType::FuzzFace: return "VOLUME";
        case dsp::circuits::PedalType::TrebleBooster: return "LEVEL";
        case dsp::circuits::PedalType::None:
        default: return "LEVEL";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getGainKnobLabel() const {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::Tweed5F6A: return "VOLUME";
        case dsp::circuits::PreampType::BlackfaceAB763: return "VOLUME";
        case dsp::circuits::PreampType::JCM800_2203: return "PRE-AMP";
        case dsp::circuits::PreampType::AC30TopBoost: return "TOP BOOST";
        case dsp::circuits::PreampType::JTM45:
        default: return "GAIN";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getBassKnobLabel() const {
    return "BASS";
}

juce::String WDFGuitarRigAudioProcessorEditor::getMiddleKnobLabel() const {
    if (getCurrentPreampType() == dsp::circuits::PreampType::AC30TopBoost) {
        return "CUT";
    }
    return "MIDDLE";
}

juce::String WDFGuitarRigAudioProcessorEditor::getTrebleKnobLabel() const {
    return "TREBLE";
}

juce::String WDFGuitarRigAudioProcessorEditor::getPedalSectionTitle() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return "1. PEDAL: BLUESBREAKER '91";
        case dsp::circuits::PedalType::TS9: return "1. PEDAL: TS9 TUBE SCREAMER";
        case dsp::circuits::PedalType::SD1: return "1. PEDAL: SD-1 SUPER OVERDRIVE";
        case dsp::circuits::PedalType::FuzzFace: return "1. PEDAL: FUZZ FACE '66";
        case dsp::circuits::PedalType::TrebleBooster: return "1. PEDAL: RANGEMASTER '65";
        case dsp::circuits::PedalType::None:
        default: return "1. STOMPBOX PEDAL";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getPreampSectionTitle() const {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return "2. PREAMP: '65 BLACKFACE";
        case dsp::circuits::PreampType::Tweed5F6A: return "2. PREAMP: '59 TWEED BASSMAN";
        case dsp::circuits::PreampType::JTM45: return "2. PREAMP: '62 JTM45 PLEXI";
        case dsp::circuits::PreampType::AC30TopBoost: return "2. PREAMP: '63 TOP BOOST";
        case dsp::circuits::PreampType::JCM800_2203:
        default: return "2. PREAMP: '81 HIGH-GAIN 2203";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getPowerampSectionTitle() const {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return "4. POWERAMP: 6V6 (22W P-P)";
        case dsp::circuits::PowerampType::_6L6_45W: return "4. POWERAMP: 6L6 (45W P-P)";
        case dsp::circuits::PowerampType::KT66_30W: return "4. POWERAMP: KT66 (30W P-P)";
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return "4. POWERAMP: EL84 (CLASS-A)";
        case dsp::circuits::PowerampType::EL34_50W:
        default: return "4. POWERAMP: EL34 (50W P-P)";
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPedalSectionAccent() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return juce::Colour(0xffd4af37);
        case dsp::circuits::PedalType::TS9: return juce::Colour(0xff4a7c59);
        case dsp::circuits::PedalType::SD1: return juce::Colour(0xffe5a912);
        case dsp::circuits::PedalType::FuzzFace: return juce::Colour(0xff4a6984);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xffa8b0ba);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff60646c);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPreampSectionAccent() const {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xffccd2dc);
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xffc99b53);
        case dsp::circuits::PreampType::JTM45: return juce::Colour(0xffd4af37);
        case dsp::circuits::PreampType::AC30TopBoost: return juce::Colour(0xff8a2327);
        case dsp::circuits::PreampType::JCM800_2203:
        default: return juce::Colour(0xffe0ba55);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPowerampSectionAccent() const {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xffccd2dc);
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xffc99b53);
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xffd4af37);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff8a2327);
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xffe0ba55);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPedalBgTop() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return juce::Colour(0xff181614);
        case dsp::circuits::PedalType::TS9: return juce::Colour(0xff121f16);
        case dsp::circuits::PedalType::SD1: return juce::Colour(0xff221b0e);
        case dsp::circuits::PedalType::FuzzFace: return juce::Colour(0xff13181f);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff17191c);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff141619);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPedalBgBottom() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return juce::Colour(0xff100f0d);
        case dsp::circuits::PedalType::TS9: return juce::Colour(0xff0c140e);
        case dsp::circuits::PedalType::SD1: return juce::Colour(0xff141008);
        case dsp::circuits::PedalType::FuzzFace: return juce::Colour(0xff0d1014);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff101113);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff0e0f11);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPedalPillTop() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return juce::Colour(0xff262012);
        case dsp::circuits::PedalType::TS9: return juce::Colour(0xff1b2d20);
        case dsp::circuits::PedalType::SD1: return juce::Colour(0xff33260d);
        case dsp::circuits::PedalType::FuzzFace: return juce::Colour(0xff1b2632);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff282c32);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff1c1e22);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPedalPillBottom() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return juce::Colour(0xff16130a);
        case dsp::circuits::PedalType::TS9: return juce::Colour(0xff101c13);
        case dsp::circuits::PedalType::SD1: return juce::Colour(0xff1c1406);
        case dsp::circuits::PedalType::FuzzFace: return juce::Colour(0xff101720);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff181a1e);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff141518);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPedalBorderColour() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return juce::Colour(0xff504222);
        case dsp::circuits::PedalType::TS9: return juce::Colour(0xff2a4835);
        case dsp::circuits::PedalType::SD1: return juce::Colour(0xff58441a);
        case dsp::circuits::PedalType::FuzzFace: return juce::Colour(0xff2b3d4a);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff40454d);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff2a2d33);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPreampBgTop() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff14171d);
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff1b1612);
        case dsp::circuits::PreampType::JTM45: return juce::Colour(0xff181612);
        case dsp::circuits::PreampType::AC30TopBoost: return juce::Colour(0xff171012);
        case dsp::circuits::PreampType::JCM800_2203:
        default: return juce::Colour(0xff181612);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPreampBgBottom() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff0e1014);
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff110d0a);
        case dsp::circuits::PreampType::JTM45: return juce::Colour(0xff100e0a);
        case dsp::circuits::PreampType::AC30TopBoost: return juce::Colour(0xff100a0b);
        case dsp::circuits::PreampType::JCM800_2203:
        default: return juce::Colour(0xff100e0a);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPreampPillTop() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff2c323c);
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff3c2c1a);
        case dsp::circuits::PreampType::JTM45: return juce::Colour(0xff332811);
        case dsp::circuits::PreampType::AC30TopBoost: return juce::Colour(0xff361214);
        case dsp::circuits::PreampType::JCM800_2203:
        default: return juce::Colour(0xff382e14);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPreampPillBottom() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff1d222a);
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff261b0f);
        case dsp::circuits::PreampType::JTM45: return juce::Colour(0xff1e1708);
        case dsp::circuits::PreampType::AC30TopBoost: return juce::Colour(0xff20090a);
        case dsp::circuits::PreampType::JCM800_2203:
        default: return juce::Colour(0xff201a08);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPreampBorderColour() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff3d4756);
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff523e25);
        case dsp::circuits::PreampType::JTM45: return juce::Colour(0xff4a3a19);
        case dsp::circuits::PreampType::AC30TopBoost: return juce::Colour(0xff481a1c);
        case dsp::circuits::PreampType::JCM800_2203:
        default: return juce::Colour(0xff4e3e1c);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPowerampBgTop() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff13161a);
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff1b1612);
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff181612);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff171012);
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff181612);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPowerampBgBottom() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff0d0f12);
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff110d0a);
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff100e0a);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff100a0b);
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff100e0a);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPowerampPillTop() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff262d36);
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff3c2c1a);
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff332811);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff361214);
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff382e14);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPowerampPillBottom() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff181d24);
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff261b0f);
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff1e1708);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff20090a);
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff201a08);
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getPowerampBorderColour() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff354150);
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff523e25);
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff4a3a19);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff481a1c);
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff4e3e1c);
    }
}

// =============================================================================
// Unified Amplifier Chassis & Authentic Skins (Issue 28)
// =============================================================================

dsp::circuits::RigPreset WDFGuitarRigAudioProcessorEditor::getCurrentRigPreset() const noexcept {
    const int idx = rigPresetBox_.comboBox.getSelectedItemIndex();
    if (idx >= 0 && idx <= 5) {
        return static_cast<dsp::circuits::RigPreset>(idx);
    }
    return dsp::circuits::RigPreset::Bluesbreaker62;
}

juce::String WDFGuitarRigAudioProcessorEditor::getPedalSectionSubtitle() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::Bluesbreaker: return "VINTAGE OVERDRIVE";
        case dsp::circuits::PedalType::TS9: return "TUBE OVERDRIVE";
        case dsp::circuits::PedalType::SD1: return "ASYMMETRIC DRIVE";
        case dsp::circuits::PedalType::FuzzFace: return "GERMANIUM FUZZ";
        case dsp::circuits::PedalType::TrebleBooster: return "GERMANIUM BOOST";
        case dsp::circuits::PedalType::None:
        default: return "BYPASSED";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getAmpSectionTitle() const {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return "2. AMPLIFIER: '65 BLACKFACE DELUXE REVERB";
            case dsp::circuits::RigPreset::Tweed59: return "2. AMPLIFIER: '59 TWEED BASSMAN";
            case dsp::circuits::RigPreset::Bluesbreaker62: return "2. AMPLIFIER: '62 BLUESBREAKER";
            case dsp::circuits::RigPreset::AC30Chime: return "2. AMPLIFIER: '63 AC30 TOP BOOST";
            case dsp::circuits::RigPreset::JCM800HighGain: return "2. AMPLIFIER: '81 JCM800 HIGH GAIN";
            default: break;
        }
    }

    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return "2. AMPLIFIER: '65 BLACKFACE";
        case dsp::circuits::PreampType::Tweed5F6A: return "2. AMPLIFIER: '59 TWEED BASSMAN";
        case dsp::circuits::PreampType::JTM45: return "2. AMPLIFIER: '62 JTM45 PLEXI";
        case dsp::circuits::PreampType::AC30TopBoost: return "2. AMPLIFIER: '63 TOP BOOST";
        case dsp::circuits::PreampType::JCM800_2203:
        default: return "2. AMPLIFIER: '81 HIGH-GAIN 2203";
    }
}

juce::String WDFGuitarRigAudioProcessorEditor::getAmpSectionSubtitle() const {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return "AB763 22W 6V6 + SPRING REVERB";
            case dsp::circuits::RigPreset::Tweed59: return "5F6-A 45W 6L6 TWEED";
            case dsp::circuits::RigPreset::Bluesbreaker62: return "SERIES II 30W KT66 PLEXI";
            case dsp::circuits::RigPreset::AC30Chime: return "30W CLASS-A EL84 CHIME";
            case dsp::circuits::RigPreset::JCM800HighGain: return "2203 50W EL34 HIGH GAIN";
            default: break;
        }
    }

    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return "CUSTOM MODULAR AB763";
        case dsp::circuits::PreampType::Tweed5F6A: return "CUSTOM MODULAR 5F6-A";
        case dsp::circuits::PreampType::JTM45: return "CUSTOM MODULAR JTM45";
        case dsp::circuits::PreampType::AC30TopBoost: return "CUSTOM MODULAR AC30";
        case dsp::circuits::PreampType::JCM800_2203:
        default: return "CUSTOM MODULAR 2203";
    }
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpChassisAccent() const {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffdbe2ec); // Polished Chrome/Silver
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffc99b53);     // Vintage Lacquered Tweed Amber
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xffd4af37); // Marshall Champagne Gold Plexi
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff9a262a);      // Vox Deep Oxblood Maroon
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xffe0ba55); // Marshall Anodized Gold Aluminum
            default: break;
        }
    }
    return getPreampSectionAccent();
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpBgTop() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff14161a); // Fender deep-black matte
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffdcdfe5);     // Mirrored Chrome panel top highlight
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xffc5a04e); // Marshall brushed champagne-gold plexi
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff481318);      // Vox deep rich burgundy/maroon
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xffb89642); // Marshall brushed brass/gold anodized
            default: break;
        }
    }
    return getPreampBgTop();
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpBgBottom() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff090b0d); // Jet-black shadow
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff989da8);     // Mirrored Chrome metallic reflection bottom
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xff8c6e28); // Warm plexi amber shadow
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff2a080c);      // Dark oxblood shadow
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xff7a6020); // Anodized bronze shadow
            default: break;
        }
    }
    return getPreampBgBottom();
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpPillTop() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff252932);
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffb58b44);     // Tweed lacquer header
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xff443415);
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff330c0f);
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xff3d3114);
            default: break;
        }
    }
    return getPreampPillTop();
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpPillBottom() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff161920);
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff755420);     // Dark tweed lacquer
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xff2a1f0a);
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff1e0608);
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xff221b08);
            default: break;
        }
    }
    return getPreampPillBottom();
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpBorderColour() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff6a7588); // Bright silver border
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffd4aa55);     // Golden tweed outer edge
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xffd4af37); // Gold plexi frame
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xffcfb53b);      // Vintage gold piping
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xffd4a737); // Gold extruded aluminum frame
            default: break;
        }
    }
    return getPreampBorderColour();
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpLabelColour() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xfff0f4fa); // High-contrast bright white
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff121316);     // Classic black lettering on chrome
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xff15120c); // Marshall black serif on gold
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xfff5e6b8);      // Vintage cream/gold on maroon
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xff161308); // Black block font on brass
            default: break;
        }
    }
    return juce::Colour(0xffd4af37);
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpValueBoxBg() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff0d0f12);
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xfff0f2f6);     // Bright white-silver readout box
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xff2d230e);
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff20070a);
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xff261f0a);
            default: break;
        }
    }
    return juce::Colour(0xff101114);
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpValueBoxText() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffe8edf5);
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff101114);     // Dark text in bright box
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xfff5d888);
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xfff0ddb0);
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xfff8df90);
            default: break;
        }
    }
    return juce::Colour(0xffe6e8eb);
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpValueBoxOutline() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff363d4a);
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff787e8c);
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xff755a20);
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff6e1e24);
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xff7a6020);
            default: break;
        }
    }
    return juce::Colour(0x33454a54);
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpKnobBezel() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff606875); // Silver fluted skirt bezel
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff25272c);     // Bakelite black collar
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xffc5a04e); // Marshall brass ring
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff45484f);      // Vox vintage dark ribbed bezel
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xffb89642); // Marshall ribbed gold collar
            default: break;
        }
    }
    return juce::Colour(0xff4a505b);
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpKnobCap() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffd5dce6); // Fender Silver spun aluminum center cap
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff151619);     // Vintage black bakelite pointer
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xffd4af37); // Marshall spun gold plexi cap
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xff222428);      // Vox ribbed black pointer
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xffd4af37); // Marshall anodized gold cap
            default: break;
        }
    }
    return juce::Colour(0xffd4af37);
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpKnobPointer() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffffffff); // Crisp white indicator line
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffffffff);     // White pointer tick on black
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xffffffff); // White tick on gold
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xfff5e6b8);      // Cream pointer line
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xffffffff); // White tick
            default: break;
        }
    }
    return juce::Colour(0xfff5c063);
}

juce::Colour WDFGuitarRigAudioProcessorEditor::getAmpKnobArc() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffa5b4cc); // Silver arc
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffc99b53);     // Amber arc
            case dsp::circuits::RigPreset::Bluesbreaker62: return juce::Colour(0xffd4af37); // Gold arc
            case dsp::circuits::RigPreset::AC30Chime: return juce::Colour(0xffcfb53b);      // Vox gold arc
            case dsp::circuits::RigPreset::JCM800HighGain: return juce::Colour(0xffe0ba55); // Gold arc
            default: break;
        }
    }
    return juce::Colour(0xffd48b28);
}

KnobStyle WDFGuitarRigAudioProcessorEditor::getAmpKnobStyle() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return KnobStyle::FenderSilver;
            case dsp::circuits::RigPreset::Tweed59: return KnobStyle::TweedBakelite;
            case dsp::circuits::RigPreset::Bluesbreaker62: return KnobStyle::ClassicGold;
            case dsp::circuits::RigPreset::AC30Chime: return KnobStyle::VoxPointer;
            case dsp::circuits::RigPreset::JCM800HighGain: return KnobStyle::ClassicGold;
            default: break;
        }
    }

    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return KnobStyle::FenderSilver;
        case dsp::circuits::PreampType::Tweed5F6A: return KnobStyle::TweedBakelite;
        case dsp::circuits::PreampType::JTM45: return KnobStyle::ClassicGold;
        case dsp::circuits::PreampType::AC30TopBoost: return KnobStyle::VoxPointer;
        case dsp::circuits::PreampType::JCM800_2203:
        default: return KnobStyle::ClassicGold;
    }
}

KnobStyle WDFGuitarRigAudioProcessorEditor::getPedalKnobStyle() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::TS9: return KnobStyle::PedalTS9;
        case dsp::circuits::PedalType::SD1: return KnobStyle::PedalSD1;
        case dsp::circuits::PedalType::Bluesbreaker: return KnobStyle::PedalBluesbreaker;
        case dsp::circuits::PedalType::FuzzFace: return KnobStyle::PedalFuzzFace;
        case dsp::circuits::PedalType::TrebleBooster: return KnobStyle::PedalTrebleBooster;
        case dsp::circuits::PedalType::None:
        default: return KnobStyle::Standard;
    }
}

