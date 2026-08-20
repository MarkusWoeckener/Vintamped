#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/speaker/KlippelModel.h"
#include "dsp/speaker/ConeBreakup.h"
#include "dsp/convolver/PartitionedConvolver.h"

#include <array>
#include <atomic>

class WDFGuitarRigAudioProcessor : public juce::AudioProcessor {
public:
    WDFGuitarRigAudioProcessor();
    ~WDFGuitarRigAudioProcessor() override = default;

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

    [[nodiscard]] juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    juce::AudioProcessorValueTreeState apvts_;

    // Cached atomic parameter pointers for real-time safe audio thread access
    std::atomic<float>* inputGainParam_ = nullptr;
    std::atomic<float>* driveParam_ = nullptr;
    std::atomic<float>* bassParam_ = nullptr;
    std::atomic<float>* middleParam_ = nullptr;
    std::atomic<float>* trebleParam_ = nullptr;
    std::atomic<float>* toneStackTypeParam_ = nullptr;
    std::atomic<float>* speakerDriveParam_ = nullptr;
    std::atomic<float>* breakupAmountParam_ = nullptr;
    std::atomic<float>* cabBypassParam_ = nullptr;
    std::atomic<float>* masterParam_ = nullptr;

    // Hard real-time DSP chain instances per audio channel (Dual-Mono / Stereo)
    static constexpr size_t kMaxChannels = 2;
    std::array<dsp::wdf::TriodeStage, kMaxChannels> triodeStages_;
    std::array<dsp::circuits::ToneStack, kMaxChannels> toneStacks_;
    std::array<dsp::speaker::KlippelModel, kMaxChannels> speakers_;
    std::array<dsp::speaker::ConeBreakup, kMaxChannels> coneBreakups_;
    std::array<dsp::convolver::PartitionedConvolver, kMaxChannels> convolvers_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WDFGuitarRigAudioProcessor)
};
