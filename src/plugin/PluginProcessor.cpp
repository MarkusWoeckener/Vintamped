#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "AmpModels.h"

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
    pedalBypassParam_ = apvts_.getRawParameterValue("pedal_bypass");
    jcm800ModelParam_ = apvts_.getRawParameterValue("jcm800_model");
    pedalDriveParam_ = apvts_.getRawParameterValue("pedal_drive");
    pedalToneParam_ = apvts_.getRawParameterValue("pedal_tone");
    pedalLevelParam_ = apvts_.getRawParameterValue("pedal_level");
    pedalTS9ModParam_ = apvts_.getRawParameterValue("pedal_ts9_mod");
    bbVersionParam_ = apvts_.getRawParameterValue("pedal_bb_version");
    tremoloSpeedParam_=apvts_.getRawParameterValue("tremolo_speed");
    tremoloIntensityParam_=apvts_.getRawParameterValue("tremolo_intensity");
    tremoloEnabledParam_=apvts_.getRawParameterValue("tremolo_enabled");
    bassmanPowerParam_=apvts_.getRawParameterValue("bassman_power");
    bassmanStandbyPlayParam_=apvts_.getRawParameterValue("bassman_standby_play");
    bassmanGroundParam_=apvts_.getRawParameterValue("bassman_ground");
    normalVolumeParam_ = apvts_.getRawParameterValue("volume_normal");
    inputChannelParam_ = apvts_.getRawParameterValue("amp_input");
    normalTrebleParam_ = apvts_.getRawParameterValue("treble_normal");
    normalBassParam_ = apvts_.getRawParameterValue("bass_normal");
    reverbPedalParam_ = apvts_.getRawParameterValue("reverb_footswitch");
    gainParam_ = apvts_.getRawParameterValue("gain");
    bassParam_ = apvts_.getRawParameterValue("bass");
    middleParam_ = apvts_.getRawParameterValue("middle");
    trebleParam_ = apvts_.getRawParameterValue("treble");
    presenceParam_ = apvts_.getRawParameterValue("presence");
    sagAmountParam_ = apvts_.getRawParameterValue("sag_amount");
    masterParam_ = apvts_.getRawParameterValue("master");
    outputLevelParam_ = apvts_.getRawParameterValue("output_db");
    cabBypassParam_ = apvts_.getRawParameterValue("cab_bypass");
    cabTypeParam_ = apvts_.getRawParameterValue("cab_type");
    oversamplingParam_ = apvts_.getRawParameterValue("oversampling_enabled");
    reverbMixParam_ = apvts_.getRawParameterValue("reverb_mix");
    reverbDwellParam_ = apvts_.getRawParameterValue("reverb_dwell");
    reverbTypeParam_ = apvts_.getRawParameterValue("reverb_type");

    // A fresh instance starts with the factory controls of its default amp.
    const int initialAmp = static_cast<int>(std::round(rigPresetParam_->load()));
    ampWithControls_.store(initialAmp);
    applySmartPresetDefaults(plugin_amp::ampFromIndex(initialAmp));
    apvts_.addParameterListener("rig_preset", this);
}

WDFGuitarRigAudioProcessor::~WDFGuitarRigAudioProcessor() {
    apvts_.removeParameterListener("rig_preset", this);
    cancelPendingUpdate();
}

void WDFGuitarRigAudioProcessor::parameterChanged(const juce::String& parameterID, float newValue) {
    if (parameterID != "rig_preset") return;
    // Factory controls are set with setValueNotifyingHost, which must not run on the
    // audio thread (host automation of rig_preset arrives there). Apply them on the
    // message thread; when already there (menu, tests), apply right away.
    pendingAmp_.store(static_cast<int>(std::round(newValue)));
    if (juce::MessageManager::existsAndIsCurrentThread()) {
        cancelPendingUpdate();
        handleAsyncUpdate();
    } else {
        triggerAsyncUpdate();
    }
}

