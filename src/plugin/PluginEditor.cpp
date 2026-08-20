#include "PluginEditor.h"

WDFGuitarRigAudioProcessorEditor::WDFGuitarRigAudioProcessorEditor(WDFGuitarRigAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p)
{
    // Setup Rotary Knobs with APVTS Attachments
    setupKnob(inputGainKnob_, "input_gain", "IN GAIN", " dB");
    setupKnob(driveKnob_, "drive", "DRIVE");
    setupKnob(bassKnob_, "bass", "BASS");
    setupKnob(middleKnob_, "middle", "MID");
    setupKnob(trebleKnob_, "treble", "TREBLE");
    setupKnob(speakerDriveKnob_, "speaker_drive", "SPK DRIVE");
    setupKnob(breakupKnob_, "breakup_amount", "BREAKUP");
    setupKnob(masterKnob_, "master", "MASTER", " dB");

    // Setup Tone Stack Selector ComboBox
    toneStackComboBox_.addItem("Marshall (JCM800)", 1);
    toneStackComboBox_.addItem("Fender (Bassman)", 2);
    toneStackComboBox_.addItem("Vox (AC30)", 3);
    toneStackComboBox_.setJustificationType(juce::Justification::centred);
    toneStackComboBox_.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff23262b));
    toneStackComboBox_.setColour(juce::ComboBox::textColourId, juce::Colour(0xffe6e8eb));
    toneStackComboBox_.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3f454f));
    addAndMakeVisible(toneStackComboBox_);

    toneStackLabel_.setText("MODEL", juce::dontSendNotification);
    toneStackLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    toneStackLabel_.setJustificationType(juce::Justification::centred);
    toneStackLabel_.setColour(juce::Label::textColourId, juce::Colour(0xffb8bac0));
    addAndMakeVisible(toneStackLabel_);

    toneStackAttachment_ = std::make_unique<ComboBoxAttachment>(
        processor_.getAPVTS(), "tone_stack_type", toneStackComboBox_);

    // Setup Cab Bypass Toggle Button
    cabBypassButton_.setButtonText("CAB BYPASS");
    cabBypassButton_.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe6e8eb));
    cabBypassButton_.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xffd48b28));
    addAndMakeVisible(cabBypassButton_);

    cabBypassAttachment_ = std::make_unique<ButtonAttachment>(
        processor_.getAPVTS(), "cab_bypass", cabBypassButton_);

    // Set fixed GUI window size
    setSize(860, 360);
    setResizable(false, false);
}

void WDFGuitarRigAudioProcessorEditor::setupKnob(KnobControl& knob,
                                                const juce::String& paramId,
                                                const juce::String& labelText,
                                                const juce::String& suffix)
{
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 18);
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
    // Background metal panel
    g.fillAll(juce::Colour(0xff141518));

    // Top Header Banner
    g.setColour(juce::Colour(0xff1c1e23));
    g.fillRect(0, 0, getWidth(), 50);

    g.setColour(juce::Colour(0xffd4af37));
    g.setFont(juce::FontOptions(19.0f, juce::Font::bold));
    g.drawText("WDF GUITAR RIG", 25, 0, 300, 50, juce::Justification::centredLeft);

    g.setFont(juce::FontOptions(11.0f, juce::Font::plain));
    g.setColour(juce::Colour(0xff8a8f99));
    g.drawText("PHYSICALLY COUPLED TUBE & SPEAKER EMULATION (C++20)", getWidth() - 375, 0, 350, 50, juce::Justification::centredRight);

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

    // 4 Distinct Signal Chain Sections
    drawSection(15, 60, 190, 285, "1. 12AX7 PREAMP");
    drawSection(215, 60, 275, 285, "2. FMV TONE STACK");
    drawSection(500, 60, 215, 285, "3. HYBRID SPEAKER & CAB");
    drawSection(725, 60, 120, 285, "4. MASTER");
}

void WDFGuitarRigAudioProcessorEditor::resized()
{
    // Section 1: Preamp (Input Gain, Drive)
    inputGainKnob_.slider.setBounds(25, 95, 80, 105);
    inputGainKnob_.label.setBounds(25, 205, 80, 18);

    driveKnob_.slider.setBounds(115, 95, 80, 105);
    driveKnob_.label.setBounds(115, 205, 80, 18);

    // Section 2: Tone Stack (Bass, Middle, Treble, Topology Model)
    bassKnob_.slider.setBounds(225, 95, 80, 105);
    bassKnob_.label.setBounds(225, 205, 80, 18);

    middleKnob_.slider.setBounds(315, 95, 80, 105);
    middleKnob_.label.setBounds(315, 205, 80, 18);

    trebleKnob_.slider.setBounds(400, 95, 80, 105);
    trebleKnob_.label.setBounds(400, 205, 80, 18);

    toneStackComboBox_.setBounds(235, 255, 235, 26);
    toneStackLabel_.setBounds(235, 233, 235, 18);

    // Section 3: Speaker (Speaker Drive, Cone Breakup, Cab Bypass)
    speakerDriveKnob_.slider.setBounds(510, 95, 80, 105);
    speakerDriveKnob_.label.setBounds(510, 205, 80, 18);

    breakupKnob_.slider.setBounds(600, 95, 80, 105);
    breakupKnob_.label.setBounds(600, 205, 80, 18);

    cabBypassButton_.setBounds(535, 255, 140, 26);

    // Section 4: Master Output
    masterKnob_.slider.setBounds(745, 95, 80, 105);
    masterKnob_.label.setBounds(745, 205, 80, 18);
}
