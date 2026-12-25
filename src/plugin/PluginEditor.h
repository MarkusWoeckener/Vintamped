#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "MenuOrder.h"
#include "PedalChainStrip.h"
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
    juce::Font getTextButtonFont(juce::TextButton&, int height) override {
        return juce::Font(std::min(20.0f, height * 0.5f), juce::Font::bold);
    }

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

enum class KnobStyle {
    ClassicGold,
    SilverSkirt,
    TweedBakelite,
    PointerFin,
    PedalKnurled,
    PedalBritBluesOD,
    PedalRoundFuzzGe,
    PedalTrebleBooster,
    Standard
};

/**
 * @brief Heavy-duty 3PDT stompbox footswitch with jewel status LED (pure vector).
 */
class StompboxFootswitchButton : public juce::ToggleButton {
public:
    StompboxFootswitchButton();
    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
};

/**
 * @brief Discrete miniature bat-handle toggle switch for TS-9 Clean Mod (pure vector).
 */
class GreenOD9ModToggleSwitch : public juce::ToggleButton {
public:
    GreenOD9ModToggleSwitch();
    /// Reuse the mini toggle for other pedal switches (off/on labels, tooltip).
    void setLabels(juce::String offLabel, juce::String onLabel);
private:
    juce::String offLabel_ { "STOCK" };
    juce::String onLabel_ { "CLEAN" };
public:
    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
};

class VintampedAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         public juce::AudioProcessorValueTreeState::Listener,
                                         private juce::Timer {
public:
    explicit VintampedAudioProcessorEditor(VintampedAudioProcessor&);
    ~VintampedAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void updatePedalKnobDimming(bool isBypassed);
    void updateContextualUI();
    [[nodiscard]] juce::Slider& getTrebleBoosterBoostSlider() noexcept { return trebleBoosterKnob_.slider; }
    [[nodiscard]] juce::Slider& getPedalToneSlider() noexcept { return pedalToneKnob_.slider; }
    [[nodiscard]] juce::Slider& getPedalBassSlider() noexcept { return pedalBassKnob_.slider; }
    [[nodiscard]] juce::Slider& getPedalMiddleSlider() noexcept { return pedalMiddleKnob_.slider; }
    [[nodiscard]] juce::Slider& getPedalLevelSlider() noexcept { return pedalLevelKnob_.slider; }
    [[nodiscard]] juce::String getReleaseIdentity() const;
    [[nodiscard]] juce::String getBuildBadge() const;
    // Issue #78: licence, trademark disclaimer and third-party notices shown by the INFO button.
    [[nodiscard]] static juce::String getLegalNotice();

    /// Pedal slot whose controls are shown (issue #162).
    void selectPedalSlot(int slot);
    [[nodiscard]] int getSelectedPedalSlot() const noexcept { return processor_.editedPedalSlot; }
    [[nodiscard]] PedalChainStrip& getPedalChainStrip() noexcept { return pedalChainStrip_; }

    // Contextual Potentiometer & Section Label Getters (Issue 22)
    [[nodiscard]] juce::String getDriveKnobLabel() const;
    [[nodiscard]] juce::String getToneKnobLabel() const;
    [[nodiscard]] juce::String getLevelKnobLabel() const;

    [[nodiscard]] juce::String getGainKnobLabel() const;
    [[nodiscard]] juce::String getBassKnobLabel() const;
    [[nodiscard]] juce::String getMiddleKnobLabel() const;
    [[nodiscard]] juce::String getTrebleKnobLabel() const;

    [[nodiscard]] juce::String getPedalSectionTitle() const;
    [[nodiscard]] juce::String getPedalSectionSubtitle() const;
    [[nodiscard]] juce::String getPreampSectionTitle() const;
    [[nodiscard]] juce::String getPowerampSectionTitle() const;

    [[nodiscard]] juce::String getAmpSectionTitle() const;
    [[nodiscard]] juce::String getAmpSectionSubtitle() const;

    [[nodiscard]] juce::Colour getPedalSectionAccent() const;
    [[nodiscard]] juce::Colour getPreampSectionAccent() const;
    [[nodiscard]] juce::Colour getPowerampSectionAccent() const;
    [[nodiscard]] juce::Colour getAmpChassisAccent() const;

    [[nodiscard]] dsp::circuits::PedalType getCurrentPedalType() const noexcept;
    [[nodiscard]] dsp::circuits::PreampType getCurrentPreampType() const noexcept;
    [[nodiscard]] dsp::circuits::PowerampType getCurrentPowerampType() const noexcept;
    [[nodiscard]] dsp::circuits::RigPreset getCurrentRigPreset() const noexcept;

    [[nodiscard]] juce::Colour getPedalBgTop() const noexcept;
    [[nodiscard]] juce::Colour getPedalBgBottom() const noexcept;
    [[nodiscard]] juce::Colour getPedalPillTop() const noexcept;
    [[nodiscard]] juce::Colour getPedalPillBottom() const noexcept;
    [[nodiscard]] juce::Colour getPedalBorderColour() const noexcept;

    [[nodiscard]] juce::Colour getAmpBgTop() const noexcept;
    [[nodiscard]] juce::Colour getAmpBgBottom() const noexcept;
    [[nodiscard]] juce::Colour getAmpPillTop() const noexcept;
    [[nodiscard]] juce::Colour getAmpPillBottom() const noexcept;
    [[nodiscard]] juce::Colour getAmpBorderColour() const noexcept;
    [[nodiscard]] juce::Colour getAmpLabelColour() const noexcept;
    [[nodiscard]] juce::Colour getAmpValueBoxBg() const noexcept;
    [[nodiscard]] juce::Colour getAmpValueBoxText() const noexcept;
    [[nodiscard]] juce::Colour getAmpValueBoxOutline() const noexcept;
    [[nodiscard]] juce::Colour getAmpKnobBezel() const noexcept;
    [[nodiscard]] juce::Colour getAmpKnobCap() const noexcept;
    [[nodiscard]] juce::Colour getAmpKnobPointer() const noexcept;
    [[nodiscard]] juce::Colour getAmpKnobArc() const noexcept;
    [[nodiscard]] KnobStyle getAmpKnobStyle() const noexcept;
    [[nodiscard]] KnobStyle getPedalKnobStyle() const noexcept;

    [[nodiscard]] juce::Colour getPreampBgTop() const noexcept;
    [[nodiscard]] juce::Colour getPreampBgBottom() const noexcept;
    [[nodiscard]] juce::Colour getPreampPillTop() const noexcept;
    [[nodiscard]] juce::Colour getPreampPillBottom() const noexcept;
    [[nodiscard]] juce::Colour getPreampBorderColour() const noexcept;

    [[nodiscard]] juce::Colour getPowerampBgTop() const noexcept;
    [[nodiscard]] juce::Colour getPowerampBgBottom() const noexcept;
    [[nodiscard]] juce::Colour getPowerampPillTop() const noexcept;
    [[nodiscard]] juce::Colour getPowerampPillBottom() const noexcept;
    [[nodiscard]] juce::Colour getPowerampBorderColour() const noexcept;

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
        std::unique_ptr<plugin_menu::ChoiceIdAttachment> idAttachment; // grouped menus (issue #141)
    };

    [[nodiscard]] const KnobControl& getReverbMixKnob() const noexcept { return reverbMixKnob_; }

