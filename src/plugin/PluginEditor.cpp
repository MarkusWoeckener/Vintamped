#include "PluginEditor.h"

#include "ReleaseInfo.h"
#include "BuildInfo.h"
#include "AmpModels.h"

namespace {

/// Pedals with at most two original knobs (drive-like and level-like); the tone slot stays hidden.
[[nodiscard]] bool isTwoKnobPedal(dsp::circuits::PedalType p) noexcept {
    return p == dsp::circuits::PedalType::RoundFuzzGe || p == dsp::circuits::PedalType::TrebleBooster ||
           p == dsp::circuits::PedalType::PlusDist || p == dsp::circuits::PedalType::BritFuzzMk2 ||
           p == dsp::circuits::PedalType::OrangePhase || p == dsp::circuits::PedalType::BlueChorus ||
           p == dsp::circuits::PedalType::RedComp;
}
// Product name on the amp nameplate (product name decided in #73).
constexpr const char* kProductPlateText = "VINTAMPED";
}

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

    // -------------------------------------------------------------------------
    // STYLE 1: Silver Skirted "Witch Hat" Knob (Blackface '65)
    // -------------------------------------------------------------------------
    if (style == KnobStyle::SilverSkirt) {
        // 0. 3D Drop Shadow onto faceplate
        const float shadowR = radius * 0.94f;
        g.setColour(juce::Colour(0x60000000));
        g.fillEllipse(centreX - shadowR + 1.5f, centreY - shadowR + 2.5f, shadowR * 2.0f, shadowR * 2.0f);

        // 1. Wide Skirt Flange (Base plate)
        const float skirtR = radius * 0.94f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff2d3036), centreX, centreY - skirtR,
            juce::Colour(0xff121316), centreX, centreY + skirtR, false));
        g.fillEllipse(centreX - skirtR, centreY - skirtR, skirtR * 2.0f, skirtR * 2.0f);

        // Chamfered silver outer skirt ring
        g.setColour(juce::Colour(0xff8a93a2));
        g.drawEllipse(centreX - skirtR, centreY - skirtR, skirtR * 2.0f, skirtR * 2.0f, 1.2f);

        // Active sweep arc around skirt
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, skirtR * 0.95f, skirtR * 0.95f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol.withAlpha(0.75f));
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Witch-Hat skirt: Numbers 1 through 10 and radial ticks on the flared skirt!
        const int numTicks = 9; // 10 points: 1 to 10
        g.setFont(juce::Font(std::clamp(radius * 0.24f, 10.0f, 14.0f), juce::Font::bold));
        for (int i = 0; i <= numTicks; ++i) {
            const float tProp = static_cast<float>(i) / static_cast<float>(numTicks);
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float tSin = std::sin(tickA);
            const float tCos = -std::cos(tickA);

            // Tick on outer rim of skirt
            const float tickInner = skirtR * 0.88f;
            const float tickOuter = skirtR * 0.96f;
            g.setColour(juce::Colour(0xdde8edf5));
            g.drawLine(centreX + tickInner * tSin, centreY + tickInner * tCos,
                       centreX + tickOuter * tSin, centreY + tickOuter * tCos, 1.2f);

            // Number label on skirt (1..10)
            const float numR = skirtR * 0.72f;
            const float numX = centreX + numR * tSin;
            const float numY = centreY + numR * tCos;
            g.setColour(juce::Colour(0xffffffff));
            g.drawText(juce::String(i + 1),
                       static_cast<int>(numX - 10.0f), static_cast<int>(numY - 8.0f), 20, 16,
                       juce::Justification::centred, false);
        }

        // 2. Raised Cylindrical Fluted Barrel
        const float barrelR = radius * 0.52f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff33373f), centreX, centreY - barrelR,
            juce::Colour(0xff0d0e10), centreX, centreY + barrelR, false));
        g.fillEllipse(centreX - barrelR, centreY - barrelR, barrelR * 2.0f, barrelR * 2.0f);
        g.setColour(juce::Colour(0xff16171b));
        g.drawEllipse(centreX - barrelR, centreY - barrelR, barrelR * 2.0f, barrelR * 2.0f, 1.0f);

        // Fluted barrel ribs
        for (int b = 0; b < 12; ++b) {
            const float bAng = b * (juce::MathConstants<float>::twoPi / 12.0f);
            const float bSin = std::sin(bAng);
            const float bCos = -std::cos(bAng);
            g.setColour(juce::Colour(0x18ffffff));
            g.drawLine(centreX + (barrelR * 0.65f) * bSin, centreY + (barrelR * 0.65f) * bCos,
                       centreX + (barrelR * 0.96f) * bSin, centreY + (barrelR * 0.96f) * bCos, 1.0f);
        }

        // 3. Spun Aluminum Center Cap with Sunburst concentric grain
        const float capR = barrelR * 0.62f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xfff0f4fa), centreX - capR * 0.3f, centreY - capR * 0.3f,
            juce::Colour(0xff8590a0), centreX + capR * 0.5f, centreY + capR * 0.5f, false));
        g.fillEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f);
        g.setColour(juce::Colour(0x22000000));
        g.drawEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f, 0.8f);
        g.setColour(juce::Colour(0x1fffffff));
        g.drawEllipse(centreX - capR * 0.55f, centreY - capR * 0.55f, capR * 1.1f, capR * 1.1f, 0.8f);

        // 4. White Indicator Line across Cap & Barrel
        juce::Path pointer;
        pointer.startNewSubPath(centreX + (capR * 0.25f) * sinA, centreY + (capR * 0.25f) * cosA);
        pointer.lineTo(centreX + (barrelR * 0.98f) * sinA, centreY + (barrelR * 0.98f) * cosA);
        g.setColour(juce::Colour(0xffffffff));
        g.strokePath(pointer, juce::PathStrokeType(std::max(1.8f, radius * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    // -------------------------------------------------------------------------
    // STYLE 2: Vintage Chicken-Head Pointer Knob (Tweed '59)
    // -------------------------------------------------------------------------
    if (style == KnobStyle::TweedBakelite) {
        // Dial Scale Ring on Chrome Chassis (Ticks 1..12)
        const float dialR = radius * 0.96f;
        const int numTicks = 11; // 12 points: 1 to 12
        g.setFont(juce::Font(std::clamp(radius * 0.27f, 11.0f, 15.0f), juce::Font::bold));

        for (int i = 0; i <= numTicks; ++i) {
            const float tProp = static_cast<float>(i) / static_cast<float>(numTicks);
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float tSin = std::sin(tickA);
            const float tCos = -std::cos(tickA);

            // Chrome chassis dial tick
            const float tickInner = dialR * 0.88f;
            const float tickOuter = dialR;
            g.setColour(juce::Colour(0xcc181a1f));
            g.drawLine(centreX + tickInner * tSin, centreY + tickInner * tCos,
                       centreX + tickOuter * tSin, centreY + tickOuter * tCos, 1.4f);

            // Numbers 1 through 12 silkscreened in bold black on chrome
            const float numR = dialR * 0.74f;
            const float numX = centreX + numR * tSin;
            const float numY = centreY + numR * tCos;
            g.setColour(juce::Colour(0xff101114));
            g.drawText(juce::String(i + 1),
                       static_cast<int>(numX - 10.0f), static_cast<int>(numY - 8.0f), 20, 16,
                       juce::Justification::centred, false);
        }

        // Active amber sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, dialR * 0.98f, dialR * 0.98f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3D Drop Shadow of Chickenhead pointer
        // Length 0.62f leaves clear space to numbers at 0.74f
        const float headLength = radius * 0.62f;
        const float tailLength = radius * 0.28f;
        const float bodyWidth = radius * 0.22f;
        const float perpX = -cosA;
        const float perpY = sinA;

        auto createChPath = [&](float offX, float offY) {
            juce::Path p;
            p.startNewSubPath(centreX + headLength * sinA + offX, centreY + headLength * cosA + offY);
            p.lineTo(centreX + bodyWidth * perpX - (tailLength * 0.1f) * sinA + offX,
                     centreY + bodyWidth * perpY - (tailLength * 0.1f) * cosA + offY);
            p.lineTo(centreX - tailLength * sinA + offX, centreY - tailLength * cosA + offY);
            p.lineTo(centreX - bodyWidth * perpX - (tailLength * 0.1f) * sinA + offX,
                     centreY - bodyWidth * perpY - (tailLength * 0.1f) * cosA + offY);
            p.closeSubPath();
            return p;
        };

        // Shadow
        g.setColour(juce::Colour(0x55000000));
        g.fillPath(createChPath(1.5f, 2.5f));

        // Circular Bakelite Base
        const float baseR = radius * 0.38f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff3c3e46), centreX, centreY - baseR,
            juce::Colour(0xff121316), centreX, centreY + baseR, false));
        g.fillEllipse(centreX - baseR, centreY - baseR, baseR * 2.0f, baseR * 2.0f);

        // Chickenhead Body
        juce::Path chPath = createChPath(0.0f, 0.0f);
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff32353c), centreX + headLength * 0.5f * sinA, centreY + headLength * 0.5f * cosA,
            juce::Colour(0xff101114), centreX - tailLength * 0.5f * sinA, centreY - tailLength * 0.5f * cosA, false));
        g.fillPath(chPath);
        g.setColour(juce::Colour(0xff4e535e));
        g.strokePath(chPath, juce::PathStrokeType(1.2f));

        // Center Ridge Highlight Line
        juce::Path ridge;
        ridge.startNewSubPath(centreX + headLength * sinA, centreY + headLength * cosA);
        ridge.lineTo(centreX - tailLength * sinA, centreY - tailLength * cosA);
        g.setColour(juce::Colour(0xdde8edf5));
        g.strokePath(ridge, juce::PathStrokeType(std::max(1.8f, radius * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Center screw rivet with brass sheen
        g.setColour(juce::Colour(0xff18191d));
        g.fillEllipse(centreX - 3.0f, centreY - 3.0f, 6.0f, 6.0f);
        g.setColour(juce::Colour(0xffc5a04e));
        g.drawEllipse(centreX - 3.0f, centreY - 3.0f, 6.0f, 6.0f, 1.0f);
        return;
    }

    // -------------------------------------------------------------------------
    // STYLE 3: Pointer Knob with Raised Arrow Fin (Class-A 30)
    // -------------------------------------------------------------------------
    if (style == KnobStyle::PointerFin) {
        // Dial Scale Numbers & Dots around perimeter (0 to 10)
        const float finR = radius * 0.96f;
        g.setFont(juce::Font(std::clamp(radius * 0.26f, 11.0f, 15.0f), juce::Font::bold));

        for (int i = 0; i <= 10; ++i) {
            const float tProp = static_cast<float>(i) / 10.0f;
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float tSin = std::sin(tickA);
            const float tCos = -std::cos(tickA);

            // Vintage burgundy/cream dot or tick
            const float dotR = finR * 0.94f;
            g.setColour(juce::Colour(0xdde6d8b0));
            g.fillEllipse(centreX + dotR * tSin - 1.5f, centreY + dotR * tCos - 1.5f, 3.0f, 3.0f);

            // Numbers 0, 2, 4, 6, 8, 10
            if (i % 2 == 0) {
                const float numR = finR * 0.75f;
                const float numX = centreX + numR * tSin;
                const float numY = centreY + numR * tCos;
                g.setColour(juce::Colour(0xfff5e6b8)); // vintage cream
                g.drawText(juce::String(i),
                           static_cast<int>(numX - 10.0f), static_cast<int>(numY - 8.0f), 20, 16,
                           juce::Justification::centred, false);
            }
        }

        // Active gold sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, finR * 0.98f, finR * 0.98f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3D Drop shadow
        g.setColour(juce::Colour(0x55000000));
        g.fillEllipse(centreX - radius * 0.58f + 1.5f, centreY - radius * 0.58f + 2.5f, radius * 1.16f, radius * 1.16f);

        // Ribbed Bakelite Cone Base
        const float baseR = radius * 0.54f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff33363e), centreX, centreY - baseR,
            juce::Colour(0xff0d0e10), centreX, centreY + baseR, false));
        g.fillEllipse(centreX - baseR, centreY - baseR, baseR * 2.0f, baseR * 2.0f);
        g.setColour(juce::Colour(0xff555c68));
        g.drawEllipse(centreX - baseR, centreY - baseR, baseR * 2.0f, baseR * 2.0f, 1.2f);

        // Pointer Nose (Teardrop pointing along angle)
        const float noseLength = radius * 0.65f;
        const float perpX = -cosA;
        const float perpY = sinA;
        const float noseW = radius * 0.18f;

        juce::Path nosePath;
        nosePath.startNewSubPath(centreX + noseLength * sinA, centreY + noseLength * cosA);
        nosePath.lineTo(centreX + (baseR * 0.5f) * sinA + noseW * perpX, centreY + (baseR * 0.5f) * cosA + noseW * perpY);
        nosePath.lineTo(centreX + (baseR * 0.5f) * sinA - noseW * perpX, centreY + (baseR * 0.5f) * cosA - noseW * perpY);
        nosePath.closeSubPath();

        g.setColour(juce::Colour(0xff181a1d));
        g.fillPath(nosePath);
        g.setColour(juce::Colour(0xff454b57));
        g.strokePath(nosePath, juce::PathStrokeType(1.0f));

        // Cream/Vintage White Indicator Groove Line
        juce::Path groove;
        groove.startNewSubPath(centreX + (baseR * 0.15f) * sinA, centreY + (baseR * 0.15f) * cosA);
        groove.lineTo(centreX + (noseLength * 0.95f) * sinA, centreY + (noseLength * 0.95f) * cosA);
        g.setColour(juce::Colour(0xfff5e6b8));
        g.strokePath(groove, juce::PathStrokeType(std::max(2.0f, radius * 0.09f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Center Cap with brass tint
        const float capR = baseR * 0.35f;
        g.setColour(juce::Colour(0xff1f2126));
        g.fillEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f);
        return;
    }

    // -------------------------------------------------------------------------
    // STYLE 4: Generic Knurled Pedal Knob (overdrive pedals)
    // Own design: knurled barrel, flat top, cream notch pointer at the rim.
    // -------------------------------------------------------------------------
    if (style == KnobStyle::PedalKnurled) {
        const float scaleR = radius * 0.96f;
        g.setFont(juce::Font(std::clamp(radius * 0.24f, 10.0f, 14.0f), juce::Font::bold));

        for (int i = 0; i <= 10; ++i) {
            const float tProp = static_cast<float>(i) / 10.0f;
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float tSin = std::sin(tickA);
            const float tCos = -std::cos(tickA);

            const float tickInner = scaleR * (i % 5 == 0 ? 0.88f : 0.92f);
            g.setColour(juce::Colour(0xaae8e2d0));
            g.drawLine(centreX + tickInner * tSin, centreY + tickInner * tCos,
                       centreX + scaleR * tSin, centreY + scaleR * tCos, i % 5 == 0 ? 1.4f : 0.9f);

            if (i == 0 || i == 5 || i == 10) {
                const float numR = scaleR * 0.72f;
                g.setColour(juce::Colour(0xffe8e2d0));
                g.drawText(juce::String(i),
                           static_cast<int>(centreX + numR * tSin - 10.0f), static_cast<int>(centreY + numR * tCos - 8.0f), 20, 16,
                           juce::Justification::centred, false);
            }
        }

        // Drop shadow
        g.setColour(juce::Colour(0x60000000));
        g.fillEllipse(centreX - radius * 0.58f + 1.5f, centreY - radius * 0.58f + 2.5f, radius * 1.16f, radius * 1.16f);

        // Knurled barrel
        const float barrelR = radius * 0.56f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff3a3d44), centreX, centreY - barrelR,
            juce::Colour(0xff101114), centreX, centreY + barrelR, false));
        g.fillEllipse(centreX - barrelR, centreY - barrelR, barrelR * 2.0f, barrelR * 2.0f);
        g.setColour(juce::Colour(0x30ffffff));
        for (int k = 0; k < 28; ++k) {
            const float kA = k * (juce::MathConstants<float>::twoPi / 28.0f);
            g.drawLine(centreX + barrelR * 0.80f * std::sin(kA), centreY - barrelR * 0.80f * std::cos(kA),
                       centreX + barrelR * 0.98f * std::sin(kA), centreY - barrelR * 0.98f * std::cos(kA), 0.9f);
        }

        // Active sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, scaleR, scaleR, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Flat top with a turned ring
        const float topR = barrelR * 0.76f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff2c2f35), centreX - topR * 0.4f, centreY - topR * 0.4f,
            juce::Colour(0xff0c0d0f), centreX + topR * 0.6f, centreY + topR * 0.6f, false));
        g.fillEllipse(centreX - topR, centreY - topR, topR * 2.0f, topR * 2.0f);
        g.setColour(juce::Colour(0x26ffffff));
        g.drawEllipse(centreX - topR * 0.6f, centreY - topR * 0.6f, topR * 1.2f, topR * 1.2f, 0.8f);

        // Cream notch pointer at the rim
        const float perpX = -cosA;
        const float perpY = sinA;
        const float notchW = std::max(2.2f, radius * 0.09f);
        juce::Path notch;
        notch.startNewSubPath(centreX + barrelR * 1.02f * sinA, centreY + barrelR * 1.02f * cosA);
        notch.lineTo(centreX + topR * 0.55f * sinA + notchW * perpX, centreY + topR * 0.55f * cosA + notchW * perpY);
        notch.lineTo(centreX + topR * 0.55f * sinA - notchW * perpX, centreY + topR * 0.55f * cosA - notchW * perpY);
        notch.closeSubPath();
        g.setColour(juce::Colour(0xfff0ead8));
        g.fillPath(notch);
        return;
    }

    // -------------------------------------------------------------------------
    // STYLE 6: Vintage Fuzz / Treble Booster Massive Round Knob
    // -------------------------------------------------------------------------
    if (style == KnobStyle::PedalRoundFuzzGe || style == KnobStyle::PedalTrebleBooster) {
        // Dial scale ticks around perimeter (1 to 10)
        const float scaleR = radius * 0.96f;
        g.setFont(juce::Font(std::clamp(radius * 0.24f, 10.0f, 14.0f), juce::Font::bold));

        for (int i = 1; i <= 10; ++i) {
            const float tProp = static_cast<float>(i - 1) / 9.0f;
            const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
            const float tSin = std::sin(tickA);
            const float tCos = -std::cos(tickA);

            const float tickInner = scaleR * 0.90f;
            const float tickOuter = scaleR;
            g.setColour(juce::Colour(0xaa707684));
            g.drawLine(centreX + tickInner * tSin, centreY + tickInner * tCos,
                       centreX + tickOuter * tSin, centreY + tickOuter * tCos, 1.2f);

            if (i == 1 || i == 5 || i == 10) {
                const float numR = scaleR * 0.74f;
                const float numX = centreX + numR * tSin;
                const float numY = centreY + numR * tCos;
                g.setColour(juce::Colour(0xffdbe2ec));
                g.drawText(juce::String(i),
                           static_cast<int>(numX - 10.0f), static_cast<int>(numY - 8.0f), 20, 16,
                           juce::Justification::centred, false);
            }
        }

        // Drop shadow
        g.setColour(juce::Colour(0x60000000));
        g.fillEllipse(centreX - radius * 0.58f + 1.5f, centreY - radius * 0.58f + 2.5f, radius * 1.16f, radius * 1.16f);

        // Coarse Heavy Fluted Outer Rim
        const float outerR = radius * 0.58f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff383b42), centreX, centreY - outerR,
            juce::Colour(0xff121316), centreX, centreY + outerR, false));
        g.fillEllipse(centreX - outerR, centreY - outerR, outerR * 2.0f, outerR * 2.0f);
        g.setColour(juce::Colour(0xff555b66));
        g.drawEllipse(centreX - outerR, centreY - outerR, outerR * 2.0f, outerR * 2.0f, 1.4f);

        // Active sweep arc
        juce::Path arcPath;
        arcPath.addCentredArc(centreX, centreY, radius * 0.96f, radius * 0.96f, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(arcCol);
        g.strokePath(arcPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Deep Machined Inset Disc
        const float discR = outerR * 0.78f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff1f2126), centreX, centreY - discR,
            juce::Colour(0xff090a0c), centreX, centreY + discR, false));
        g.fillEllipse(centreX - discR, centreY - discR, discR * 2.0f, discR * 2.0f);

        // Concentric lathe grooves
        g.setColour(juce::Colour(0x22ffffff));
        g.drawEllipse(centreX - discR * 0.65f, centreY - discR * 0.65f, discR * 1.3f, discR * 1.3f, 0.8f);

        // High-contrast indicator dot
        const float dotDistance = discR * 0.72f;
        const float dotX = centreX + dotDistance * sinA;
        const float dotY = centreY + dotDistance * cosA;
        g.setColour(juce::Colour(0xffffffff));
        g.fillEllipse(dotX - 2.5f, dotY - 2.5f, 5.0f, 5.0f);
        return;
    }

    // -------------------------------------------------------------------------
    // STYLE 7: Gold Cap Fluted Knob (Brit amps and Brit Blues pedal)
    // -------------------------------------------------------------------------
    // 0. Dial Scale Markings & Numbers on Faceplate (0 to 10)
    const float dialR = radius * 0.96f;
    g.setFont(juce::Font(std::clamp(radius * 0.26f, 11.0f, 15.0f), juce::Font::bold));

    for (int i = 0; i <= 10; ++i) {
        const float tProp = static_cast<float>(i) / 10.0f;
        const float tickA = rotaryStartAngle + tProp * (rotaryEndAngle - rotaryStartAngle);
        const float tSin = std::sin(tickA);
        const float tCos = -std::cos(tickA);

        // Major ticks for even numbers, minor ticks for odd
        const bool isMajor = (i % 2 == 0);
        const float tickInner = isMajor ? (dialR * 0.88f) : (dialR * 0.92f);
        const float tickOuter = dialR;

        // Dial tick colour (sharp dark charcoal/sepia on gold faceplate)
        g.setColour(juce::Colour(0xdd18150c));
        g.drawLine(centreX + tickInner * tSin, centreY + tickInner * tCos,
                   centreX + tickOuter * tSin, centreY + tickOuter * tCos, isMajor ? 1.4f : 0.8f);

        // Numbers 0, 2, 4, 6, 8, 10
        if (isMajor) {
            const float numR = dialR * 0.74f;
            const float numX = centreX + numR * tSin;
            const float numY = centreY + numR * tCos;
            g.setColour(juce::Colour(0xff18150c));
            g.drawText(juce::String(i),
                       static_cast<int>(numX - 10.0f), static_cast<int>(numY - 8.0f), 20, 16,
                       juce::Justification::centred, false);
        }
    }

    // 1. 3D Drop Shadow onto faceplate
    g.setColour(juce::Colour(0x55000000));
    g.fillEllipse(centreX - radius * 0.58f + 1.5f, centreY - radius * 0.58f + 2.5f, radius * 1.16f, radius * 1.16f);

    // 2. Outer Metallic Bezel Ring with Chamfer
    const float bodyR = radius * 0.56f;
    g.setGradientFill(juce::ColourGradient(
        bezelCol.brighter(0.25f), centreX, centreY - bodyR,
        bezelCol.darker(0.40f), centreX, centreY + bodyR, false));
    g.fillEllipse(centreX - bodyR, centreY - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour(bezelCol.darker(0.55f));
    g.drawEllipse(centreX - bodyR, centreY - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.4f);

    // 3. Dark Fluted Bakelite Body with Radial Grip Flutes
    const float innerR = bodyR * 0.88f;
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xff383b42), centreX, centreY - innerR,
        juce::Colour(0xff0d0e10), centreX, centreY + innerR, false));
    g.fillEllipse(centreX - innerR, centreY - innerR, innerR * 2.0f, innerR * 2.0f);

    // Fluted edge ribs (12 flutes around bakelite body)
    for (int f = 0; f < 12; ++f) {
        const float fAng = f * (juce::MathConstants<float>::twoPi / 12.0f);
        const float fSin = std::sin(fAng);
        const float fCos = -std::cos(fAng);
        g.setColour(juce::Colour(0x1fffffff));
        g.drawLine(centreX + (innerR * 0.65f) * fSin, centreY + (innerR * 0.65f) * fCos,
                   centreX + (innerR * 0.98f) * fSin, centreY + (innerR * 0.98f) * fCos, 1.0f);
    }

    // 4. Active Sweep Arc
    juce::Path arcPath;
    arcPath.addCentredArc(centreX, centreY, dialR * 0.98f, dialR * 0.98f, 0.0f, rotaryStartAngle, angle, true);
    g.setColour(arcCol);
    g.strokePath(arcPath, juce::PathStrokeType(std::max(1.5f, radius * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 5. Spun Gold Anodized Metal Cap
    const float capR = innerR * 0.54f;
    g.setGradientFill(juce::ColourGradient(
        capCol.brighter(0.40f), centreX - capR * 0.3f, centreY - capR * 0.3f,
        capCol.darker(0.35f), centreX + capR * 0.4f, centreY + capR * 0.4f, false));
    g.fillEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(capCol.darker(0.50f));
    g.drawEllipse(centreX - capR, centreY - capR, capR * 2.0f, capR * 2.0f, 0.8f);

    // Concentric lathe rings on gold cap
    g.setColour(juce::Colour(0x22ffffff));
    g.drawEllipse(centreX - capR * 0.6f, centreY - capR * 0.6f, capR * 1.2f, capR * 1.2f, 0.6f);

    // 6. Glowing / Crisp White Pointer Line extending to rim
    const auto notchStartRadius = capR * 0.30f;
    const auto notchEndRadius = innerR * 0.98f;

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
    const float scale = std::clamp(w / 200.0f, 0.6f, 1.8f);

    const float pressOffY = shouldDrawButtonAsDown ? (2.0f * scale) : 0.0f;

    {
        // ---------------------------------------------------------------------
        // Generic 3PDT heavy-duty mechanical footswitch (same for every pedal)
        // ---------------------------------------------------------------------
        const float switchCenterX = bounds.getCentreX();
        const float switchCenterY = bounds.getCentreY() + pressOffY;
        const float switchOuterR = std::clamp(h * 0.28f, 22.0f * scale, 34.0f * scale);

        // 1. Drop shadow onto pedal deck
        g.setColour(juce::Colour(0x66000000));
        g.fillEllipse(switchCenterX - switchOuterR + 1.5f, switchCenterY - switchOuterR + 2.5f,
                       switchOuterR * 2.0f, switchOuterR * 2.0f);

        // 2. Heavy Hexagonal Stomp Nut
        juce::Path hexPath;
        const int numSides = 6;
        for (int i = 0; i < numSides; ++i) {
            const float a = i * (juce::MathConstants<float>::twoPi / 6.0f) + juce::MathConstants<float>::pi / 6.0f;
            const float hx = switchCenterX + switchOuterR * std::cos(a);
            const float hy = switchCenterY + switchOuterR * std::sin(a);
            if (i == 0) hexPath.startNewSubPath(hx, hy);
            else hexPath.lineTo(hx, hy);
        }
        hexPath.closeSubPath();

        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xffd5dce6), switchCenterX - switchOuterR * 0.5f, switchCenterY - switchOuterR * 0.5f,
            juce::Colour(0xff555c69), switchCenterX + switchOuterR * 0.5f, switchCenterY + switchOuterR * 0.5f, false));
        g.fillPath(hexPath);
        g.setColour(juce::Colour(0xff333842));
        g.strokePath(hexPath, juce::PathStrokeType(1.2f * scale));

        // 3. Toothed star lock washer
        const float washerR = switchOuterR * 0.82f;
        g.setColour(juce::Colour(0xff3a3e47));
        g.fillEllipse(switchCenterX - washerR, switchCenterY - washerR, washerR * 2.0f, washerR * 2.0f);
        g.setColour(juce::Colour(0xff8c96a4));
        g.drawEllipse(switchCenterX - washerR, switchCenterY - washerR, washerR * 2.0f, washerR * 2.0f, 1.0f * scale);

        // 4. Cylindrical switch bushing collar
        const float collarR = washerR * 0.82f;
        g.setGradientFill(juce::ColourGradient(
            shouldDrawButtonAsHighlighted ? juce::Colour(0xffb5bdc9) : juce::Colour(0xff8a929e),
            switchCenterX - collarR, switchCenterY - collarR,
            juce::Colour(0xff383d46), switchCenterX + collarR, switchCenterY + collarR, false));
        g.fillEllipse(switchCenterX - collarR, switchCenterY - collarR, collarR * 2.0f, collarR * 2.0f);

        // 5. Chrome Plunger Stomp Button
        const float plungerR = collarR * (shouldDrawButtonAsDown ? 0.66f : 0.74f);
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xffffffff), switchCenterX - plungerR * 0.4f, switchCenterY - plungerR * 0.4f,
            juce::Colour(0xff606674), switchCenterX + plungerR * 0.6f, switchCenterY + plungerR * 0.6f, false));
        g.fillEllipse(switchCenterX - plungerR, switchCenterY - plungerR, plungerR * 2.0f, plungerR * 2.0f);

        // Plunger concentric anti-slip grooves
        g.setColour(juce::Colour(0x44000000));
        g.drawEllipse(switchCenterX - plungerR * 0.65f, switchCenterY - plungerR * 0.65f, plungerR * 1.3f, plungerR * 1.3f, 0.9f * scale);
        g.setColour(juce::Colour(0x44ffffff));
        g.drawEllipse(switchCenterX - plungerR * 0.35f, switchCenterY - plungerR * 0.35f, plungerR * 0.7f, plungerR * 0.7f, 0.9f * scale);
    }
}

