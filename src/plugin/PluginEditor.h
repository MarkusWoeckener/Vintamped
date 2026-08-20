#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

#include <memory>

class WDFGuitarRigAudioProcessorEditor : public juce::AudioProcessorEditor {
public:
    explicit WDFGuitarRigAudioProcessorEditor(WDFGuitarRigAudioProcessor&);
    ~WDFGuitarRigAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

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

    // Cabinet Convolver Bypass Toggle
    juce::ToggleButton cabBypassButton_;
    std::unique_ptr<ButtonAttachment> cabBypassAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WDFGuitarRigAudioProcessorEditor)
};