private:
    static constexpr float kPedalsBaseWidth = 340.0f; // pedal plugin canvas (issue #139)
    [[nodiscard]] float editionBaseWidth() const noexcept;
    [[nodiscard]] bool isPedalComponent(const juce::Component* c) const noexcept;
    void applyEditionVisibility();
    std::unique_ptr<ButtonAttachment> attachButton(const juce::String& paramId, juce::Button& button);
    void timerCallback() override;
    void showLegalInfo();
    void syncTrebleBoosterControl();
    /// Connects the pedal menu, knobs and switches to the selected slot's parameters.
    void bindPedalControls();
    /// Parameter of the selected slot, from the ID of the first slot.
    [[nodiscard]] juce::String pedalParam(const char* id) const {
        return plugin_memory::slotParamId(processor_.editedPedalSlot, id);
    }
    // Issue #78: licence, trademark disclaimer and third-party notices.
    juce::TextButton legalInfoButton_{"INFO / LICENCE"};
    // Issue #68: reset only the active amp / pedal to its factory settings.
    juce::TextButton ampResetButton_{"RESET"}, pedalResetButton_{"RESET"};
    juce::Label releaseLabel_;
    KnobControl trebleBoosterKnob_;

    void setupKnob(KnobControl& knob, const juce::String& paramId, const juce::String& labelText, const juce::String& suffix = "");
    void setupComboBox(ComboBoxControl& combo, const juce::String& paramId, const juce::String& labelText, const juce::StringArray& items);
    template <std::size_t N>
    void setupGroupedComboBox(ComboBoxControl& combo, const juce::String& paramId, const juce::String& labelText,
                              const std::array<plugin_menu::Entry, N>& menu);

    VintampedAudioProcessor& processor_;
    juce::Slider outputLevelSlider_;
    juce::Label outputLevelLabel_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputLevelAttachment_;
    VintageChassisLookAndFeel lookAndFeel_;

    // Rig Preset & Circuit Model Selectors
    ComboBoxControl rigPresetBox_;
    ComboBoxControl pedalTypeBox_;
    ComboBoxControl cabTypeBox_;
    ComboBoxControl cabMicBox_;

    // Pedal Controls (of the selected slot)
    PedalChainStrip pedalChainStrip_;
    KnobControl pedalDriveKnob_;
    KnobControl pedalToneKnob_;
    KnobControl pedalLevelKnob_;
    KnobControl pedalBassKnob_;   // pedals with a tone stack
    KnobControl pedalMiddleKnob_;

    // Preamp Controls
    KnobControl gainKnob_;
    KnobControl normalVolumeKnob_;
    KnobControl normalTrebleKnob_, normalBassKnob_;   // AB763 Normal channel
    KnobControl normalMiddleKnob_;                     // AB763 2x12 Normal MIDDLE
    juce::ToggleButton brightButton_, normalBrightButton_;   // AB763 2x12 BRIGHT switches
    std::unique_ptr<ButtonAttachment> brightAttachment_, normalBrightAttachment_;
    juce::ToggleButton reverbPedalButton_;              // AB763 reverb pedal (open = on)
    std::unique_ptr<ButtonAttachment> reverbPedalAttachment_;
    juce::ToggleButton brillianceButton_;               // Class-A 15 brilliance switch SW5
    std::unique_ptr<ButtonAttachment> brillianceAttachment_;
    KnobControl tremoloSpeedKnob_, tremoloIntensityKnob_;
    juce::ToggleButton tremoloButton_;
    std::unique_ptr<ButtonAttachment> tremoloAttachment_;
    ComboBoxControl inputChannelBox_;
    ComboBoxControl britLeadModelBox_;   // JCM800 panel: original model 2204 / 2203 (issue #39)
    ComboBoxControl britEL34ModelBox_;      // Brit EL34 panel: original model 1959 / 1987 (issue #104)
    ComboBoxControl britLeadInputBox_;   // Brit Lead input jacks High / Low (issue #94)
    // Class-A 30 Normal and Vib/Trem channels (issue #93)
    KnobControl classA30NormalVolumeKnob_, classA30VibTremVolumeKnob_;
    ComboBoxControl classA30InputBox_, classA30SpeedBox_, classA30ModeBox_;
    KnobControl bassKnob_;
    KnobControl middleKnob_;
    KnobControl trebleKnob_;

    // Spring Reverb Controls
    KnobControl reverbMixKnob_;

    // Poweramp & Master Controls
    KnobControl presenceKnob_;
    KnobControl sagKnob_;
    KnobControl masterKnob_;

    // Switches: Cabinet Convolver Bypass & 4x Oversampling Toggle
    juce::ToggleButton cabBypassButton_;
    std::unique_ptr<ButtonAttachment> cabBypassAttachment_;

    juce::ToggleButton oversamplingButton_;
    std::unique_ptr<ButtonAttachment> oversamplingAttachment_;
    juce::ToggleButton levelMatchButton_;
    std::unique_ptr<ButtonAttachment> levelMatchAttachment_;

    // Stompbox Pedal Footswitch & Jewel LED Bypass Button
    StompboxFootswitchButton pedalBypassButton_;
    std::unique_ptr<ButtonAttachment> pedalBypassAttachment_;

    // TS-9 Clean Mod Mini Toggle Switch
    GreenOD9ModToggleSwitch greenOD9ModToggle_;
    std::unique_ptr<ButtonAttachment> greenOD9ModAttachment_;
    GreenOD9ModToggleSwitch bbVersionToggle_;
    std::unique_ptr<ButtonAttachment> bbVersionAttachment_;
    GreenOD9ModToggleSwitch fuzzVersionToggle_;
    std::unique_ptr<ButtonAttachment> fuzzVersionAttachment_;
    GreenOD9ModToggleSwitch sustainVersionToggle_;
    std::unique_ptr<ButtonAttachment> sustainVersionAttachment_;
    GreenOD9ModToggleSwitch phaseVersionToggle_;
    std::unique_ptr<ButtonAttachment> phaseVersionAttachment_;
    GreenOD9ModToggleSwitch vibeModeToggle_;
    std::unique_ptr<ButtonAttachment> vibeModeAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VintampedAudioProcessorEditor)
};