// =============================================================================
// GreenOD9ModToggleSwitch Implementation (Discrete Mini Bat-Handle Toggle Switch)
// =============================================================================

GreenOD9ModToggleSwitch::GreenOD9ModToggleSwitch()
    : juce::ToggleButton("CLEAN MOD") {
    setClickingTogglesState(true);
    setTooltip("TS-9 Clean Mod: Toggle between 1982 Factory Stock (51k) and Clean Mod (4.7k)");
}

void GreenOD9ModToggleSwitch::setLabels(juce::String offLabel, juce::String onLabel) {
    offLabel_ = std::move(offLabel);
    onLabel_ = std::move(onLabel);
    repaint();
}

void GreenOD9ModToggleSwitch::paintButton(juce::Graphics& g,
                                     bool shouldDrawButtonAsHighlighted,
                                     bool /*shouldDrawButtonAsDown*/) {
    const auto bounds = getLocalBounds().toFloat();
    const float w = bounds.getWidth();
    const float h = bounds.getHeight();
    if (w < 10.0f || h < 10.0f) return;

    const float scale = std::clamp(h / 20.0f, 0.5f, 2.0f);
    const bool isCleanMod = getToggleState();

    // 1. Recessed Mounting Plate
    const float plateX = 1.0f * scale;
    const float plateY = 1.0f * scale;
    const float plateW = w - 2.0f * scale;
    const float plateH = h - 2.0f * scale;

    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xbb14161a), plateX, plateY,
        juce::Colour(0xee0a0b0d), plateX, plateY + plateH, false));
    g.fillRoundedRectangle(plateX, plateY, plateW, plateH, 3.5f * scale);

    g.setColour(juce::Colour(0x33ffffff));
    g.drawRoundedRectangle(plateX, plateY, plateW, plateH, 3.5f * scale, 0.9f * scale);

    // 2. Toggle Switch Slot
    const float slotW = 20.0f * scale;
    const float slotH = 9.0f * scale;
    const float slotX = plateX + 4.0f * scale;
    const float slotY = plateY + (plateH - slotH) * 0.5f;

    g.setColour(juce::Colour(0xff0e1012));
    g.fillRoundedRectangle(slotX, slotY, slotW, slotH, 4.5f * scale);
    g.setColour(juce::Colour(0x44ffffff));
    g.drawRoundedRectangle(slotX, slotY, slotW, slotH, 4.5f * scale, 0.8f * scale);

    // 3. Bat-Handle Lever / Plunger
    const float batDiam = 8.5f * scale;
    const float batX = isCleanMod ? (slotX + slotW - batDiam - 0.5f * scale) : (slotX + 0.5f * scale);
    const float batY = slotY + (slotH - batDiam) * 0.5f;

    // Lever gradient: Classic Chrome / Nickel for Stock, Emerald Green Accent for Clean Mod
    juce::Colour batTop = isCleanMod ? juce::Colour(0xff55d882) : juce::Colour(0xffd8dee9);
    juce::Colour batBot = isCleanMod ? juce::Colour(0xff1b6834) : juce::Colour(0xff505663);

    if (shouldDrawButtonAsHighlighted) {
        batTop = batTop.brighter(0.2f);
    }

    g.setGradientFill(juce::ColourGradient(
        batTop, batX, batY,
        batBot, batX, batY + batDiam, false));
    g.fillEllipse(batX, batY, batDiam, batDiam);

    g.setColour(juce::Colour(0xaaffffff));
    g.drawEllipse(batX, batY, batDiam, batDiam, 0.8f * scale);

    // Small highlight gleam on bat tip
    g.setColour(juce::Colour(0xccffffff));
    g.fillEllipse(batX + batDiam * 0.2f, batY + batDiam * 0.2f, batDiam * 0.35f, batDiam * 0.25f);

    // 4. Mode Text Label
    const float textX = slotX + slotW + 4.0f * scale;
    const float textW = plateW - (textX - plateX) - 2.0f * scale;
    g.setFont(juce::Font(std::clamp(8.5f * scale, 7.5f, 11.0f), juce::Font::bold));
    g.setColour(isCleanMod ? juce::Colour(0xff55d882) : juce::Colour(0xff98a0ac));
    g.drawText(isCleanMod ? onLabel_ : offLabel_,
               static_cast<int>(textX), static_cast<int>(plateY),
               static_cast<int>(textW), static_cast<int>(plateH),
               juce::Justification::centredLeft);
}

// =============================================================================
// VintampedAudioProcessorEditor Implementation
// =============================================================================

VintampedAudioProcessorEditor::VintampedAudioProcessorEditor(VintampedAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p), pedalChainStrip_(p.getAPVTS())
{
    setLookAndFeel(&lookAndFeel_);

    outputLevelSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    outputLevelSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 90, 28);
    outputLevelSlider_.setTextValueSuffix(" dB");
    outputLevelSlider_.setTitle("Digital output level");
    outputLevelSlider_.setTooltip("Recording level after amp, cabinet and reverb. Does not change amplifier drive.");
    outputLevelSlider_.setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
    outputLevelSlider_.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::black);
    outputLevelSlider_.setColour(juce::Slider::trackColourId, juce::Colour(0xfff5c063));
    outputLevelLabel_.setText("OUTPUT", juce::dontSendNotification);
    outputLevelLabel_.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(outputLevelSlider_);addAndMakeVisible(outputLevelLabel_);
    if (processor_.getAPVTS().getParameter("output_db") != nullptr)
        outputLevelAttachment_ = std::make_unique<SliderAttachment>(processor_.getAPVTS(), "output_db", outputLevelSlider_);
    levelMatchButton_.setButtonText("LEVEL MATCH");
    levelMatchButton_.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe6e8eb));
    levelMatchButton_.setTooltip("On: every amp about as loud as the others at full drive. "
                                 "Off: the real loudness differences between the original amps.");
    addAndMakeVisible(levelMatchButton_);
    levelMatchAttachment_ = attachButton("level_match", levelMatchButton_);

    releaseLabel_.setText(getReleaseIdentity(), juce::dontSendNotification);
    releaseLabel_.setMinimumHorizontalScale(0.6f);  // long branch names must stay fully readable
    releaseLabel_.setColour(juce::Label::textColourId, juce::Colours::white);
    releaseLabel_.setColour(juce::Label::backgroundColourId, juce::Colours::black);
    addAndMakeVisible(releaseLabel_);
    legalInfoButton_.setName("Legal Info");
    legalInfoButton_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff26384b));
    legalInfoButton_.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    legalInfoButton_.onClick = [this] { showLegalInfo(); };
    legalInfoButton_.setTooltip("Licence (GPLv3), trademark notice and third-party software.");
    addAndMakeVisible(legalInfoButton_);
    for (auto* b : { &ampResetButton_, &pedalResetButton_ }) {
        b->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2a2d34));
        b->setColour(juce::TextButton::textColourOffId, juce::Colour(0xfff0f2f5));
        addAndMakeVisible(b);
    }
    ampResetButton_.setName("Amp Reset");
    ampResetButton_.setTooltip("Resets only this amp to its factory settings. The remembered settings of the other amps stay.");
    ampResetButton_.onClick = [this] { processor_.resetActiveAmp(); updateContextualUI(); };
    pedalResetButton_.setName("Pedal Reset");
    pedalResetButton_.setTooltip("Resets only this pedal to its factory settings. The remembered settings of the other pedals stay.");
    pedalResetButton_.onClick = [this] { processor_.resetActivePedal(processor_.editedPedalSlot); updateContextualUI(); };
    setupKnob(trebleBoosterKnob_, "pedal_drive", "BOOST");
    trebleBoosterKnob_.attachment.reset();
    trebleBoosterKnob_.slider.setName("Treble Booster Boost");
    trebleBoosterKnob_.slider.setRange(0.0, 1.0, 0.0);
    trebleBoosterKnob_.slider.onValueChange = [this] {
        // The old two host parameters describe ONE physical wiper. Preserve
        // old projects/automation; a UI edit sets its canonical drive * 1 form.
        const float value = static_cast<float>(trebleBoosterKnob_.slider.getValue());
        auto& state = processor_.getAPVTS();
        auto* drive = state.getParameter(pedalParam("pedal_drive"));
        auto* level = state.getParameter(pedalParam("pedal_level"));
        if (drive == nullptr || level == nullptr) return;
        drive->beginChangeGesture(); level->beginChangeGesture();
        drive->setValueNotifyingHost(drive->convertTo0to1(value));
        level->setValueNotifyingHost(1.0f);
        level->endChangeGesture(); drive->endChangeGesture();
    };
    startTimerHz(20); // GUI polling; no new allocations/listeners on the audio thread.

    // Setup Model and Preset Selectors
    // Amp selection: each entry is one original amp with its own preamp and power amp
    // (issue #39). Amps with several factory models switch them on their own panel.
    // Both menus are grouped (issue #141); names come from the parameters' choices.
    setupGroupedComboBox(rigPresetBox_, "rig_preset", "RIG PRESET", plugin_menu::kAmpMenu);
    setupGroupedComboBox(pedalTypeBox_, "pedal_type", "PEDAL TYPE", plugin_menu::kPedalMenu);
    setupComboBox(cabTypeBox_, "cab_type", "CABINET TYPE",
                  { "Blackface 1x12", "Tweed 4x10", "Brit 25W 4x12", "Brit Alnico 2x12", "Brit 60W 4x12", "2x12 Alnico Open Back", "Tweed 1x8", "Brit Alnico 1x12", "Tweed 1x12", "Blackface 1x10", "Blackface 2x12", "Solid State 1x10" });

    setupComboBox(cabMicBox_, "cab_mic", "MIC POSITION", { "Close", "Close Axis", "Room 1 m" });

    addAndMakeVisible(pedalChainStrip_);
    pedalChainStrip_.onSelect = [this](int slot) { selectPedalSlot(slot); };

    // Setup Rotary Knobs
    setupKnob(pedalDriveKnob_, "pedal_drive", "DRIVE");
    setupKnob(pedalToneKnob_, "pedal_tone", "TONE");
    setupKnob(pedalLevelKnob_, "pedal_level", "LEVEL");
    setupKnob(pedalBassKnob_, "pedal_bass", "BASS");
    setupKnob(pedalMiddleKnob_, "pedal_middle", "MIDDLE");

    setupKnob(gainKnob_, "gain", "GAIN");
    setupKnob(tremoloSpeedKnob_, "tremolo_speed", "SPEED");
    setupKnob(tremoloIntensityKnob_, "tremolo_intensity", "INTENSITY");
    tremoloButton_.setButtonText("TREMOLO / FOOTSWITCH");
    tremoloButton_.setColour(juce::ToggleButton::textColourId, juce::Colours::white);
    tremoloButton_.setTooltip("Original tremolo on channel II (Normal); speed and intensity on the front panel.");
    addAndMakeVisible(tremoloButton_);
    tremoloAttachment_=attachButton("tremolo_enabled", tremoloButton_);
    setupKnob(normalVolumeKnob_, "volume_normal", "NORMAL VOLUME");
    setupKnob(normalTrebleKnob_, "treble_normal", "NORMAL TREBLE");
    setupKnob(normalBassKnob_, "bass_normal", "NORMAL BASS");
    setupKnob(normalMiddleKnob_, "middle_normal", "NORMAL MIDDLE");
    for (auto* b : {&brightButton_, &normalBrightButton_}) {
        b->setColour(juce::ToggleButton::textColourId, juce::Colours::white);
        addAndMakeVisible(*b);
    }
    brightButton_.setButtonText("VIBRATO BRIGHT");
    brightButton_.setTooltip("Original BRIGHT switch of the Vibrato channel: 120 pF across the VOLUME pot.");
    normalBrightButton_.setButtonText("NORMAL BRIGHT");
    normalBrightButton_.setTooltip("Original BRIGHT switch of the Normal channel: 120 pF across the VOLUME pot.");
    brightAttachment_=attachButton("bright", brightButton_);
    normalBrightAttachment_=attachButton("bright_normal", normalBrightButton_);
    reverbPedalButton_.setButtonText("REVERB / FOOTSWITCH");
    reverbPedalButton_.setColour(juce::ToggleButton::textColourId, juce::Colours::white);
    reverbPedalButton_.setTooltip("Original reverb footswitch of the AB763 reverb combo: off = V4a grid to ground, the tank keeps decaying.");
    addAndMakeVisible(reverbPedalButton_);
    reverbPedalAttachment_=attachButton("reverb_footswitch", reverbPedalButton_);
    brillianceButton_.setButtonText("BRILLIANCE");
    brillianceButton_.setColour(juce::ToggleButton::textColourId, juce::Colours::white);
    brillianceButton_.setTooltip("Original brilliance switch of the Class-A 15 Normal channel: off shorts the 250 pF coupling capacitor.");
    addAndMakeVisible(brillianceButton_);
    brillianceAttachment_=attachButton("brilliance", brillianceButton_);
    setupComboBox(inputChannelBox_, "amp_input", "INPUT / CABLE", {"Bright High", "Normal High", "High I + II (Y)", "Bright Low", "Normal Low"});
    setupComboBox(britLeadModelBox_, "jcm800_model", "MODEL",
                  {"2204 (50W, 2x EL34)", "2203 (100W, 4x EL34)"});
    britLeadModelBox_.comboBox.setName("Brit Lead Model");
    britLeadModelBox_.comboBox.setTooltip("Original model of the Brit Lead: 2204 (50 W, 2x EL34, 3.2k output transformer) "
                                        "or 2203 (100 W, 4x EL34, 1.75k). Same front panel, different output stage.");
    britLeadModelBox_.comboBox.onChange = [this] { updateContextualUI(); };
    setupComboBox(britEL34ModelBox_, "brit_el34_model", "MODEL", {"1959 (100W, 4x EL34)", "1987 (50W, 2x EL34)"});
    britEL34ModelBox_.comboBox.setName("Brit EL34 Model");
    britEL34ModelBox_.comboBox.setTooltip("Original model of the Brit EL34: 1959 Super Lead (100 W, 4x EL34) or "
                                       "1987 Lead (50 W, 2x EL34), Unicord drawings 70-6-11 / 70-19-11.");
    britEL34ModelBox_.comboBox.onChange = [this] { updateContextualUI(); repaint(); };
    // Class-A 30 (OS/065): Vib/Trem and Normal channel volumes, speed switch SW1, Vib/Trem switch SW3.
    setupKnob(classA30VibTremVolumeKnob_, "classa30_vibtrem_volume", "VIB/TREM VOLUME");
    setupKnob(classA30NormalVolumeKnob_, "classa30_normal_volume", "NORMAL VOLUME");
    setupComboBox(classA30InputBox_, "classa30_input", "INPUT / CABLE",
                  {"Brilliant", "Normal", "Vib/Trem", "Brilliant + Normal (Y)", "Brilliant + Vib/Trem (Y)"});
    classA30InputBox_.comboBox.setName("Class-A 30 Input");
    classA30InputBox_.comboBox.setTooltip("Input jacks of the Class-A 30: one channel, or a Y cable into two channels.");
    setupComboBox(classA30SpeedBox_, "classa30_vibtrem_speed", "SPEED", {"Slow", "Medium", "Fast"});
    classA30SpeedBox_.comboBox.setName("Class-A 30 Vib/Trem Speed");
    classA30SpeedBox_.comboBox.setTooltip("Original three-position speed switch SW1 of the Vib/Trem oscillator V9.");
    setupComboBox(classA30ModeBox_, "classa30_vibtrem_mode", "VIB / TREM", {"Vibrato", "Tremolo"});
    classA30ModeBox_.comboBox.setName("Class-A 30 Vib/Trem Switch");
    classA30ModeBox_.comboBox.setTooltip("Original Vib/Trem switch SW3: Tremolo shorts one side of the V8 modulator through C38.");
    setupComboBox(britLeadInputBox_, "brit_lead_input", "INPUT", {"High", "Low"});
    britLeadInputBox_.comboBox.setName("Brit Lead Input");
    britLeadInputBox_.comboBox.setTooltip("Original input jacks: High through the first preamp stage, "
                                        "Low straight onto the 470k/470p network before the Preamp Volume (first stage bypassed).");
    setupKnob(bassKnob_, "bass", "BASS");
    setupKnob(middleKnob_, "middle", "MIDDLE");
    setupKnob(trebleKnob_, "treble", "TREBLE");

    setupKnob(presenceKnob_, "presence", "PRESENCE");
    setupKnob(sagKnob_, "sag_amount", "SAG");
    setupKnob(masterKnob_, "master", "MASTER");

    // REVERB pot of amps with a reverb in the original circuit (AB763)
    setupKnob(reverbMixKnob_, "reverb_mix", "REVERB");

    // Setup Cab Bypass Toggle Button
    cabBypassButton_.setButtonText("CAB BYPASS");
    cabBypassButton_.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe6e8eb));
    addAndMakeVisible(cabBypassButton_);
    cabBypassAttachment_ = attachButton("cab_bypass", cabBypassButton_);

    // Setup Oversampling Toggle Button (4x at 44.1/48k, 2x at 88.2/96k)
    oversamplingButton_.setButtonText("OVERSAMPLING");
    oversamplingButton_.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe6e8eb));
    addAndMakeVisible(oversamplingButton_);
    oversamplingAttachment_ = attachButton("oversampling_enabled", oversamplingButton_);

    // Setup Stompbox Pedal Bypass Footswitch & Jewel LED Button
    addAndMakeVisible(pedalBypassButton_);

    // Setup TS-9 Clean Mod Mini Toggle Switch
    addChildComponent(greenOD9ModToggle_);

    // Bluesbreaker factory version switch (issue #61), same mini toggle on the pedal.
    bbVersionToggle_.setButtonText("BB VERSION");
    bbVersionToggle_.setName("Brit Blues OD Version");
    bbVersionToggle_.setLabels("PROD", "FIRST");
    bbVersionToggle_.setTooltip("Pedal version: production (ground leg 4k7/3k3, 47 pF) or very first run (27k/33k, 10 pF)");
    addChildComponent(bbVersionToggle_);

    // Round Fuzz factory version switch (issue #115): germanium or silicon.
    fuzzVersionToggle_.setButtonText("FUZZ VERSION");
    fuzzVersionToggle_.setName("Round Fuzz Version");
    fuzzVersionToggle_.setLabels("GE", "SI");
    fuzzVersionToggle_.setTooltip("Factory version: germanium (PNP, 470R) or silicon (BC108C NPN, 330R)");
    addChildComponent(fuzzVersionToggle_);

    sustainVersionToggle_.setButtonText("SUSTAIN VERSION");
    sustainVersionToggle_.setName("Sustain Fuzz Version");
    sustainVersionToggle_.setLabels("'77", "'73");
    sustainVersionToggle_.setTooltip("Factory version: '77 (1u coupling caps, 10k/150R stages) or '73 (100n caps, 12k/100R stages)");
    addChildComponent(sustainVersionToggle_);

    // Orange Phase factory version switch (issue #154): without or with the feedback resistor.
    phaseVersionToggle_.setButtonText("PHASE VERSION");
    phaseVersionToggle_.setName("Orange Phase Version");
    phaseVersionToggle_.setLabels("'74", "'77");
    phaseVersionToggle_.setTooltip("Factory version: '74 (no feedback) or '77 (22k feedback into the second stage)");
    addChildComponent(phaseVersionToggle_);
    vibeModeToggle_.setButtonText("VIBE MODE");
    vibeModeToggle_.setName("Photo Vibe Mode");
    vibeModeToggle_.setLabels("CHORUS", "VIBRATO");
    vibeModeToggle_.setTooltip("CHORUS mixes the straight and the shifted signal, VIBRATO is the shifted signal alone");
    addChildComponent(vibeModeToggle_);

    bindPedalControls();

    // Register APVTS listener for bypass state updates and contextual styling
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k)
        for (const char* id : {"pedal_bypass", "pedal_type"})
            processor_.getAPVTS().addParameterListener(plugin_memory::slotParamId(k, id), this);
    processor_.getAPVTS().addParameterListener("jcm800_model", this);
    processor_.getAPVTS().addParameterListener("rig_preset", this);

    updateContextualUI();

    // Preset selection change listener
    rigPresetBox_.comboBox.onChange = [this] {
        // The attachment sets rig_preset; the processor applies the amp's factory
        // controls itself (per-model memory, issue #68), so host automation behaves the same.
        updateContextualUI();
    };

    // ComboBox change listeners for immediate responsive UI feedback
    pedalTypeBox_.comboBox.onChange = [this] { processor_.syncModelMemory(); updateContextualUI(); };

    // Enable Resizability and constrain aspect ratio (980 x 520 base canvas, high-accessibility default 1350 x 716)
    setResizable(true, true);
    // Same scale steps for every edition; the pedal plugin's canvas is narrower.
    const float widthRatio = editionBaseWidth() / 980.0f;
    setResizeLimits(juce::roundToInt(900 * widthRatio), 538, juce::roundToInt(2800 * widthRatio), 1674);
    getConstrainer()->setFixedAspectRatio(editionBaseWidth() / 586.0);
    setSize(juce::roundToInt(1350 * widthRatio), 807);
}

