#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <numbers>
#include <vector>

WDFGuitarRigAudioProcessor::WDFGuitarRigAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "Parameters", createParameterLayout())
{
    // Cache raw atomic parameter pointers for real-time safe lock-free access
    inputGainParam_ = apvts_.getRawParameterValue("input_gain");
    driveParam_ = apvts_.getRawParameterValue("drive");
    bassParam_ = apvts_.getRawParameterValue("bass");
    middleParam_ = apvts_.getRawParameterValue("middle");
    trebleParam_ = apvts_.getRawParameterValue("treble");
    toneStackTypeParam_ = apvts_.getRawParameterValue("tone_stack_type");
    speakerDriveParam_ = apvts_.getRawParameterValue("speaker_drive");
    breakupAmountParam_ = apvts_.getRawParameterValue("breakup_amount");
    cabBypassParam_ = apvts_.getRawParameterValue("cab_bypass");
    masterParam_ = apvts_.getRawParameterValue("master");
}

juce::AudioProcessorValueTreeState::ParameterLayout WDFGuitarRigAudioProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // 1. Input Gain (-24 dB to +24 dB)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "input_gain", 1 },
        "Input Gain",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")
    ));

    // 2. Preamp Drive (1.0 to 10.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "drive", 1 },
        "Preamp Drive",
        juce::NormalisableRange<float>(1.0f, 10.0f, 0.05f),
        2.5f
    ));

    // 3. Tone Stack Bass (0.0 to 1.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "bass", 1 },
        "Bass",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 4. Tone Stack Middle (0.0 to 1.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "middle", 1 },
        "Middle",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 5. Tone Stack Treble (0.0 to 1.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "treble", 1 },
        "Treble",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 6. Tone Stack Topology Type (Marshall, Fender, Vox)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "tone_stack_type", 1 },
        "Tone Stack Type",
        juce::StringArray{ "Marshall", "Fender", "Vox" },
        0
    ));

    // 7. Speaker Drive (0.0 to 1.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "speaker_drive", 1 },
        "Speaker Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 8. Cone Breakup Amount (0.0 to 1.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "breakup_amount", 1 },
        "Cone Breakup",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.4f
    ));

    // 9. Cabinet Convolver Bypass (bool)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "cab_bypass", 1 },
        "Cab Bypass",
        false
    ));

    // 10. Master Output Gain (-48 dB to +12 dB)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "master", 1 },
        "Master Gain",
        juce::NormalisableRange<float>(-48.0f, 12.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")
    ));

    return { params.begin(), params.end() };
}

void WDFGuitarRigAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const double validSampleRate = std::max(sampleRate, 1000.0);
    const size_t validBlockSize = static_cast<size_t>(std::max(samplesPerBlock, 64));

    // Generate built-in 4x12 Celestion Guitar Cabinet IR (~21 ms, 1024 samples)
    constexpr size_t kDefaultCabIrLength = 1024;
    std::vector<float> defaultCabIr(kDefaultCabIrLength);
    for (size_t i = 0; i < kDefaultCabIrLength; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(validSampleRate);
        const float decay = std::exp(-static_cast<float>(i) / 120.0f);
        const float r85 = std::sin(2.0f * std::numbers::pi_v<float> * 85.0f * t);
        const float r3000 = 0.6f * std::sin(2.0f * std::numbers::pi_v<float> * 3000.0f * t);
        const float r4500 = 0.3f * std::sin(2.0f * std::numbers::pi_v<float> * 4500.0f * t);
        defaultCabIr[i] = decay * (r85 + r3000 + r4500);
    }

    for (size_t ch = 0; ch < kMaxChannels; ++ch) {
        triodeStages_[ch].prepare(validSampleRate);
        toneStacks_[ch].prepare(validSampleRate);
        speakers_[ch].prepare(validSampleRate);
        coneBreakups_[ch].prepare(validSampleRate);

        convolvers_[ch].prepare(validBlockSize, kDefaultCabIrLength);
        convolvers_[ch].loadImpulseResponse(defaultCabIr.data(), kDefaultCabIrLength);
    }
}

void WDFGuitarRigAudioProcessor::releaseResources() {
    for (size_t ch = 0; ch < kMaxChannels; ++ch) {
        triodeStages_[ch].reset();
        toneStacks_[ch].reset();
        speakers_[ch].reset();
        coneBreakups_[ch].reset();
        convolvers_[ch].reset();
    }
}