void WDFGuitarRigAudioProcessor::handleAsyncUpdate() {
    const int newAmp = pendingAmp_.exchange(-1);
    if (newAmp < 0) return;
    const int previousAmp = ampWithControls_.load();
    if (previousAmp == newAmp) return;
    // Mark the amp only once its controls are set: until then processBlock runs
    // the new amp with its factory controls (see effectiveAmpControls).
    onAmpChanged(previousAmp, newAmp);
    ampWithControls_.store(newAmp);
}

void WDFGuitarRigAudioProcessor::onAmpChanged(int /*previousAmp*/, int newAmp) {
    // Issue #68 (per-model memory) hooks in here.
    applySmartPresetDefaults(plugin_amp::ampFromIndex(newAmp));
}

juce::AudioProcessorValueTreeState::ParameterLayout WDFGuitarRigAudioProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // 1. Rig Preset: one original amp each. Preamp and power amp follow from the amp
    // (issue #39); there is no free "Custom" combination any more.
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "rig_preset", 1 },
        "Rig Preset",
        juce::StringArray{ "65 Blackface", "59 Tweed", "Bluesbreaker 1962", "63 AC30", "81 JCM800" },
        0
    ));

    // 2. Pedal Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "pedal_type", 1 },
        "Pedal Type",
        juce::StringArray{ "None", "Bluesbreaker", "TS9", "SD1", "FuzzFace", "TrebleBooster" },
        0
    ));

    // 3. JCM800 model switch on the JCM800 panel: 2204 (50 W, reference) or 2203 (100 W)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "jcm800_model", 1 },
        "JCM800 Model",
        juce::StringArray{ "2204 50W", "2203 100W" },
        plugin_amp::kJCM800_2204
    ));

    // 5. Cab Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "cab_type", 1 },
        "Cab Type",
        juce::StringArray{ "Deluxe 1x12", "Tweed 4x10", "Greenback 4x12", "Blue Alnico 2x12", "Vintage30 4x12", "2x12 Alnico offen" },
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

    // 9. Pedal Bypass (Bool, def: false)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "pedal_bypass", 1 },
        "Pedal Bypass",
        false
    ));

    // 10. TS9 Clean Mod (Bool, def: false)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "pedal_ts9_mod", 1 },
        "TS9 Clean Mod",
        false
    ));

    // 10b. Bluesbreaker factory version on the pedal itself (issue #61):
    // 0 = later series (4k7/3k3, 47 pF), 1 = very first run (27k/33k, 10 pF).
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "pedal_bb_version", 1 },
        "Bluesbreaker Version",
        juce::StringArray{ "Serie", "Erste Version" },
        0
    ));

    // 11. Gain (0.0 .. 1.0, def: 0.50)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "gain", 1 },
        "Gain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.50f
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

    // 15. Master (0.0 .. 1.0, def: 0.8)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "master", 1 },
        "Master",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.8f
    ));

    // 16. Cab Bypass (Bool, def: false)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "cab_bypass", 1 },
        "Cab Bypass",
        false
    ));

    // 17. Oversampling Enabled (Bool, def: true): 4x up to 50 kHz, 2x above
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "oversampling_enabled", 1 },
        "Oversampling",
        true
    ));

    // 18. Reverb Mix (0.0 .. 1.0, def: 0.0)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "reverb_mix", 1 },
        "Reverb Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f
    ));

    // 19. Reverb Dwell (0.0 .. 1.0, def: 0.50)
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "reverb_dwell", 1 },
        "Reverb Dwell",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.50f
    ));

    // 20. Reverb Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "reverb_type", 1 },
        "Reverb Type",
        juce::StringArray{ "Accutronics 4AB3C1B (2-Spring)", "Accutronics 9AB3C1B (3-Spring)" },
        0
    ));

    // Global digital output trim is separate from original amplifier controls.
    // -15 dB leaves headroom before the safety limiter without reducing amp drive.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "output_db", 1 }, "Output Level",
        juce::NormalisableRange<float>(-36.0f, 0.0f, 0.1f), -15.0f));
    // Append only: preserve all existing host parameter indices.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"volume_normal",1}, "Normal Volume", juce::NormalisableRange<float>(0.0f,1.0f,0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"amp_input",1}, "Amp Input Jack", juce::StringArray{"Bright High", "Normal High", "High I + II (Y)", "Bright Low", "Normal Low"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"tremolo_speed",1}, "Tremolo Speed", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"tremolo_intensity",1}, "Tremolo Intensity", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"tremolo_enabled",1}, "Tremolo Footswitch", false));
    // Append only: the original Bassman switches keep existing host indices intact.
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bassman_power",1}, "Bassman Power", true));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bassman_standby_play",1}, "Bassman Standby Play", true));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"bassman_ground",1}, "Bassman Ground", juce::StringArray{"AC SWITCH SIDE", "FUSE SIDE"}, 0));
    // Append only: AB763 Normal channel tone controls and the original reverb pedal (#30, #32).
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"treble_normal",1}, "Normal Treble", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"bass_normal",1}, "Normal Bass", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"reverb_footswitch",1}, "Reverb Footswitch", true));
    return { params.begin(), params.end() };
}

void WDFGuitarRigAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const double validSampleRate = std::max(sampleRate, 1000.0);
    const size_t validBlockSize = static_cast<size_t>(std::max(samplesPerBlock, 64));

    lastRigPreset_ = -1;

    for (size_t ch = 0; ch < kMaxChannels; ++ch) {
        rigManagers_[ch].setOutputLevelDb(outputLevelParam_->load(std::memory_order_relaxed));
        rigManagers_[ch].prepare(validSampleRate, validBlockSize);
    }

    monoInput_.assign(std::max<size_t>(validBlockSize, 4096), 0.0f);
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

namespace {
void applyParamsToRig(dsp::circuits::RigManager& rig,
                      bool oversamplingEnabled,
                      dsp::circuits::PedalType pedalType,
                      bool pedalBypass,
                      float pedalDrive, float pedalTone, float pedalLevel,
                      bool pedalTS9Mod, bool bbFirstVersion,
                      float gain, float bass, float middle, float treble,
                      float presence, float sagAmount, float master,
                      bool cabBypass, dsp::circuits::CabType cabType,
                      float reverbMix, float reverbDwell, dsp::circuits::ReverbType reverbType) noexcept {
    rig.setOversamplingEnabled(oversamplingEnabled);
    rig.setPedalType(pedalType);
    rig.setPedalBypass(pedalBypass);
    rig.setTargetPedalDrive(pedalDrive);
    rig.setTargetPedalTone(pedalTone);
    rig.setTargetPedalLevel(pedalLevel);
    rig.setTS9CleanMod(pedalTS9Mod);
    rig.setBluesbreakerFirstVersion(bbFirstVersion);
    rig.setTargetGain(gain);
    rig.setTargetBass(bass);
    rig.setTargetMiddle(middle);
    rig.setTargetTreble(treble);
    rig.setTargetPresence(presence);
    rig.setTargetSagAmount(sagAmount);
    rig.setTargetMaster(master);
    rig.setCabBypass(cabBypass);
    rig.setCabType(cabType);
    rig.setTargetReverbMix(reverbMix);
    rig.setTargetReverbDwell(reverbDwell);
    rig.setReverbType(reverbType);
}
} // namespace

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
    const int rigPresetIdx = static_cast<int>(std::round(rigPresetParam_->load(std::memory_order_relaxed)));
    const int pedalTypeIdx = static_cast<int>(std::round(pedalTypeParam_->load(std::memory_order_relaxed)));
    const int jcm800Model = static_cast<int>(std::round(jcm800ModelParam_->load(std::memory_order_relaxed)));
    // Between an amp change and the message thread setting that amp's controls
    // (host automation, offline render), the DSP already runs the new amp with its
    // factory controls, so the rendered sound does not depend on message-thread
    // timing (issue #67). The parameters themselves are set on the message thread.
    const bool factoryPending = ampWithControls_.load(std::memory_order_acquire) != rigPresetIdx;
    const auto factory = dsp::circuits::getPresetConfig(plugin_amp::ampFromIndex(rigPresetIdx));
    auto amp = [factoryPending](std::atomic<float>* param, float factoryValue) {
        return factoryPending ? factoryValue : param->load(std::memory_order_relaxed);
    };
    const int cabTypeIdx = static_cast<int>(std::round(amp(cabTypeParam_, static_cast<float>(factory.cab))));

    const bool pedalBypass = (pedalBypassParam_->load(std::memory_order_relaxed) > 0.5f);
    const float pedalDrive = pedalDriveParam_->load(std::memory_order_relaxed);
    const float pedalTone = pedalToneParam_->load(std::memory_order_relaxed);
    const float pedalLevel = pedalLevelParam_->load(std::memory_order_relaxed);
    const bool pedalTS9Mod = (pedalTS9ModParam_->load(std::memory_order_relaxed) > 0.5f);
    const bool bbFirstVersion = (bbVersionParam_->load(std::memory_order_relaxed) > 0.5f);
    const float gain = amp(gainParam_, factory.gain);
    const float bass = amp(bassParam_, factory.bass);
    const float middle = amp(middleParam_, factory.middle);
    const float treble = amp(trebleParam_, factory.treble);
    const float presence = amp(presenceParam_, factory.presence);
    const float sagAmount = amp(sagAmountParam_, factory.sag);
    const float master = amp(masterParam_, factory.powerampMaster);
    const bool cabBypass = (cabBypassParam_->load(std::memory_order_relaxed) > 0.5f);
    const bool oversamplingEnabled = (oversamplingParam_->load(std::memory_order_relaxed) > 0.5f);
    const float reverbMix = amp(reverbMixParam_, factory.reverbMix);
    const float reverbDwell = amp(reverbDwellParam_, factory.reverbDwell);
    const int reverbTypeIdx = static_cast<int>(std::round(amp(reverbTypeParam_, static_cast<float>(factory.reverbType))));
    const auto reverbType = static_cast<dsp::circuits::ReverbType>(std::clamp(reverbTypeIdx, 0, 1));

    // Dynamic Host Latency Compensation Update on Oversampling Toggle
    if (oversamplingEnabled != lastOversamplingEnabled_) {
        setLatencySamples(oversamplingEnabled
            ? static_cast<int>(std::round(dsp::wdf::Oversampler4x::getLatencyInSamples(
                  dsp::wdf::Oversampler4x::factorForRate(getSampleRate()))))
            : 0);
        lastOversamplingEnabled_ = oversamplingEnabled;
    }

    const auto rigPreset = plugin_amp::ampFromIndex(rigPresetIdx);
    const auto pedalType = static_cast<dsp::circuits::PedalType>(std::clamp(pedalTypeIdx, 0, 5));
    const auto powerampType = plugin_amp::powerampFor(rigPreset, jcm800Model);
    const auto cabType = static_cast<dsp::circuits::CabType>(std::clamp(cabTypeIdx, 0, 5));

    // Only the DSP follows an amp change here; the factory controls are set on the
    // message thread (parameterChanged), never in processBlock (issue #67).
    if (rigPresetIdx != lastRigPreset_) {
        for (auto& rig : rigManagers_) rig.setRigPreset(rigPreset);
        lastRigPreset_ = rigPresetIdx;
    }
    // The amp's own model switch (JCM800 2204/2203) picks its original output stage.
    for (auto& rig : rigManagers_) {
        if (rig.getPowerampType() != powerampType) rig.setPowerampType(powerampType);
    }

    for (auto& rig : rigManagers_) {
        // Factory values here mirror applySmartPresetDefaults().
        rig.setBassmanPowerSwitches(amp(bassmanPowerParam_, 1.f)>.5f,
                                   amp(bassmanStandbyPlayParam_, 1.f)>.5f,
                                   static_cast<int>(std::round(amp(bassmanGroundParam_, 0.f))));
        rig.setOutputLevelDb(outputLevelParam_->load(std::memory_order_relaxed));
        rig.setTremolo(amp(tremoloSpeedParam_, .5f),amp(tremoloIntensityParam_, .5f),amp(tremoloEnabledParam_, 0.f)>.5f);
        rig.setTargetNormalVolume(amp(normalVolumeParam_, factory.gain));
        rig.setInputChannel(static_cast<int>(std::round(amp(inputChannelParam_, 0.f))));
        rig.setNormalTreble(amp(normalTrebleParam_, factory.treble));
        rig.setNormalBass(amp(normalBassParam_, factory.bass));
        rig.setReverbFootswitch(amp(reverbPedalParam_, 1.f)>.5f);
    }
    auto& mainRig = rigManagers_[0];
    applyParamsToRig(mainRig, oversamplingEnabled, pedalType, pedalBypass,
                     pedalDrive, pedalTone, pedalLevel, pedalTS9Mod, bbFirstVersion,
                     gain, bass, middle, treble, presence, sagAmount,
                     master, cabBypass, cabType,
                     reverbMix, reverbDwell, reverbType);

    // A guitar amp has one input. A stereo track (e.g. a mono guitar input on a
    // REAPER track) used to run one full rig per channel on the same signal, which
    // doubles the CPU load and overran the realtime deadline with the AC30.
    // One rig now processes the guitar signal (left channel, or L + R when the
    // channels differ) and feeds both outputs (same path as mono-in).
    if (totalNumOutputChannels >= 2 && !monoInput_.empty()) {
        const float* inL = buffer.getReadPointer(0);
        const float* inR = totalNumInputChannels >= 2 ? buffer.getReadPointer(1) : nullptr;
        const size_t n = static_cast<size_t>(numSamples);
        // Identical channels: the left one. Otherwise L + R, which is the left one when
        // the right is silent and vice versa, so a side that falls silent for a block
        // causes no level step.
        bool same = true;
        if (inR != nullptr) {
            for (size_t i = 0; i < n && same; ++i) same = (inL[i] == inR[i]);
        }
        float* outL = buffer.getWritePointer(0);
        float* outR = buffer.getWritePointer(1);
        for (size_t off = 0; off < n; off += monoInput_.size()) {
            const size_t len = std::min(monoInput_.size(), n - off);
            for (size_t i = 0; i < len; ++i) {
                const size_t k = off + i;
                monoInput_[i] = same ? inL[k] : inL[k] + inR[k];
            }
            mainRig.processBlockStereo(monoInput_.data(), outL + off, outR + off, len);
        }
    } else {
        // single output channel: process the guitar input in place
        mainRig.processBlock(buffer.getWritePointer(0), static_cast<size_t>(numSamples));
    }

    // Clear any remaining silent output channels (> 2)
    for (int ch = 2; ch < totalNumOutputChannels; ++ch) {
        buffer.clear(ch, 0, numSamples);
    }
}

