#include "PluginEditor.h"

// =============================================================================
// VintageChassisLookAndFeel Implementation (Pure-Vector Rendering)
// =============================================================================

VintageChassisLookAndFeel::VintageChassisLookAndFeel() {
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff121417));
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe6e8eb));
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1e2025));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xffe6e8eb));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3c424e));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xffd48b28));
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
    const auto centreX = bounds.getCentreX();
    const auto centreY = bounds.getCentreY();
    const auto rx = centreX - radius;
    const auto ry = centreY - radius;
    const auto rw = radius * 2.0f;

    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // 1. Outer Metallic Bezel Ring
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xff454a54), centreX, ry,
        juce::Colour(0xff1f2126), centreX, ry + rw, false));
    g.fillEllipse(rx, ry, rw, rw);

    // 2. Bezel Border Rim
    g.setColour(juce::Colour(0xff151619));
    g.drawEllipse(rx, ry, rw, rw, 1.5f);

    // 3. Dark Bakelite Knob Body
    const auto innerRadius = radius * 0.82f;
    const auto irx = centreX - innerRadius;
    const auto iry = centreY - innerRadius;
    const auto irw = innerRadius * 2.0f;

    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xff2a2d33), centreX, iry,
        juce::Colour(0xff111214), centreX, iry + irw, false));
    g.fillEllipse(irx, iry, irw, irw);

    // 4. Concentric Machined Texture Grooves
    g.setColour(juce::Colour(0x22ffffff));
    g.drawEllipse(centreX - innerRadius * 0.65f, centreY - innerRadius * 0.65f, innerRadius * 1.30f, innerRadius * 1.30f, 0.8f);
    g.drawEllipse(centreX - innerRadius * 0.40f, centreY - innerRadius * 0.40f, innerRadius * 0.80f, innerRadius * 0.80f, 0.8f);

    // 5. Active Sweep Arc (Amber Glowing Line)
    juce::Path arcPath;
    const auto arcRadius = radius * 0.92f;
    arcPath.addCentredArc(centreX, centreY, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
    g.setColour(juce::Colour(0xffd48b28));
    g.strokePath(arcPath, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 6. Glowing Pointer Line / Dot
    const auto notchStartRadius = innerRadius * 0.25f;
    const auto notchEndRadius = innerRadius * 0.90f;

    juce::Path pointer;
    const float sinA = std::sin(angle);
    const float cosA = -std::cos(angle);

    pointer.startNewSubPath(centreX + notchStartRadius * sinA, centreY + notchStartRadius * cosA);
    pointer.lineTo(centreX + notchEndRadius * sinA, centreY + notchEndRadius * cosA);

    g.setColour(juce::Colour(0xfff0b853));
    g.strokePath(pointer, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Center Gold Cap
    g.setGradientFill(juce::ColourGradient(
        juce::Colour(0xffd4af37), centreX, centreY - innerRadius * 0.20f,
        juce::Colour(0xff8a6d1c), centreX, centreY + innerRadius * 0.20f, false));
    g.fillEllipse(centreX - innerRadius * 0.20f, centreY - innerRadius * 0.20f, innerRadius * 0.40f, innerRadius * 0.40f);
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
    const float toggleHeight = bounds.getHeight();
    const float toggleWidth = toggleHeight * 1.8f;
    const auto toggleRect = juce::Rectangle<float>(bounds.getX(), bounds.getY(), toggleWidth, toggleHeight).reduced(2.0f);

    const bool isOn = button.getToggleState();

    // Toggle Slot Background
    g.setColour(isOn ? juce::Colour(0xff2d2212) : juce::Colour(0xff181a1d));
    g.fillRoundedRectangle(toggleRect, toggleRect.getHeight() * 0.5f);
    g.setColour(isOn ? juce::Colour(0xffd48b28) : juce::Colour(0xff3f454f));
    g.drawRoundedRectangle(toggleRect, toggleRect.getHeight() * 0.5f, 1.2f);

    // Rocker Switch Knob / LED Lamp
    const float knobRadius = toggleRect.getHeight() * 0.40f;
    const float knobX = isOn ? (toggleRect.getRight() - knobRadius - 3.0f) : (toggleRect.getX() + knobRadius + 3.0f);
    const float knobY = toggleRect.getCentreY();

    g.setGradientFill(juce::ColourGradient(
        isOn ? juce::Colour(0xfff5c063) : juce::Colour(0xff777c87), knobX, knobY - knobRadius,
        isOn ? juce::Colour(0xffd48b28) : juce::Colour(0xff383b42), knobX, knobY + knobRadius, false));
    g.fillEllipse(knobX - knobRadius, knobY - knobRadius, knobRadius * 2.0f, knobRadius * 2.0f);

    // Text Label
    g.setColour(button.findColour(juce::ToggleButton::textColourId));
    g.setFont(juce::Font(11.0f, juce::Font::bold));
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
                  { "62 Bluesbreaker", "59 Tweed", "65 Blackface", "81 JCM800", "63 AC30", "Custom" });
    setupComboBox(pedalTypeBox_, "pedal_type", "PEDAL TYPE",
                  { "None", "Bluesbreaker", "TS9", "SD1", "FuzzFace", "TrebleBooster" });
    setupComboBox(preampTypeBox_, "preamp_type", "PREAMP TYPE",
                  { "JTM45", "Bassman 5F6-A", "Blackface AB763", "JCM800 2203", "AC30 Top Boost" });
    setupComboBox(powerampTypeBox_, "poweramp_type", "POWERAMP TYPE",
                  { "KT66 30W", "6L6 45W", "6V6 22W", "EL34 50W", "EL84 30W" });
    setupComboBox(cabTypeBox_, "cab_type", "CABINET TYPE",
                  { "Greenback 4x12", "Tweed 4x10", "Deluxe 1x12", "Vintage30 4x12", "Blue Alnico 2x12" });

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

    // Set fixed GUI window size
    setSize(980, 520);
    setResizable(false, false);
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
    // Background metal chassis
    g.fillAll(juce::Colour(0xff141518));

    // Top Header Banner
    g.setColour(juce::Colour(0xff1c1e23));
    g.fillRect(0, 0, getWidth(), 50);

    g.setColour(juce::Colour(0xffd4af37));
    g.setFont(juce::Font(19.0f, juce::Font::bold));
    g.drawText("WDF GUITAR RIG", 25, 0, 300, 50, juce::Justification::centredLeft);

    g.setFont(juce::Font(11.0f, juce::Font::bold));
    g.setColour(juce::Colour(0xff8a8f99));
    g.drawText("JUCE 8 Pure-Vector Engine | Phase 3", getWidth() - 300, 0, 275, 50, juce::Justification::centredRight);

    // Section Card Backgrounds
    auto drawSection = [&](int x, int y, int w, int h, const juce::String& title) {
        g.setColour(juce::Colour(0xff1b1d22));
        g.fillRoundedRectangle(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), 6.0f);

        g.setColour(juce::Colour(0xff2d313a));
        g.drawRoundedRectangle(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), 6.0f, 1.0f);

        g.setColour(juce::Colour(0xff8d93a0));
        g.setFont(juce::Font(10.0f, juce::Font::bold));
        g.drawText(title, x + 10, y + 8, w - 20, 16, juce::Justification::centredLeft);
    };

    // Routing bar & 3 Main Signal Chain Sections
    drawSection(15, 60, 950, 80, "RIG PRESET & CIRCUIT TOPOLOGY");
    drawSection(15, 150, 275, 355, "1. STOMPBOX PEDAL");
    drawSection(305, 150, 350, 355, "2. TUBE PREAMP & TONE STACK");
    drawSection(670, 150, 295, 355, "3. POWERAMP & MASTER");
}