VintampedAudioProcessorEditor::~VintampedAudioProcessorEditor() {
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k)
        for (const char* id : {"pedal_bypass", "pedal_type"})
            processor_.getAPVTS().removeParameterListener(plugin_memory::slotParamId(k, id), this);
    processor_.getAPVTS().removeParameterListener("jcm800_model", this);
    processor_.getAPVTS().removeParameterListener("rig_preset", this);
    stopTimer();
    setLookAndFeel(nullptr);
}

void VintampedAudioProcessorEditor::parameterChanged(const juce::String& parameterID, float) {
    const bool pedalBypass = parameterID.endsWith("_bypass");
    juce::Component::SafePointer<VintampedAudioProcessorEditor> safeThis(this);
    juce::MessageManager::callAsync([safeThis, pedalBypass] {
        if (safeThis == nullptr) return;
        safeThis->pedalChainStrip_.refresh();
        if (pedalBypass) {
            // The switch follows the selected slot through its attachment.
            safeThis->updatePedalKnobDimming(safeThis->pedalBypassButton_.getToggleState());
            safeThis->pedalBypassButton_.repaint();
            safeThis->repaint();
        } else {
            safeThis->updateContextualUI();
        }
    });
}

void VintampedAudioProcessorEditor::bindPedalControls() {
    auto& apvts = processor_.getAPVTS();
    auto* type = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(pedalParam("pedal_type")));
    if (type == nullptr) return; // the amp plugin has no pedals
    // Detach everything from the previous slot before the controls take over new values.
    pedalTypeBox_.idAttachment.reset();
    for (auto* knob : {&pedalDriveKnob_, &pedalToneKnob_, &pedalLevelKnob_, &pedalBassKnob_, &pedalMiddleKnob_}) knob->attachment.reset();
    for (auto* button : {&pedalBypassAttachment_, &greenOD9ModAttachment_, &bbVersionAttachment_, &fuzzVersionAttachment_, &sustainVersionAttachment_,
                         &phaseVersionAttachment_, &vibeModeAttachment_})
        button->reset();

    pedalTypeBox_.idAttachment = std::make_unique<plugin_menu::ChoiceIdAttachment>(*type, pedalTypeBox_.comboBox);
    pedalDriveKnob_.attachment = std::make_unique<SliderAttachment>(apvts, pedalParam("pedal_drive"), pedalDriveKnob_.slider);
    pedalToneKnob_.attachment = std::make_unique<SliderAttachment>(apvts, pedalParam("pedal_tone"), pedalToneKnob_.slider);
    pedalLevelKnob_.attachment = std::make_unique<SliderAttachment>(apvts, pedalParam("pedal_level"), pedalLevelKnob_.slider);
    pedalBassKnob_.attachment = std::make_unique<SliderAttachment>(apvts, pedalParam("pedal_bass"), pedalBassKnob_.slider);
    pedalMiddleKnob_.attachment = std::make_unique<SliderAttachment>(apvts, pedalParam("pedal_middle"), pedalMiddleKnob_.slider);
    pedalBypassAttachment_ = attachButton(pedalParam("pedal_bypass"), pedalBypassButton_);
    greenOD9ModAttachment_ = attachButton(pedalParam("pedal_ts9_mod"), greenOD9ModToggle_);
    bbVersionAttachment_ = attachButton(pedalParam("pedal_bb_version"), bbVersionToggle_);
    fuzzVersionAttachment_ = attachButton(pedalParam("pedal_fuzz_version"), fuzzVersionToggle_);
    sustainVersionAttachment_ = attachButton(pedalParam("pedal_sustain_version"), sustainVersionToggle_);
    phaseVersionAttachment_ = attachButton(pedalParam("pedal_phase_version"), phaseVersionToggle_);
    vibeModeAttachment_ = attachButton(pedalParam("pedal_vibe_mode"), vibeModeToggle_);
    pedalTypeBox_.label.setText("PEDAL " + juce::String(processor_.editedPedalSlot + 1) + " TYPE", juce::dontSendNotification);
    pedalChainStrip_.setSelectedSlot(processor_.editedPedalSlot);
    updatePedalKnobDimming(pedalBypassButton_.getToggleState());
}

void VintampedAudioProcessorEditor::selectPedalSlot(int slot) {
    slot = std::clamp(slot, 0, plugin_memory::kNumPedalSlots - 1);
    if (slot == processor_.editedPedalSlot) return;
    processor_.editedPedalSlot = slot;
    bindPedalControls();
    updateContextualUI();
}

void VintampedAudioProcessorEditor::updatePedalKnobDimming(bool isBypassed) {
    const float alpha = isBypassed ? 0.38f : 1.0f;
    trebleBoosterKnob_.slider.setAlpha(alpha);
    trebleBoosterKnob_.label.setAlpha(alpha);
    pedalDriveKnob_.slider.setAlpha(alpha);
    pedalDriveKnob_.label.setAlpha(alpha);
    pedalToneKnob_.slider.setAlpha(alpha);
    pedalToneKnob_.label.setAlpha(alpha);
    pedalLevelKnob_.slider.setAlpha(alpha);
    pedalLevelKnob_.label.setAlpha(alpha);
    for (auto* knob : {&pedalBassKnob_, &pedalMiddleKnob_}) { knob->slider.setAlpha(alpha); knob->label.setAlpha(alpha); }
}

void VintampedAudioProcessorEditor::setupComboBox(ComboBoxControl& combo,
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

    if (paramId.isNotEmpty() && processor_.getAPVTS().getParameter(paramId) != nullptr) {
        combo.attachment = std::make_unique<ComboBoxAttachment>(
            processor_.getAPVTS(), paramId, combo.comboBox);
    }
}

template <std::size_t N>
void VintampedAudioProcessorEditor::setupGroupedComboBox(ComboBoxControl& combo,
                                                         const juce::String& paramId,
                                                         const juce::String& labelText,
                                                         const std::array<plugin_menu::Entry, N>& menu)
{
    auto* param = dynamic_cast<juce::AudioParameterChoice*>(processor_.getAPVTS().getParameter(paramId));
    if (param == nullptr) { // not part of this edition (issue #139)
        setupComboBox(combo, {}, labelText, {});
        return;
    }
    plugin_menu::fill(combo.comboBox, *param, menu);
    setupComboBox(combo, {}, labelText, {}); // look and label only; bound by item ID below
    combo.idAttachment = std::make_unique<plugin_menu::ChoiceIdAttachment>(*param, combo.comboBox);
}

void VintampedAudioProcessorEditor::setupKnob(KnobControl& knob,
                                                const juce::String& paramId,
                                                const juce::String& labelText,
                                                const juce::String& suffix)
{
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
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

    if (processor_.getAPVTS().getParameter(paramId) != nullptr)
        knob.attachment = std::make_unique<SliderAttachment>(processor_.getAPVTS(), paramId, knob.slider);
}

void VintampedAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const float scale = w / editionBaseWidth();
    const bool showPedal = plugin_edition::hasPedal(processor_.getEdition());
    const bool showAmp = plugin_edition::hasAmp(processor_.getEdition());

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
    g.drawFittedText(juce::String(plugin_edition::pluginName(processor_.getEdition())).toUpperCase(),
                     static_cast<int>(50.0f * scale), 0, static_cast<int>(std::min(350.0f * scale, w - 210.0f * scale)),
                     static_cast<int>(headerH), juce::Justification::centredLeft, 1, 0.7f);

    g.setFont(juce::Font(std::clamp(11.0f * scale, 9.0f, 15.0f), juce::Font::bold));
    g.setColour(juce::Colour(0xff8a8f99));
    g.drawText(getBuildBadge(), static_cast<int>(w - 150.0f * scale), 0, static_cast<int>(130.0f * scale), static_cast<int>(headerH), juce::Justification::centredRight);

    // =========================================================================
    // Photorealistic Amp Headunit & Stompbox Hardware Renderers (Issue 33)
    // =========================================================================
    const auto currentPreset = getCurrentRigPreset();
    const auto currentPedal = getCurrentPedalType();

    // -------------------------------------------------------------------------
    // Helper: Heavy-Duty Vintage Metal Corner Protectors (Schutzecken)
    // -------------------------------------------------------------------------
    auto drawCornerProtector = [&](float cx, float cy, int cornerIdx, juce::Colour metalCol, float cpSize) {
        // cornerIdx: 0 = Top-Left, 1 = Top-Right, 2 = Bottom-Left, 3 = Bottom-Right
        juce::Path cp;
        float r1X = 0.0f, r1Y = 0.0f, r2X = 0.0f, r2Y = 0.0f;

        if (cornerIdx == 0) { // Top-Left
            cp.startNewSubPath(cx, cy + cpSize);
            cp.lineTo(cx + cpSize * 0.42f, cy + cpSize * 0.42f);
            cp.lineTo(cx + cpSize, cy);
            cp.lineTo(cx + 6.0f * scale, cy);
            cp.addCentredArc(cx + 6.0f * scale, cy + 6.0f * scale, 6.0f * scale, 6.0f * scale, 0.0f, juce::MathConstants<float>::pi * 1.5f, juce::MathConstants<float>::pi, false);
            cp.lineTo(cx, cy + cpSize);
            cp.closeSubPath();
            r1X = cx + cpSize * 0.65f; r1Y = cy + 5.0f * scale;
            r2X = cx + 5.0f * scale;   r2Y = cy + cpSize * 0.65f;
        } else if (cornerIdx == 1) { // Top-Right
            cp.startNewSubPath(cx, cy + cpSize);
            cp.lineTo(cx - cpSize * 0.42f, cy + cpSize * 0.42f);
            cp.lineTo(cx - cpSize, cy);
            cp.lineTo(cx - 6.0f * scale, cy);
            cp.addCentredArc(cx - 6.0f * scale, cy + 6.0f * scale, 6.0f * scale, 6.0f * scale, 0.0f, 0.0f, juce::MathConstants<float>::pi * 0.5f, false);
            cp.lineTo(cx, cy + cpSize);
            cp.closeSubPath();
            r1X = cx - cpSize * 0.65f; r1Y = cy + 5.0f * scale;
            r2X = cx - 5.0f * scale;   r2Y = cy + cpSize * 0.65f;
        } else if (cornerIdx == 2) { // Bottom-Left
            cp.startNewSubPath(cx, cy - cpSize);
            cp.lineTo(cx + cpSize * 0.42f, cy - cpSize * 0.42f);
            cp.lineTo(cx + cpSize, cy);
            cp.lineTo(cx + 6.0f * scale, cy);
            cp.addCentredArc(cx + 6.0f * scale, cy - 6.0f * scale, 6.0f * scale, 6.0f * scale, 0.0f, juce::MathConstants<float>::pi, juce::MathConstants<float>::pi * 0.5f, false);
            cp.lineTo(cx, cy - cpSize);
            cp.closeSubPath();
            r1X = cx + cpSize * 0.65f; r1Y = cy - 5.0f * scale;
            r2X = cx + 5.0f * scale;   r2Y = cy - cpSize * 0.65f;
        } else { // Bottom-Right
            cp.startNewSubPath(cx, cy - cpSize);
            cp.lineTo(cx - cpSize * 0.42f, cy - cpSize * 0.42f);
            cp.lineTo(cx - cpSize, cy);
            cp.lineTo(cx - 6.0f * scale, cy);
            cp.addCentredArc(cx - 6.0f * scale, cy - 6.0f * scale, 6.0f * scale, 6.0f * scale, 0.0f, juce::MathConstants<float>::pi * 0.5f, 0.0f, false);
            cp.lineTo(cx, cy - cpSize);
            cp.closeSubPath();
            r1X = cx - cpSize * 0.65f; r1Y = cy - 5.0f * scale;
            r2X = cx - 5.0f * scale;   r2Y = cy - cpSize * 0.65f;
        }

        // 3D Metallic Gradient Fill
        g.setGradientFill(juce::ColourGradient(
            metalCol.brighter(0.40f), cx, cy - cpSize,
            metalCol.darker(0.35f), cx, cy + cpSize, false));
        g.fillPath(cp);
        g.setColour(metalCol.darker(0.60f));
        g.strokePath(cp, juce::PathStrokeType(1.0f * scale));

        // Rivet Screws
        auto drawCpScrew = [&](float sx, float sy) {
            g.setColour(juce::Colour(0xff22252a));
            g.fillEllipse(sx - 2.2f * scale, sy - 2.2f * scale, 4.4f * scale, 4.4f * scale);
            g.setColour(metalCol.brighter(0.30f));
            g.drawEllipse(sx - 2.2f * scale, sy - 2.2f * scale, 4.4f * scale, 4.4f * scale, 0.8f * scale);
            g.setColour(juce::Colour(0xff121316));
            g.drawLine(sx - 1.4f * scale, sy, sx + 1.4f * scale, sy, 0.8f * scale);
        };
        drawCpScrew(r1X, r1Y);
        drawCpScrew(r2X, r2Y);
    };

    // -------------------------------------------------------------------------
    // Helper: 1/4" Phone Input Jack Socket (Chrome hex nut + hole)
    // -------------------------------------------------------------------------
    auto drawInputJack = [&](float jx, float jy, const juce::String& jackLabel) {
        const float nutR = 7.0f * scale;
        // Hex nut outer
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xffdbe2ec), jx - nutR, jy - nutR,
            juce::Colour(0xff6a7482), jx + nutR, jy + nutR, false));
        g.fillEllipse(jx - nutR, jy - nutR, nutR * 2.0f, nutR * 2.0f);
        g.setColour(juce::Colour(0xff333842));
        g.drawEllipse(jx - nutR, jy - nutR, nutR * 2.0f, nutR * 2.0f, 1.0f * scale);

        // Washer
        const float washR = nutR * 0.72f;
        g.setColour(juce::Colour(0xff8c96a4));
        g.fillEllipse(jx - washR, jy - washR, washR * 2.0f, washR * 2.0f);

        // Jack Hole
        const float holeR = nutR * 0.44f;
        g.setColour(juce::Colour(0xff090a0d));
        g.fillEllipse(jx - holeR, jy - holeR, holeR * 2.0f, holeR * 2.0f);

        // Label above
        if (jackLabel.isNotEmpty()) {
            g.setFont(juce::Font(std::clamp(7.5f * scale, 6.5f, 9.5f), juce::Font::bold));
            g.setColour(juce::Colour(0xbbffffff));
            g.drawText(jackLabel, static_cast<int>(jx - 20.0f * scale), static_cast<int>(jy - nutR - 11.0f * scale),
                       static_cast<int>(40.0f * scale), static_cast<int>(10.0f * scale), juce::Justification::centred);
        }
    };

    // 1. Top Section: Topology & Modular Routing Card
    const float topCardX = 14.0f * scale;
    const float topCardY = 56.0f * scale;
    const float topCardW = w - 28.0f * scale;
    const float topCardH = 78.0f * scale;

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff181a1f), topCardX, topCardY, juce::Colour(0xff121316), topCardX, topCardY + topCardH, false));
    g.fillRoundedRectangle(topCardX, topCardY, topCardW, topCardH, 6.0f * scale);
    g.setColour(juce::Colour(0xff2c303a));
    g.drawRoundedRectangle(topCardX, topCardY, topCardW, topCardH, 6.0f * scale, 1.3f * scale);

    const float topTabH = 20.0f * scale;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1f2229), topCardX, topCardY, juce::Colour(0xff16171b), topCardX, topCardY + topTabH, false));
    g.fillRoundedRectangle(topCardX + 1.0f, topCardY + 1.0f, topCardW - 2.0f, topTabH, 5.0f * scale);
    g.setColour(juce::Colour(0xffd4af37));
    g.fillRoundedRectangle(topCardX + 10.0f * scale, topCardY + 5.0f * scale, 4.0f * scale, topTabH - 10.0f * scale, 2.0f * scale);
    g.setFont(juce::Font(std::clamp(10.5f * scale, 9.0f, 14.0f), juce::Font::bold));
    g.setColour(juce::Colour(0xffe2e6ed));
    g.drawText(!showAmp ? "PEDAL" : !showPedal ? "AMP & CABINET" : "AMP, PEDAL & CABINET", static_cast<int>(topCardX + 20.0f * scale), static_cast<int>(topCardY), static_cast<int>(topCardW - 30.0f * scale), static_cast<int>(topTabH), juce::Justification::centredLeft);

    // 2. Lower 2 Sections: Stompbox Pedal (left) + Photorealistic Headunit (right)
    const float lowerCardY = 140.0f * scale;
    // The narrow pedal plugin needs a taller footer for its build line.
    const float lowerCardH = h - lowerCardY - (showAmp ? 80.0f : 120.0f) * scale;
    // The pedal's own card starts below the strip with the pedal chain.
    const float pedalCardY = lowerCardY + 48.0f * scale;
    const float pedalCardH = lowerCardH - 48.0f * scale;

    // The pedal and amp plugins (issue #139) show only their own card, full width.
    const float cardPedalW = !showPedal ? 0.0f : !showAmp ? topCardW
                           : std::clamp((topCardW - 14.0f * scale) * 0.25f, 210.0f * scale, 310.0f * scale);
    const float cardAmpW = !showAmp ? 0.0f : !showPedal ? topCardW : topCardW - cardPedalW - 14.0f * scale;

    const float cardPedalX = topCardX;
    const float cardAmpX = showPedal ? cardPedalX + cardPedalW + 14.0f * scale : topCardX;

    // =========================================================================
    // SECTION A: Authentically Modeled Stompbox Pedal (Die-Cast Enclosure)
    // =========================================================================
    if (showPedal) {
        // 1. Die-Cast Metal Chassis Outer Enclosure
        g.setGradientFill(juce::ColourGradient(getPedalBgTop(), cardPedalX, pedalCardY, getPedalBgBottom(), cardPedalX, pedalCardY + pedalCardH, false));
        g.fillRoundedRectangle(cardPedalX, pedalCardY, cardPedalW, pedalCardH, 8.0f * scale);

        // Highlight top/left, Shadow bottom/right
        g.setColour(juce::Colour(0x38ffffff));
        g.drawRoundedRectangle(cardPedalX + 1.0f, pedalCardY + 1.0f, cardPedalW - 2.0f, pedalCardH - 2.0f, 7.5f * scale, 1.2f * scale);
        g.setColour(getPedalBorderColour());
        g.drawRoundedRectangle(cardPedalX, pedalCardY, cardPedalW, pedalCardH, 8.0f * scale, 1.5f * scale);

        // 2. Pedal Top Header Tab Pill
        const float pTabH = 22.0f * scale;
        g.setGradientFill(juce::ColourGradient(getPedalPillTop(), cardPedalX, pedalCardY, getPedalPillBottom(), cardPedalX, pedalCardY + pTabH, false));
        g.fillRoundedRectangle(cardPedalX + 2.0f, pedalCardY + 2.0f, cardPedalW - 4.0f, pTabH, 6.0f * scale);

        // Pedal Accent Tag
        g.setColour(getPedalSectionAccent());
        g.fillRoundedRectangle(cardPedalX + 10.0f * scale, pedalCardY + 5.0f * scale, 4.0f * scale, pTabH - 10.0f * scale, 2.0f * scale);

        // Pedal Title (Full width of header pill, prevents truncation and overlap)
        g.setFont(juce::Font(std::clamp(10.0f * scale, 8.5f, 13.0f), juce::Font::bold));
        g.setColour(juce::Colour(0xffe8edf5));
        g.drawText(showAmp ? getPedalSectionTitle() : getPedalSectionTitle().fromFirstOccurrenceOf(". ", false, false), static_cast<int>(cardPedalX + 18.0f * scale), static_cast<int>(pedalCardY), static_cast<int>(cardPedalW - 24.0f * scale), static_cast<int>(pTabH), juce::Justification::centredLeft);

        // 3. Faceted "ON" Status LED Indicator (Faceted chrome bezel + glowing ruby jewel lens)
        const bool isPedalBypassed = pedalBypassButton_.getToggleState();
        const bool isPedalActive = !isPedalBypassed;
        const float ledCenterX = cardPedalX + cardPedalW * 0.5f;
        const float ledCenterY = pedalCardY + pTabH + 11.0f * scale;
        const float ledR = 5.5f * scale;

        // Bezel
        g.setColour(juce::Colour(0xff1a1c20));
        g.fillEllipse(ledCenterX - ledR - 2.5f * scale, ledCenterY - ledR - 2.5f * scale, (ledR + 2.5f * scale) * 2.0f, (ledR + 2.5f * scale) * 2.0f);
        g.setColour(juce::Colour(0xff8a929e));
        g.drawEllipse(ledCenterX - ledR - 2.5f * scale, ledCenterY - ledR - 2.5f * scale, (ledR + 2.5f * scale) * 2.0f, (ledR + 2.5f * scale) * 2.0f, 1.2f * scale);

        if (isPedalActive) {
            // Radiant Red Bloom
            g.setColour(juce::Colour(0x66ff2211));
            g.fillEllipse(ledCenterX - ledR * 2.0f, ledCenterY - ledR * 2.0f, ledR * 4.0f, ledR * 4.0f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xffff9988), ledCenterX - 1.5f * scale, ledCenterY - 1.5f * scale, juce::Colour(0xffbb1205), ledCenterX, ledCenterY + ledR, true));
            g.fillEllipse(ledCenterX - ledR, ledCenterY - ledR, ledR * 2.0f, ledR * 2.0f);
            g.setColour(juce::Colour(0xaaffffff));
            g.fillEllipse(ledCenterX - ledR * 0.5f, ledCenterY - ledR * 0.5f, ledR * 0.6f, ledR * 0.4f);
        } else {
            // Smoked Ruby (Off)
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a100d), ledCenterX, ledCenterY - ledR, juce::Colour(0xff180504), ledCenterX, ledCenterY + ledR, false));
            g.fillEllipse(ledCenterX - ledR, ledCenterY - ledR, ledR * 2.0f, ledR * 2.0f);
        }

        // "ON" silkscreen label
        g.setFont(juce::Font(std::clamp(8.5f * scale, 7.5f, 11.0f), juce::Font::bold));
        g.setColour(isPedalActive ? juce::Colour(0xffff5533) : juce::Colour(0x88ffffff));
        g.drawText("ON", static_cast<int>(ledCenterX - 30.0f * scale), static_cast<int>(ledCenterY + ledR + 2.0f * scale), static_cast<int>(60.0f * scale), static_cast<int>(10.0f * scale), juce::Justification::centred);

        // 4. Recessed Control Faceplate / Knob Bay (Sunken into pedal body)
        const float pBayX = cardPedalX + 10.0f * scale;
        const float pBayY = pedalCardY + pTabH + 28.0f * scale;
        const float pBayW = cardPedalW - 20.0f * scale;
        const float pBayH = std::clamp(135.0f * scale, 115.0f, 160.0f);

        // Bay Background Gradient per pedal
        juce::Colour bayTopCol(0xff181a1e);
        juce::Colour bayBotCol(0xff0d0e10);
        if (currentPedal == dsp::circuits::PedalType::GreenOD9) {
            bayTopCol = juce::Colour(0xff16261c);
            bayBotCol = juce::Colour(0xff0e1711);
        } else if (currentPedal == dsp::circuits::PedalType::YellowAsymOD) {
            bayTopCol = juce::Colour(0xff22242a);
            bayBotCol = juce::Colour(0xff121316);
        } else if (currentPedal == dsp::circuits::PedalType::BritBluesOD) {
            bayTopCol = juce::Colour(0xff1e2024);
            bayBotCol = juce::Colour(0xff0f1012);
        }

        g.setGradientFill(juce::ColourGradient(bayTopCol, pBayX, pBayY, bayBotCol, pBayX, pBayY + pBayH, false));
        g.fillRoundedRectangle(pBayX, pBayY, pBayW, pBayH, 4.0f * scale);

        // 3D Inner Drop Shadow on recessed bay (top overhang)
        g.setGradientFill(juce::ColourGradient(juce::Colour(0x99000000), pBayX, pBayY, juce::Colour(0x00000000), pBayX, pBayY + 12.0f * scale, false));
        g.fillRect(pBayX, pBayY, pBayW, 12.0f * scale);

        // Framing border
        if (currentPedal == dsp::circuits::PedalType::BritBluesOD) {
            g.setColour(juce::Colour(0x88d4af37)); // Gold pinstripe
            g.drawRoundedRectangle(pBayX, pBayY, pBayW, pBayH, 4.0f * scale, 1.2f * scale);
        } else {
            g.setColour(juce::Colour(0x44ffffff));
            g.drawRoundedRectangle(pBayX, pBayY, pBayW, pBayH, 4.0f * scale, 1.0f * scale);
        }

        // 5. Dividing Cast Ridge / Step between Knob Bay and Footswitch
        const float ridgeY = pBayY + pBayH + 4.0f * scale;
        g.setColour(juce::Colour(0x66000000));
        g.drawHorizontalLine(static_cast<int>(ridgeY), cardPedalX + 8.0f * scale, cardPedalX + cardPedalW - 8.0f * scale);
        g.setColour(juce::Colour(0x33ffffff));
        g.drawHorizontalLine(static_cast<int>(ridgeY + 1.0f * scale), cardPedalX + 8.0f * scale, cardPedalX + cardPedalW - 8.0f * scale);

        // 6. Pedal Corner Screws
        auto drawPedalScrew = [&](float sx, float sy) {
            g.setColour(juce::Colour(0xff22252a));
            g.fillEllipse(sx - 3.0f * scale, sy - 3.0f * scale, 6.0f * scale, 6.0f * scale);
            g.setColour(juce::Colour(0xff606674));
            g.drawEllipse(sx - 3.0f * scale, sy - 3.0f * scale, 6.0f * scale, 6.0f * scale, 0.8f * scale);
            g.setColour(juce::Colour(0xff121316));
            g.drawLine(sx - 2.0f * scale, sy, sx + 2.0f * scale, sy, 0.8f * scale);
        };
        drawPedalScrew(cardPedalX + 8.0f * scale, pedalCardY + 8.0f * scale);
        drawPedalScrew(cardPedalX + cardPedalW - 8.0f * scale, pedalCardY + 8.0f * scale);
        drawPedalScrew(cardPedalX + 8.0f * scale, pedalCardY + pedalCardH - 8.0f * scale);
        drawPedalScrew(cardPedalX + cardPedalW - 8.0f * scale, pedalCardY + pedalCardH - 8.0f * scale);
    }

    // =========================================================================
    // SECTION B: Photorealistic Amplifier Headunit (Tolex Frame + Recessed Faceplate)
    // =========================================================================
    if (showAmp) {
        // ---------------------------------------------------------------------
        // 1. Heavy Wooden Cabinet Outer Shell (Tolex / Tweed Covered Housing)
        // ---------------------------------------------------------------------
        // Authentic vintage head / combo cabinet proportions
        const float frameTop = 46.0f * scale;
        const float faceH = std::clamp(172.0f * scale, 140.0f, 205.0f);
        const float frameSide = 20.0f * scale;

        const float faceX = cardAmpX + frameSide;
        const float faceY = lowerCardY + frameTop;
        const float faceW = cardAmpW - frameSide * 2.0f;

        // Lower cabinet section (Speaker Baffle / Grille Cloth / Skirt)
        const float lowerBaffleY = faceY + faceH;
        const float lowerBaffleH = (lowerCardY + lowerCardH) - lowerBaffleY;

        // Base Cabinet Shell Fill
        if (plugin_amp::hasTweedLook(currentPreset)) {
            // '59 Tweed: Lacquered Honey-Amber Woven Tweed Fabric
            g.setGradientFill(juce::ColourGradient(
                juce::Colour(0xffd8a856), cardAmpX, lowerCardY,
                juce::Colour(0xff986c26), cardAmpX, lowerCardY + lowerCardH, false));
            g.fillRoundedRectangle(cardAmpX, lowerCardY, cardAmpW, lowerCardH, 8.0f * scale);

            // Tweed Herringbone Twill Weave Diagonal Texture
            g.saveState();
            g.reduceClipRegion(cardAmpX, lowerCardY, cardAmpW, lowerCardH);
            g.setColour(juce::Colour(0x1e362208));
            for (float diag = -lowerCardH; diag < cardAmpW + lowerCardH; diag += 8.0f * scale) {
                g.drawLine(cardAmpX + diag, lowerCardY, cardAmpX + diag + lowerCardH, lowerCardY + lowerCardH, 1.2f * scale);
            }
            g.setColour(juce::Colour(0x14fffae0));
            for (float diag = -lowerCardH; diag < cardAmpW + lowerCardH; diag += 8.0f * scale) {
                g.drawLine(cardAmpX + diag + lowerCardH, lowerCardY, cardAmpX + diag, lowerCardY + lowerCardH, 0.8f * scale);
            }
            g.restoreState();
        } else if ((currentPreset == dsp::circuits::RigPreset::Blackface65 || currentPreset == dsp::circuits::RigPreset::Blackface65_1x10 || currentPreset == dsp::circuits::RigPreset::SolidState85_1x10)) {
            // '65 Blackface: Rough Levant Jet-Black Tolex
            g.setGradientFill(juce::ColourGradient(
                juce::Colour(0xff22252b), cardAmpX, lowerCardY,
                juce::Colour(0xff0d0e11), cardAmpX, lowerCardY + lowerCardH, false));
            g.fillRoundedRectangle(cardAmpX, lowerCardY, cardAmpW, lowerCardH, 8.0f * scale);

            // Subtle Levant grain stippling
            g.saveState();
            g.reduceClipRegion(cardAmpX, lowerCardY, cardAmpW, lowerCardH);
            g.setColour(juce::Colour(0x0cffffff));
            for (float ty = lowerCardY; ty < lowerCardY + lowerCardH; ty += 4.0f * scale) {
                g.drawHorizontalLine(static_cast<int>(ty), cardAmpX, cardAmpX + cardAmpW);
            }
            g.restoreState();
        } else if (currentPreset == dsp::circuits::RigPreset::BritKT66_62 || currentPreset == dsp::circuits::RigPreset::BritKT66_65 || currentPreset == dsp::circuits::RigPreset::BritEL34_69 || currentPreset == dsp::circuits::RigPreset::BritLeadHighGain) {
            // Brit amps: Heavy Elephant Black Tolex
            g.setGradientFill(juce::ColourGradient(
                juce::Colour(0xff262930), cardAmpX, lowerCardY,
                juce::Colour(0xff0e1012), cardAmpX, lowerCardY + lowerCardH, false));
            g.fillRoundedRectangle(cardAmpX, lowerCardY, cardAmpW, lowerCardH, 8.0f * scale);
        } else {
            // Class-A 30: Vintage Dark Pebble Tolex
            g.setGradientFill(juce::ColourGradient(
                juce::Colour(0xff24262c), cardAmpX, lowerCardY,
                juce::Colour(0xff0d0e10), cardAmpX, lowerCardY + lowerCardH, false));
            g.fillRoundedRectangle(cardAmpX, lowerCardY, cardAmpW, lowerCardH, 8.0f * scale);
        }

        // ---------------------------------------------------------------------
        // 1b. Vintage Leather Strap Handle (Center top cabinet)
        // ---------------------------------------------------------------------
        const juce::Colour cpMetal = ((currentPreset == dsp::circuits::RigPreset::Blackface65 || currentPreset == dsp::circuits::RigPreset::Blackface65_1x10 || currentPreset == dsp::circuits::RigPreset::SolidState85_1x10))
            ? juce::Colour(0xffccd5e2)  // Chrome
            : (plugin_amp::hasTweedLook(currentPreset))
                ? juce::Colour(0xffd4aa55)  // Tweed Brass/Gold
                : juce::Colour(0xffc5a04e); // Brass Gold

        const float handleW = std::clamp(170.0f * scale, 130.0f, 220.0f);
        const float handleH = 14.0f * scale;
        const float handleX = cardAmpX + (cardAmpW - handleW) * 0.5f;
        const float handleY = lowerCardY + (frameTop - handleH) * 0.5f;

        // Leather strap shadow
        g.setColour(juce::Colour(0x55000000));
        g.fillRoundedRectangle(handleX + 1.0f, handleY + 2.0f, handleW, handleH, 3.0f * scale);

        // Leather strap body
        const juce::Colour handleTop = (plugin_amp::hasTweedLook(currentPreset))
            ? juce::Colour(0xff6a4218) : juce::Colour(0xff2a2b30);
        const juce::Colour handleBot = (plugin_amp::hasTweedLook(currentPreset))
            ? juce::Colour(0xff3c220a) : juce::Colour(0xff121316);
        g.setGradientFill(juce::ColourGradient(handleTop, handleX, handleY, handleBot, handleX, handleY + handleH, false));
        g.fillRoundedRectangle(handleX, handleY, handleW, handleH, 3.0f * scale);

        // Leather stitching lines
        g.setColour(plugin_amp::hasTweedLook(currentPreset) ? juce::Colour(0x77d8a856) : juce::Colour(0x558a93a2));
        g.drawHorizontalLine(static_cast<int>(handleY + 2.0f * scale), handleX + 18.0f * scale, handleX + handleW - 18.0f * scale);
        g.drawHorizontalLine(static_cast<int>(handleY + handleH - 3.0f * scale), handleX + 18.0f * scale, handleX + handleW - 18.0f * scale);

        // Handle metal end caps / mounting brackets
        auto drawHandleMount = [&](float mx) {
            const float mw = 14.0f * scale;
            const float mh = handleH + 4.0f * scale;
            const float my = handleY - 2.0f * scale;
            g.setColour(juce::Colour(0x60000000));
            g.fillRoundedRectangle(mx + 1.0f, my + 1.5f, mw, mh, 2.0f * scale);
            g.setGradientFill(juce::ColourGradient(cpMetal.brighter(0.3f), mx, my, cpMetal.darker(0.3f), mx, my + mh, false));
            g.fillRoundedRectangle(mx, my, mw, mh, 2.0f * scale);
            g.setColour(juce::Colour(0x44000000));
            g.drawRoundedRectangle(mx, my, mw, mh, 2.0f * scale, 0.8f * scale);
            // Center rivet
            g.setColour(juce::Colour(0xff1a1c20));
            g.fillEllipse(mx + mw * 0.5f - 1.5f * scale, my + mh * 0.5f - 1.5f * scale, 3.0f * scale, 3.0f * scale);
        };
        drawHandleMount(handleX);
        drawHandleMount(handleX + handleW - 14.0f * scale);

        // ---------------------------------------------------------------------
        // 1c. Lower Cabinet Section (Speaker Baffle / Grille Cloth & Nameplate)
        // ---------------------------------------------------------------------
        const juce::Colour pipingCol = ((currentPreset == dsp::circuits::RigPreset::Blackface65 || currentPreset == dsp::circuits::RigPreset::Blackface65_1x10 || currentPreset == dsp::circuits::RigPreset::SolidState85_1x10))
            ? juce::Colour(0xddced6e2) // Silver/White
            : (plugin_amp::hasTweedLook(currentPreset))
                ? juce::Colour(0xaa78501e) // Tweed dark leather piping
                : juce::Colour(0xffd4af37); // Gold

        // Horizontal dividing piping bead separating faceplate from lower baffle
        g.setColour(pipingCol);
        g.drawHorizontalLine(static_cast<int>(lowerBaffleY + 1.0f * scale), cardAmpX + 4.0f * scale, cardAmpX + cardAmpW - 4.0f * scale);

        const float bafX = cardAmpX + frameSide;
        const float bafY = lowerBaffleY + 6.0f * scale;
        const float bafW = faceW;
        const float bafH = lowerBaffleH - 18.0f * scale;

        if (bafH > 24.0f * scale) {
            if (plugin_amp::hasTweedLook(currentPreset)) {
                // Tweed oxblood / gold stripe grille cloth
                g.setGradientFill(juce::ColourGradient(
                    juce::Colour(0xff50341c), bafX, bafY,
                    juce::Colour(0xff2a180a), bafX, bafY + bafH, false));
                g.fillRoundedRectangle(bafX, bafY, bafW, bafH, 3.0f * scale);

                g.saveState();
                g.reduceClipRegion(bafX, bafY, bafW, bafH);
                g.setColour(juce::Colour(0x24ffd770));
                for (float gx = bafX; gx < bafX + bafW; gx += 6.5f * scale) {
                    g.drawVerticalLine(static_cast<int>(gx), bafY, bafY + bafH);
                }
                g.restoreState();

                // Subtle inner shadow
                g.setColour(juce::Colour(0x55000000));
                g.drawRoundedRectangle(bafX, bafY, bafW, bafH, 3.0f * scale, 1.5f * scale);
            } else if ((currentPreset == dsp::circuits::RigPreset::Blackface65 || currentPreset == dsp::circuits::RigPreset::Blackface65_1x10 || currentPreset == dsp::circuits::RigPreset::SolidState85_1x10)) {
                // Silver sparkle grille cloth with turquoise thread
                g.setGradientFill(juce::ColourGradient(
                    juce::Colour(0xff2e343d), bafX, bafY,
                    juce::Colour(0xff181b20), bafX, bafY + bafH, false));
                g.fillRoundedRectangle(bafX, bafY, bafW, bafH, 3.0f * scale);

                g.saveState();
                g.reduceClipRegion(bafX, bafY, bafW, bafH);
                g.setColour(juce::Colour(0x28a6c8e0)); // Silver/cyan sparkle thread
                for (float gx = bafX; gx < bafX + bafW; gx += 4.5f * scale) {
                    g.drawVerticalLine(static_cast<int>(gx), bafY, bafY + bafH);
                }
                g.setColour(juce::Colour(0x18ffffff));
                for (float gy = bafY; gy < bafY + bafH; gy += 4.5f * scale) {
                    g.drawHorizontalLine(static_cast<int>(gy), bafX, bafX + bafW);
                }
                g.restoreState();

            } else if (currentPreset == dsp::circuits::RigPreset::BritKT66_62 || currentPreset == dsp::circuits::RigPreset::BritKT66_65 || currentPreset == dsp::circuits::RigPreset::BritEL34_69 || currentPreset == dsp::circuits::RigPreset::BritLeadHighGain) {
                // Basketweave / salt-and-pepper cloth
                g.setGradientFill(juce::ColourGradient(
                    juce::Colour(0xff22252a), bafX, bafY,
                    juce::Colour(0xff101114), bafX, bafY + bafH, false));
                g.fillRoundedRectangle(bafX, bafY, bafW, bafH, 3.0f * scale);

                g.saveState();
                g.reduceClipRegion(bafX, bafY, bafW, bafH);
                g.setColour(juce::Colour(0x1a8f95a0));
                for (float gx = bafX; gx < bafX + bafW; gx += 5.0f * scale) {
                    g.drawVerticalLine(static_cast<int>(gx), bafY, bafY + bafH);
                }
                for (float gy = bafY; gy < bafY + bafH; gy += 5.0f * scale) {
                    g.drawHorizontalLine(static_cast<int>(gy), bafX, bafX + bafW);
                }
                g.restoreState();

            } else {
                // Brown & gold diamond cloth
                g.setGradientFill(juce::ColourGradient(
                    juce::Colour(0xff3b2416), bafX, bafY,
                    juce::Colour(0xff1c1009), bafX, bafY + bafH, false));
                g.fillRoundedRectangle(bafX, bafY, bafW, bafH, 3.0f * scale);

                g.saveState();
                g.reduceClipRegion(bafX, bafY, bafW, bafH);
                g.setColour(juce::Colour(0x30d8a856));
                const float dStep = 16.0f * scale;
                for (float dx = -bafH; dx < bafW + bafH; dx += dStep) {
                    g.drawLine(bafX + dx, bafY, bafX + dx + bafH, bafY + bafH, 1.2f * scale);
                    g.drawLine(bafX + dx + bafH, bafY, bafX + dx, bafY + bafH, 1.2f * scale);
                }
                g.restoreState();

            }

            // Own product nameplate, identical for every amp (no manufacturer logo)
            const float plateH = std::clamp(16.0f * scale, 13.0f, 22.0f);
            const float plateW = plateH * 6.2f;
            const float plateX = bafX + bafW - plateW - 14.0f * scale;
            const float plateY = bafY + bafH - plateH - 10.0f * scale;
            g.setColour(juce::Colour(0x66000000));
            g.fillRoundedRectangle(plateX + 1.0f, plateY + 1.5f, plateW, plateH, 2.5f * scale);
            g.setGradientFill(juce::ColourGradient(
                juce::Colour(0xff2a2d33), plateX, plateY,
                juce::Colour(0xff15171a), plateX, plateY + plateH, false));
            g.fillRoundedRectangle(plateX, plateY, plateW, plateH, 2.5f * scale);
            g.setColour(juce::Colour(0xff6e7684));
            g.drawRoundedRectangle(plateX, plateY, plateW, plateH, 2.5f * scale, 1.0f * scale);
            g.setColour(juce::Colour(0xffd9dde4));
            g.setFont(juce::Font(plateH * 0.62f, juce::Font::bold).withExtraKerningFactor(0.18f));
            g.drawText(kProductPlateText, juce::Rectangle<float>(plateX, plateY, plateW, plateH), juce::Justification::centred, false);
        }

        // Cabinet bottom rubber/metal feet
        auto drawCabinetFoot = [&](float fx) {
            const float footW = 28.0f * scale;
            const float footH = 6.0f * scale;
            const float fy = lowerCardY + lowerCardH - footH;
            g.setColour(juce::Colour(0x66000000));
            g.fillRoundedRectangle(fx - footW * 0.5f + 1.0f, fy + 1.0f, footW, footH, 2.0f * scale);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2b2e34), fx, fy, juce::Colour(0xff141518), fx, fy + footH, false));
            g.fillRoundedRectangle(fx - footW * 0.5f, fy, footW, footH, 2.0f * scale);
            g.setColour(juce::Colour(0xff444852));
            g.drawRoundedRectangle(fx - footW * 0.5f, fy, footW, footH, 2.0f * scale, 0.8f * scale);
        };
        drawCabinetFoot(cardAmpX + 48.0f * scale);
        drawCabinetFoot(cardAmpX + cardAmpW - 48.0f * scale);

        // ---------------------------------------------------------------------
        // 1d. Decorative Piping Framing the Recessed Faceplate Opening
        // ---------------------------------------------------------------------
        g.setColour(pipingCol);
        g.drawRoundedRectangle(faceX - 2.0f * scale, faceY - 2.0f * scale,
                                faceW + 4.0f * scale, faceH + 4.0f * scale,
                                4.0f * scale, 1.4f * scale);

        // Outer cabinet frame 3D lighting (Top light highlight, bottom shadow)
        g.setColour(juce::Colour(0x33ffffff));
        g.drawRoundedRectangle(cardAmpX + 1.0f, lowerCardY + 1.0f, cardAmpW - 2.0f, lowerCardH - 2.0f, 7.5f * scale, 1.2f * scale);
        g.setColour(getAmpBorderColour());
        g.drawRoundedRectangle(cardAmpX, lowerCardY, cardAmpW, lowerCardH, 8.0f * scale, 1.5f * scale);

        // ---------------------------------------------------------------------
        // 2. Heavy-Duty Metal Corner Protectors on Cabinet (Schutzecken)
        // ---------------------------------------------------------------------
        const float cpSize = 30.0f * scale;

        drawCornerProtector(cardAmpX, lowerCardY, 0, cpMetal, cpSize);                     // Top-Left
        drawCornerProtector(cardAmpX + cardAmpW, lowerCardY, 1, cpMetal, cpSize);          // Top-Right
        drawCornerProtector(cardAmpX, lowerCardY + lowerCardH, 2, cpMetal, cpSize);        // Bottom-Left
        drawCornerProtector(cardAmpX + cardAmpW, lowerCardY + lowerCardH, 3, cpMetal, cpSize); // Bottom-Right

        // ---------------------------------------------------------------------
        // 3. Recessed Amplifier Faceplate (Sunken into wooden cabinet)
        // ---------------------------------------------------------------------
        // Faceplate Base Material Gradient
        g.setGradientFill(juce::ColourGradient(getAmpBgTop(), faceX, faceY, getAmpBgBottom(), faceX, faceY + faceH, false));
        g.fillRoundedRectangle(faceX, faceY, faceW, faceH, 3.0f * scale);

        // Faceplate Specific Authentic Materials
        if (plugin_amp::hasTweedLook(currentPreset)) {
            // '59 Tweed: High-Gloss Polished Chrome Mirror Finish
            g.setGradientFill(juce::ColourGradient(
                juce::Colour(0xbbeff3f8), faceX, faceY,
                juce::Colour(0x33ffffff), faceX, faceY + 50.0f * scale, false));
            g.fillRect(faceX, faceY, faceW, 45.0f * scale);

            // Chrome specular reflection lines
            g.setColour(juce::Colour(0x55ffffff));
            g.drawHorizontalLine(static_cast<int>(faceY + 2.0f * scale), faceX, faceX + faceW);
            g.drawHorizontalLine(static_cast<int>(faceY + 46.0f * scale), faceX, faceX + faceW);
        } else if ((currentPreset == dsp::circuits::RigPreset::Blackface65 || currentPreset == dsp::circuits::RigPreset::Blackface65_1x10 || currentPreset == dsp::circuits::RigPreset::SolidState85_1x10)) {
            // '65 Blackface: Thin Silver Framing Pinstripe Enclosure Line
            g.setColour(juce::Colour(0xff687484));
            g.drawRoundedRectangle(faceX + 3.0f * scale, faceY + 3.0f * scale, faceW - 6.0f * scale, faceH - 6.0f * scale, 2.0f * scale, 1.0f * scale);

            // Bottom silver chassis molding strip
            const float bStripH = 7.0f * scale;
            const float bStripY = faceY + faceH - bStripH - 3.0f * scale;
            g.setGradientFill(juce::ColourGradient(
                juce::Colour(0xffccd5e2), faceX, bStripY,
                juce::Colour(0xff6e7888), faceX, bStripY + bStripH, false));
            g.fillRoundedRectangle(faceX + 4.0f * scale, bStripY, faceW - 8.0f * scale, bStripH, 1.5f * scale);
        } else if (currentPreset == dsp::circuits::RigPreset::BritKT66_62 || currentPreset == dsp::circuits::RigPreset::BritKT66_65 || currentPreset == dsp::circuits::RigPreset::BritEL34_69 || currentPreset == dsp::circuits::RigPreset::BritLeadHighGain) {
            // Gold Faceplate Brushed Metallic Vertical Grain Lines
            g.saveState();
            g.reduceClipRegion(faceX, faceY, faceW, faceH);
            g.setColour(juce::Colour(0x12ffffff));
            for (float bx = faceX; bx < faceX + faceW; bx += 3.5f * scale) {
                g.drawVerticalLine(static_cast<int>(bx), faceY, faceY + faceH);
            }
            g.restoreState();

            // Gold edge pinstripes
            g.setColour(juce::Colour(0x99e0ba55));
            g.drawHorizontalLine(static_cast<int>(faceY + 3.0f * scale), faceX + 4.0f * scale, faceX + faceW - 4.0f * scale);
            g.drawHorizontalLine(static_cast<int>(faceY + faceH - 5.0f * scale), faceX + 4.0f * scale, faceX + faceW - 4.0f * scale);
        } else if (currentPreset == dsp::circuits::RigPreset::ClassA30Chime
                   || currentPreset == dsp::circuits::RigPreset::ClassA15EF86) {
            // Burgundy Diamond Pattern
            g.saveState();
            g.reduceClipRegion(faceX, faceY, faceW, faceH);
            g.setColour(juce::Colour(0x18cfb53b));
            const float diamondStep = 18.0f * scale;
            for (float dx = -faceH; dx < faceW + faceH; dx += diamondStep) {
                g.drawLine(faceX + dx, faceY, faceX + dx + faceH * 0.5f, faceY + faceH, 1.0f * scale);
                g.drawLine(faceX + dx + faceH * 0.5f, faceY, faceX + dx, faceY + faceH, 1.0f * scale);
            }
            g.restoreState();

            // Double Gold Trim Lines
            g.setColour(juce::Colour(0xddcfb53b));
            g.drawHorizontalLine(static_cast<int>(faceY + 3.0f * scale), faceX + 4.0f * scale, faceX + faceW - 4.0f * scale);
            g.drawHorizontalLine(static_cast<int>(faceY + 6.0f * scale), faceX + 4.0f * scale, faceX + faceW - 4.0f * scale);
            g.drawHorizontalLine(static_cast<int>(faceY + faceH - 5.0f * scale), faceX + 4.0f * scale, faceX + faceW - 4.0f * scale);
            g.drawHorizontalLine(static_cast<int>(faceY + faceH - 8.0f * scale), faceX + 4.0f * scale, faceX + faceW - 4.0f * scale);
        }

        // ---------------------------------------------------------------------
        // 4. Optical 3D Inset Shadows (Cabinet Overhang onto Recessed Faceplate)
        // ---------------------------------------------------------------------
        // Top Deep Drop Shadow
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xee000000), faceX, faceY,
            juce::Colour(0x00000000), faceX, faceY + 22.0f * scale, false));
        g.fillRect(faceX, faceY, faceW, 22.0f * scale);

        // Left Inner Drop Shadow
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0x99000000), faceX, faceY,
            juce::Colour(0x00000000), faceX + 14.0f * scale, faceY, false));
        g.fillRect(faceX, faceY, 14.0f * scale, faceH);

        // Right Inner Drop Shadow
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0x99000000), faceX + faceW, faceY,
            juce::Colour(0x00000000), faceX + faceW - 14.0f * scale, faceY, false));
        g.fillRect(faceX + faceW - 14.0f * scale, faceY, 14.0f * scale, faceH);

        // Bottom Reflection Line
        g.setColour(juce::Colour(0x35ffffff));
        g.drawHorizontalLine(static_cast<int>(faceY + faceH - 1.0f), faceX, faceX + faceW);

        // ---------------------------------------------------------------------
        // 5. Faceplate Header Pill, Titles & Vintage Hardware Elements
        // ---------------------------------------------------------------------
        const float fTabH = 22.0f * scale;
        g.setGradientFill(juce::ColourGradient(getAmpPillTop(), faceX, faceY, getAmpPillBottom(), faceX, faceY + fTabH, false));
        g.fillRoundedRectangle(faceX + 1.0f, faceY + 1.0f, faceW - 2.0f, fTabH, 2.0f * scale);

        // Amp Model Accent Tag
        g.setColour(getAmpChassisAccent());
        g.fillRoundedRectangle(faceX + 8.0f * scale, faceY + 5.0f * scale, 4.0f * scale, fTabH - 10.0f * scale, 2.0f * scale);

        // Faceplate Model Title
        g.setFont(juce::Font(std::clamp(10.5f * scale, 8.5f, 14.0f), juce::Font::bold));
        g.setColour(juce::Colour(0xffe8edf5));
        g.drawText(showPedal ? getAmpSectionTitle() : getAmpSectionTitle().fromFirstOccurrenceOf(". ", false, false), static_cast<int>(faceX + 18.0f * scale), static_cast<int>(faceY), static_cast<int>(faceW * 0.52f), static_cast<int>(fTabH), juce::Justification::centredLeft);

        g.setFont(juce::Font(std::clamp(9.0f * scale, 7.5f, 12.0f), juce::Font::bold));
        g.setColour(getAmpChassisAccent().withAlpha(0.90f));
        g.drawText(getAmpSectionSubtitle(), static_cast<int>(faceX + faceW * 0.52f), static_cast<int>(faceY), static_cast<int>(faceW * 0.48f - 65.0f * scale), static_cast<int>(fTabH), juce::Justification::centredRight);

        // ---------------------------------------------------------------------
        // 6. Vintage 1/4" Input Jacks & Pilot Jewel Lamp on Faceplate (Right side)
        // ---------------------------------------------------------------------
        const float jackY = faceY + fTabH * 0.5f;
        drawInputJack(faceX + faceW - 55.0f * scale, jackY, "");
        drawInputJack(faceX + faceW - 38.0f * scale, jackY, "");

        const float ampJewelX = faceX + faceW - 18.0f * scale;
        const float ampJewelY = faceY + fTabH * 0.5f;
        const float ampJewelR = 7.0f * scale;

        // Radiant Jewel Glow Bloom
        const juce::Colour glowCol = (plugin_amp::hasTweedLook(currentPreset) || currentPreset == dsp::circuits::RigPreset::ClassA30Chime || currentPreset == dsp::circuits::RigPreset::ClassA15EF86)
            ? juce::Colour(0x66f5a623) // Amber Glow
            : juce::Colour(0x66ff2211); // Ruby Red Glow

        g.setGradientFill(juce::ColourGradient(glowCol, ampJewelX, ampJewelY, juce::Colour(0x00ff2211), ampJewelX + ampJewelR * 2.2f, ampJewelY + ampJewelR * 2.2f, true));
        g.fillEllipse(ampJewelX - ampJewelR * 2.0f, ampJewelY - ampJewelR * 2.0f, ampJewelR * 4.0f, ampJewelR * 4.0f);

        // Chrome/Brass Faceted Bezel Ring
        g.setColour(juce::Colour(0xff22252a));
        g.fillEllipse(ampJewelX - ampJewelR - 2.5f * scale, ampJewelY - ampJewelR - 2.5f * scale, (ampJewelR + 2.5f * scale) * 2.0f, (ampJewelR + 2.5f * scale) * 2.0f);
        g.setColour(juce::Colour(0xff9aa0a6));
        g.drawEllipse(ampJewelX - ampJewelR - 2.5f * scale, ampJewelY - ampJewelR - 2.5f * scale, (ampJewelR + 2.5f * scale) * 2.0f, (ampJewelR + 2.5f * scale) * 2.0f, 1.2f * scale);

        // Faceted Glass Dome
        const juce::Colour jewelTopCol = (plugin_amp::hasTweedLook(currentPreset) || currentPreset == dsp::circuits::RigPreset::ClassA30Chime || currentPreset == dsp::circuits::RigPreset::ClassA15EF86)
            ? juce::Colour(0xfffff090)
            : juce::Colour(0xffff9988);
        const juce::Colour jewelBotCol = (plugin_amp::hasTweedLook(currentPreset) || currentPreset == dsp::circuits::RigPreset::ClassA30Chime || currentPreset == dsp::circuits::RigPreset::ClassA15EF86)
            ? juce::Colour(0xffc4720e)
            : juce::Colour(0xffbb1205);

        g.setGradientFill(juce::ColourGradient(jewelTopCol, ampJewelX - ampJewelR * 0.3f, ampJewelY - ampJewelR * 0.3f, jewelBotCol, ampJewelX + ampJewelR * 0.6f, ampJewelY + ampJewelR * 0.6f, false));
        g.fillEllipse(ampJewelX - ampJewelR, ampJewelY - ampJewelR, ampJewelR * 2.0f, ampJewelR * 2.0f);

        // Facet reflection triangles
        g.setColour(juce::Colour(0x66ffffff));
        juce::Path facet1;
        facet1.addTriangle(ampJewelX, ampJewelY, ampJewelX - ampJewelR * 0.7f, ampJewelY - ampJewelR * 0.5f, ampJewelX, ampJewelY - ampJewelR * 0.85f);
        g.fillPath(facet1);
    }
}