void WDFGuitarRigAudioProcessor::applySmartPresetDefaults(dsp::circuits::RigPreset preset) {
    if (preset == dsp::circuits::RigPreset::Custom) return;
    // The model switch is part of the amp, not a sweet-spot default: keep it.
    // The pedal (type, bypass, knobs, switches) is a separate unit and stays as it
    // is (issue #67). The original cab and the built-in reverb belong to the amp.

    auto setParam = [this](const char* id, float val) {
        if (auto* param = apvts_.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(val));
        }
    };

    const auto cfg = dsp::circuits::getPresetConfig(preset);
    setParam("gain", cfg.gain);
    setParam("tremolo_speed", .5f);
    setParam("tremolo_intensity", .5f);
    setParam("tremolo_enabled", 0.f);
    setParam("bassman_power", 1.f);
    setParam("bassman_standby_play", 1.f);
    setParam("bassman_ground", 0.f);
    setParam("volume_normal", cfg.gain);
    setParam("amp_input", 0.0f);
    setParam("treble_normal", cfg.treble);
    setParam("bass_normal", cfg.bass);
    setParam("reverb_footswitch", 1.f);
    setParam("bass", cfg.bass);
    setParam("middle", cfg.middle);
    setParam("treble", cfg.treble);
    setParam("presence", cfg.presence);
    setParam("sag_amount", cfg.sag);
    setParam("master", cfg.powerampMaster);
    setParam("cab_type", static_cast<float>(cfg.cab));
    setParam("reverb_mix", cfg.reverbMix);
    setParam("reverb_dwell", cfg.reverbDwell);
    setParam("reverb_type", static_cast<float>(cfg.reverbType));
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
        auto state=juce::ValueTree::fromXml(*xmlState);
        // Loading an older project into an already switched-off instance must
        // restore the playable defaults too, not retain that instance's values.
        for (const auto& entry : {std::pair{"bassman_power",1.f},
                                 std::pair{"bassman_standby_play",1.f},
                                 std::pair{"bassman_ground",0.f}}) {
            if (!state.getChildWithProperty("id",entry.first).isValid()) {
                juce::ValueTree parameter("PARAM");
                parameter.setProperty("id",entry.first,nullptr);
                parameter.setProperty("value",entry.second,nullptr);
                state.appendChild(parameter,nullptr);
            }
        }
        migrateLegacyAmpSelection(state);
        // The restored controls belong to the restored amp: mark them before the
        // parameters change, so the rig_preset listener applies no factory defaults.
        if (const auto rig = state.getChildWithProperty("id", "rig_preset"); rig.isValid()) {
            ampWithControls_.store(static_cast<int>(plugin_amp::ampFromIndex(
                static_cast<int>(std::round(static_cast<float>(rig.getProperty("value", 0.0f)))))));
        } else {
            ampWithControls_.store(0);
        }
        pendingAmp_.store(-1);
        apvts_.replaceState(state);
    }
}

