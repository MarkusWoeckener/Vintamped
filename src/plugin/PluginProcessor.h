#pragma once
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/circuits/RigManager.h"

#include <array>
#include <atomic>

class WDFGuitarRigAudioProcessor : public juce::AudioProcessor,
                                   private juce::AudioProcessorValueTreeState::Listener,
                                   private juce::AsyncUpdater {
public:
    WDFGuitarRigAudioProcessor();
    ~WDFGuitarRigAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "WDF Guitar Rig"; }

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

    /// Factory controls of one amp: amp knobs/switches, its original cab and reverb.
    /// Never touches the pedal section (issue #67). Message thread only.
    void applySmartPresetDefaults(dsp::circuits::RigPreset preset);

    /// The one place an amp change lands, always on the message thread (menu,
    /// host automation, editor). Not called when a saved state is restored.
    void onAmpChanged(int previousAmp, int newAmp);

    [[nodiscard]] juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    static void migrateLegacyAmpSelection(juce::ValueTree& state);

    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;

    juce::AudioProcessorValueTreeState apvts_;

    // Cached atomic parameter pointers for real-time safe audio thread access
    std::atomic<float>* rigPresetParam_ = nullptr;
    std::atomic<float>* pedalTypeParam_ = nullptr;
    std::atomic<float>* pedalBypassParam_ = nullptr;
    std::atomic<float>* jcm800ModelParam_ = nullptr;
    std::atomic<float>* pedalDriveParam_ = nullptr;
    std::atomic<float>* pedalToneParam_ = nullptr;
    std::atomic<float>* pedalLevelParam_ = nullptr;
    std::atomic<float>* pedalTS9ModParam_ = nullptr;
    std::atomic<float>* bbVersionParam_ = nullptr;
    std::atomic<float>* tremoloSpeedParam_=nullptr;
    std::atomic<float>* tremoloIntensityParam_=nullptr;
    std::atomic<float>* tremoloEnabledParam_=nullptr;
    std::atomic<float>* bassmanPowerParam_=nullptr;
    std::atomic<float>* bassmanStandbyPlayParam_=nullptr;
    std::atomic<float>* bassmanGroundParam_=nullptr;
    std::atomic<float>* normalVolumeParam_ = nullptr;
    std::atomic<float>* inputChannelParam_ = nullptr;
    std::atomic<float>* normalTrebleParam_ = nullptr;
    std::atomic<float>* normalBassParam_ = nullptr;
    std::atomic<float>* reverbPedalParam_ = nullptr;
    std::atomic<float>* gainParam_ = nullptr;
    std::atomic<float>* bassParam_ = nullptr;
    std::atomic<float>* middleParam_ = nullptr;
    std::atomic<float>* trebleParam_ = nullptr;
    std::atomic<float>* presenceParam_ = nullptr;
    std::atomic<float>* sagAmountParam_ = nullptr;
    std::atomic<float>* masterParam_ = nullptr;
    std::atomic<float>* outputLevelParam_ = nullptr;
    std::atomic<float>* cabBypassParam_ = nullptr;
    std::atomic<float>* cabTypeParam_ = nullptr;
    std::atomic<float>* oversamplingParam_ = nullptr;
    std::atomic<float>* reverbMixParam_ = nullptr;
    std::atomic<float>* reverbDwellParam_ = nullptr;
    std::atomic<float>* reverbTypeParam_ = nullptr;

    int lastRigPreset_ = -1; // audio thread: amp the rigs were last switched to
    // Amp whose factory controls the parameters currently hold (or that a restored
    // state selected). An amp change applies defaults only when it differs, so
    // restoring a project or restarting audio never overwrites saved controls.
    std::atomic<int> ampWithControls_{0};
    // Amp change seen off the message thread (host automation), applied asynchronously.
    std::atomic<int> pendingAmp_{-1};
    bool lastOversamplingEnabled_ = false;

    // Hard real-time DSP RigManager instances per audio channel (Dual-Mono / Stereo)
    static constexpr size_t kMaxChannels = 2;
    std::array<dsp::circuits::RigManager, kMaxChannels> rigManagers_;
    /// Mono guitar input for a stereo track (allocated in prepareToPlay, used in chunks).
    std::vector<float> monoInput_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WDFGuitarRigAudioProcessor)
};