void VintampedAudioProcessorEditor::resized()
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const float scale = w / editionBaseWidth();
    const bool showPedal = plugin_edition::hasPedal(processor_.getEdition());
    const bool showAmp = plugin_edition::hasAmp(processor_.getEdition());

    const int footerY = int(h - (showAmp ? 67.0f : 107.0f) * scale);
    legalInfoButton_.setBounds(int(w - 134*scale), footerY, int(120*scale), int(29*scale));
    releaseLabel_.setFont(juce::Font((showAmp ? 16.0f : 13.0f) * scale, juce::Font::bold));
    releaseLabel_.setBounds(int(14*scale), footerY + int(33*scale), int(w - 28*scale), int((showAmp ? 28.0f : 68.0f) * scale));

    outputLevelLabel_.setFont(juce::Font(16.0f * scale, juce::Font::bold));
    levelMatchButton_.setBounds(int(240*scale), int(8*scale), int(150*scale), int(32*scale));
    outputLevelLabel_.setBounds(int(400*scale), int(8*scale), int(80*scale), int(32*scale));
    outputLevelSlider_.setBounds(int(480*scale), int(8*scale), int(340*scale), int(32*scale));

    // 1. Section Top: Rig Preset & Topology Routing
    const float topCardX = 14.0f * scale;
    const float topCardY = 56.0f * scale;
    const float topCardW = w - 28.0f * scale;
    const float topTabH = 20.0f * scale;
    const float labelY = topCardY + topTabH + 3.0f * scale;
    const float labelH = 13.0f * scale;
    const float elemY = labelY + labelH + 2.0f * scale;
    const float elemH = 26.0f * scale;

    const float boxW = (topCardW - 325.0f * scale) / 4.0f; // 4th box: cabinet mic position

    const auto comboLabelFont = juce::Font(std::clamp(9.5f * scale, 8.0f, 12.0f), juce::Font::bold);
    rigPresetBox_.label.setFont(comboLabelFont);
    pedalTypeBox_.label.setFont(comboLabelFont);
    cabTypeBox_.label.setFont(comboLabelFont);
    cabMicBox_.label.setFont(comboLabelFont);

    rigPresetBox_.label.setBounds(static_cast<int>(topCardX + 15.0f * scale), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    rigPresetBox_.comboBox.setBounds(static_cast<int>(topCardX + 15.0f * scale), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    pedalTypeBox_.label.setBounds(static_cast<int>(topCardX + 20.0f * scale + boxW), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    pedalTypeBox_.comboBox.setBounds(static_cast<int>(topCardX + 20.0f * scale + boxW), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    cabTypeBox_.label.setBounds(static_cast<int>(topCardX + 25.0f * scale + boxW * 2.0f), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    cabTypeBox_.comboBox.setBounds(static_cast<int>(topCardX + 25.0f * scale + boxW * 2.0f), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));
    cabMicBox_.label.setBounds(static_cast<int>(topCardX + 30.0f * scale + boxW * 3.0f), static_cast<int>(labelY), static_cast<int>(boxW), static_cast<int>(labelH));
    cabMicBox_.comboBox.setBounds(static_cast<int>(topCardX + 30.0f * scale + boxW * 3.0f), static_cast<int>(elemY), static_cast<int>(boxW), static_cast<int>(elemH));

    // Toggle Switches (Generous width to prevent any text clipping)
    cabBypassButton_.setBounds(static_cast<int>(topCardX + topCardW - 275.0f * scale), static_cast<int>(elemY), static_cast<int>(115.0f * scale), static_cast<int>(elemH));
    oversamplingButton_.setBounds(static_cast<int>(topCardX + topCardW - 155.0f * scale), static_cast<int>(elemY), static_cast<int>(150.0f * scale), static_cast<int>(elemH));
    if (!showAmp) {
        // Pedal plugin: the pedal menu spans the card; OVERSAMPLING sits in the footer.
        const float pedalBoxW = topCardW - 30.0f * scale;
        pedalTypeBox_.label.setBounds(static_cast<int>(topCardX + 15.0f * scale), static_cast<int>(labelY), static_cast<int>(pedalBoxW), static_cast<int>(labelH));
        pedalTypeBox_.comboBox.setBounds(static_cast<int>(topCardX + 15.0f * scale), static_cast<int>(elemY), static_cast<int>(pedalBoxW), static_cast<int>(elemH));
        oversamplingButton_.setBounds(int(14*scale), footerY, int(150*scale), int(29*scale));
    } else if (!showPedal) {
        // Amp plugin: amp, cabinet and mic menus share the space of the four.
        const float ampBoxW = (topCardW - 325.0f * scale) / 3.0f;
        int i = 0;
        for (auto* box : {&rigPresetBox_, &cabTypeBox_, &cabMicBox_}) {
            const float x = topCardX + (15.0f + 5.0f * static_cast<float>(i)) * scale + ampBoxW * static_cast<float>(i);
            box->label.setBounds(static_cast<int>(x), static_cast<int>(labelY), static_cast<int>(ampBoxW), static_cast<int>(labelH));
            box->comboBox.setBounds(static_cast<int>(x), static_cast<int>(elemY), static_cast<int>(ampBoxW), static_cast<int>(elemH));
            ++i;
        }
    }

    // 2. Lower 2 Sections: Stompbox Pedal (left) + Unified Amplifier Chassis (right) (Issue 28)
    const float lowerCardY = 140.0f * scale;
    // The narrow pedal plugin needs a taller footer for its build line.
    const float lowerCardH = h - lowerCardY - (showAmp ? 80.0f : 120.0f) * scale;
    // The pedal's own card starts below the strip with the pedal chain.
    const float pedalCardY = lowerCardY + 48.0f * scale;
    const float pedalCardH = lowerCardH - 48.0f * scale;

    // The pedal and amp plugins (issue #139) show only their own card, full width.
    const float cardPedalW = !showPedal ? 0.0f : !showAmp ? topCardW
                           : std::clamp((topCardW - 14.0f * scale) * 0.25f, 210.0f * scale, 310.0f * scale);
    const float cardPedalX = topCardX;

    pedalChainStrip_.setBounds(juce::Rectangle<float>(cardPedalX, lowerCardY, cardPedalW, 40.0f * scale).toNearestInt());

    // Section 1: Stompbox Pedal (Drive, Tone, Level Knobs + Heavy-Duty Footswitch)
    const float pTabH = 22.0f * scale;
    const float pBayX = cardPedalX + 10.0f * scale;
    const float pBayY = pedalCardY + pTabH + 28.0f * scale;
    const float pBayW = cardPedalW - 20.0f * scale;
    const float pBayH = std::clamp(135.0f * scale, 115.0f, 160.0f);

    auto layoutPedalKnob = [&](KnobControl& knob, float kx, float kw) {
        // Never squeezed or cut: a name wider than its column gets a slightly smaller font.
        juce::Font labelFont(std::clamp(11.0f * scale, 9.0f, 14.0f), juce::Font::bold);
        const float textW = labelFont.getStringWidthFloat(knob.label.getText());
        const float labelW = std::floor(kw) - 0.5f; // the label's bounds are whole pixels
        if (textW > labelW) labelFont.setHeight(labelFont.getHeight() * labelW / textW);
        knob.label.setFont(labelFont);
        knob.label.setMinimumHorizontalScale(1.0f);
        knob.label.setBorderSize(juce::BorderSize<int>(0));
        const float pKnobDiam = std::clamp(kw * 0.88f, 48.0f * scale, 76.0f * scale);
        const float pSliderH = pKnobDiam; // Exact 1:1 square rotary area, NO textbox!
        const float pLabelH = 14.0f * scale;
        const float pTotalH = pLabelH + 2.0f * scale + pSliderH;
        const float pStartY = pBayY + std::max(0.0f, (pBayH - pTotalH) * 0.42f);

        knob.label.setBounds(static_cast<int>(kx), static_cast<int>(pStartY), static_cast<int>(kw), static_cast<int>(pLabelH));
        knob.slider.setBounds(static_cast<int>(kx), static_cast<int>(pStartY + pLabelH + 2.0f * scale), static_cast<int>(kw), static_cast<int>(pSliderH));
    };

    const auto pedalType = getCurrentPedalType();
    const bool isTwoKnob = isTwoKnobPedal(pedalType);

    if (pedalType == dsp::circuits::PedalType::TrebleBooster) {
        layoutPedalKnob(trebleBoosterKnob_, pBayX + pBayW * 0.25f, pBayW * 0.5f);
    } else if (pedalType == dsp::circuits::PedalType::OrangePhase) {
        layoutPedalKnob(pedalDriveKnob_, pBayX + pBayW * 0.25f, pBayW * 0.5f); // SPEED only
    } else if (isTwoKnob) {
        // Centered 2-knob layout: Drive (Left) and Level (Right)
        const float k2KnobW = (pBayW - 16.0f * scale) / 2.0f;
        layoutPedalKnob(pedalDriveKnob_, pBayX + 6.0f * scale, k2KnobW);
        layoutPedalKnob(pedalLevelKnob_, pBayX + 10.0f * scale + k2KnobW, k2KnobW);
        pedalToneKnob_.slider.setBounds(0, 0, 0, 0);
        pedalToneKnob_.label.setBounds(0, 0, 0, 0);
    } else if (pedalType == dsp::circuits::PedalType::BritDrive) {
        // Five knobs in panel order: one row where it fits, else GAIN BASS MIDDLE above TREBLE VOLUME.
        KnobControl* const knobs[] = {&pedalDriveKnob_, &pedalBassKnob_, &pedalMiddleKnob_, &pedalToneKnob_, &pedalLevelKnob_};
        if (pBayW >= 5.0f * 58.0f * scale) {
            const float kw = (pBayW - 8.0f * scale) / 5.0f;
            for (int i = 0; i < 5; ++i) layoutPedalKnob(*knobs[i], pBayX + 4.0f * scale + kw * static_cast<float>(i), kw);
        } else {
            const float kw = (pBayW - 12.0f * scale) / 3.0f, rowH = (pBayH - 4.0f * scale) / 2.0f;
            const juce::Font font(std::clamp(10.0f * scale, 8.5f, 13.0f), juce::Font::bold);
            for (int i = 0; i < 5; ++i) {
                const bool upper = i < 3;
                const float x = pBayX + 6.0f * scale + kw * (upper ? static_cast<float>(i) : static_cast<float>(i - 3) + 0.5f);
                const float y = pBayY + 2.0f * scale + (upper ? 0.0f : rowH), labelH = 13.0f * scale;
                knobs[i]->label.setFont(font);
                knobs[i]->label.setMinimumHorizontalScale(1.0f);
                knobs[i]->label.setBorderSize(juce::BorderSize<int>(0));
                knobs[i]->label.setBounds(juce::Rectangle<float>(x, y, kw, labelH).toNearestInt());
                knobs[i]->slider.setBounds(juce::Rectangle<float>(x, y + labelH, kw, rowH - labelH).toNearestInt());
            }
        }
    } else {
        // 3-knob layout: Drive, Tone, Level
        const float k1W = (pBayW - 12.0f * scale) / 3.0f;
        layoutPedalKnob(pedalDriveKnob_, pBayX + 4.0f * scale, k1W);
        layoutPedalKnob(pedalToneKnob_, pBayX + 6.0f * scale + k1W, k1W);
        layoutPedalKnob(pedalLevelKnob_, pBayX + 8.0f * scale + k1W * 2.0f, k1W);
    }

    const float pSwitchY = pBayY + pBayH + 8.0f * scale;
    const float pSwitchH = (pedalCardY + pedalCardH) - pSwitchY - 8.0f * scale;
    pedalBypassButton_.setBounds(static_cast<int>(cardPedalX + 10.0f * scale),
                                static_cast<int>(pSwitchY),
                                static_cast<int>(cardPedalW - 20.0f * scale),
                                static_cast<int>(pSwitchH));

    // Pedal reset sits at the right end of the pedal's title tab.
    pedalResetButton_.setVisible(pedalType != dsp::circuits::PedalType::None);
    pedalResetButton_.setBounds(static_cast<int>(cardPedalX + cardPedalW - 62.0f * scale),
                                static_cast<int>(pedalCardY + 4.0f * scale),
                                static_cast<int>(54.0f * scale), static_cast<int>(pTabH - 4.0f * scale));

    if (pedalType == dsp::circuits::PedalType::GreenOD9) {
        const float modW = 68.0f * scale;
        const float modH = 20.0f * scale;
        const float modX = cardPedalX + cardPedalW - modW - 12.0f * scale;
        const float modY = pedalCardY + pTabH + 3.0f * scale;
        greenOD9ModToggle_.setBounds(static_cast<int>(modX), static_cast<int>(modY),
                                static_cast<int>(modW), static_cast<int>(modH));
    } else {
        greenOD9ModToggle_.setBounds(0, 0, 0, 0);
    }

    if (pedalType == dsp::circuits::PedalType::BritBluesOD) {
        const float modW = 68.0f * scale;
        const float modH = 20.0f * scale;
        bbVersionToggle_.setBounds(static_cast<int>(cardPedalX + cardPedalW - modW - 12.0f * scale),
                                   static_cast<int>(pedalCardY + pTabH + 3.0f * scale),
                                   static_cast<int>(modW), static_cast<int>(modH));
    } else {
        bbVersionToggle_.setBounds(0, 0, 0, 0);
    }

    if (pedalType == dsp::circuits::PedalType::RoundFuzzGe) {
        const float modW = 68.0f * scale;
        const float modH = 20.0f * scale;
        fuzzVersionToggle_.setBounds(static_cast<int>(cardPedalX + cardPedalW - modW - 12.0f * scale),
                                     static_cast<int>(pedalCardY + pTabH + 3.0f * scale),
                                     static_cast<int>(modW), static_cast<int>(modH));
    } else {
        fuzzVersionToggle_.setBounds(0, 0, 0, 0);
    }

    if (pedalType == dsp::circuits::PedalType::SustainFuzz) {
        const float modW = 68.0f * scale;
        const float modH = 20.0f * scale;
        sustainVersionToggle_.setBounds(static_cast<int>(cardPedalX + cardPedalW - modW - 12.0f * scale),
                                        static_cast<int>(pedalCardY + pTabH + 3.0f * scale),
                                        static_cast<int>(modW), static_cast<int>(modH));
    } else {
        sustainVersionToggle_.setBounds(0, 0, 0, 0);
    }

    if (pedalType == dsp::circuits::PedalType::OrangePhase) {
        const float modW = 68.0f * scale;
        const float modH = 20.0f * scale;
        phaseVersionToggle_.setBounds(static_cast<int>(cardPedalX + cardPedalW - modW - 12.0f * scale),
                                      static_cast<int>(pedalCardY + pTabH + 3.0f * scale),
                                      static_cast<int>(modW), static_cast<int>(modH));
    } else {
        phaseVersionToggle_.setBounds(0, 0, 0, 0);
    }

    if (pedalType == dsp::circuits::PedalType::PhotoVibe) {
        const float modW = 92.0f * scale; // room for VIBRATO, clear of the ON lamp
        const float modH = 20.0f * scale;
        vibeModeToggle_.setBounds(static_cast<int>(cardPedalX + cardPedalW - modW - 12.0f * scale),
                                  static_cast<int>(pedalCardY + pTabH + 3.0f * scale),
                                  static_cast<int>(modW), static_cast<int>(modH));
    } else {
        vibeModeToggle_.setBounds(0, 0, 0, 0);
    }

    // Section 2: Unified Amplifier Chassis (Proportional vintage chassis with focused control strip)
    const float cardAmpW = !showAmp ? 0.0f : !showPedal ? topCardW : topCardW - cardPedalW - 14.0f * scale;
    const float cardAmpX = showPedal ? cardPedalX + cardPedalW + 14.0f * scale : topCardX;

    const float frameTop = 46.0f * scale;
    const float faceH = std::clamp(172.0f * scale, 140.0f, 205.0f);
    const float frameSide = 20.0f * scale;

    const float faceX = cardAmpX + frameSide;
    const float faceY = lowerCardY + frameTop;
    const float faceW = cardAmpW - frameSide * 2.0f;

    // Amp reset sits top right on the amp card, beside the handle.
    ampResetButton_.setBounds(static_cast<int>(cardAmpX + cardAmpW - 76.0f * scale),
                              static_cast<int>(lowerCardY + 12.0f * scale),
                              static_cast<int>(62.0f * scale), static_cast<int>(22.0f * scale));

    const float fTabH = 22.0f * scale;
    const float ampControlsAreaY = faceY + fTabH + 4.0f * scale;
    const float ampControlsAreaH = faceH - fTabH - 8.0f * scale;

    const auto preamp = getCurrentPreampType();
    const auto rigPreset = getCurrentRigPreset();

    // Determine if this amp model has an onboard spring reverb
    const bool hasReverb = (preamp == dsp::circuits::PreampType::BlackfaceAB763) ||
                           (rigPreset == dsp::circuits::RigPreset::Blackface65);
    const bool blackface1x10 = preamp == dsp::circuits::PreampType::Blackface1x10;
    const bool blackface2x12 = preamp == dsp::circuits::PreampType::Blackface2x12;
    const bool solidState = preamp == dsp::circuits::PreampType::SolidState25;

    // Helper to completely disable and hide a knob
    auto hideKnob = [](KnobControl& knob) {
        knob.slider.setVisible(false);
        knob.slider.setEnabled(false);
        knob.label.setVisible(false);
        knob.slider.setBounds(0, 0, 0, 0);
        knob.label.setBounds(0, 0, 0, 0);
    };

    // Helper to activate and position a knob with tight, authentic label-to-knob spacing
    auto showAndLayoutKnob = [&](KnobControl& knob, float kx, float kw) {
        knob.slider.setVisible(true);
        knob.slider.setEnabled(true);
        knob.label.setVisible(true);
        const juce::Font labelFont(std::clamp(11.5f * scale, 9.5f, 15.0f), juce::Font::bold);
        knob.label.setFont(labelFont);
        // Labels are never squeezed or cut: a name wider than its column wraps onto a second
        // line above the first, so the knob row stays where it is.
        knob.label.setMinimumHorizontalScale(1.0f);
        knob.label.setBorderSize(juce::BorderSize<int>(0));
        knob.label.setJustificationType(juce::Justification::centredBottom);

        const float ampKnobDiam = std::clamp(kw * 0.84f, 52.0f * scale, 82.0f * scale);
        const float ampSliderH = ampKnobDiam; // Exact 1:1, NO textbox!
        const float ampLabelH = 15.0f * scale;
        const float totalSlotH = ampLabelH + 2.0f * scale + ampSliderH;

        // Centered vertically inside ampControlsAreaH
        const float startY = ampControlsAreaY + std::max(0.0f, (ampControlsAreaH - totalSlotH) * 0.42f);

        const float labelPad = 3.0f * scale; // every layout leaves at least 6 px * scale between columns
        const float labelH = 2.0f * labelFont.getHeight() + 2.0f;
        knob.label.setBounds(static_cast<int>(kx - labelPad), static_cast<int>(startY + ampLabelH - labelH),
                             static_cast<int>(kw + 2.0f * labelPad), static_cast<int>(std::ceil(labelH)));
        knob.slider.setBounds(static_cast<int>(kx), static_cast<int>(startY + ampLabelH + 2.0f * scale), static_cast<int>(kw), static_cast<int>(ampSliderH));
    };

    // Always hide Sag from the main vintage faceplate (kept in DSP)
    hideKnob(sagKnob_);
    hideKnob(normalVolumeKnob_);
    hideKnob(tremoloSpeedKnob_);hideKnob(tremoloIntensityKnob_);
    hideKnob(normalTrebleKnob_);hideKnob(normalBassKnob_);hideKnob(normalMiddleKnob_);
    hideKnob(classA30NormalVolumeKnob_);hideKnob(classA30VibTremVolumeKnob_);
    // The 2x12 has the AB763 channels, jacks and pedals (plus MIDDLE and BRIGHT).
    const bool ab763 = preamp == dsp::circuits::PreampType::BlackfaceAB763 || blackface2x12;
    const bool classA30 = preamp == dsp::circuits::PreampType::ClassA30ToneUnit;
    tremoloButton_.setVisible(preamp==dsp::circuits::PreampType::BritKT66 || ab763 || classA30 || blackface1x10);
    tremoloButton_.setButtonText(classA30 ? "VIB/TREM / FOOTSWITCH" : "TREMOLO / FOOTSWITCH");
    tremoloButton_.setTooltip(blackface1x10 ? "Original vibrato pedal of the 1x10 reverb combo (on = pedal open): V4A oscillator swings the 6V6 bias."
                            : ab763 ? "Original vibrato footswitch of the AB763 reverb combo (closed = on): V5 oscillator, neon/LDR in the Vibrato channel."
                            : classA30 ? "Original Vib/Trem footswitch SW2 (closed = on): stops the V9 oscillator when open."
                                       : "Original tremolo on channel II (Normal); speed and intensity on the front panel.");
    tremoloButton_.setBounds(int(faceX+420*scale),int(faceY+faceH+12*scale),int(255*scale),int(28*scale));
    reverbPedalButton_.setVisible(ab763 || blackface1x10 || solidState);
    reverbPedalButton_.setTooltip(solidState ? "Original reverb footswitch of the solid-state combo: off = the pedal shorts the top of the REVERB pot, the tank keeps decaying."
                                             : "Original reverb footswitch of the AB763 reverb combo: off = V4a grid to ground, the tank keeps decaying.");
    // Below the TREMOLO footswitch (x 690 ran past the panel's right edge); the 2x12 has its
    // BRIGHT switches on the second row, the solid-state combo has no tremolo.
    const float reverbPedalRow = solidState ? 12.f : blackface2x12 ? 84.f : 48.f;
    reverbPedalButton_.setBounds(int(faceX+420*scale),int(faceY+faceH+reverbPedalRow*scale),int(255*scale),int(28*scale));
    brillianceButton_.setVisible(preamp == dsp::circuits::PreampType::ClassA15EF86);
    brillianceButton_.setBounds(int(faceX+420*scale),int(faceY+faceH+12*scale),int(255*scale),int(28*scale));
    normalBrightButton_.setVisible(blackface2x12);
    brightButton_.setVisible(blackface2x12);
    normalBrightButton_.setBounds(int(faceX),int(faceY+faceH+48*scale),int(255*scale),int(28*scale));
    brightButton_.setBounds(int(faceX+420*scale),int(faceY+faceH+48*scale),int(255*scale),int(28*scale));
    const bool dual = preamp == dsp::circuits::PreampType::Tweed5F6A || preamp == dsp::circuits::PreampType::BritKT66
                   || preamp == dsp::circuits::PreampType::BritEL34
                   || preamp == dsp::circuits::PreampType::BritKT66Head;
    const bool tweed1x8 = preamp == dsp::circuits::PreampType::Tweed5F1;
    const bool tweed5E3 = preamp == dsp::circuits::PreampType::Tweed5E3;
    {   // The AB763 uses the same five jack choices with its own channel names. The 1x8 has
        // one channel with INPUT 1 (choice 0) and INPUT 2 (choice 3); the other choices are off.
        static const char* const generic[] = {"Bright High", "Normal High", "High I + II (Y)", "Bright Low", "Normal Low"};
        static const char* const britEL34[] = {"High Treble I", "Normal I", "Both I (Y cable)", "High Treble II", "Normal II"};
        const bool britEL34Jacks = preamp == dsp::circuits::PreampType::BritEL34
                                || preamp == dsp::circuits::PreampType::BritKT66Head; // same panel jacks
        static const char* const blackface[] = {"Vibrato Input 1", "Normal Input 1", "Input 1 beide (Y)", "Vibrato Input 2", "Normal Input 2"};
        static const char* const oneChannel[] = {"Input 1", "-", "-", "Input 2", "-"};
        for (int i = 0; i < 5; ++i) {
            const bool single = tweed1x8 || blackface1x10 || solidState;
            inputChannelBox_.comboBox.changeItemText(i + 1, single ? oneChannel[i] : ab763 ? blackface[i] : britEL34Jacks ? britEL34[i] : generic[i]);
            inputChannelBox_.comboBox.setItemEnabled(i + 1, !single || i == 0 || i == 3);
        }
        // changeItemText does not refresh the closed box's label: show the renamed choice of
        // the current parameter value (silently; the parameter itself is unchanged).
        auto& box = inputChannelBox_.comboBox;
        if (auto* input = processor_.getAPVTS().getRawParameterValue("amp_input")) {
            const int id = juce::jlimit(1, 5, static_cast<int>(std::lround(input->load())) + 1);
            if (box.getText() != box.getItemText(id - 1)) {
                box.setSelectedId(0, juce::dontSendNotification);
                box.setSelectedId(id, juce::dontSendNotification);
            }
        }
    }
    inputChannelBox_.comboBox.setVisible(dual || ab763 || tweed1x8 || tweed5E3 || blackface1x10 || solidState);
    inputChannelBox_.label.setVisible(dual || ab763 || tweed1x8 || tweed5E3 || blackface1x10 || solidState);
    inputChannelBox_.label.setFont(juce::Font(13.0f*scale, juce::Font::bold));
    inputChannelBox_.label.setBounds(int(faceX), int(faceY + faceH + 12*scale), int(175*scale), int(28*scale));
    inputChannelBox_.comboBox.setBounds(int(faceX + 180*scale), int(faceY + faceH + 12*scale), int(225*scale), int(28*scale));
    {   // Class-A 30: input jacks, then the Vib/Trem switches in a second row.
        const float rowY = faceY + faceH + 12*scale, row2Y = faceY + faceH + 48*scale;
        for (auto* box : {&classA30InputBox_, &classA30SpeedBox_, &classA30ModeBox_}) {
            box->comboBox.setVisible(classA30);
            box->label.setVisible(classA30);
            box->label.setFont(juce::Font(13.0f*scale, juce::Font::bold));
        }
        classA30InputBox_.label.setBounds(int(faceX), int(rowY), int(175*scale), int(28*scale));
        classA30InputBox_.comboBox.setBounds(int(faceX + 180*scale), int(rowY), int(225*scale), int(28*scale));
        classA30SpeedBox_.label.setBounds(int(faceX), int(row2Y), int(175*scale), int(28*scale));
        classA30SpeedBox_.comboBox.setBounds(int(faceX + 180*scale), int(row2Y), int(225*scale), int(28*scale));
        classA30ModeBox_.label.setBounds(int(faceX + 420*scale), int(row2Y), int(110*scale), int(28*scale));
        classA30ModeBox_.comboBox.setBounds(int(faceX + 535*scale), int(row2Y), int(140*scale), int(28*scale));
    }
    // JCM800: model switch 2204 / 2203 below the panel, where the other amps show their input jacks.
    const bool britLead = rigPreset == dsp::circuits::RigPreset::BritLeadHighGain;
    britLeadModelBox_.comboBox.setVisible(britLead);
    britLeadModelBox_.label.setVisible(britLead);
    britLeadModelBox_.label.setFont(juce::Font(13.0f*scale, juce::Font::bold));
    britLeadModelBox_.label.setBounds(int(faceX), int(faceY + faceH + 12*scale), int(175*scale), int(28*scale));
    britLeadModelBox_.comboBox.setBounds(int(faceX + 180*scale), int(faceY + faceH + 12*scale), int(225*scale), int(28*scale));
    britLeadInputBox_.comboBox.setVisible(britLead);
    britLeadInputBox_.label.setVisible(britLead);
    britLeadInputBox_.label.setFont(juce::Font(13.0f*scale, juce::Font::bold));
    britLeadInputBox_.label.setBounds(int(faceX + 420*scale), int(faceY + faceH + 12*scale), int(90*scale), int(28*scale));
    britLeadInputBox_.comboBox.setBounds(int(faceX + 515*scale), int(faceY + faceH + 12*scale), int(160*scale), int(28*scale));
    // Brit EL34: model switch 1959 / 1987 next to the input jacks.
    const bool britEL34Amp = rigPreset == dsp::circuits::RigPreset::BritEL34_69;
    britEL34ModelBox_.comboBox.setVisible(britEL34Amp);
    britEL34ModelBox_.label.setVisible(britEL34Amp);
    britEL34ModelBox_.label.setFont(juce::Font(13.0f*scale, juce::Font::bold));
    britEL34ModelBox_.label.setBounds(int(faceX + 420*scale), int(faceY + faceH + 12*scale), int(90*scale), int(28*scale));
    britEL34ModelBox_.comboBox.setBounds(int(faceX + 515*scale), int(faceY + faceH + 12*scale), int(200*scale), int(28*scale));

    if (solidState) {
        // --- 8-Slot Layout: solid-state reverb combo, controls of the June 1985 drawing ---
        // [VOLUME] [GAIN] [TREBLE] [MIDDLE] [BASS] [PRESENCE] [REVERB] [MASTER]; the reverb
        // footswitch sits below the panel.
        const float colSpacing = 8.0f * scale;
        const float colW = (faceW - 20.0f * scale - 7.0f * colSpacing) / 8.0f;
        const float startX = faceX + 10.0f * scale;
        KnobControl* controls[] = {&gainKnob_, &normalVolumeKnob_, &trebleKnob_, &middleKnob_, &bassKnob_,
                                   &presenceKnob_, &reverbMixKnob_, &masterKnob_};
        for (int i = 0; i < 8; ++i) showAndLayoutKnob(*controls[i], startX + i * (colW + colSpacing), colW);
    } else if (blackface2x12) {
        // --- 11-Slot Layout: 2x12 reverb combo (AB763), original front panel ---
        // Normal: [VOLUME] [TREBLE] [MIDDLE] [BASS]  Vibrato: [VOLUME] [TREBLE] [MIDDLE] [BASS]
        // [REVERB] [SPEED] [INTENSITY]; the BRIGHT switches sit below the panel. No master.
        hideKnob(presenceKnob_); hideKnob(masterKnob_);
        const float colSpacing = 6.0f * scale;
        const float colW = (faceW - 20.0f * scale - 10.0f * colSpacing) / 11.0f;
        const float startX = faceX + 10.0f * scale;
        KnobControl* controls[] = {&normalVolumeKnob_, &normalTrebleKnob_, &normalMiddleKnob_, &normalBassKnob_,
                                   &gainKnob_, &trebleKnob_, &middleKnob_, &bassKnob_, &reverbMixKnob_,
                                   &tremoloSpeedKnob_, &tremoloIntensityKnob_};
        for (int i = 0; i < 11; ++i) showAndLayoutKnob(*controls[i], startX + i * (colW + colSpacing), colW);
    } else if (blackface1x10) {
        // --- 6-Slot Layout: 1x10 reverb combo (AA1164), original front panel ---
        // [VOLUME] [TREBLE] [BASS] [REVERB] [SPEED] [INTENSITY]; fixed 6.8k mid, no master.
        hideKnob(middleKnob_); hideKnob(presenceKnob_); hideKnob(masterKnob_);
        const float colSpacing = 10.0f * scale;
        const float colW = (faceW - 28.0f * scale - 5.0f * colSpacing) / 6.0f;
        const float startX = faceX + 14.0f * scale;
        KnobControl* controls[] = {&gainKnob_, &trebleKnob_, &bassKnob_, &reverbMixKnob_,
                                   &tremoloSpeedKnob_, &tremoloIntensityKnob_};
        for (int i = 0; i < 6; ++i) showAndLayoutKnob(*controls[i], startX + i * (colW + colSpacing), colW);
    } else if (hasReverb) {
        hideKnob(middleKnob_);
        hideKnob(presenceKnob_);

        // --- 9-Slot Layout: Blackface '65 Deluxe Reverb, original front panel ---
        // Normal: [VOLUME] [TREBLE] [BASS]  Vibrato: [VOLUME] [TREBLE] [BASS] [REVERB] [SPEED] [INTENSITY].
        // REVERB is the amp's own reverb pot (4AB3C1B tank). No master on the original.

        const float colSpacing = 8.0f * scale;
        const float totalColWidth = faceW - 20.0f * scale;
        const float colW = (totalColWidth - 8.0f * colSpacing) / 9.0f;
        const float startX = faceX + 10.0f * scale;
        KnobControl* controls[] = {&normalVolumeKnob_, &normalTrebleKnob_, &normalBassKnob_,
                                   &gainKnob_, &trebleKnob_, &bassKnob_, &reverbMixKnob_,
                                   &tremoloSpeedKnob_, &tremoloIntensityKnob_};
        for (int i = 0; i < 9; ++i) showAndLayoutKnob(*controls[i], startX + i * (colW + colSpacing), colW);
        hideKnob(masterKnob_);
    } else {
        // Amps without a reverb in the original circuit have no REVERB control.
        hideKnob(reverbMixKnob_);

        if (dual) {
            hideKnob(masterKnob_);
            const int count=preamp==dsp::circuits::PreampType::BritKT66?8:6;
            const float gap = 10.0f*scale, width=(faceW-28.0f*scale-(count-1)*gap)/count;
            const float start=faceX+14*scale;
            KnobControl* controls[] = {&presenceKnob_, &bassKnob_, &middleKnob_, &trebleKnob_, &gainKnob_, &normalVolumeKnob_, &tremoloSpeedKnob_, &tremoloIntensityKnob_};
            for (int i=0;i<count;++i) showAndLayoutKnob(*controls[i], start+i*(width+gap), width);
        } else if (tweed5E3) {
            // --- 3-Slot Layout: 1x12 combo (5E3): [NORMAL VOL] [BRIGHT VOL] [TONE] ---
            // The two volumes and the tone pot interact (one network); no bass, middle,
            // presence or master on the original.
            hideKnob(bassKnob_); hideKnob(middleKnob_);
            hideKnob(presenceKnob_); hideKnob(masterKnob_);
            const float colSpacing = 12.0f * scale;
            const float colW = (faceW - 32.0f * scale - 3.0f * colSpacing) / 4.0f;
            const float startX = faceX + 16.0f * scale + 0.5f * (colW + colSpacing);
            showAndLayoutKnob(normalVolumeKnob_, startX, colW);
            showAndLayoutKnob(gainKnob_, startX + (colW + colSpacing), colW);
            showAndLayoutKnob(trebleKnob_, startX + 2.0f * (colW + colSpacing), colW);
        } else if (tweed1x8) {
            // --- 1-Slot Layout: 1x8 combo (5F1): VOLUME is the only control ---
            hideKnob(bassKnob_); hideKnob(middleKnob_); hideKnob(trebleKnob_);
            hideKnob(presenceKnob_); hideKnob(masterKnob_);
            const float colW = (faceW - 32.0f * scale) / 4.0f;
            showAndLayoutKnob(gainKnob_, faceX + 0.5f * (faceW - colW), colW);
        } else if (preamp == dsp::circuits::PreampType::ClassA15EF86) {
            // --- 2-Slot Layout: Class-A 15 Normal channel (OA/031): [VOLUME (VR1)] [CUT (VR3)].
            // Brilliance is the toggle below the panel; no master, bass or treble.
            hideKnob(presenceKnob_);
            hideKnob(masterKnob_);
            hideKnob(bassKnob_);
            hideKnob(trebleKnob_);
            const float colSpacing = 12.0f * scale;
            const float colW = (faceW - 32.0f * scale - 3.0f * colSpacing) / 4.0f;
            const float startX = faceX + 16.0f * scale + (colW + colSpacing);
            showAndLayoutKnob(gainKnob_, startX, colW);
            showAndLayoutKnob(middleKnob_, startX + (colW + colSpacing), colW);
        } else if (preamp == dsp::circuits::PreampType::ClassA30ToneUnit) {
            // --- 6-Slot Layout: AC30 Top Boost (OS/065 + OS/010 controls) ---
            // Slots: [VIB/TREM VOLUME (VR4)] [NORMAL VOLUME (VR1)] [VOLUME (Brilliant, VR2)] [BASS] [TREBLE] [CUT]
            // Speed and Vib/Trem switches sit below the panel. No master volume on the AC30/6.
            hideKnob(presenceKnob_);
            hideKnob(masterKnob_);

            const float colSpacing = 10.0f * scale;
            const float totalColWidth = faceW - 28.0f * scale;
            const float colW = (totalColWidth - 5.0f * colSpacing) / 6.0f;
            const float startX = faceX + 14.0f * scale;

            KnobControl* controls[] = {&classA30VibTremVolumeKnob_, &classA30NormalVolumeKnob_, &gainKnob_,
                                       &bassKnob_, &trebleKnob_, &middleKnob_};
            for (int i = 0; i < 6; ++i) showAndLayoutKnob(*controls[i], startX + i * (colW + colSpacing), colW);
        } else {
            // --- 6-Slot Layout: Tweed '59, JTM45 '62, JCM800 '81, Modular Custom ---
            // Slots: [GAIN / PRE-AMP] [BASS] [MIDDLE] [TREBLE] [PRESENCE] [MASTER]
            const float colSpacing = 10.0f * scale;
            const float totalColWidth = faceW - 28.0f * scale;
            const float colW = (totalColWidth - 5.0f * colSpacing) / 6.0f;
            const float startX = faceX + 14.0f * scale;

            showAndLayoutKnob(gainKnob_, startX, colW);
            showAndLayoutKnob(bassKnob_, startX + (colW + colSpacing), colW);
            showAndLayoutKnob(middleKnob_, startX + (colW + colSpacing) * 2.0f, colW);
            showAndLayoutKnob(trebleKnob_, startX + (colW + colSpacing) * 3.0f, colW);
            showAndLayoutKnob(presenceKnob_, startX + (colW + colSpacing) * 4.0f, colW);
            showAndLayoutKnob(masterKnob_, startX + (colW + colSpacing) * 5.0f, colW);
        }
    }
    applyEditionVisibility();
}

// =============================================================================
// Contextual Potentiometers, Authentic Colors & Dynamic Labels (Issue 22)
// =============================================================================

dsp::circuits::PedalType VintampedAudioProcessorEditor::getCurrentPedalType() const noexcept {
    const int idx = pedalTypeBox_.comboBox.getSelectedId() - 1; // item ID = parameter index + 1
    if (idx >= 0 && idx <= plugin_memory::kNumPedals) {
        return static_cast<dsp::circuits::PedalType>(idx);
    }
    return dsp::circuits::PedalType::None;
}

dsp::circuits::PreampType VintampedAudioProcessorEditor::getCurrentPreampType() const noexcept {
    return plugin_amp::preampFor(getCurrentRigPreset());
}

dsp::circuits::PowerampType VintampedAudioProcessorEditor::getCurrentPowerampType() const noexcept {
    return plugin_amp::powerampFor(getCurrentRigPreset(), britLeadModelBox_.comboBox.getSelectedItemIndex());
}

void VintampedAudioProcessorEditor::updateContextualUI() {
    // 1. Contextual Potentiometer Labels
    pedalDriveKnob_.label.setText(getDriveKnobLabel(), juce::dontSendNotification);
    pedalToneKnob_.label.setText(getToneKnobLabel(), juce::dontSendNotification);
    pedalLevelKnob_.label.setText(getLevelKnobLabel(), juce::dontSendNotification);

    gainKnob_.label.setText(getGainKnobLabel(), juce::dontSendNotification);
    normalVolumeKnob_.label.setText(getCurrentPreampType()==dsp::circuits::PreampType::BritKT66
                                    || getCurrentPreampType()==dsp::circuits::PreampType::BritEL34
                                    || getCurrentPreampType()==dsp::circuits::PreampType::BritKT66Head ? "LOUDNESS II"
                                    : getCurrentPreampType()==dsp::circuits::PreampType::SolidState25 ? "GAIN" : "NORMAL VOLUME", juce::dontSendNotification);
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
    styleAmpKnob(normalVolumeKnob_);
    styleAmpKnob(classA30NormalVolumeKnob_);styleAmpKnob(classA30VibTremVolumeKnob_);
    styleAmpKnob(normalTrebleKnob_);styleAmpKnob(normalBassKnob_);styleAmpKnob(normalMiddleKnob_);
    styleAmpKnob(tremoloSpeedKnob_);styleAmpKnob(tremoloIntensityKnob_);
    styleAmpKnob(bassKnob_);
    styleAmpKnob(middleKnob_);
    styleAmpKnob(trebleKnob_);
    styleAmpKnob(presenceKnob_);
    styleAmpKnob(sagKnob_);
    styleAmpKnob(masterKnob_);
    styleAmpKnob(reverbMixKnob_);

    // 3. Pedal Knobs Styling
    const auto pedalKnobStyle = getPedalKnobStyle();
    const auto pedalAccent = getPedalSectionAccent();
    auto stylePedalKnob = [&](KnobControl& k) {
        k.label.setColour(juce::Label::textColourId, juce::Colour(0xfff0f4fa));
        k.slider.setColour(juce::Slider::rotarySliderFillColourId, pedalAccent);
        k.slider.getProperties().set("knob_style", static_cast<int>(pedalKnobStyle));
    };
    stylePedalKnob(trebleBoosterKnob_);
    stylePedalKnob(pedalDriveKnob_);
    stylePedalKnob(pedalToneKnob_);
    stylePedalKnob(pedalLevelKnob_);
    stylePedalKnob(pedalBassKnob_);
    stylePedalKnob(pedalMiddleKnob_);

    // 4. Hide / Dim middle knob for 2-knob pedals (Fuzz, Treble Booster)
    const auto pedalType = getCurrentPedalType();
    if (isTwoKnobPedal(pedalType)) {
        pedalToneKnob_.slider.setEnabled(false);
        pedalToneKnob_.slider.setVisible(false);
        pedalToneKnob_.label.setVisible(false);
    } else {
        pedalToneKnob_.slider.setEnabled(true);
        pedalToneKnob_.slider.setVisible(true);
        pedalToneKnob_.label.setVisible(true);
    }

    const bool toneStack = pedalType == dsp::circuits::PedalType::BritDrive;
    for (auto* knob : {&pedalBassKnob_, &pedalMiddleKnob_}) { knob->slider.setVisible(toneStack); knob->label.setVisible(toneStack); }
    const bool trebleBooster = pedalType == dsp::circuits::PedalType::TrebleBooster;
    trebleBoosterKnob_.slider.setVisible(trebleBooster); trebleBoosterKnob_.label.setVisible(trebleBooster);
    pedalDriveKnob_.slider.setVisible(!trebleBooster); pedalDriveKnob_.label.setVisible(!trebleBooster);
    const bool hasLevel = !trebleBooster && pedalType != dsp::circuits::PedalType::OrangePhase; // SPEED only
    pedalLevelKnob_.slider.setVisible(hasLevel); pedalLevelKnob_.label.setVisible(hasLevel);
    syncTrebleBoosterControl();
    pedalBypassButton_.repaint();

    const bool isGreenOD9 = (pedalType == dsp::circuits::PedalType::GreenOD9);
    greenOD9ModToggle_.setVisible(isGreenOD9);
    greenOD9ModToggle_.setEnabled(isGreenOD9);
    const bool isBB = (pedalType == dsp::circuits::PedalType::BritBluesOD);
    bbVersionToggle_.setVisible(isBB);
    bbVersionToggle_.setEnabled(isBB);
    const bool isFuzz = (pedalType == dsp::circuits::PedalType::RoundFuzzGe);
    fuzzVersionToggle_.setVisible(isFuzz);
    fuzzVersionToggle_.setEnabled(isFuzz);
    const bool isSustain = (pedalType == dsp::circuits::PedalType::SustainFuzz);
    sustainVersionToggle_.setVisible(isSustain);
    sustainVersionToggle_.setEnabled(isSustain);
    const bool isPhase = (pedalType == dsp::circuits::PedalType::OrangePhase);
    phaseVersionToggle_.setVisible(isPhase);
    phaseVersionToggle_.setEnabled(isPhase);
    const bool isVibe = (pedalType == dsp::circuits::PedalType::PhotoVibe);
    vibeModeToggle_.setVisible(isVibe);
    vibeModeToggle_.setEnabled(isVibe);

    resized();
    repaint();
    applyEditionVisibility();
}

juce::String VintampedAudioProcessorEditor::getDriveKnobLabel() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::BritBluesOD: return "GAIN";
        case dsp::circuits::PedalType::GreenOD9: return "DRIVE";
        case dsp::circuits::PedalType::YellowAsymOD: return "DRIVE";
        case dsp::circuits::PedalType::RoundFuzzGe: return "FUZZ";
        case dsp::circuits::PedalType::TrebleBooster: return "BOOST";
        case dsp::circuits::PedalType::PlusDist: return "DISTORTION";
        case dsp::circuits::PedalType::BlackOpDist: return "DISTORTION";
        case dsp::circuits::PedalType::GoldTransparentOD: return "GAIN";
        case dsp::circuits::PedalType::OrangeDist: return "DIST";
        case dsp::circuits::PedalType::BritFuzzMk2: return "ATTACK";
        case dsp::circuits::PedalType::SustainFuzz: return "SUSTAIN";
        case dsp::circuits::PedalType::BritDrive: return "GAIN";
        case dsp::circuits::PedalType::OrangePhase: return "SPEED";
        case dsp::circuits::PedalType::BlueChorus: return "RATE";
        case dsp::circuits::PedalType::AnalogEcho: return "REPEAT RATE";
        case dsp::circuits::PedalType::RedComp: return "SENSITIVITY";
        case dsp::circuits::PedalType::PhotoVibe: return "SPEED";
        case dsp::circuits::PedalType::None:
        default: return "DRIVE";
    }
}

juce::String VintampedAudioProcessorEditor::getToneKnobLabel() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::BritBluesOD: return "TONE";
        case dsp::circuits::PedalType::GreenOD9: return "TONE";
        case dsp::circuits::PedalType::YellowAsymOD: return "TONE";
        case dsp::circuits::PedalType::RoundFuzzGe: return "-";
        case dsp::circuits::PedalType::TrebleBooster: return "-";
        case dsp::circuits::PedalType::PlusDist: return "-";
        case dsp::circuits::PedalType::BlackOpDist: return "FILTER";
        case dsp::circuits::PedalType::GoldTransparentOD: return "TREBLE";
        case dsp::circuits::PedalType::OrangeDist: return "TONE";
        case dsp::circuits::PedalType::BritFuzzMk2: return "-";
        case dsp::circuits::PedalType::SustainFuzz: return "TONE";
        case dsp::circuits::PedalType::BritDrive: return "TREBLE";
        case dsp::circuits::PedalType::OrangePhase: return "-";
        case dsp::circuits::PedalType::BlueChorus: return "-";
        case dsp::circuits::PedalType::AnalogEcho: return "ECHO";
        case dsp::circuits::PedalType::RedComp: return "-";
        case dsp::circuits::PedalType::PhotoVibe: return "INTENSITY";
        case dsp::circuits::PedalType::None:
        default: return "TONE";
    }
}

