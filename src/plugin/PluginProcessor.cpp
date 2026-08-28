#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <vector>

WDFGuitarRigAudioProcessor::WDFGuitarRigAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "Parameters", createParameterLayout())
{
    // Cache raw atomic parameter pointers for real-time safe lock-free access
    rigPresetParam_ = apvts_.getRawParameterValue("rig_preset");
    pedalTypeParam_ = apvts_.getRawParameterValue("pedal_type");
    preampTypeParam_ = apvts_.getRawParameterValue("preamp_type");
    powerampTypeParam_ = apvts_.getRawParameterValue("poweramp_type");
    pedalDriveParam_ = apvts_.getRawParameterValue("pedal_drive");
    pedalToneParam_ = apvts_.getRawParameterValue("pedal_tone");
    pedalLevelParam_ = apvts_.getRawParameterValue("pedal_level");
    gainParam_ = apvts_.getRawParameterValue("gain");
    bassParam_ = apvts_.getRawParameterValue("bass");
    middleParam_ = apvts_.getRawParameterValue("middle");
    trebleParam_ = apvts_.getRawParameterValue("treble");
    presenceParam_ = apvts_.getRawParameterValue("presence");
    sagAmountParam_ = apvts_.getRawParameterValue("sag_amount");
    masterParam_ = apvts_.getRawParameterValue("master");
    cabBypassParam_ = apvts_.getRawParameterValue("cab_bypass");
    cabTypeParam_ = apvts_.getRawParameterValue("cab_type");
    oversamplingParam_ = apvts_.getRawParameterValue("oversampling_enabled");
}

juce::AudioProcessorValueTreeState::ParameterLayout WDFGuitarRigAudioProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // 1. Rig Preset
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "rig_preset", 1 },
        "Rig Preset",
        juce::StringArray{ "62 Bluesbreaker", "59 Tweed", "65 Blackface", "81 JCM800", "63 AC30", "Custom" },
        0
    ));

    // 2. Pedal Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "pedal_type", 1 },
        "Pedal Type",
        juce::StringArray{ "None", "Bluesbreaker", "TS9", "SD1", "FuzzFace", "TrebleBooster" },
        0
    ));

    // 3. Preamp Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "preamp_type", 1 },
        "Preamp Type",
        juce::StringArray{ "JTM45", "Bassman 5F6-A", "Blackface AB763", "JCM800 2203", "AC30 Top Boost" },
        0
    ));

    // 4. Poweramp Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "poweramp_type", 1 },
        "Poweramp Type",
        juce::StringArray{ "KT66 30W", "6L6 45W", "6V6 22W", "EL34 50W", "EL84 30W" },
        0
    ));

    // 5. Cab Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "cab_type", 1 },
        "Cab Type",
        juce::StringArray{ "Greenback 4x12", "Tweed 4x10", "Deluxe 1x12", "Vintage30 4x12", "Blue Alnico 2x12" },
        0
    ));

    // 6. Pedal Drive (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "pedal_drive", 1 },
        "Pedal Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 7. Pedal Tone (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "pedal_tone", 1 },
        "Pedal Tone",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 8. Pedal Level (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "pedal_level", 1 },
        "Pedal Level",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 9. Gain (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "gain", 1 },
        "Gain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 10. Bass (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "bass", 1 },
        "Bass",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 11. Middle (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "middle", 1 },
        "Middle",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 12. Treble (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "treble", 1 },
        "Treble",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 13. Presence (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "presence", 1 },
        "Presence",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 14. Sag Amount (0.0 .. 1.0, def: 0.5)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "sag_amount", 1 },
        "Sag",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f
    ));

    // 15. Master (-48 dB .. +12 dB, def: 0.0 dB)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "master", 1 },
        "Master",
        juce::NormalisableRange<float>(-48.0f, 12.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")
    ));

    // 16. Cab Bypass (Bool, def: false)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "cab_bypass", 1 },
        "Cab Bypass",
        false
    ));

    // 17. 4x Oversampling Enabled (Bool, def: true)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "oversampling_enabled", 1 },
        "4x Oversampling",
        true
    ));

    return { params.begin(), params.end() };
}

void WDFGuitarRigAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const double validSampleRate = std::max(sampleRate, 1000.0);
    const size_t validBlockSize = static_cast<size_t>(std::max(samplesPerBlock, 64));

    lastRigPreset_ = -1;

    for (size_t ch = 0; ch < kMaxChannels; ++ch) {
        rigManagers_[ch].prepare(validSampleRate, validBlockSize);
    }

    setLatencySamples(static_cast<int>(std::round(rigManagers_[0].getLatencyInSamples())));
}

