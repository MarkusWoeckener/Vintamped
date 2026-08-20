#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

#include <memory>
#include <vector>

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

    void setupKnob(KnobControl& knob, const juce::String& paramId, const juce::String& labelText, const juce::String& suffix = "");

    WDFGuitarRigAudioProcessor& processor_;

    // Knobs
    KnobControl inputGainKnob_;
    KnobControl driveKnob_;
    KnobControl bassKnob_;
    KnobControl middleKnob_;
    KnobControl trebleKnob_;
    KnobControl speakerDriveKnob_;
    KnobControl breakupKnob_;
    KnobControl masterKnob_;

    // Tone Stack Topology Selector
    juce::ComboBox toneStackComboBox_;
    juce::Label toneStackLabel_;
    std::unique_ptr<ComboBoxAttachment> toneStackAttachment_;

    // Cabinet Convolver Bypass Toggle
    juce::ToggleButton cabBypassButton_;
    std::unique_ptr<ButtonAttachment> cabBypassAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WDFGuitarRigAudioProcessorEditor)
};