juce::String VintampedAudioProcessorEditor::getLevelKnobLabel() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::BritBluesOD: return "VOLUME";
        case dsp::circuits::PedalType::GreenOD9: return "LEVEL";
        case dsp::circuits::PedalType::YellowAsymOD: return "LEVEL";
        case dsp::circuits::PedalType::RoundFuzzGe: return "VOLUME";
        case dsp::circuits::PedalType::TrebleBooster: return "LEVEL";
        case dsp::circuits::PedalType::PlusDist: return "OUTPUT";
        case dsp::circuits::PedalType::BlackOpDist: return "VOLUME";
        case dsp::circuits::PedalType::GoldTransparentOD: return "OUTPUT";
        case dsp::circuits::PedalType::OrangeDist: return "LEVEL";
        case dsp::circuits::PedalType::BritFuzzMk2: return "LEVEL";
        case dsp::circuits::PedalType::SustainFuzz: return "VOLUME";
        case dsp::circuits::PedalType::BritDrive: return "VOLUME";
        case dsp::circuits::PedalType::OrangePhase: return "-";
        case dsp::circuits::PedalType::BlueChorus: return "DEPTH";
        case dsp::circuits::PedalType::AnalogEcho: return "INTENSITY";
        case dsp::circuits::PedalType::RedComp: return "OUTPUT";
        case dsp::circuits::PedalType::PhotoVibe: return "VOLUME";
        case dsp::circuits::PedalType::None:
        default: return "LEVEL";
    }
}