void WDFGuitarRigAudioProcessor::releaseResources() {
    for (size_t ch = 0; ch < kMaxChannels; ++ch) {
        rigManagers_[ch].reset();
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

    if (totalNumInputChannels == 0) {
        buffer.clear();
        return;
    }

    // Read cached atomic parameters (zero locks, zero heap allocations)
    const int rigPresetIdx = static_cast<int>(rigPresetParam_->load(std::memory_order_relaxed));
    const int pedalTypeIdx = static_cast<int>(pedalTypeParam_->load(std::memory_order_relaxed));
    const int preampTypeIdx = static_cast<int>(preampTypeParam_->load(std::memory_order_relaxed));
    const int powerampTypeIdx = static_cast<int>(powerampTypeParam_->load(std::memory_order_relaxed));
    const int cabTypeIdx = static_cast<int>(cabTypeParam_->load(std::memory_order_relaxed));

    const float pedalDrive = pedalDriveParam_->load(std::memory_order_relaxed);
    const float pedalTone = pedalToneParam_->load(std::memory_order_relaxed);
    const float pedalLevel = pedalLevelParam_->load(std::memory_order_relaxed);
    const float gain = gainParam_->load(std::memory_order_relaxed);
    const float bass = bassParam_->load(std::memory_order_relaxed);
    const float middle = middleParam_->load(std::memory_order_relaxed);
    const float treble = trebleParam_->load(std::memory_order_relaxed);
    const float presence = presenceParam_->load(std::memory_order_relaxed);
    const float sagAmount = sagAmountParam_->load(std::memory_order_relaxed);
    const float masterDb = masterParam_->load(std::memory_order_relaxed);
    const float masterGain = juce::Decibels::decibelsToGain(masterDb);
    const bool cabBypass = (cabBypassParam_->load(std::memory_order_relaxed) > 0.5f);
    const bool oversamplingEnabled = (oversamplingParam_->load(std::memory_order_relaxed) > 0.5f);

    const auto rigPreset = static_cast<dsp::circuits::RigPreset>(std::clamp(rigPresetIdx, 0, 5));
    const auto pedalType = static_cast<dsp::circuits::PedalType>(std::clamp(pedalTypeIdx, 0, 5));
    const auto preampType = static_cast<dsp::circuits::PreampType>(std::clamp(preampTypeIdx, 0, 4));
    const auto powerampType = static_cast<dsp::circuits::PowerampType>(std::clamp(powerampTypeIdx, 0, 4));
    const auto cabType = static_cast<dsp::circuits::CabType>(std::clamp(cabTypeIdx, 0, 4));

    if (rigPresetIdx != lastRigPreset_) {
        for (size_t ch = 0; ch < kMaxChannels; ++ch) {
            if (rigPreset == dsp::circuits::RigPreset::Custom) {
                rigManagers_[ch].setCustomRig(pedalType, preampType, powerampType);
            } else {
                rigManagers_[ch].setRigPreset(rigPreset);
            }
        }
        lastRigPreset_ = rigPresetIdx;
    } else if (rigPreset == dsp::circuits::RigPreset::Custom) {
        for (size_t ch = 0; ch < kMaxChannels; ++ch) {
            rigManagers_[ch].setPreampType(preampType);
            rigManagers_[ch].setPowerampType(powerampType);
        }
    }

    auto& mainRig = rigManagers_[0];
    mainRig.setOversamplingEnabled(oversamplingEnabled);
    mainRig.setPedalType(pedalType);
    mainRig.setTargetPedalDrive(pedalDrive);
    mainRig.setTargetPedalTone(pedalTone);
    mainRig.setTargetPedalLevel(pedalLevel);
    mainRig.setTargetGain(gain);
    mainRig.setTargetBass(bass);
    mainRig.setTargetMiddle(middle);
    mainRig.setTargetTreble(treble);
    mainRig.setTargetPresence(presence);
    mainRig.setTargetSagAmount(sagAmount);
    mainRig.setTargetMasterGain(masterGain);
    mainRig.setCabBypass(cabBypass);
    mainRig.setCabType(cabType);

    if (totalNumInputChannels == 1 && totalNumOutputChannels >= 2) {
        // High-Performance Mono-in -> Stereo-out Spatial Routing
        mainRig.processBlockStereo(buffer.getReadPointer(0),
                                   buffer.getWritePointer(0),
                                   buffer.getWritePointer(1),
                                   static_cast<size_t>(numSamples));
    } else {
        const int channelsToProcess = std::min(totalNumInputChannels, static_cast<int>(kMaxChannels));
        for (int ch = 0; ch < channelsToProcess; ++ch) {
            auto& rig = rigManagers_[static_cast<size_t>(ch)];
            if (ch > 0) {
                rig.setOversamplingEnabled(oversamplingEnabled);
                rig.setPedalType(pedalType);
                rig.setTargetPedalDrive(pedalDrive);
                rig.setTargetPedalTone(pedalTone);
                rig.setTargetPedalLevel(pedalLevel);
                rig.setTargetGain(gain);
                rig.setTargetBass(bass);
                rig.setTargetMiddle(middle);
                rig.setTargetTreble(treble);
                rig.setTargetPresence(presence);
                rig.setTargetSagAmount(sagAmount);
                rig.setTargetMasterGain(masterGain);
                rig.setCabBypass(cabBypass);
                rig.setCabType(cabType);
            }
            float* channelData = buffer.getWritePointer(ch);
            rig.processBlock(channelData, static_cast<size_t>(numSamples));
        }
    }

    // Clear any remaining silent output channels (> 2)
    for (int ch = 2; ch < totalNumOutputChannels; ++ch) {
        buffer.clear(ch, 0, numSamples);
    }
}

void WDFGuitarRigAudioProcessor::applySmartPresetDefaults(dsp::circuits::RigPreset preset) {
    auto setParam = [this](const char* id, float val) {
        if (auto* param = apvts_.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(val));
        }
    };

    switch (preset) {
        case dsp::circuits::RigPreset::Bluesbreaker62:
            setParam("gain", 0.55f);
            setParam("bass", 0.60f);
            setParam("middle", 0.50f);
            setParam("treble", 0.65f);
            setParam("presence", 0.50f);
            setParam("sag_amount", 0.60f);
            setParam("master", 0.0f);
            setParam("pedal_type", static_cast<float>(dsp::circuits::PedalType::None));
            setParam("preamp_type", static_cast<float>(dsp::circuits::PreampType::JTM45));
            setParam("poweramp_type", static_cast<float>(dsp::circuits::PowerampType::KT66_30W));
            setParam("cab_type", static_cast<float>(dsp::circuits::CabType::Greenback4x12));
            break;

        case dsp::circuits::RigPreset::Tweed59:
            setParam("gain", 0.65f);
            setParam("bass", 0.55f);
            setParam("middle", 0.60f);
            setParam("treble", 0.70f);
            setParam("presence", 0.60f);
            setParam("sag_amount", 0.50f);
            setParam("master", 0.0f);
            setParam("pedal_type", static_cast<float>(dsp::circuits::PedalType::None));
            setParam("preamp_type", static_cast<float>(dsp::circuits::PreampType::Tweed5F6A));
            setParam("poweramp_type", static_cast<float>(dsp::circuits::PowerampType::_6L6_45W));
            setParam("cab_type", static_cast<float>(dsp::circuits::CabType::Tweed4x10));
            break;

        case dsp::circuits::RigPreset::Blackface65:
            setParam("gain", 0.40f);
            setParam("bass", 0.50f);
            setParam("middle", 0.50f);
            setParam("treble", 0.70f);
            setParam("presence", 0.40f);
            setParam("sag_amount", 0.45f);
            setParam("master", 0.0f);
            setParam("pedal_type", static_cast<float>(dsp::circuits::PedalType::None));
            setParam("preamp_type", static_cast<float>(dsp::circuits::PreampType::BlackfaceAB763));
            setParam("poweramp_type", static_cast<float>(dsp::circuits::PowerampType::_6V6_22W));
            setParam("cab_type", static_cast<float>(dsp::circuits::CabType::Deluxe1x12));
            break;

        case dsp::circuits::RigPreset::JCM800HighGain:
            setParam("gain", 0.80f);
            setParam("bass", 0.60f);
            setParam("middle", 0.55f);
            setParam("treble", 0.65f);
            setParam("presence", 0.65f);
            setParam("sag_amount", 0.30f);
            setParam("master", 0.0f);
            setParam("pedal_type", static_cast<float>(dsp::circuits::PedalType::None));
            setParam("preamp_type", static_cast<float>(dsp::circuits::PreampType::JCM800_2203));
            setParam("poweramp_type", static_cast<float>(dsp::circuits::PowerampType::EL34_50W));
            setParam("cab_type", static_cast<float>(dsp::circuits::CabType::Vintage30_4x12));
            break;

        case dsp::circuits::RigPreset::AC30Chime:
            setParam("gain", 0.60f);
            setParam("bass", 0.50f);
            setParam("middle", 0.50f);
            setParam("treble", 0.60f);
            setParam("presence", 0.70f);
            setParam("sag_amount", 0.70f);
            setParam("master", 0.0f);
            setParam("pedal_type", static_cast<float>(dsp::circuits::PedalType::None));
            setParam("preamp_type", static_cast<float>(dsp::circuits::PreampType::AC30TopBoost));
            setParam("poweramp_type", static_cast<float>(dsp::circuits::PowerampType::EL84_30W_ClassA));
            setParam("cab_type", static_cast<float>(dsp::circuits::CabType::BlueAlnico2x12));
            break;

        case dsp::circuits::RigPreset::Custom:
            break;
    }
}

juce::AudioProcessorEditor* WDFGuitarRigAudioProcessor::createEditor() {
    return new WDFGuitarRigAudioProcessorEditor(*this);
}

void WDFGuitarRigAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml != nullptr) {
        copyXmlToBinary(*xml, destData);
    }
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

