#include "PluginEditor.h"

WDFGuitarRigAudioProcessorEditor::WDFGuitarRigAudioProcessorEditor(WDFGuitarRigAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p)
{
    // Setup Model and Preset Selectors
    setupComboBox(rigPresetBox_, "rig_preset", "RIG PRESET",
                  { "62 Bluesbreaker", "59 Tweed", "65 Blackface", "81 JCM800", "63 AC30", "Custom" });
    setupComboBox(pedalTypeBox_, "pedal_type", "PEDAL TYPE",
                  { "None", "Bluesbreaker", "TS9", "SD1", "FuzzFace", "TrebleBooster" });
    setupComboBox(preampTypeBox_, "preamp_type", "PREAMP TYPE",
                  { "JTM45", "Bassman 5F6-A", "Blackface AB763", "JCM800 2203", "AC30 Top Boost" });
    setupComboBox(powerampTypeBox_, "poweramp_type", "POWERAMP TYPE",
                  { "KT66 30W", "6L6 45W", "6V6 22W", "EL34 50W", "EL84 30W" });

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
    cabBypassButton_.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xffd48b28));
    addAndMakeVisible(cabBypassButton_);

    cabBypassAttachment_ = std::make_unique<ButtonAttachment>(
        processor_.getAPVTS(), "cab_bypass", cabBypassButton_);

    // Set fixed GUI window size
    setSize(900, 520);
    setResizable(false, false);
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
    combo.comboBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff23262b));
    combo.comboBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xffe6e8eb));
    combo.comboBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3f454f));
    addAndMakeVisible(combo.comboBox);

    combo.label.setText(labelText, juce::dontSendNotification);
    combo.label.setFont(juce::FontOptions(10.0f, juce::Font::bold));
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
    knob.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffd48b28));
    knob.slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff2a2d33));
    knob.slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff0b853));
    knob.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe6e8eb));
    knob.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff181a1d));
    knob.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff33373e));
    addAndMakeVisible(knob.slider);

    knob.label.setText(labelText, juce::dontSendNotification);
    knob.label.setFont(juce::FontOptions(11.0f, juce::Font::bold));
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
    g.setFont(juce::FontOptions(19.0f, juce::Font::bold));
    g.drawText("WDF GUITAR RIG", 25, 0, 300, 50, juce::Justification::centredLeft);

    g.setFont(juce::FontOptions(11.0f, juce::Font::plain));
    g.setColour(juce::Colour(0xff8a8f99));
    g.drawText("CIRCUIT-LEVEL WDF & MULTI-AMP RIG EMULATION (C++20)", getWidth() - 400, 0, 375, 50, juce::Justification::centredRight);

    // Section Card Backgrounds
    auto drawSection = [&](int x, int y, int w, int h, const juce::String& title) {
        g.setColour(juce::Colour(0xff1b1d22));
        g.fillRoundedRectangle(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), 6.0f);

        g.setColour(juce::Colour(0xff2d313a));
        g.drawRoundedRectangle(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), 6.0f, 1.0f);

        g.setColour(juce::Colour(0xff8d93a0));
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(title, x + 10, y + 8, w - 20, 16, juce::Justification::centredLeft);
    };

    // Routing bar & 3 Main Signal Chain Sections
    drawSection(15, 60, 870, 80, "RIG PRESET & CIRCUIT TOPOLOGY");
    drawSection(15, 150, 260, 355, "1. STOMPBOX PEDAL");
    drawSection(290, 150, 325, 355, "2. TUBE PREAMP & TONE STACK");
    drawSection(630, 150, 255, 355, "3. POWERAMP & MASTER");
}

void WDFGuitarRigAudioProcessorEditor::resized()
{
    // Section Top: Rig Preset & Topology Routing
    rigPresetBox_.label.setBounds(25, 76, 175, 16);
    rigPresetBox_.comboBox.setBounds(25, 96, 175, 28);

    pedalTypeBox_.label.setBounds(215, 76, 155, 16);
    pedalTypeBox_.comboBox.setBounds(215, 96, 155, 28);

    preampTypeBox_.label.setBounds(385, 76, 165, 16);
    preampTypeBox_.comboBox.setBounds(385, 96, 165, 28);

    powerampTypeBox_.label.setBounds(565, 76, 155, 16);
    powerampTypeBox_.comboBox.setBounds(565, 96, 155, 28);

    cabBypassButton_.setBounds(745, 96, 125, 28);

    // Section 1: Stompbox Pedal (Drive, Tone, Level)
    pedalDriveKnob_.label.setBounds(25, 205, 70, 18);
    pedalDriveKnob_.slider.setBounds(25, 230, 70, 110);

    pedalToneKnob_.label.setBounds(110, 205, 70, 18);
    pedalToneKnob_.slider.setBounds(110, 230, 70, 110);

    pedalLevelKnob_.label.setBounds(195, 205, 70, 18);
    pedalLevelKnob_.slider.setBounds(195, 230, 70, 110);

    // Section 2: Preamp & Tone Stack (Gain, Bass, Middle, Treble)
    gainKnob_.label.setBounds(300, 205, 70, 18);
    gainKnob_.slider.setBounds(300, 230, 70, 110);

    bassKnob_.label.setBounds(377, 205, 70, 18);
    bassKnob_.slider.setBounds(377, 230, 70, 110);

    middleKnob_.label.setBounds(454, 205, 70, 18);
    middleKnob_.slider.setBounds(454, 230, 70, 110);

    trebleKnob_.label.setBounds(531, 205, 70, 18);
    trebleKnob_.slider.setBounds(531, 230, 70, 110);

    // Section 3: Poweramp & Master (Presence, Sag, Master)
    presenceKnob_.label.setBounds(640, 205, 70, 18);
    presenceKnob_.slider.setBounds(640, 230, 70, 110);

    sagKnob_.label.setBounds(722, 205, 70, 18);
    sagKnob_.slider.setBounds(722, 230, 70, 110);

    masterKnob_.label.setBounds(804, 205, 70, 18);
    masterKnob_.slider.setBounds(804, 230, 70, 110);
}