juce::String VintampedAudioProcessorEditor::getGainKnobLabel() const {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::Tweed5F6A: return "BRIGHT VOLUME";
        case dsp::circuits::PreampType::Tweed5E3: return "BRIGHT VOLUME";
        case dsp::circuits::PreampType::Tweed5F1: return "VOLUME";
        case dsp::circuits::PreampType::BlackfaceAB763: return "VOLUME";
        case dsp::circuits::PreampType::Blackface1x10: return "VOLUME";
        case dsp::circuits::PreampType::SolidState25: return "VOLUME";
        case dsp::circuits::PreampType::Blackface2x12: return "VOLUME";
        case dsp::circuits::PreampType::BritLead2203: return "PRE-AMP";
        case dsp::circuits::PreampType::ClassA30ToneUnit: return "BRILLIANT VOLUME"; // VR2 Brilliant volume (OS/065)
        case dsp::circuits::PreampType::ClassA15EF86: return "VOLUME"; // VR1 Normal volume (OA/031)
        case dsp::circuits::PreampType::BritKT66:
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritEL34: return "LOUDNESS I";
        default: return "GAIN";
    }
}

juce::String VintampedAudioProcessorEditor::getBassKnobLabel() const {
    return "BASS";
}

juce::String VintampedAudioProcessorEditor::getMiddleKnobLabel() const {
    if (getCurrentPreampType() == dsp::circuits::PreampType::ClassA30ToneUnit
        || getCurrentPreampType() == dsp::circuits::PreampType::ClassA15EF86) {
        return "CUT";
    }
    return "MIDDLE";
}

juce::String VintampedAudioProcessorEditor::getTrebleKnobLabel() const {
    if (getCurrentPreampType() == dsp::circuits::PreampType::Tweed5E3) return "TONE";
    return "TREBLE";
}

juce::String VintampedAudioProcessorEditor::getPedalSectionTitle() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::BritBluesOD: return "1. PEDAL: '91 BRIT BLUES OD";
        case dsp::circuits::PedalType::GreenOD9: return "1. PEDAL: GREEN OD 9";
        case dsp::circuits::PedalType::YellowAsymOD: return "1. PEDAL: YELLOW ASYM OD";
        case dsp::circuits::PedalType::RoundFuzzGe: return "1. PEDAL: ROUND FUZZ";
        case dsp::circuits::PedalType::TrebleBooster: return "1. PEDAL: '65 TREBLE BOOSTER";
        case dsp::circuits::PedalType::PlusDist: return "1. PEDAL: PLUS DIST";
        case dsp::circuits::PedalType::BlackOpDist: return "1. PEDAL: BLACK OP DIST";
        case dsp::circuits::PedalType::GoldTransparentOD: return "1. PEDAL: GOLD TRANSPARENT OD";
        case dsp::circuits::PedalType::OrangeDist: return "1. PEDAL: ORANGE DIST 1";
        case dsp::circuits::PedalType::BritFuzzMk2: return "1. PEDAL: BRIT FUZZ MKII";
        case dsp::circuits::PedalType::SustainFuzz: return "1. PEDAL: SUSTAIN FUZZ";
        case dsp::circuits::PedalType::BritDrive: return "1. PEDAL: BRIT DRIVE";
        case dsp::circuits::PedalType::OrangePhase: return "1. PEDAL: ORANGE PHASE";
        case dsp::circuits::PedalType::BlueChorus: return "1. PEDAL: BLUE CHORUS";
        case dsp::circuits::PedalType::AnalogEcho: return "1. PEDAL: ANALOG ECHO";
        case dsp::circuits::PedalType::RedComp: return "1. PEDAL: RED COMP";
        case dsp::circuits::PedalType::PhotoVibe: return "1. PEDAL: PHOTO VIBE";
        case dsp::circuits::PedalType::None:
        default: return "1. STOMPBOX PEDAL";
    }
}

juce::String VintampedAudioProcessorEditor::getPreampSectionTitle() const {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return "2. PREAMP: '65 BLACKFACE";
        case dsp::circuits::PreampType::Blackface1x10: return "2. PREAMP: '65 BLACKFACE 1x10 (AA1164)";
        case dsp::circuits::PreampType::SolidState25: return "2. PREAMP: '85 SOLID STATE OP-AMP";
        case dsp::circuits::PreampType::Blackface2x12: return "2. PREAMP: '65 BLACKFACE 2x12 (AB763)";
        case dsp::circuits::PreampType::Tweed5F6A: return "2. PREAMP: '59 TWEED 4x10 (5F6-A)";
        case dsp::circuits::PreampType::Tweed5F1: return "2. PREAMP: '58 TWEED 1x8 (5F1)";
        case dsp::circuits::PreampType::Tweed5E3: return "2. PREAMP: '57 TWEED 1x12 (5E3)";
        case dsp::circuits::PreampType::BritKT66: return "2. PREAMP: '62 BRIT KT66 TREMOLO";
        case dsp::circuits::PreampType::BritEL34: return "2. PREAMP: '69 BRIT EL34";
        case dsp::circuits::PreampType::BritKT66Head: return "2. PREAMP: '65 BRIT KT66 HEAD";
        case dsp::circuits::PreampType::ClassA30ToneUnit: return "2. PREAMP: '63 CLASS-A 30 TREBLE";
        case dsp::circuits::PreampType::ClassA15EF86: return "2. PREAMP: '60 CLASS-A 15 EF86";
        case dsp::circuits::PreampType::BritLead2203:
        default: return "2. PREAMP: '81 HIGH-GAIN 2203";
    }
}

juce::String VintampedAudioProcessorEditor::getPowerampSectionTitle() const {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::_6V6_22W: return "4. POWERAMP: 6V6 (22W P-P)";
        case dsp::circuits::PowerampType::PushPull6V6_1x10: return "4. POWERAMP: 2x 6V6 / 5U4GB (FIXED BIAS)";
        case dsp::circuits::PowerampType::SolidState25W: return "4. POWERAMP: 25 W TRANSISTOR CLASS AB";
        case dsp::circuits::PowerampType::SingleEnded6V6: return "4. POWERAMP: 6V6 SINGLE-ENDED / 5Y3";
        case dsp::circuits::PowerampType::PushPull6V6_5E3: return "4. POWERAMP: 2x 6V6 / 5Y3 (CATHODE BIAS)";
        case dsp::circuits::PowerampType::_6L6_45W:
            return getCurrentPreampType()==dsp::circuits::PreampType::Tweed5F6A
                ? "4. POWERAMP: 2x 5881 / GZ34"
                : "4. POWERAMP: 6L6 (45W P-P)";
        case dsp::circuits::PowerampType::KT66_30W: return "4. POWERAMP: KT66 (30W P-P)";
        case dsp::circuits::PowerampType::KT66_Head65: return "4. POWERAMP: 2x KT66 / GZ34 (30W P-P)";
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return "4. POWERAMP: EL84 (CLASS-A)";
        case dsp::circuits::PowerampType::EL34_50W: return "4. POWERAMP: 2x EL34 (2204, 50W P-P)";
        case dsp::circuits::PowerampType::EL84_15W_ClassA15: return "4. POWERAMP: 2x EL84 / EZ81 (15W)";
        case dsp::circuits::PowerampType::EL34_Brit69:
            return britEL34ModelBox_.comboBox.getSelectedItemIndex() == plugin_amp::kBritEL341987
                ? "4. POWERAMP: 2x EL34 (1987, 50W P-P)" : "4. POWERAMP: 4x EL34 (1959, 100W P-P)";
        case dsp::circuits::PowerampType::EL34_100W:
        default: return "4. POWERAMP: 4x EL34 (2203, 100W P-P)";
    }
}

juce::Colour VintampedAudioProcessorEditor::getPedalSectionAccent() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::BritBluesOD: return juce::Colour(0xffd4af37);
        case dsp::circuits::PedalType::GreenOD9: return juce::Colour(0xff4a7c59);
        case dsp::circuits::PedalType::YellowAsymOD: return juce::Colour(0xffe5a912);
        case dsp::circuits::PedalType::RoundFuzzGe: return juce::Colour(0xff4a6984);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xffa8b0ba);
        case dsp::circuits::PedalType::PlusDist: return juce::Colour(0xffe2d6a8);
        case dsp::circuits::PedalType::BlackOpDist: return juce::Colour(0xff9aa0aa);
        case dsp::circuits::PedalType::GoldTransparentOD: return juce::Colour(0xfff0d68a);
        case dsp::circuits::PedalType::OrangeDist: return juce::Colour(0xffffb347);
        case dsp::circuits::PedalType::BritFuzzMk2: return juce::Colour(0xffd8d2c4);
        case dsp::circuits::PedalType::SustainFuzz: return juce::Colour(0xffe0453a);
        case dsp::circuits::PedalType::BritDrive: return juce::Colour(0xffe2583a);
        case dsp::circuits::PedalType::OrangePhase: return juce::Colour(0xffff9a3c);
        case dsp::circuits::PedalType::BlueChorus: return juce::Colour(0xff6fb7e6);
        case dsp::circuits::PedalType::AnalogEcho: return juce::Colour(0xffe58aa8);
        case dsp::circuits::PedalType::RedComp: return juce::Colour(0xffff6a5c);
        case dsp::circuits::PedalType::PhotoVibe: return juce::Colour(0xffd8c27a);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff60646c);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPreampSectionAccent() const {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::SolidState25:
        case dsp::circuits::PreampType::Blackface1x10:
        case dsp::circuits::PreampType::Blackface2x12:
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xffccd2dc);
        case dsp::circuits::PreampType::Tweed5F1:
        case dsp::circuits::PreampType::Tweed5E3:
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xffc99b53);
        case dsp::circuits::PreampType::BritEL34:
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritKT66: return juce::Colour(0xffd4af37);
        case dsp::circuits::PreampType::ClassA15EF86:
        case dsp::circuits::PreampType::ClassA30ToneUnit: return juce::Colour(0xff8a2327);
        case dsp::circuits::PreampType::BritLead2203:
        default: return juce::Colour(0xffe0ba55);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPowerampSectionAccent() const {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::SolidState25W:
        case dsp::circuits::PowerampType::PushPull6V6_1x10:
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xffccd2dc);
        case dsp::circuits::PowerampType::SingleEnded6V6:
        case dsp::circuits::PowerampType::PushPull6V6_5E3:
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xffc99b53);
        case dsp::circuits::PowerampType::KT66_Head65:
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xffd4af37);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff8a2327);
        case dsp::circuits::PowerampType::EL34_100W:
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xffe0ba55);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPedalBgTop() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::GreenOD9: return juce::Colour(0xff2d6639);          // Green
        case dsp::circuits::PedalType::YellowAsymOD: return juce::Colour(0xffd49d15);          // Warm yellow
        case dsp::circuits::PedalType::BritBluesOD: return juce::Colour(0xff25272e); // Matte black folded steel
        case dsp::circuits::PedalType::RoundFuzzGe: return juce::Colour(0xff2c5468);     // Vintage Hammered Teal / Blue
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff4c515a);// Vintage Hammered Steel Grey
        case dsp::circuits::PedalType::PlusDist: return juce::Colour(0xffcdbf8c); // Sand
        case dsp::circuits::PedalType::BlackOpDist: return juce::Colour(0xff2a2b2f); // Black crinkle
        case dsp::circuits::PedalType::GoldTransparentOD: return juce::Colour(0xffc9a344); // Gold
        case dsp::circuits::PedalType::OrangeDist: return juce::Colour(0xffe8741c); // Orange
        case dsp::circuits::PedalType::BritFuzzMk2: return juce::Colour(0xff8e8a80); // Hammered grey
        case dsp::circuits::PedalType::SustainFuzz: return juce::Colour(0xffd9d4ca); // Off-white
        case dsp::circuits::PedalType::BritDrive: return juce::Colour(0xff2b2624); // Black, warm
        case dsp::circuits::PedalType::OrangePhase: return juce::Colour(0xffef7d1a); // Orange
        case dsp::circuits::PedalType::BlueChorus: return juce::Colour(0xff3f86c4); // Blue
        case dsp::circuits::PedalType::AnalogEcho: return juce::Colour(0xffb8466c); // Magenta
        case dsp::circuits::PedalType::RedComp: return juce::Colour(0xffc4232b); // Red
        case dsp::circuits::PedalType::PhotoVibe: return juce::Colour(0xff5d6166); // Grey hammertone
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff181a1d);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPedalBgBottom() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::GreenOD9: return juce::Colour(0xff1b4224);          // Deep green
        case dsp::circuits::PedalType::YellowAsymOD: return juce::Colour(0xff9e7208);          // Deep gold yellow
        case dsp::circuits::PedalType::BritBluesOD: return juce::Colour(0xff121417); // Deep Charcoal
        case dsp::circuits::PedalType::RoundFuzzGe: return juce::Colour(0xff182e38);     // Deep Teal
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff2a2c32);// Dark Hammered Steel
        case dsp::circuits::PedalType::PlusDist: return juce::Colour(0xff8f8158); // Deep sand
        case dsp::circuits::PedalType::BlackOpDist: return juce::Colour(0xff121315);
        case dsp::circuits::PedalType::GoldTransparentOD: return juce::Colour(0xff8a6a1e);
        case dsp::circuits::PedalType::OrangeDist: return juce::Colour(0xffa84a0c);
        case dsp::circuits::PedalType::BritFuzzMk2: return juce::Colour(0xff4a4740);
        case dsp::circuits::PedalType::SustainFuzz: return juce::Colour(0xff9c968a);
        case dsp::circuits::PedalType::BritDrive: return juce::Colour(0xff141110);
        case dsp::circuits::PedalType::OrangePhase: return juce::Colour(0xffb4540a);
        case dsp::circuits::PedalType::BlueChorus: return juce::Colour(0xff1f4f7c);
        case dsp::circuits::PedalType::AnalogEcho: return juce::Colour(0xff6e2440);
        case dsp::circuits::PedalType::RedComp: return juce::Colour(0xff7a1016);
        case dsp::circuits::PedalType::PhotoVibe: return juce::Colour(0xff33363a);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff101114);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPedalPillTop() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::GreenOD9: return juce::Colour(0xff1f4528);
        case dsp::circuits::PedalType::YellowAsymOD: return juce::Colour(0xff523d0c);
        case dsp::circuits::PedalType::BritBluesOD: return juce::Colour(0xff2d2614);
        case dsp::circuits::PedalType::RoundFuzzGe: return juce::Colour(0xff1e3946);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff34383e);
        case dsp::circuits::PedalType::PlusDist: return juce::Colour(0xff4a4330);
        case dsp::circuits::PedalType::BlackOpDist: return juce::Colour(0xff2e3036);
        case dsp::circuits::PedalType::GoldTransparentOD: return juce::Colour(0xff5a4618);
        case dsp::circuits::PedalType::OrangeDist: return juce::Colour(0xff5c2a08);
        case dsp::circuits::PedalType::BritFuzzMk2: return juce::Colour(0xff33312c);
        case dsp::circuits::PedalType::SustainFuzz: return juce::Colour(0xff4a1414);
        case dsp::circuits::PedalType::BritDrive: return juce::Colour(0xff4a1c12);
        case dsp::circuits::PedalType::OrangePhase: return juce::Colour(0xff2b1c10);
        case dsp::circuits::PedalType::BlueChorus: return juce::Colour(0xff101f2b);
        case dsp::circuits::PedalType::AnalogEcho: return juce::Colour(0xff2b131c);
        case dsp::circuits::PedalType::RedComp: return juce::Colour(0xff2b1012);
        case dsp::circuits::PedalType::PhotoVibe: return juce::Colour(0xff1f1f1c);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff1c1e22);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPedalPillBottom() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::GreenOD9: return juce::Colour(0xff132b1a);
        case dsp::circuits::PedalType::YellowAsymOD: return juce::Colour(0xff362706);
        case dsp::circuits::PedalType::BritBluesOD: return juce::Colour(0xff191408);
        case dsp::circuits::PedalType::RoundFuzzGe: return juce::Colour(0xff13232c);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff202226);
        case dsp::circuits::PedalType::PlusDist: return juce::Colour(0xff2c271b);
        case dsp::circuits::PedalType::BlackOpDist: return juce::Colour(0xff17181b);
        case dsp::circuits::PedalType::GoldTransparentOD: return juce::Colour(0xff32270c);
        case dsp::circuits::PedalType::OrangeDist: return juce::Colour(0xff331704);
        case dsp::circuits::PedalType::BritFuzzMk2: return juce::Colour(0xff1c1b18);
        case dsp::circuits::PedalType::SustainFuzz: return juce::Colour(0xff2a0b0b);
        case dsp::circuits::PedalType::BritDrive: return juce::Colour(0xff260e09);
        case dsp::circuits::PedalType::OrangePhase: return juce::Colour(0xff160e08);
        case dsp::circuits::PedalType::BlueChorus: return juce::Colour(0xff081016);
        case dsp::circuits::PedalType::AnalogEcho: return juce::Colour(0xff16090e);
        case dsp::circuits::PedalType::RedComp: return juce::Colour(0xff160708);
        case dsp::circuits::PedalType::PhotoVibe: return juce::Colour(0xff10100e);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff141518);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPedalBorderColour() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::GreenOD9: return juce::Colour(0xff559666);
        case dsp::circuits::PedalType::YellowAsymOD: return juce::Colour(0xffe8b835);
        case dsp::circuits::PedalType::BritBluesOD: return juce::Colour(0xffd4af37); // Gold border
        case dsp::circuits::PedalType::RoundFuzzGe: return juce::Colour(0xff4a7b94);
        case dsp::circuits::PedalType::TrebleBooster: return juce::Colour(0xff6e7480);
        case dsp::circuits::PedalType::PlusDist: return juce::Colour(0xffe8dcae);
        case dsp::circuits::PedalType::BlackOpDist: return juce::Colour(0xff7d838e);
        case dsp::circuits::PedalType::GoldTransparentOD: return juce::Colour(0xfff3dc96);
        case dsp::circuits::PedalType::OrangeDist: return juce::Colour(0xffffc07a);
        case dsp::circuits::PedalType::BritFuzzMk2: return juce::Colour(0xffb8b2a4);
        case dsp::circuits::PedalType::SustainFuzz: return juce::Colour(0xffeeeae2);
        case dsp::circuits::PedalType::BritDrive: return juce::Colour(0xffa8442c);
        case dsp::circuits::PedalType::OrangePhase: return juce::Colour(0xffffb066);
        case dsp::circuits::PedalType::BlueChorus: return juce::Colour(0xff9ad0f2);
        case dsp::circuits::PedalType::AnalogEcho: return juce::Colour(0xfff2aec4);
        case dsp::circuits::PedalType::RedComp: return juce::Colour(0xfff08a84);
        case dsp::circuits::PedalType::PhotoVibe: return juce::Colour(0xffa9adb2);
        case dsp::circuits::PedalType::None:
        default: return juce::Colour(0xff363a42);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPreampBgTop() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::SolidState25:
        case dsp::circuits::PreampType::Blackface1x10:
        case dsp::circuits::PreampType::Blackface2x12:
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff14171d);
        case dsp::circuits::PreampType::Tweed5F1:
        case dsp::circuits::PreampType::Tweed5E3:
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff1b1612);
        case dsp::circuits::PreampType::BritEL34:
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritKT66: return juce::Colour(0xff181612);
        case dsp::circuits::PreampType::ClassA15EF86:
        case dsp::circuits::PreampType::ClassA30ToneUnit: return juce::Colour(0xff171012);
        case dsp::circuits::PreampType::BritLead2203:
        default: return juce::Colour(0xff181612);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPreampBgBottom() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::SolidState25:
        case dsp::circuits::PreampType::Blackface1x10:
        case dsp::circuits::PreampType::Blackface2x12:
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff0e1014);
        case dsp::circuits::PreampType::Tweed5F1:
        case dsp::circuits::PreampType::Tweed5E3:
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff110d0a);
        case dsp::circuits::PreampType::BritEL34:
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritKT66: return juce::Colour(0xff100e0a);
        case dsp::circuits::PreampType::ClassA15EF86:
        case dsp::circuits::PreampType::ClassA30ToneUnit: return juce::Colour(0xff100a0b);
        case dsp::circuits::PreampType::BritLead2203:
        default: return juce::Colour(0xff100e0a);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPreampPillTop() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::SolidState25:
        case dsp::circuits::PreampType::Blackface1x10:
        case dsp::circuits::PreampType::Blackface2x12:
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff2c323c);
        case dsp::circuits::PreampType::Tweed5F1:
        case dsp::circuits::PreampType::Tweed5E3:
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff3c2c1a);
        case dsp::circuits::PreampType::BritEL34:
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritKT66: return juce::Colour(0xff332811);
        case dsp::circuits::PreampType::ClassA15EF86:
        case dsp::circuits::PreampType::ClassA30ToneUnit: return juce::Colour(0xff361214);
        case dsp::circuits::PreampType::BritLead2203:
        default: return juce::Colour(0xff382e14);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPreampPillBottom() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::SolidState25:
        case dsp::circuits::PreampType::Blackface1x10:
        case dsp::circuits::PreampType::Blackface2x12:
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff1d222a);
        case dsp::circuits::PreampType::Tweed5F1:
        case dsp::circuits::PreampType::Tweed5E3:
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff261b0f);
        case dsp::circuits::PreampType::BritEL34:
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritKT66: return juce::Colour(0xff1e1708);
        case dsp::circuits::PreampType::ClassA15EF86:
        case dsp::circuits::PreampType::ClassA30ToneUnit: return juce::Colour(0xff20090a);
        case dsp::circuits::PreampType::BritLead2203:
        default: return juce::Colour(0xff201a08);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPreampBorderColour() const noexcept {
    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::SolidState25:
        case dsp::circuits::PreampType::Blackface1x10:
        case dsp::circuits::PreampType::Blackface2x12:
        case dsp::circuits::PreampType::BlackfaceAB763: return juce::Colour(0xff3d4756);
        case dsp::circuits::PreampType::Tweed5F1:
        case dsp::circuits::PreampType::Tweed5E3:
        case dsp::circuits::PreampType::Tweed5F6A: return juce::Colour(0xff523e25);
        case dsp::circuits::PreampType::BritEL34:
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritKT66: return juce::Colour(0xff4a3a19);
        case dsp::circuits::PreampType::ClassA15EF86:
        case dsp::circuits::PreampType::ClassA30ToneUnit: return juce::Colour(0xff481a1c);
        case dsp::circuits::PreampType::BritLead2203:
        default: return juce::Colour(0xff4e3e1c);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPowerampBgTop() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::SolidState25W:
        case dsp::circuits::PowerampType::PushPull6V6_1x10:
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff13161a);
        case dsp::circuits::PowerampType::SingleEnded6V6:
        case dsp::circuits::PowerampType::PushPull6V6_5E3:
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff1b1612);
        case dsp::circuits::PowerampType::KT66_Head65:
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff181612);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff171012);
        case dsp::circuits::PowerampType::EL34_100W:
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff181612);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPowerampBgBottom() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::SolidState25W:
        case dsp::circuits::PowerampType::PushPull6V6_1x10:
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff0d0f12);
        case dsp::circuits::PowerampType::SingleEnded6V6:
        case dsp::circuits::PowerampType::PushPull6V6_5E3:
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff110d0a);
        case dsp::circuits::PowerampType::KT66_Head65:
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff100e0a);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff100a0b);
        case dsp::circuits::PowerampType::EL34_100W:
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff100e0a);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPowerampPillTop() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::SolidState25W:
        case dsp::circuits::PowerampType::PushPull6V6_1x10:
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff262d36);
        case dsp::circuits::PowerampType::SingleEnded6V6:
        case dsp::circuits::PowerampType::PushPull6V6_5E3:
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff3c2c1a);
        case dsp::circuits::PowerampType::KT66_Head65:
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff332811);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff361214);
        case dsp::circuits::PowerampType::EL34_100W:
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff382e14);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPowerampPillBottom() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::SolidState25W:
        case dsp::circuits::PowerampType::PushPull6V6_1x10:
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff181d24);
        case dsp::circuits::PowerampType::SingleEnded6V6:
        case dsp::circuits::PowerampType::PushPull6V6_5E3:
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff261b0f);
        case dsp::circuits::PowerampType::KT66_Head65:
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff1e1708);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff20090a);
        case dsp::circuits::PowerampType::EL34_100W:
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff201a08);
    }
}

