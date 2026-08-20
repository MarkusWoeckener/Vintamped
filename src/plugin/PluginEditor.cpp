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
    cabBypassButton_.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xffd48b28));
    addAndMakeVisible(cabBypassButton_);

    cabBypassAttachment_ = std::make_unique<ButtonAttachment>(
        processor_.getAPVTS(), "cab_bypass", cabBypassButton_);

    // Set fixed GUI window size
    setSize(980, 520);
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
    knob.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffd48b28));
    knob.slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff2a2d33));
    knob.slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff0b853));
    knob.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe6e8eb));
    knob.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff181a1d));
    knob.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff33373e));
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

    g.setFont(juce::Font(11.0f, juce::Font::plain));
    g.setColour(juce::Colour(0xff8a8f99));
    g.drawText("CIRCUIT-LEVEL WDF & MULTI-AMP RIG EMULATION (C++20)", getWidth() - 400, 0, 375, 50, juce::Justification::centredRight);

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
    rigPresetBox_.label.setBounds(25, 76, 140, 16);
    rigPresetBox_.comboBox.setBounds(25, 96, 140, 28);

    pedalTypeBox_.label.setBounds(175, 76, 130, 16);
    pedalTypeBox_.comboBox.setBounds(175, 96, 130, 28);

    preampTypeBox_.label.setBounds(315, 76, 140, 16);
    preampTypeBox_.comboBox.setBounds(315, 96, 140, 28);

    powerampTypeBox_.label.setBounds(465, 76, 130, 16);
    powerampTypeBox_.comboBox.setBounds(465, 96, 130, 28);

    cabTypeBox_.label.setBounds(605, 76, 150, 16);
    cabTypeBox_.comboBox.setBounds(605, 96, 150, 28);

    cabBypassButton_.setBounds(770, 96, 180, 28);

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

