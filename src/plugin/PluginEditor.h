#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

#include <memory>

/**
 * @brief Custom Pure-Vector Vintage Chassis Look & Feel.
 * 
 * Features:
 *  - Brushed dark aluminum & metallic gold knob bezels
 *  - Glowing amber/orange LED notch indicators & active sweep arc
 *  - Sleek dark rack-mount combo boxes and toggle switches
 *  - 100% vector-rendered using JUCE Graphics (Zero PNG / Bitmap files, perfect High-DPI scaling)
 */
class VintageChassisLookAndFeel : public juce::LookAndFeel_V4 {
public:
    VintageChassisLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;
};

/**
 * @brief Heavy-duty 3PDT stompbox footswitch with jewel status LED (pure vector).
 */
class StompboxFootswitchButton : public juce::ToggleButton {
public:
    StompboxFootswitchButton();
    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
};

class WDFGuitarRigAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         public juce::AudioProcessorValueTreeState::Listener {
public:
    explicit WDFGuitarRigAudioProcessorEditor(WDFGuitarRigAudioProcessor&);
    ~WDFGuitarRigAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void updatePedalKnobDimming(bool isBypassed);

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct KnobControl {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
    };

    struct ComboBoxControl {
        juce::ComboBox comboBox;
        juce::Label label;
        std::unique_ptr<ComboBoxAttachment> attachment;
    };

    void setupKnob(KnobControl& knob, const juce::String& paramId, const juce::String& labelText, const juce::String& suffix = "");
    void setupComboBox(ComboBoxControl& combo, const juce::String& paramId, const juce::String& labelText, const juce::StringArray& items);

    WDFGuitarRigAudioProcessor& processor_;
    VintageChassisLookAndFeel lookAndFeel_;

    // Rig Preset & Circuit Model Selectors
    ComboBoxControl rigPresetBox_;
    ComboBoxControl pedalTypeBox_;
    ComboBoxControl preampTypeBox_;
    ComboBoxControl powerampTypeBox_;
    ComboBoxControl cabTypeBox_;

    // Pedal Controls
    KnobControl pedalDriveKnob_;
    KnobControl pedalToneKnob_;
    KnobControl pedalLevelKnob_;

    // Preamp Controls
    KnobControl gainKnob_;
    KnobControl bassKnob_;
    KnobControl middleKnob_;
    KnobControl trebleKnob_;

    // Poweramp & Master Controls
    KnobControl presenceKnob_;
    KnobControl sagKnob_;
    KnobControl masterKnob_;

    // Switches: Cabinet Convolver Bypass & 4x Oversampling Toggle
    juce::ToggleButton cabBypassButton_;
    std::unique_ptr<ButtonAttachment> cabBypassAttachment_;

    juce::ToggleButton oversamplingButton_;
    std::unique_ptr<ButtonAttachment> oversamplingAttachment_;

    // Stompbox Pedal Footswitch & Jewel LED Bypass Button
    StompboxFootswitchButton pedalBypassButton_;
    std::unique_ptr<ButtonAttachment> pedalBypassAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WDFGuitarRigAudioProcessorEditor)
};