juce::Colour VintampedAudioProcessorEditor::getPowerampBorderColour() const noexcept {
    switch (getCurrentPowerampType()) {
        case dsp::circuits::PowerampType::SolidState25W:
        case dsp::circuits::PowerampType::PushPull6V6_1x10:
        case dsp::circuits::PowerampType::_6V6_22W: return juce::Colour(0xff354150);
        case dsp::circuits::PowerampType::SingleEnded6V6:
        case dsp::circuits::PowerampType::PushPull6V6_5E3:
        case dsp::circuits::PowerampType::_6L6_45W: return juce::Colour(0xff523e25);
        case dsp::circuits::PowerampType::KT66_Head65:
        case dsp::circuits::PowerampType::KT66_30W: return juce::Colour(0xff4a3a19);
        case dsp::circuits::PowerampType::EL84_30W_ClassA: return juce::Colour(0xff481a1c);
        case dsp::circuits::PowerampType::EL34_100W:
        case dsp::circuits::PowerampType::EL34_50W:
        default: return juce::Colour(0xff4e3e1c);
    }
}

// =============================================================================
// Unified Amplifier Chassis & Authentic Skins (Issue 28)
// =============================================================================

dsp::circuits::RigPreset VintampedAudioProcessorEditor::getCurrentRigPreset() const noexcept {
    const int idx = rigPresetBox_.comboBox.getSelectedId() - 1; // item ID = parameter index + 1
    if (idx >= 0 && idx < plugin_amp::kNumAmps) {
        return static_cast<dsp::circuits::RigPreset>(idx);
    }
    return dsp::circuits::RigPreset::BritKT66_62;
}

juce::String VintampedAudioProcessorEditor::getPedalSectionSubtitle() const {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::BritBluesOD: return "VINTAGE OVERDRIVE";
        case dsp::circuits::PedalType::GreenOD9: return "TUBE OVERDRIVE";
        case dsp::circuits::PedalType::YellowAsymOD: return "ASYMMETRIC DRIVE";
        case dsp::circuits::PedalType::RoundFuzzGe: return "GE / SI FUZZ";
        case dsp::circuits::PedalType::TrebleBooster: return "GERMANIUM BOOST";
        case dsp::circuits::PedalType::PlusDist: return "OP-AMP DISTORTION";
        case dsp::circuits::PedalType::BlackOpDist: return "LM308 DISTORTION";
        case dsp::circuits::PedalType::GoldTransparentOD: return "CLEAN-BLEND OVERDRIVE";
        case dsp::circuits::PedalType::OrangeDist: return "DISTORTION";
        case dsp::circuits::PedalType::BritFuzzMk2: return "3-TRANSISTOR GE FUZZ";
        case dsp::circuits::PedalType::SustainFuzz: return "FOUR-TRANSISTOR FUZZ";
        case dsp::circuits::PedalType::BritDrive: return "OP-AMP / LED CLIPPING";
        case dsp::circuits::PedalType::OrangePhase: return "FOUR-STAGE JFET PHASER";
        case dsp::circuits::PedalType::BlueChorus: return "BUCKET-BRIGADE CHORUS";
        case dsp::circuits::PedalType::AnalogEcho: return "BUCKET-BRIGADE DELAY";
        case dsp::circuits::PedalType::RedComp: return "OTA COMPRESSOR";
        case dsp::circuits::PedalType::PhotoVibe: return "LAMP AND PHOTOCELL PHASER";
        case dsp::circuits::PedalType::None:
        default: return "BYPASSED";
    }
}

juce::String VintampedAudioProcessorEditor::getAmpSectionTitle() const {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return "2. AMPLIFIER: '65 BLACKFACE REVERB (AB763)";
            case dsp::circuits::RigPreset::Blackface65_1x10: return "2. AMPLIFIER: '65 BLACKFACE 1x10 REVERB (AA1164)";
            case dsp::circuits::RigPreset::SolidState85_1x10: return "2. AMPLIFIER: '85 SOLID STATE 1x10 REVERB";
            case dsp::circuits::RigPreset::Tweed59: return "2. AMPLIFIER: '59 TWEED 4x10 (5F6-A)";
            case dsp::circuits::RigPreset::Tweed58_1x8: return "2. AMPLIFIER: '58 TWEED 1x8 (5F1)";
            case dsp::circuits::RigPreset::Tweed57_1x12: return "2. AMPLIFIER: '57 TWEED 1x12 (5E3)";
            case dsp::circuits::RigPreset::BritKT66_62: return "2. AMPLIFIER: '62 BRIT KT66 TREMOLO";
            case dsp::circuits::RigPreset::BritKT66_65: return "2. AMPLIFIER: '65 BRIT KT66 HEAD";
            case dsp::circuits::RigPreset::BritEL34_69: return "2. AMPLIFIER: '69 BRIT EL34";
            case dsp::circuits::RigPreset::ClassA30Chime: return "2. AMPLIFIER: '63 CLASS-A 30 TREBLE";
            case dsp::circuits::RigPreset::ClassA15EF86: return "2. AMPLIFIER: '60 CLASS-A 15";
            case dsp::circuits::RigPreset::BritLeadHighGain: return "2. AMPLIFIER: '81 BRIT LEAD";
            default: break;
        }
    }

    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return "2. AMPLIFIER: '65 BLACKFACE";
        case dsp::circuits::PreampType::Blackface1x10: return "2. AMPLIFIER: '65 BLACKFACE 1x10 REVERB (AA1164)";
        case dsp::circuits::PreampType::SolidState25: return "2. AMPLIFIER: '85 SOLID STATE 1x10 REVERB";
        case dsp::circuits::PreampType::Blackface2x12: return "2. AMPLIFIER: '65 BLACKFACE 2x12 REVERB (AB763)";
        case dsp::circuits::PreampType::Tweed5F6A: return "2. AMPLIFIER: '59 TWEED 4x10 (5F6-A)";
        case dsp::circuits::PreampType::Tweed5F1: return "2. AMPLIFIER: '58 TWEED 1x8 (5F1)";
        case dsp::circuits::PreampType::Tweed5E3: return "2. AMPLIFIER: '57 TWEED 1x12 (5E3)";
        case dsp::circuits::PreampType::BritKT66: return "2. AMPLIFIER: '62 BRIT KT66 TREMOLO";
        case dsp::circuits::PreampType::BritKT66Head: return "2. AMPLIFIER: '65 BRIT KT66 HEAD";
        case dsp::circuits::PreampType::BritEL34: return "2. AMPLIFIER: '69 BRIT EL34";
        case dsp::circuits::PreampType::ClassA30ToneUnit: return "2. AMPLIFIER: '63 CLASS-A 30 TREBLE";
        case dsp::circuits::PreampType::ClassA15EF86: return "2. AMPLIFIER: '60 CLASS-A 15";
        case dsp::circuits::PreampType::BritLead2203:
        default: return "2. AMPLIFIER: '81 HIGH-GAIN 2203";
    }
}

juce::String VintampedAudioProcessorEditor::getAmpSectionSubtitle() const {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::Blackface65: return "AB763 22W 6V6 + SPRING REVERB";
            case dsp::circuits::RigPreset::Blackface65_1x10: return "AA1164 2x 6V6 + SPRING REVERB";
            case dsp::circuits::RigPreset::SolidState85_1x10: return "25 W TRANSISTOR + SPRING REVERB";
            case dsp::circuits::RigPreset::Tweed59: return "5F6-A: 2x5881 / GZ34";
            case dsp::circuits::RigPreset::Tweed58_1x8: return "5F1: 6V6 SINGLE-ENDED / 5Y3";
            case dsp::circuits::RigPreset::Tweed57_1x12: return "5E3: 2x 6V6 / 5Y3";
            case dsp::circuits::RigPreset::BritKT66_62: return "30W KT66 COMBO / TREMOLO";
            case dsp::circuits::RigPreset::BritKT66_65: return "30W HEAD / 2x KT66 / GZ34";
            case dsp::circuits::RigPreset::BritEL34_69:
                return britEL34ModelBox_.comboBox.getSelectedItemIndex() == plugin_amp::kBritEL341987
                    ? "1987 50W / 2x EL34" : "1959 100W / 4x EL34";
            case dsp::circuits::RigPreset::ClassA30Chime: return "30W CLASS-A EL84 CHIME";
            case dsp::circuits::RigPreset::ClassA15EF86: return "15W EF86 / 2x EL84 / EZ81";
            case dsp::circuits::RigPreset::BritLeadHighGain:
                return getCurrentPowerampType() == dsp::circuits::PowerampType::EL34_100W
                    ? "2203 100W / 4x EL34" : "2204 50W / 2x EL34";
            default: break;
        }
    }

    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::BlackfaceAB763: return "CUSTOM MODULAR AB763";
        case dsp::circuits::PreampType::Blackface1x10: return "AA1164 2x 6V6 + SPRING REVERB";
        case dsp::circuits::PreampType::SolidState25: return "25 W TRANSISTOR + SPRING REVERB";
        case dsp::circuits::PreampType::Blackface2x12: return "AB763 4x 6L6GC + SPRING REVERB";
        case dsp::circuits::PreampType::Tweed5F6A: return "CUSTOM MODULAR 5F6-A";
        case dsp::circuits::PreampType::Tweed5F1: return "5F1: 6V6 SINGLE-ENDED / 5Y3";
        case dsp::circuits::PreampType::Tweed5E3: return "5E3: 2x 6V6 / 5Y3";
        case dsp::circuits::PreampType::BritKT66: return "CUSTOM MODULAR BRIT KT66";
        case dsp::circuits::PreampType::BritKT66Head: return "30W HEAD / 2x KT66 / GZ34";
        case dsp::circuits::PreampType::BritEL34: return "CUSTOM MODULAR BRIT EL34";
        case dsp::circuits::PreampType::ClassA30ToneUnit: return "CUSTOM MODULAR CLASS-A 30";
        case dsp::circuits::PreampType::ClassA15EF86: return "CUSTOM MODULAR CLASS-A 15";
        case dsp::circuits::PreampType::BritLead2203:
        default: return "CUSTOM MODULAR 2203";
    }
}

juce::Colour VintampedAudioProcessorEditor::getAmpChassisAccent() const {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffdbe2ec); // Polished Chrome/Silver
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffc99b53);     // Vintage Lacquered Tweed Amber
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xffd4af37); // Champagne gold
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff9a262a);      // Deep oxblood maroon
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xffe0ba55); // Anodized gold aluminum
            default: break;
        }
    }
    return getPreampSectionAccent();
}

juce::Colour VintampedAudioProcessorEditor::getAmpBgTop() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff14161a); // Deep-black matte
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffdcdfe5);     // Mirrored Chrome panel top highlight
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xffc5a04e); // Brushed champagne gold
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff481318);      // Deep burgundy/maroon
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xffb89642); // Brushed brass/gold anodized
            default: break;
        }
    }
    return getPreampBgTop();
}

juce::Colour VintampedAudioProcessorEditor::getAmpBgBottom() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff090b0d); // Jet-black shadow
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff989da8);     // Mirrored Chrome metallic reflection bottom
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xff8c6e28); // Warm plexi amber shadow
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff2a080c);      // Dark oxblood shadow
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xff7a6020); // Anodized bronze shadow
            default: break;
        }
    }
    return getPreampBgBottom();
}

juce::Colour VintampedAudioProcessorEditor::getAmpPillTop() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff252932);
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffb58b44);     // Tweed lacquer header
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xff443415);
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff330c0f);
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xff3d3114);
            default: break;
        }
    }
    return getPreampPillTop();
}

juce::Colour VintampedAudioProcessorEditor::getAmpPillBottom() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff161920);
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff755420);     // Dark tweed lacquer
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xff2a1f0a);
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff1e0608);
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xff221b08);
            default: break;
        }
    }
    return getPreampPillBottom();
}

juce::Colour VintampedAudioProcessorEditor::getAmpBorderColour() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff6a7588); // Bright silver border
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffd4aa55);     // Golden tweed outer edge
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xffd4af37); // Gold plexi frame
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xffcfb53b);      // Vintage gold piping
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xffd4a737); // Gold extruded aluminum frame
            default: break;
        }
    }
    return getPreampBorderColour();
}

juce::Colour VintampedAudioProcessorEditor::getAmpLabelColour() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xfff0f4fa); // High-contrast bright white
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff121316);     // Classic black lettering on chrome
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xff15120c); // Black serif on gold
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xfff5e6b8);      // Vintage cream/gold on maroon
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xff161308); // Black block font on brass
            default: break;
        }
    }
    return juce::Colour(0xffd4af37);
}

juce::Colour VintampedAudioProcessorEditor::getAmpValueBoxBg() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff0d0f12);
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xfff0f2f6);     // Bright white-silver readout box
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xff2d230e);
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff20070a);
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xff261f0a);
            default: break;
        }
    }
    return juce::Colour(0xff101114);
}

juce::Colour VintampedAudioProcessorEditor::getAmpValueBoxText() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffe8edf5);
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff101114);     // Dark text in bright box
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xfff5d888);
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xfff0ddb0);
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xfff8df90);
            default: break;
        }
    }
    return juce::Colour(0xffe6e8eb);
}

juce::Colour VintampedAudioProcessorEditor::getAmpValueBoxOutline() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff363d4a);
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff787e8c);
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xff755a20);
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff6e1e24);
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xff7a6020);
            default: break;
        }
    }
    return juce::Colour(0x33454a54);
}

juce::Colour VintampedAudioProcessorEditor::getAmpKnobBezel() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xff606875); // Silver fluted skirt bezel
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff25272c);     // Bakelite black collar
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xffc5a04e); // Brass ring
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff45484f);      // Dark ribbed bezel
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xffb89642); // Ribbed gold collar
            default: break;
        }
    }
    return juce::Colour(0xff4a505b);
}

juce::Colour VintampedAudioProcessorEditor::getAmpKnobCap() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffd5dce6); // Silver spun aluminum center cap
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xff151619);     // Vintage black bakelite pointer
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xffd4af37); // Spun gold cap
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xff222428);      // Ribbed black pointer
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xffd4af37); // Anodized gold cap
            default: break;
        }
    }
    return juce::Colour(0xffd4af37);
}

juce::Colour VintampedAudioProcessorEditor::getAmpKnobPointer() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffffffff); // Crisp white indicator line
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffffffff);     // White pointer tick on black
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xffffffff); // White tick on gold
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xfff5e6b8);      // Cream pointer line
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xffffffff); // White tick
            default: break;
        }
    }
    return juce::Colour(0xfff5c063);
}

juce::Colour VintampedAudioProcessorEditor::getAmpKnobArc() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return juce::Colour(0xffa5b4cc); // Silver arc
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return juce::Colour(0xffc99b53);     // Amber arc
            case dsp::circuits::RigPreset::BritEL34_69:
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return juce::Colour(0xffd4af37); // Gold arc
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return juce::Colour(0xffcfb53b);      // Gold arc
            case dsp::circuits::RigPreset::BritLeadHighGain: return juce::Colour(0xffe0ba55); // Gold arc
            default: break;
        }
    }
    return juce::Colour(0xffd48b28);
}

KnobStyle VintampedAudioProcessorEditor::getAmpKnobStyle() const noexcept {
    const auto rigPreset = getCurrentRigPreset();
    if (rigPreset != dsp::circuits::RigPreset::Custom) {
        switch (rigPreset) {
            case dsp::circuits::RigPreset::SolidState85_1x10:
            case dsp::circuits::RigPreset::Blackface65_1x10:
            case dsp::circuits::RigPreset::Blackface65: return KnobStyle::SilverSkirt;
            case dsp::circuits::RigPreset::Tweed58_1x8:
            case dsp::circuits::RigPreset::Tweed57_1x12:
            case dsp::circuits::RigPreset::Tweed59: return KnobStyle::TweedBakelite;
            case dsp::circuits::RigPreset::BritKT66_65:
            case dsp::circuits::RigPreset::BritKT66_62: return KnobStyle::ClassicGold;
            case dsp::circuits::RigPreset::ClassA15EF86:
            case dsp::circuits::RigPreset::ClassA30Chime: return KnobStyle::PointerFin;
            case dsp::circuits::RigPreset::BritLeadHighGain: return KnobStyle::ClassicGold;
            default: break;
        }
    }

    switch (getCurrentPreampType()) {
        case dsp::circuits::PreampType::SolidState25:
        case dsp::circuits::PreampType::Blackface1x10:
        case dsp::circuits::PreampType::Blackface2x12:
        case dsp::circuits::PreampType::BlackfaceAB763: return KnobStyle::SilverSkirt;
        case dsp::circuits::PreampType::Tweed5E3:
        case dsp::circuits::PreampType::Tweed5F6A: return KnobStyle::TweedBakelite;
        case dsp::circuits::PreampType::BritKT66Head:
        case dsp::circuits::PreampType::BritKT66: return KnobStyle::ClassicGold;
        case dsp::circuits::PreampType::ClassA15EF86:
        case dsp::circuits::PreampType::ClassA30ToneUnit: return KnobStyle::PointerFin;
        case dsp::circuits::PreampType::BritLead2203:
        default: return KnobStyle::ClassicGold;
    }
}

KnobStyle VintampedAudioProcessorEditor::getPedalKnobStyle() const noexcept {
    switch (getCurrentPedalType()) {
        case dsp::circuits::PedalType::GreenOD9:
        case dsp::circuits::PedalType::YellowAsymOD: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::BritBluesOD: return KnobStyle::PedalBritBluesOD;
        case dsp::circuits::PedalType::RoundFuzzGe: return KnobStyle::PedalRoundFuzzGe;
        case dsp::circuits::PedalType::TrebleBooster: return KnobStyle::PedalTrebleBooster;
        case dsp::circuits::PedalType::PlusDist: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::BlackOpDist: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::GoldTransparentOD: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::OrangeDist: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::BritFuzzMk2: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::SustainFuzz: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::BritDrive: return KnobStyle::Standard;
        case dsp::circuits::PedalType::OrangePhase: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::BlueChorus: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::AnalogEcho: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::RedComp: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::PhotoVibe: return KnobStyle::PedalKnurled;
        case dsp::circuits::PedalType::None:
        default: return KnobStyle::Standard;
    }
}


// Product name chosen in #73 (also PRODUCT_NAME since #77).
static constexpr const char* kLegalProductName = "Vintamped";
juce::String VintampedAudioProcessorEditor::getBuildBadge() const {
    // Short form for the header: version, commit, '*' = built with local changes.
    return juce::String("v" WDF_RELEASE_VERSION " | ") + juce::String::fromUTF8(wdf::build::gitCommit())
        + (wdf::build::gitDirty() ? "*" : "");
}
juce::String VintampedAudioProcessorEditor::getReleaseIdentity() const {
    return juce::String("Loaded: ") + plugin_edition::pluginName(processor_.getEdition()) + " " WDF_RELEASE_VERSION " | Source: "
        + juce::String::fromUTF8(wdf::build::gitBranch()) + " @ " + juce::String::fromUTF8(wdf::build::gitCommit())
        + (wdf::build::gitDirty() ? " + local changes" : "")
        + " | Build: " + juce::String::fromUTF8(wdf::build::buildTime());
}
void VintampedAudioProcessorEditor::syncTrebleBoosterControl() {
    if(!trebleBoosterKnob_.slider.isMouseButtonDown()) {
        auto& a = processor_.getAPVTS();
        const auto* drive = a.getRawParameterValue(pedalParam("pedal_drive"));
        const auto* level = a.getRawParameterValue(pedalParam("pedal_level"));
        if (drive == nullptr || level == nullptr) return;
        const double wiper = drive->load() * level->load();
        trebleBoosterKnob_.slider.setValue(wiper, juce::dontSendNotification);
    }
}
void VintampedAudioProcessorEditor::timerCallback() { pedalChainStrip_.refresh(); syncTrebleBoosterControl(); }

float VintampedAudioProcessorEditor::editionBaseWidth() const noexcept {
    // Design canvas width; every layout coordinate is in these units (height 586).
    return plugin_edition::hasAmp(processor_.getEdition()) ? 980.0f : kPedalsBaseWidth;
}

bool VintampedAudioProcessorEditor::isPedalComponent(const juce::Component* c) const noexcept {
    return c == &pedalChainStrip_ || c == &pedalTypeBox_.comboBox || c == &pedalTypeBox_.label ||
           c == &pedalDriveKnob_.slider || c == &pedalDriveKnob_.label ||
           c == &pedalToneKnob_.slider || c == &pedalToneKnob_.label ||
           c == &pedalLevelKnob_.slider || c == &pedalLevelKnob_.label ||
           c == &pedalBassKnob_.slider || c == &pedalBassKnob_.label ||
           c == &pedalMiddleKnob_.slider || c == &pedalMiddleKnob_.label ||
           c == &trebleBoosterKnob_.slider || c == &trebleBoosterKnob_.label ||
           c == &pedalBypassButton_ || c == &pedalResetButton_ || c == &greenOD9ModToggle_ ||
           c == &bbVersionToggle_ || c == &fuzzVersionToggle_ || c == &sustainVersionToggle_ ||
           c == &phaseVersionToggle_ || c == &vibeModeToggle_;
}

void VintampedAudioProcessorEditor::applyEditionVisibility() {
    // The pedal and amp plugins (issue #139) hide the other part's controls; their
    // parameters do not exist there.
    const auto edition = processor_.getEdition();
    if (edition == plugin_edition::Edition::Full) return;
    for (auto* c : getChildren()) {
        const bool shared = c == &legalInfoButton_ || c == &releaseLabel_ || c == &oversamplingButton_;
        if (shared) continue;
        const bool pedal = isPedalComponent(c);
        if (edition == plugin_edition::Edition::Amp && pedal) c->setVisible(false);
        if (edition == plugin_edition::Edition::Pedals && !pedal) c->setVisible(false);
    }
}

std::unique_ptr<VintampedAudioProcessorEditor::ButtonAttachment>
VintampedAudioProcessorEditor::attachButton(const juce::String& paramId, juce::Button& button) {
    if (processor_.getAPVTS().getParameter(paramId) == nullptr) return {};
    return std::make_unique<ButtonAttachment>(processor_.getAPVTS(), paramId, button);
}
juce::String VintampedAudioProcessorEditor::getLegalNotice() {
    return juce::String(kLegalProductName) + " " WDF_RELEASE_VERSION " - Vintage Amp & Pedal Simulation\n"
        "Copyright (C) 2026 Markus Woeckener\n\n"
        "LICENCE\n"
        "This program is free software under the GNU General Public License version 3 (GPLv3).\n"
        "You may redistribute and modify it under those terms. It is distributed WITHOUT ANY\n"
        "WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A\n"
        "PARTICULAR PURPOSE. Licence text: file LICENSE in the source code,\n"
        "https://www.gnu.org/licenses/gpl-3.0.html\n\n"
        "TRADEMARK NOTICE\n"
        "All product and manufacturer names mentioned are trademarks of their respective owners.\n"
        "Vintamped is not affiliated with or endorsed by these manufacturers. The names are used\n"
        "only to describe the circuits whose sound was studied.\n"
        "VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other\n"
        "countries. ASIO is a trademark of Steinberg Media Technologies GmbH.\n\n"
        "THIRD-PARTY SOFTWARE (details: THIRD_PARTY_NOTICES.md in the source code)\n"
        "- JUCE 7.0.12, Raw Material Software Ltd., under GPLv3 (parts ISC)\n"
        "- VST3 SDK 3.7.8, Steinberg Media Technologies GmbH, under GPLv3\n"
        "- zlib (zlib licence), libpng (libpng licence), FLAC and Ogg Vorbis (BSD), included in JUCE\n"
        "- IJG libjpeg: This software is based in part on the work of the Independent JPEG Group.\n"
        "- Windows standalone with ASIO: ASIO SDK, Steinberg Media Technologies GmbH, under GPLv3\n";
}
void VintampedAudioProcessorEditor::showLegalInfo() {
    auto content = std::make_unique<juce::TextEditor>();
    content->setMultiLine(true); content->setReadOnly(true); content->setScrollbarsShown(true);
    content->setFont(juce::Font(18.0f));
    content->setColour(juce::TextEditor::backgroundColourId, juce::Colours::black);
    content->setColour(juce::TextEditor::textColourId, juce::Colours::white);
    content->setText(getLegalNotice()); content->setSize(920,650);
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(content.release()); options.dialogTitle = juce::String(kLegalProductName) + " - Licence and notices";
    options.dialogBackgroundColour = juce::Colours::black; options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true; options.resizable = true; options.componentToCentreAround = this;
    options.launchAsync();
}