void WDFGuitarRigAudioProcessorEditor::resized()
{
    // Section Top: Rig Preset & Topology Routing
    rigPresetBox_.label.setBounds(25, 76, 125, 16);
    rigPresetBox_.comboBox.setBounds(25, 96, 125, 28);

    pedalTypeBox_.label.setBounds(160, 76, 115, 16);
    pedalTypeBox_.comboBox.setBounds(160, 96, 115, 28);

    preampTypeBox_.label.setBounds(285, 76, 130, 16);
    preampTypeBox_.comboBox.setBounds(285, 96, 130, 28);

    powerampTypeBox_.label.setBounds(425, 76, 120, 16);
    powerampTypeBox_.comboBox.setBounds(425, 96, 120, 28);

    cabTypeBox_.label.setBounds(555, 76, 135, 16);
    cabTypeBox_.comboBox.setBounds(555, 96, 135, 28);

    cabBypassButton_.setBounds(700, 96, 120, 28);
    oversamplingButton_.setBounds(825, 96, 135, 28);

    // Section 1: Stompbox Pedal (Drive, Tone, Level)
    pedalDriveKnob_.label.setBounds(25, 205, 75, 18);
    pedalDriveKnob_.slider.setBounds(25, 230, 75, 110);

    pedalToneKnob_.label.setBounds(115, 205, 75, 18);
    pedalToneKnob_.slider.setBounds(115, 230, 75, 110);

    pedalLevelKnob_.label.setBounds(205, 205, 75, 18);
    pedalLevelKnob_.slider.setBounds(205, 230, 75, 110);

    // Section 2: Preamp & Tone Stack (Gain, Bass, Middle, Treble)
    gainKnob_.label.setBounds(315, 205, 75, 18);
    gainKnob_.slider.setBounds(315, 230, 75, 110);

    bassKnob_.label.setBounds(400, 205, 75, 18);
    bassKnob_.slider.setBounds(400, 230, 75, 110);

    middleKnob_.label.setBounds(485, 205, 75, 18);
    middleKnob_.slider.setBounds(485, 230, 75, 110);

    trebleKnob_.label.setBounds(570, 205, 75, 18);
    trebleKnob_.slider.setBounds(570, 230, 75, 110);

    // Section 3: Poweramp & Master (Presence, Sag, Master)
    presenceKnob_.label.setBounds(680, 205, 75, 18);
    presenceKnob_.slider.setBounds(680, 230, 75, 110);

    sagKnob_.label.setBounds(775, 205, 75, 18);
    sagKnob_.slider.setBounds(775, 230, 75, 110);

    masterKnob_.label.setBounds(870, 205, 75, 18);
    masterKnob_.slider.setBounds(870, 230, 75, 110);
}