bool WDFGuitarRigAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& mainInput = layouts.getMainInputChannelSet();
    const auto& mainOutput = layouts.getMainOutputChannelSet();

    if (mainOutput != juce::AudioChannelSet::mono() && mainOutput != juce::AudioChannelSet::stereo()) {
        return false;
    }

    if (mainInput != juce::AudioChannelSet::disabled()) {
        if (mainInput != juce::AudioChannelSet::mono() && mainInput != juce::AudioChannelSet::stereo()) {
            return false;
        }
    }

    return true;
}

void WDFGuitarRigAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midiMessages*/) {
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || totalNumOutputChannels == 0) {
        return;
    }

    // Read cached atomic parameters (zero locks, zero heap allocations)
    const float inGainLinear = juce::Decibels::decibelsToGain(inputGainParam_->load(std::memory_order_relaxed));
    const float masterGainLinear = juce::Decibels::decibelsToGain(masterParam_->load(std::memory_order_relaxed));
    const float drive = driveParam_->load(std::memory_order_relaxed);
    const float bass = bassParam_->load(std::memory_order_relaxed);
    const float middle = middleParam_->load(std::memory_order_relaxed);
    const float treble = trebleParam_->load(std::memory_order_relaxed);
    const int toneStackTypeIdx = static_cast<int>(toneStackTypeParam_->load(std::memory_order_relaxed));
    const float speakerDrive = speakerDriveParam_->load(std::memory_order_relaxed);
    const float breakupAmount = breakupAmountParam_->load(std::memory_order_relaxed);
    const bool cabBypass = (cabBypassParam_->load(std::memory_order_relaxed) > 0.5f);

    const auto toneStackType = static_cast<dsp::circuits::ToneStackType>(std::clamp(toneStackTypeIdx, 0, 2));

    const int channelsToProcess = std::min(totalNumInputChannels, static_cast<int>(kMaxChannels));

    for (int ch = 0; ch < channelsToProcess; ++ch) {
        auto& triode = triodeStages_[static_cast<size_t>(ch)];
        auto& toneStack = toneStacks_[static_cast<size_t>(ch)];
        auto& speaker = speakers_[static_cast<size_t>(ch)];
        auto& breakup = coneBreakups_[static_cast<size_t>(ch)];
        auto& convolver = convolvers_[static_cast<size_t>(ch)];

        // Update Tone Stack & Breakup parameters
        toneStack.setType(toneStackType);
        toneStack.setBass(bass);
        toneStack.setMiddle(middle);
        toneStack.setTreble(treble);

        breakup.setDrive(1.0f + 3.0f * speakerDrive);
        breakup.setAmount(breakupAmount);

        float* channelData = buffer.getWritePointer(ch);

        // Core Signal Chain:
        // Input Gain -> 12AX7 Triode Preamp -> FMV Tone Stack -> Klippel Speaker -> Cone Breakup -> Partitioned Convolver -> Master Output
        for (int i = 0; i < numSamples; ++i) {
            const float inSample = channelData[i] * inGainLinear;

            // 1. 12AX7 Triode Preamp (Scaled to standard guitar voltage domain)
            const float vIn = inSample * drive * 0.5f;
            const float vPreamp = triode.processSample(vIn);

            // 2. FMV Tone Stack EQ
            const float vTone = toneStack.processSample(vPreamp);

            // 3. Klippel Speaker Electromechanics
            const float uCoil = vTone * (0.5f + 1.5f * speakerDrive);
            const float pSpeaker = speaker.processSample(uCoil);

            // 4. Paper Cone Breakup Modals
            const float pBreakup = breakup.processSample(pSpeaker);

            // 5. Zero-Latency Cabinet IR Convolver
            const float cabOut = cabBypass ? pBreakup : convolver.processSample(pBreakup);

            // 6. Master Output Gain
            channelData[i] = cabOut * masterGainLinear;
        }
    }

    // Handle Mono-in -> Stereo-out copy
    if (totalNumInputChannels == 1 && totalNumOutputChannels > 1) {
        buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);
    }

    // Clear any remaining silent output channels
    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch) {
        if (ch > 1) {
            buffer.clear(ch, 0, numSamples);
        }
    }
}

juce::AudioProcessorEditor* WDFGuitarRigAudioProcessor::createEditor() {
    return new WDFGuitarRigAudioProcessorEditor(*this);
}

void WDFGuitarRigAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void WDFGuitarRigAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts_.state.getType())) {
        apvts_.replaceState(juce::ValueTree::fromXml(*xmlState));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new WDFGuitarRigAudioProcessor();
}
