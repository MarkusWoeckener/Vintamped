#pragma once
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/circuits/RigManager.h"
#include "dsp/circuits/PedalRig.h"
#include "Edition.h"
#include "ModelMemory.h"

#include <array>
#include <atomic>

class VintampedAudioProcessor : public juce::AudioProcessor,
                                   private juce::AudioProcessorValueTreeState::Listener,
                                   private juce::AsyncUpdater {
public:
    /// The edition comes from the build (VINTAMPED_EDITION); tests may pick one.
    explicit VintampedAudioProcessor(plugin_edition::Edition edition = plugin_edition::kBuildEdition);
    ~VintampedAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return plugin_edition::pluginName(edition_); }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    /// Writes the factory settings of an amp into the amp controls (not the pedal).
    void applySmartPresetDefaults(dsp::circuits::RigPreset preset);

    /// Per-model memory (issue #68). Message thread only.
    void syncModelMemory() { modelMemory_.syncActiveModels(); }
    void resetActiveAmp() { modelMemory_.resetActiveAmp(); }
    void resetActivePedal(int slot = 0) { modelMemory_.resetActivePedal(slot); }
    /// Pedal slot shown by the editor (kept while the editor is closed, not saved).
    int editedPedalSlot = 0;
    /// Runs a pending automated amp/pedal switch now (message thread; tests).
    void flushPendingModelSwitch() { handleUpdateNowIfNeeded(); }
    [[nodiscard]] const plugin_memory::ModelMemory& getModelMemory() const noexcept { return modelMemory_; }

    [[nodiscard]] juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }

    [[nodiscard]] plugin_edition::Edition getEdition() const noexcept { return edition_; }
    /// Parameters of one edition: the matching subset of the full plugin's parameters.
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout(
        plugin_edition::Edition edition = plugin_edition::Edition::Full);

private:
    static void migrateLegacyAmpSelection(juce::ValueTree& state);

    // Amp/pedal selection changed: save the leaving model, load the new one.
    // Host automation may call this on the audio thread, so the switch itself
    // always runs on the message thread (never in processBlock()).
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;

    const plugin_edition::Edition edition_;
    juce::AudioProcessorValueTreeState apvts_;

    // Cached atomic parameter pointers for real-time safe audio thread access
    std::atomic<float>* rigPresetParam_ = nullptr;
    struct PedalSlotParams {
        std::atomic<float>* type = nullptr;
        std::atomic<float>* bypass = nullptr;
        std::array<std::atomic<float>*, plugin_memory::kPedalParams.size()> controls{};
    };
    std::array<PedalSlotParams, plugin_memory::kNumPedalSlots> pedalSlotParams_{};
    std::atomic<float>* pedalOrderParam_ = nullptr;
    std::atomic<float>* britLeadModelParam_ = nullptr;
    std::atomic<float>* tremoloSpeedParam_=nullptr;
    std::atomic<float>* tremoloIntensityParam_=nullptr;
    std::atomic<float>* tremoloEnabledParam_=nullptr;
    std::atomic<float>* tweedPowerParam_=nullptr;
    std::atomic<float>* tweedStandbyPlayParam_=nullptr;
    std::atomic<float>* tweedGroundParam_=nullptr;
    std::atomic<float>* normalVolumeParam_ = nullptr;
    std::atomic<float>* inputChannelParam_ = nullptr;
    std::atomic<float>* britLeadInputParam_ = nullptr;
    std::atomic<float>* normalTrebleParam_ = nullptr;
    std::atomic<float>* normalBassParam_ = nullptr;
    std::atomic<float>* reverbPedalParam_ = nullptr;
    std::atomic<float>* classA30InputParam_ = nullptr;
    std::atomic<float>* classA30NormalVolumeParam_ = nullptr;
    std::atomic<float>* classA30VibTremVolumeParam_ = nullptr;
    std::atomic<float>* classA30VibTremSpeedParam_ = nullptr;
    std::atomic<float>* classA30VibTremModeParam_ = nullptr;
    std::atomic<float>* gainParam_ = nullptr;
    std::atomic<float>* bassParam_ = nullptr;
    std::atomic<float>* middleParam_ = nullptr;
    std::atomic<float>* trebleParam_ = nullptr;
    std::atomic<float>* presenceParam_ = nullptr;
    std::atomic<float>* sagAmountParam_ = nullptr;
    std::atomic<float>* masterParam_ = nullptr;
    std::atomic<float>* outputLevelParam_ = nullptr;
    std::atomic<float>* cabBypassParam_ = nullptr;
    std::atomic<float>* levelMatchParam_ = nullptr;
    std::atomic<float>* cabTypeParam_ = nullptr;
    std::atomic<float>* cabMicParam_ = nullptr;
    std::atomic<float>* oversamplingParam_ = nullptr;
    std::atomic<float>* reverbMixParam_ = nullptr;
    std::atomic<float>* brillianceParam_ = nullptr;
    std::atomic<float>* normalMiddleParam_ = nullptr;
    std::atomic<float>* brightParam_ = nullptr;
    std::atomic<float>* normalBrightParam_ = nullptr;
    std::atomic<float>* britEL34ModelParam_ = nullptr;

    plugin_memory::ModelMemory modelMemory_{apvts_};
    std::atomic<bool> restoringState_{false};

    int lastRigPreset_ = -1;
    bool lastOversamplingEnabled_ = false;

    // Hard real-time DSP RigManager instances per audio channel (Dual-Mono / Stereo)
    static constexpr size_t kMaxChannels = 2;
    std::array<dsp::circuits::RigManager, kMaxChannels> rigManagers_;
    /// The pedals on their own (Vintamped Pedals edition only).
    dsp::circuits::PedalRig pedalRig_;
    /// Sets the pedal chain of a RigManager or PedalRig from the parameters (audio thread).
    template <typename Rig> void applyPedalChain(Rig& rig) noexcept;
    void processPedalsEdition(juce::AudioBuffer<float>& buffer);
    /// Mono guitar input for a stereo track (allocated in prepareToPlay, used in chunks).
    std::vector<float> monoInput_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VintampedAudioProcessor)
};
