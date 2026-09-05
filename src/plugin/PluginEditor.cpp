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
                                                juce::Slider& /*slider*/) {
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(2.0f);
    const auto radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    if (radius <= 2.0f) return;

    const auto centreX = bounds.getCentreX();
    const auto centreY = bounds.getCentreY();
    const auto rx = centreX - radius;
    const auto ry = centreY - radius;
    const auto rw = radius * 2.0f;

    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // 1. Outer Metallic Bezel Ring with Chamfer
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xff4a505b), centreX, ry,
        juce::Colour(0xff1c1e22), centreX, ry + rw, false));
    g.fillEllipse(rx, ry, rw, rw);

    // 2. Bezel Border Rim
    g.setColour(juce::Colour(0xff121316));
    g.drawEllipse(rx, ry, rw, rw, 1.5f);

    // 3. Dark Bakelite Knob Body
    const auto innerRadius = radius * 0.82f;
    const auto irx = centreX - innerRadius;
    const auto iry = centreY - innerRadius;
    const auto irw = innerRadius * 2.0f;

    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xff2d3037), centreX, iry,
        juce::Colour(0xff0d0e10), centreX, iry + irw, false));
    g.fillEllipse(irx, iry, irw, irw);

    // 4. Concentric Machined Texture Grooves
    g.setColour(juce::Colour(0x1fffffff));
    g.drawEllipse(centreX - innerRadius * 0.70f, centreY - innerRadius * 0.70f, innerRadius * 1.40f, innerRadius * 1.40f, 0.8f);
    g.drawEllipse(centreX - innerRadius * 0.45f, centreY - innerRadius * 0.45f, innerRadius * 0.90f, innerRadius * 0.90f, 0.8f);

    // 5. Active Sweep Arc (Amber Glowing Line)
    juce::Path arcPath;
    const auto arcRadius = radius * 0.93f;
    arcPath.addCentredArc(centreX, centreY, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
    g.setColour(juce::Colour(0xffd48b28));
    g.strokePath(arcPath, juce::PathStrokeType(std::max(1.5f, radius * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 6. Glowing Pointer Line
    const auto notchStartRadius = innerRadius * 0.20f;
    const auto notchEndRadius = innerRadius * 0.90f;

    juce::Path pointer;
    const float sinA = std::sin(angle);
    const float cosA = -std::cos(angle);

    pointer.startNewSubPath(centreX + notchStartRadius * sinA, centreY + notchStartRadius * cosA);
    pointer.lineTo(centreX + notchEndRadius * sinA, centreY + notchEndRadius * cosA);

    g.setColour(juce::Colour(0xfff5c063));
    g.strokePath(pointer, juce::PathStrokeType(std::max(1.8f, radius * 0.09f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 7. Center Gold Cap
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xffd4af37), centreX, centreY - innerRadius * 0.25f,
        juce::Colour(0xff8a6d1c), centreX, centreY + innerRadius * 0.25f, false));
    g.fillEllipse(centreX - innerRadius * 0.25f, centreY - innerRadius * 0.25f, innerRadius * 0.50f, innerRadius * 0.50f);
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
    setupKnob(masterKnob_, "master", "MASTER", " dB");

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

    // Preset selection change listener
    rigPresetBox_.comboBox.onChange = [this] {
        const int idx = rigPresetBox_.comboBox.getSelectedItemIndex();
        if (idx >= 0 && idx < 5) {
            processor_.applySmartPresetDefaults(static_cast<dsp::circuits::RigPreset>(idx));
        }
    };

    // Enable Resizability and constrain aspect ratio (980 x 520 base canvas, high-accessibility default 1350 x 716)
    setResizable(true, true);
    setResizeLimits(900, 477, 2800, 1485);
    getConstrainer()->setFixedAspectRatio(980.0 / 520.0);
    setSize(1350, 716);
}

WDFGuitarRigAudioProcessorEditor::~WDFGuitarRigAudioProcessorEditor() {
    setLookAndFeel(nullptr);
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
    g.drawText("v0.5.1 (2-Stage BB & Authentic Gain) | Pure-Vector WDF", static_cast<int>(w - 380.0f * scale), 0, static_cast<int>(360.0f * scale), static_cast<int>(headerH), juce::Justification::centredRight);

    // Section Card Renderer Helper
    auto drawSectionCard = [&](float x, float y, float cw, float ch, const juce::String& title, juce::Colour accent) {
        // Outer Card Shadow / Background
        g.setColour(juce::Colour(0xff181a1f));
        g.fillRoundedRectangle(x, y, cw, ch, 6.0f * scale);

        // Subtle Machined Border
        g.setColour(juce::Colour(0xff2c303a));
        g.drawRoundedRectangle(x, y, cw, ch, 6.0f * scale, 1.2f * scale);

        // Header Tab Pill
        const float tabH = 22.0f * scale;
        g.setColour(juce::Colour(0xff1f2229));
        g.fillRoundedRectangle(x + 1.0f, y + 1.0f, cw - 2.0f, tabH, 5.0f * scale);

        // Card Accent Tag
        g.setColour(accent);
        g.fillRoundedRectangle(x + 10.0f * scale, y + 6.0f * scale, 4.0f * scale, tabH - 12.0f * scale, 2.0f * scale);

        g.setFont(juce::Font(std::clamp(10.5f * scale, 8.5f, 14.0f), juce::Font::bold));
        g.setColour(juce::Colour(0xffc5cad4));
        g.drawText(title, static_cast<int>(x + 20.0f * scale), static_cast<int>(y), static_cast<int>(cw - 30.0f * scale), static_cast<int>(tabH), juce::Justification::centredLeft);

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
    drawSectionCard(topCardX, topCardY, topCardW, topCardH, "CIRCUIT TOPOLOGY & MODULAR ROUTING", juce::Colour(0xffd4af37));

    // 2. Lower 3 Signal Chain Sections (Height optimized to eliminate empty bottom space)
    const float lowerCardY = 140.0f * scale;
    const float lowerCardH = h - lowerCardY - 14.0f * scale;

    const float card1W = (topCardW - 24.0f * scale) * 0.30f;
    const float card2W = (topCardW - 24.0f * scale) * 0.38f;
    const float card3W = (topCardW - 24.0f * scale) * 0.32f;

    const float card1X = topCardX;
    const float card2X = card1X + card1W + 12.0f * scale;
    const float card3X = card2X + card2W + 12.0f * scale;

    drawSectionCard(card1X, lowerCardY, card1W, lowerCardH, "1. STOMPBOX PEDAL", juce::Colour(0xffd48b28));
    drawSectionCard(card2X, lowerCardY, card2W, lowerCardH, "2. TUBE PREAMP & TONE STACK", juce::Colour(0xffe5a83b));
    drawSectionCard(card3X, lowerCardY, card3W, lowerCardH, "3. POWERAMP & MASTER", juce::Colour(0xfff0c168));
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

    // 2. Lower 3 Signal Chain Sections
    const float lowerCardY = 140.0f * scale;
    const float lowerCardH = h - lowerCardY - 14.0f * scale;

    const float card1W = (topCardW - 24.0f * scale) * 0.30f;
    const float card2W = (topCardW - 24.0f * scale) * 0.38f;
    const float card3W = (topCardW - 24.0f * scale) * 0.32f;

    const float card1X = topCardX;
    const float card2X = card1X + card1W + 12.0f * scale;
    const float card3X = card2X + card2W + 12.0f * scale;

    const float knobAreaY = lowerCardY + 28.0f * scale;
    const float knobAreaH = lowerCardH - 35.0f * scale;
    const float knobLabelH = 18.0f * scale;
    const float knobSliderH = knobAreaH - knobLabelH - 6.0f * scale;

    // Helper to position Knob and its Label
    auto layoutKnob = [&](KnobControl& knob, float kx, float kw) {
        knob.label.setBounds(static_cast<int>(kx), static_cast<int>(knobAreaY), static_cast<int>(kw), static_cast<int>(knobLabelH));
        knob.slider.setBounds(static_cast<int>(kx), static_cast<int>(knobAreaY + knobLabelH), static_cast<int>(kw), static_cast<int>(knobSliderH));
    };

    // Section 1: Stompbox Pedal (Drive, Tone, Level)
    const float k1W = (card1W - 20.0f * scale) / 3.0f;
    layoutKnob(pedalDriveKnob_, card1X + 10.0f * scale, k1W);
    layoutKnob(pedalToneKnob_, card1X + 10.0f * scale + k1W, k1W);
    layoutKnob(pedalLevelKnob_, card1X + 10.0f * scale + k1W * 2.0f, k1W);

    // Section 2: Preamp & Tone Stack (Gain, Bass, Middle, Treble)
    const float k2W = (card2W - 20.0f * scale) / 4.0f;
    layoutKnob(gainKnob_, card2X + 10.0f * scale, k2W);
    layoutKnob(bassKnob_, card2X + 10.0f * scale + k2W, k2W);
    layoutKnob(middleKnob_, card2X + 10.0f * scale + k2W * 2.0f, k2W);
    layoutKnob(trebleKnob_, card2X + 10.0f * scale + k2W * 3.0f, k2W);

    // Section 3: Poweramp & Master (Presence, Sag, Master)
    const float k3W = (card3W - 20.0f * scale) / 3.0f;
    layoutKnob(presenceKnob_, card3X + 10.0f * scale, k3W);
    layoutKnob(sagKnob_, card3X + 10.0f * scale + k3W, k3W);
    layoutKnob(masterKnob_, card3X + 10.0f * scale + k3W * 2.0f, k3W);
}