void WDFGuitarRigAudioProcessor::migrateLegacyAmpSelection(juce::ValueTree& state) {
    // States saved before issue #39 carry "preamp_type"/"poweramp_type" and may select
    // rig preset 5 ("Custom"). Map them onto the original amps so old projects load:
    // a Custom rig becomes the amp its preamp belongs to (both lists share the order
    // AB763, 5F6-A, JTM45, AC30, JCM800); a JCM800 with the 4x EL34 stage becomes the
    // 2203 model, every other JCM800 the 2204 (what the factory preset used).
    auto param = [&state](const char* id) { return state.getChildWithProperty("id", id); };
    auto valueOf = [&param](const char* id, float fallback) {
        const auto p = param(id);
        return p.isValid() ? static_cast<float>(p.getProperty("value", fallback)) : fallback;
    };
    constexpr int kLegacyCustom = 5;
    constexpr int kLegacyEL34_100W = 4; // old "poweramp_type" index of the 2203 stage

    auto rig = param("rig_preset");
    const bool legacy = param("preamp_type").isValid() || param("poweramp_type").isValid();
    if (rig.isValid()) {
        int rigIndex = static_cast<int>(std::round(valueOf("rig_preset", 0.0f)));
        const bool wasCustom = rigIndex >= kLegacyCustom;
        if (wasCustom) rigIndex = static_cast<int>(std::round(valueOf("preamp_type", 0.0f)));
        rigIndex = static_cast<int>(plugin_amp::ampFromIndex(rigIndex));
        rig.setProperty("value", rigIndex, nullptr);

        if (legacy && !param("jcm800_model").isValid()) {
            const bool is2203 = wasCustom &&
                rigIndex == static_cast<int>(dsp::circuits::RigPreset::JCM800HighGain) &&
                static_cast<int>(std::round(valueOf("poweramp_type", -1.0f))) == kLegacyEL34_100W;
            juce::ValueTree model("PARAM");
            model.setProperty("id", "jcm800_model", nullptr);
            model.setProperty("value", is2203 ? plugin_amp::kJCM800_2203 : plugin_amp::kJCM800_2204, nullptr);
            state.appendChild(model, nullptr);
        }
    }
    for (const char* id : {"preamp_type", "poweramp_type"}) {
        if (auto old = param(id); old.isValid()) state.removeChild(old, nullptr);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new WDFGuitarRigAudioProcessor();
}

