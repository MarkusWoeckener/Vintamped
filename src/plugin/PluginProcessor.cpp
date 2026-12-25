#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "AmpModels.h"

#include <algorithm>
#include <vector>

VintampedAudioProcessor::VintampedAudioProcessor(plugin_edition::Edition edition)
    : AudioProcessor(BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      edition_(edition),
      apvts_(*this, nullptr, plugin_edition::stateType(edition), createParameterLayout(edition))
{
    // Cache raw atomic parameter pointers for real-time safe lock-free access
    rigPresetParam_ = apvts_.getRawParameterValue("rig_preset");
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k) {
        auto& slot = pedalSlotParams_[static_cast<size_t>(k)];
        slot.type = apvts_.getRawParameterValue(plugin_memory::slotParamId(k, "pedal_type"));
        slot.bypass = apvts_.getRawParameterValue(plugin_memory::slotParamId(k, "pedal_bypass"));
        for (size_t i = 0; i < slot.controls.size(); ++i)
            slot.controls[i] = apvts_.getRawParameterValue(plugin_memory::slotPedalParams(k)[i]);
    }
    pedalOrderParam_ = apvts_.getRawParameterValue(plugin_memory::kPedalOrderParam);
    britLeadModelParam_ = apvts_.getRawParameterValue("jcm800_model");
    tremoloSpeedParam_=apvts_.getRawParameterValue("tremolo_speed");
    tremoloIntensityParam_=apvts_.getRawParameterValue("tremolo_intensity");
    tremoloEnabledParam_=apvts_.getRawParameterValue("tremolo_enabled");
    normalVolumeParam_ = apvts_.getRawParameterValue("volume_normal");
    inputChannelParam_ = apvts_.getRawParameterValue("amp_input");
    britLeadInputParam_ = apvts_.getRawParameterValue("brit_lead_input");
    normalTrebleParam_ = apvts_.getRawParameterValue("treble_normal");
    normalBassParam_ = apvts_.getRawParameterValue("bass_normal");
    reverbPedalParam_ = apvts_.getRawParameterValue("reverb_footswitch");
    classA30InputParam_ = apvts_.getRawParameterValue("classa30_input");
    classA30NormalVolumeParam_ = apvts_.getRawParameterValue("classa30_normal_volume");
    classA30VibTremVolumeParam_ = apvts_.getRawParameterValue("classa30_vibtrem_volume");
    classA30VibTremSpeedParam_ = apvts_.getRawParameterValue("classa30_vibtrem_speed");
    classA30VibTremModeParam_ = apvts_.getRawParameterValue("classa30_vibtrem_mode");
    gainParam_ = apvts_.getRawParameterValue("gain");
    bassParam_ = apvts_.getRawParameterValue("bass");
    middleParam_ = apvts_.getRawParameterValue("middle");
    trebleParam_ = apvts_.getRawParameterValue("treble");
    presenceParam_ = apvts_.getRawParameterValue("presence");
    sagAmountParam_ = apvts_.getRawParameterValue("sag_amount");
    masterParam_ = apvts_.getRawParameterValue("master");
    outputLevelParam_ = apvts_.getRawParameterValue("output_db");
    cabBypassParam_ = apvts_.getRawParameterValue("cab_bypass");
    levelMatchParam_ = apvts_.getRawParameterValue("level_match");
    cabTypeParam_ = apvts_.getRawParameterValue("cab_type");
    cabMicParam_ = apvts_.getRawParameterValue("cab_mic");
    oversamplingParam_ = apvts_.getRawParameterValue("oversampling_enabled");
    reverbMixParam_ = apvts_.getRawParameterValue("reverb_mix");
    brillianceParam_ = apvts_.getRawParameterValue("brilliance");
    britEL34ModelParam_ = apvts_.getRawParameterValue("brit_el34_model");
    normalMiddleParam_ = apvts_.getRawParameterValue("middle_normal");
    brightParam_ = apvts_.getRawParameterValue("bright");
    normalBrightParam_ = apvts_.getRawParameterValue("bright_normal");

    // A fresh instance starts with the factory settings of its amp and pedal.
    modelMemory_.loadFactorySettingsForActiveModels();
    apvts_.addParameterListener("rig_preset", this);
    for (const char* id : plugin_memory::kAmpParams) apvts_.addParameterListener(id, this);
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k) {
        apvts_.addParameterListener(plugin_memory::slotParamId(k, "pedal_type"), this);
        for (const auto& id : plugin_memory::slotPedalParams(k)) apvts_.addParameterListener(id, this);
    }
}

VintampedAudioProcessor::~VintampedAudioProcessor() {
    apvts_.removeParameterListener("rig_preset", this);
    for (const char* id : plugin_memory::kAmpParams) apvts_.removeParameterListener(id, this);
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k) {
        apvts_.removeParameterListener(plugin_memory::slotParamId(k, "pedal_type"), this);
        for (const auto& id : plugin_memory::slotPedalParams(k)) apvts_.removeParameterListener(id, this);
    }
    cancelPendingUpdate();
}

void VintampedAudioProcessor::parameterChanged(const juce::String& parameterID, float) {
    if (restoringState_.load()) return;
    const bool pedalType = parameterID.startsWith("pedal") && parameterID.endsWith("_type");
    if (parameterID != "rig_preset" && !pedalType) {
        modelMemory_.controlChanged(parameterID); // lock-free; may be the audio thread
        return;
    }
    modelMemory_.selectionChanged();
    if (juce::MessageManager::existsAndIsCurrentThread()) {
        modelMemory_.syncActiveModels();
    } else {
        triggerAsyncUpdate();
    }
}

void VintampedAudioProcessor::handleAsyncUpdate() {
    if (!restoringState_.load()) modelMemory_.syncActiveModels();
}

juce::AudioProcessorValueTreeState::ParameterLayout VintampedAudioProcessor::createParameterLayout(plugin_edition::Edition edition) {
    // Parameter IDs are stored in hosts' projects and never change. A few still carry
    // the historical model names of the first versions (bassman_power, bassman_standby_play,
    // bassman_ground, jcm800_model, pedal_ts9_mod); they are keys only, never shown, and
    // tools/check_trademarks.py allows exactly these (issue #80).
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // 1. Rig Preset: one original amp each. Preamp and power amp follow from the amp
    // (issue #39); there is no free "Custom" combination any more.
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "rig_preset", 1 },
        "Rig Preset",
        juce::StringArray{ "Blackface '65 Reverb", "Tweed '59 4x10", "Brit KT66 Tremolo '62", "Class-A 30 Treble '63", "Brit Lead '81", "Tweed '58 1x8", "Class-A 15 '60", "Brit EL34 '69", "Tweed '57 1x12", "Blackface '65 1x10", "Blackface '65 2x12", "Solid State '85 1x10", "Brit KT66 '65 Head" },
        0
    ));

    // 2. Pedal Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "pedal_type", 1 },
        "Pedal Type",
        juce::StringArray{ "None", "Brit Blues OD", "Green OD 9", "Yellow Asym OD", "Round Fuzz", "Treble Booster", "Plus Dist", "Black Op Dist", "Gold Transparent OD", "Orange Dist 1", "Brit Fuzz MkII", "Sustain Fuzz", "Brit Drive", "Orange Phase", "Blue Chorus", "Analog Echo", "Red Comp", "Photo Vibe" },
        0
    ));

    // 3. Brit Lead (JCM800) model switch on its panel: 2204 (50 W, reference) or 2203 (100 W)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "jcm800_model", 1 },
        "Brit Lead Model",
        juce::StringArray{ "2204 50W", "2203 100W" },
        plugin_amp::kBritLead2204
    ));

    // 4. Brit EL34 model switch on its panel: 1959 (100 W) or 1987 (50 W)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "brit_el34_model", 1 },
        "Brit EL34 Model",
        juce::StringArray{ "1959 100W", "1987 50W" },
        plugin_amp::kBritEL341959
    ));

    // 5. Cab Type
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "cab_type", 1 },
        "Cab Type",
        juce::StringArray{ "Blackface 1x12", "Tweed 4x10", "Brit 25W 4x12", "Brit Alnico 2x12", "Brit 60W 4x12", "2x12 Alnico Open Back", "Tweed 1x8", "Brit Alnico 1x12", "Tweed 1x12", "Blackface 1x10", "Blackface 2x12", "Solid State 1x10" },
        0
    ));

    // Microphone position of the simulated cabinet (dsp::convolver::SimCabinet)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "cab_mic", 1 },
        "Mic Position",
        juce::StringArray{ "Close", "Close Axis", "Room 1 m" },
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
        "Green OD Clean Mod",
        false
    ));

    // 10b. Bluesbreaker factory version on the pedal itself (issue #61):
    // 0 = later series (4k7/3k3, 47 pF), 1 = very first run (27k/33k, 10 pF).
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "pedal_bb_version", 1 },
        "Brit Blues OD Version",
        juce::StringArray{ "Production", "First Run" },
        0
    ));

    // 10c. Round Fuzz factory version on the pedal (issue #115):
    // 0 = germanium (PNP, 470R), 1 = silicon (BC108C NPN, 330R).
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "pedal_fuzz_version", 1 },
        "Round Fuzz Version",
        juce::StringArray{ "Germanium", "Silicon" },
        0
    ));

    // 10d. Sustain Fuzz factory version on the pedal (issue #110):
    // 0 = '77 (ElectroSmash V3 values), 1 = '73 (Kit Rae's 73#18 trace).
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "pedal_sustain_version", 1 },
        "Sustain Fuzz Version",
        juce::StringArray{ "'77", "'73" },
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

    // 18. Reverb Mix (0.0 .. 1.0, def: 0.0): the REVERB pot of amps with a reverb in the
    // original circuit (AB763). The other amps have no reverb and ignore it.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "reverb_mix", 1 },
        "Reverb Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f
    ));

    // 19./20. reverb_dwell and reverb_type have no effect. They stay registered so that
    // saved projects load and the host parameter list keeps its order.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "reverb_dwell", 1 },
        "Reverb Dwell",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.50f
    ));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "reverb_type", 1 },
        "Reverb Type",
        juce::StringArray{ "2-Spring Long Tank (Type 4AB3C1B)", "3-Spring Long Tank (Type 9AB3C1B)" },
        0
    ));

    // Global digital output trim is separate from original amplifier controls.
    // -15 dB leaves headroom before the safety limiter without reducing amp drive.
    // Up to +24 dB so quiet amps (one 8" speaker, level match off) still reach full scale.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "output_db", 1 }, "Output Level",
        juce::NormalisableRange<float>(dsp::circuits::RigManager::kOutputLevelMinDb,
                                       dsp::circuits::RigManager::kOutputLevelMaxDb, 0.1f), -15.0f));
    // Append only: preserve all existing host parameter indices.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"volume_normal",1}, "Normal Volume", juce::NormalisableRange<float>(0.0f,1.0f,0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"amp_input",1}, "Amp Input Jack", juce::StringArray{"Bright High", "Normal High", "High I + II (Y)", "Bright Low", "Normal Low"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"tremolo_speed",1}, "Tremolo Speed", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"tremolo_intensity",1}, "Tremolo Intensity", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"tremolo_enabled",1}, "Tremolo Footswitch", false));
    // Class-A 15 brilliance switch SW5 (original control; off shorts C5 250 pF).
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"brilliance",1}, "Brilliance", false));
    // bassman_power, bassman_standby_play and bassman_ground have no effect: the Tweed
    // '59 4x10 always runs with POWER on, STANDBY at PLAY and GROUND at the AC switch
    // side. They stay registered so that saved projects load and the host parameter
    // list keeps its order.
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bassman_power",1}, "Tweed Power", true));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bassman_standby_play",1}, "Tweed Standby Play", true));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"bassman_ground",1}, "Tweed Ground", juce::StringArray{"AC SWITCH SIDE", "FUSE SIDE"}, 0));
    // Append only: AB763 Normal channel tone controls and the original reverb pedal (#30, #32).
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"treble_normal",1}, "Normal Treble", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"bass_normal",1}, "Normal Bass", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"reverb_footswitch",1}, "Reverb Footswitch", true));
    // Append only: per-amp level match after the speaker (on = all amps about equally loud
    // at full drive; off = the real loudness differences, RigManager::levelMatchDb).
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"level_match",1}, "Level Match", true));
    // Append only: Class-A 30 Normal and Vib/Trem channels (#93). Defaults = Brilliant input,
    // both volumes at zero, so projects saved before keep their sound.
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"classa30_input",1}, "Class-A 30 Input",
        juce::StringArray{"Brilliant", "Normal", "Vib/Trem", "Brilliant + Normal (Y)", "Brilliant + Vib/Trem (Y)"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"classa30_normal_volume",1}, "Class-A 30 Normal Volume", juce::NormalisableRange<float>(0.f,1.f,.01f), 0.f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"classa30_vibtrem_volume",1}, "Class-A 30 Vib/Trem Volume", juce::NormalisableRange<float>(0.f,1.f,.01f), 0.f));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"classa30_vibtrem_speed",1}, "Class-A 30 Vib/Trem Speed",
        juce::StringArray{"Slow", "Medium", "Fast"}, 1));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"classa30_vibtrem_mode",1}, "Class-A 30 Vib/Trem Switch",
        juce::StringArray{"Vibrato", "Tremolo"}, 0));
    // Brit Lead input jacks (issue #94): High (default, through the first stage) or Low.
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"brit_lead_input",1}, "Brit Lead Input", juce::StringArray{"High", "Low"}, 0));
    // Append only: Blackface '65 2x12 (#106) Normal-channel MIDDLE and the BRIGHT switches of
    // both channels (120 pF across the VOLUME pot). Off by default, as on the panel.
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"middle_normal",1}, "Normal Middle", juce::NormalisableRange<float>(0.f,1.f,.01f), .5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bright",1}, "Bright Switch", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bright_normal",1}, "Normal Bright Switch", false));
    // Append only: pedal slots 2 to 4 (issue #162), each with a copy of every control of the
    // first slot, and the signal order of the four slots.
    const size_t firstSlotEnd = params.size();
    for (int k = 1; k < plugin_memory::kNumPedalSlots; ++k) {
        for (size_t i = 0; i < firstSlotEnd; ++i) {
            const auto* first = params[i].get();
            if (!plugin_edition::isPedalParam(first->getParameterID().toStdString())) continue;
            const juce::ParameterID id(plugin_memory::slotParamId(k, first->getParameterID().toRawUTF8()), 1);
            const juce::String base = first->getName(64);
            const auto name = "Pedal " + juce::String(k + 1) + " " + (base.startsWith("Pedal ") ? base.substring(6) : base);
            if (const auto* c = dynamic_cast<const juce::AudioParameterChoice*>(first))
                params.push_back(std::make_unique<juce::AudioParameterChoice>(id, name, c->choices, 0));
            else if (dynamic_cast<const juce::AudioParameterBool*>(first) != nullptr)
                params.push_back(std::make_unique<juce::AudioParameterBool>(id, name, false));
            else
                params.push_back(std::make_unique<juce::AudioParameterFloat>(id, name, first->getNormalisableRange(),
                                                                             first->convertFrom0to1(first->getDefaultValue())));
        }
    }
    juce::StringArray orders;
    for (int i = 0; i < dsp::circuits::pedal_order::kCount; ++i) {
        juce::StringArray slots;
        for (const int slot : dsp::circuits::pedal_order::fromIndex(i)) slots.add(juce::String(slot + 1));
        orders.add(slots.joinIntoString("-"));
    }
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ plugin_memory::kPedalOrderParam, 1 }, "Pedal Order", orders, 0));
    // Append only: BASS and MIDDLE of the pedals with a tone stack (Brit Drive), every slot.
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k)
        for (const auto& [id, name] : {std::pair{"pedal_bass", "Bass"}, std::pair{"pedal_middle", "Middle"}})
            params.push_back(std::make_unique<juce::AudioParameterFloat>(
                juce::ParameterID{plugin_memory::slotParamId(k, id), 1},
                (k == 0 ? juce::String("Pedal ") : "Pedal " + juce::String(k + 1) + " ") + name,
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    // Append only: Orange Phase factory version (issue #154), every slot: '74 without or '77
    // with the feedback resistor into the second stage.
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k)
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{plugin_memory::slotParamId(k, "pedal_phase_version"), 1},
            (k == 0 ? juce::String() : "Pedal " + juce::String(k + 1) + " ") + "Orange Phase Version",
            juce::StringArray{"'74", "'77"}, 0));
    // Append only: CHORUS / VIBRATO switch of the Photo Vibe (issue #156), every slot.
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k)
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{plugin_memory::slotParamId(k, "pedal_vibe_mode"), 1},
            (k == 0 ? juce::String() : "Pedal " + juce::String(k + 1) + " ") + "Photo Vibe Mode",
            juce::StringArray{"Chorus", "Vibrato"}, 0));
    // The pedal and amp plugins (issue #139) keep only their own controls, with the same
    // IDs, ranges and defaults as the full plugin.
    params.erase(std::remove_if(params.begin(), params.end(), [edition](const auto& p) {
        return !plugin_edition::hasParam(edition, p->getParameterID().toStdString());
    }), params.end());
    return { params.begin(), params.end() };
}

void VintampedAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const double validSampleRate = std::max(sampleRate, 1000.0);
    const size_t validBlockSize = static_cast<size_t>(std::max(samplesPerBlock, 64));

    lastRigPreset_ = -1;

    if (edition_ == plugin_edition::Edition::Pedals) {
        pedalRig_.setOversamplingEnabled(oversamplingParam_->load(std::memory_order_relaxed) > 0.5f);
        pedalRig_.prepare(validSampleRate, validBlockSize);
        lastOversamplingEnabled_ = pedalRig_.isOversamplingEnabled();
        setLatencySamples(pedalRig_.getLatencyInSamples());
        return;
    }

    for (size_t ch = 0; ch < kMaxChannels; ++ch) {
        rigManagers_[ch].setOutputLevelDb(outputLevelParam_->load(std::memory_order_relaxed));
        rigManagers_[ch].setLevelMatch(levelMatchParam_->load(std::memory_order_relaxed) > 0.5f);
        rigManagers_[ch].prepare(validSampleRate, validBlockSize);
    }

    monoInput_.assign(std::max<size_t>(validBlockSize, 4096), 0.0f);
    setLatencySamples(static_cast<int>(std::round(rigManagers_[0].getLatencyInSamples())));
}

void VintampedAudioProcessor::releaseResources() {
    pedalRig_.reset();
    // The pedal plugin never prepares the amp rigs; an unprepared rig must not be reset.
    if (edition_ == plugin_edition::Edition::Pedals) return;
    for (size_t ch = 0; ch < kMaxChannels; ++ch) {
        rigManagers_[ch].reset();
    }
}

bool VintampedAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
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
                      float gain, float bass, float middle, float treble,
                      float presence, float sagAmount, float master,
                      bool cabBypass, dsp::circuits::CabType cabType,
                      float reverbMix) noexcept {
    rig.setOversamplingEnabled(oversamplingEnabled);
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
}
} // namespace

template <typename Rig>
void VintampedAudioProcessor::applyPedalChain(Rig& rig) noexcept {
    using plugin_memory::pedalParamIndex;
    if (pedalOrderParam_ == nullptr) return; // the amp plugin has no pedals
    rig.setPedalOrder(static_cast<int>(std::round(pedalOrderParam_->load(std::memory_order_relaxed))));
    for (int k = 0; k < plugin_memory::kNumPedalSlots; ++k) {
        const auto& slot = pedalSlotParams_[static_cast<size_t>(k)];
        const int type = static_cast<int>(std::round(slot.type->load(std::memory_order_relaxed)));
        // Between a pedal change and the message thread loading its controls the DSP already
        // uses the controls the pedal is about to get (issues #67, #68).
        const bool pending = modelMemory_.pedalWithControls(k) != type;
        auto control = [&](int index) {
            return pending && !modelMemory_.pedalControlAutomated(index, k)
                ? modelMemory_.pedalTarget(type, index, k) : slot.controls[static_cast<size_t>(index)]->load(std::memory_order_relaxed);
        };
        rig.setPedalType(static_cast<dsp::circuits::PedalType>(std::clamp(type, 0, plugin_memory::kNumPedals)), k);
        rig.setPedalBypass(slot.bypass->load(std::memory_order_relaxed) > 0.5f, k);
        rig.setTargetPedalDrive(control(plugin_memory::kIdx<pedalParamIndex("pedal_drive")>), k);
        rig.setTargetPedalTone(control(plugin_memory::kIdx<pedalParamIndex("pedal_tone")>), k);
        rig.setTargetPedalLevel(control(plugin_memory::kIdx<pedalParamIndex("pedal_level")>), k);
        rig.setTargetPedalBass(control(plugin_memory::kIdx<pedalParamIndex("pedal_bass")>), k);
        rig.setTargetPedalMiddle(control(plugin_memory::kIdx<pedalParamIndex("pedal_middle")>), k);
        rig.setGreenOD9CleanMod(control(plugin_memory::kIdx<pedalParamIndex("pedal_ts9_mod")>) > 0.5f, k);
        rig.setBritBluesODFirstVersion(control(plugin_memory::kIdx<pedalParamIndex("pedal_bb_version")>) > 0.5f, k);
        rig.setRoundFuzzSilicon(control(plugin_memory::kIdx<pedalParamIndex("pedal_fuzz_version")>) > 0.5f, k);
        rig.setSustainFuzzVersion73(control(plugin_memory::kIdx<pedalParamIndex("pedal_sustain_version")>) > 0.5f, k);
        rig.setOrangePhaseVersion77(control(plugin_memory::kIdx<pedalParamIndex("pedal_phase_version")>) > 0.5f, k);
        rig.setPhotoVibeVibrato(control(plugin_memory::kIdx<pedalParamIndex("pedal_vibe_mode")>) > 0.5f, k);
    }
}

void VintampedAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midiMessages*/) {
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

    if (edition_ == plugin_edition::Edition::Pedals) {
        processPedalsEdition(buffer);
        return;
    }

    // Read cached atomic parameters (zero locks, zero heap allocations)
    const int rigPresetIdx = static_cast<int>(std::round(rigPresetParam_->load(std::memory_order_relaxed)));
    // Between an amp change and the message thread loading that model's
    // controls (host automation, offline render), the DSP already runs the new model
    // with the controls it is about to get: its remembered settings, else factory
    // (issues #67, #68). The parameters themselves are set on the message thread.
    using plugin_memory::ampParamIndex;
    const bool ampPending = modelMemory_.ampWithControls() != rigPresetIdx;
    auto amp = [&](std::atomic<float>* param, int index) {
        return ampPending && !modelMemory_.ampControlAutomated(index)
            ? modelMemory_.ampTarget(rigPresetIdx, index) : param->load(std::memory_order_relaxed);
    };
    const int britLeadModel = static_cast<int>(std::round(amp(britLeadModelParam_, plugin_memory::kIdx<ampParamIndex("jcm800_model")>)));
    const int cabTypeIdx = static_cast<int>(std::round(amp(cabTypeParam_, plugin_memory::kIdx<ampParamIndex("cab_type")>)));

    const float gain = amp(gainParam_, plugin_memory::kIdx<ampParamIndex("gain")>);
    const float bass = amp(bassParam_, plugin_memory::kIdx<ampParamIndex("bass")>);
    const float middle = amp(middleParam_, plugin_memory::kIdx<ampParamIndex("middle")>);
    const float treble = amp(trebleParam_, plugin_memory::kIdx<ampParamIndex("treble")>);
    const float presence = amp(presenceParam_, plugin_memory::kIdx<ampParamIndex("presence")>);
    const float sagAmount = amp(sagAmountParam_, plugin_memory::kIdx<ampParamIndex("sag_amount")>);
    const float master = amp(masterParam_, plugin_memory::kIdx<ampParamIndex("master")>);
    const bool cabBypass = (cabBypassParam_->load(std::memory_order_relaxed) > 0.5f);
    const bool oversamplingEnabled = (oversamplingParam_->load(std::memory_order_relaxed) > 0.5f);
    const float reverbMix = amp(reverbMixParam_, plugin_memory::kIdx<ampParamIndex("reverb_mix")>);

    // Dynamic Host Latency Compensation Update on Oversampling Toggle
    if (oversamplingEnabled != lastOversamplingEnabled_) {
        setLatencySamples(oversamplingEnabled
            ? static_cast<int>(std::round(dsp::wdf::Oversampler4x::getLatencyInSamples(
                  dsp::wdf::Oversampler4x::factorForRate(getSampleRate()))))
            : 0);
        lastOversamplingEnabled_ = oversamplingEnabled;
    }

    const auto rigPreset = plugin_amp::ampFromIndex(rigPresetIdx);
    const auto powerampType = plugin_amp::powerampFor(rigPreset, britLeadModel);
    const auto cabType = static_cast<dsp::circuits::CabType>(std::clamp(cabTypeIdx, 0, static_cast<int>(dsp::circuits::CabType::SolidState1x10)));

    // The controls of a newly selected amp are loaded on the message thread
    // (ModelMemory); the audio thread only switches the circuit.
    if (rigPresetIdx != lastRigPreset_) {
        for (auto& rig : rigManagers_) rig.setRigPreset(rigPreset);
        lastRigPreset_ = rigPresetIdx;
    }
    // The amp's own model switch (JCM800 2204/2203) picks its original output stage.
    for (auto& rig : rigManagers_) {
        if (rig.getPowerampType() != powerampType) rig.setPowerampType(powerampType);
    }

    for (auto& rig : rigManagers_) {
        // POWER on, STANDBY at PLAY, GROUND at the AC switch side: the plugin has no switches
        // for them, and the values of the three registered parameters are ignored.
        rig.setTweedPowerSwitches(true, true, 0);
        rig.setOutputLevelDb(outputLevelParam_->load(std::memory_order_relaxed));
        rig.setCabMic(static_cast<int>(std::round(cabMicParam_->load(std::memory_order_relaxed))));
        rig.setLevelMatch(levelMatchParam_->load(std::memory_order_relaxed) > 0.5f);
        rig.setTremolo(amp(tremoloSpeedParam_, plugin_memory::kIdx<ampParamIndex("tremolo_speed")>),amp(tremoloIntensityParam_, plugin_memory::kIdx<ampParamIndex("tremolo_intensity")>),amp(tremoloEnabledParam_, plugin_memory::kIdx<ampParamIndex("tremolo_enabled")>)>.5f);
        rig.setTargetNormalVolume(amp(normalVolumeParam_, plugin_memory::kIdx<ampParamIndex("volume_normal")>));
        rig.setInputChannel(static_cast<int>(std::round(amp(inputChannelParam_, plugin_memory::kIdx<ampParamIndex("amp_input")>))));
        rig.setBritLeadLowInput(amp(britLeadInputParam_, plugin_memory::kIdx<ampParamIndex("brit_lead_input")>) > .5f);
        rig.setNormalTreble(amp(normalTrebleParam_, plugin_memory::kIdx<ampParamIndex("treble_normal")>));
        rig.setNormalBass(amp(normalBassParam_, plugin_memory::kIdx<ampParamIndex("bass_normal")>));
        rig.setReverbFootswitch(amp(reverbPedalParam_, plugin_memory::kIdx<ampParamIndex("reverb_footswitch")>)>.5f);
        rig.setClassA30Channels(static_cast<int>(std::round(amp(classA30InputParam_, plugin_memory::kIdx<ampParamIndex("classa30_input")>))),
                                amp(classA30NormalVolumeParam_, plugin_memory::kIdx<ampParamIndex("classa30_normal_volume")>),
                                amp(classA30VibTremVolumeParam_, plugin_memory::kIdx<ampParamIndex("classa30_vibtrem_volume")>),
                                static_cast<int>(std::round(amp(classA30VibTremSpeedParam_, plugin_memory::kIdx<ampParamIndex("classa30_vibtrem_speed")>))),
                                amp(classA30VibTremModeParam_, plugin_memory::kIdx<ampParamIndex("classa30_vibtrem_mode")>)>.5f);
        rig.setBrilliance(amp(brillianceParam_, plugin_memory::kIdx<ampParamIndex("brilliance")>)>.5f);
        rig.setBritEL34Fifty(std::lround(amp(britEL34ModelParam_, plugin_memory::kIdx<ampParamIndex("brit_el34_model")>)) == plugin_amp::kBritEL341987);
        rig.setNormalMiddle(amp(normalMiddleParam_, plugin_memory::kIdx<ampParamIndex("middle_normal")>));
        rig.setBrightSwitches(amp(brightParam_, plugin_memory::kIdx<ampParamIndex("bright")>) > .5f,
                              amp(normalBrightParam_, plugin_memory::kIdx<ampParamIndex("bright_normal")>) > .5f);
    }
    auto& mainRig = rigManagers_[0];
    applyParamsToRig(mainRig, oversamplingEnabled,
                     gain, bass, middle, treble, presence, sagAmount,
                     master, cabBypass, cabType,
                     reverbMix);
    applyPedalChain(mainRig);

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

void VintampedAudioProcessor::processPedalsEdition(juce::AudioBuffer<float>& buffer) {
    // Same controls and memory handling as the pedals of the full plugin.
    const int numSamples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const bool oversamplingEnabled = oversamplingParam_->load(std::memory_order_relaxed) > 0.5f;
    pedalRig_.setOversamplingEnabled(oversamplingEnabled);
    if (oversamplingEnabled != lastOversamplingEnabled_) {
        setLatencySamples(pedalRig_.getLatencyInSamples());
        lastOversamplingEnabled_ = oversamplingEnabled;
    }
    applyPedalChain(pedalRig_);

    // One guitar signal, as in the full plugin: the left channel, or L + R when they differ.
    float* outL = buffer.getWritePointer(0);
    const size_t n = static_cast<size_t>(numSamples);
    if (numIn >= 2 && numOut >= 2) {
        const float* inR = buffer.getReadPointer(1);
        bool same = true;
        for (size_t i = 0; i < n && same; ++i) same = (outL[i] == inR[i]);
        if (!same) for (size_t i = 0; i < n; ++i) outL[i] += inR[i];
    }
    pedalRig_.processBlock(outL, n);
    for (int ch = 1; ch < numOut; ++ch) {
        if (ch < 2) buffer.copyFrom(ch, 0, buffer, 0, 0, numSamples);
        else buffer.clear(ch, 0, numSamples);
    }
}

void VintampedAudioProcessor::applySmartPresetDefaults(dsp::circuits::RigPreset preset) {
    if (preset == dsp::circuits::RigPreset::Custom) return;
    // Amp controls only: the pedal is never touched by an amp (issue #67), and the
    // JCM800 model switch is the amp itself, not a sweet-spot default.
    for (const char* id : plugin_memory::kAmpParams) {
        if (std::string_view(id) == "jcm800_model" || std::string_view(id) == "brit_el34_model") continue;
        if (auto* param = apvts_.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(plugin_memory::ampFactoryValue(preset, id)));
        }
    }
}

juce::AudioProcessorEditor* VintampedAudioProcessor::createEditor() {
    return new VintampedAudioProcessorEditor(*this);
}

void VintampedAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml != nullptr) {
        copyXmlToBinary(*xml, destData);
    }
}

void VintampedAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts_.state.getType())) {
        auto state=juce::ValueTree::fromXml(*xmlState);
        // Loading an older project into an already switched-off instance must
        // restore the playable defaults too, not retain that instance's values.
        for (const auto& entry : {std::pair{"bassman_power",1.f},
                                 std::pair{"bassman_standby_play",1.f},
                                 std::pair{"bassman_ground",0.f},
                                 std::pair{"pedal_fuzz_version",0.f}, // before #115: germanium only
                                 std::pair{"pedal_sustain_version",0.f}, // before #110
                                 std::pair{"pedal_bass",.5f}, // before the Brit Drive
                                 std::pair{"pedal_middle",.5f},
                                 std::pair{"pedal_phase_version",0.f}, // before #154
                                 std::pair{"pedal_vibe_mode",0.f}}) { // before #156
            if (!plugin_edition::hasParam(edition_, entry.first)) continue;
            if (!state.getChildWithProperty("id",entry.first).isValid()) {
                juce::ValueTree parameter("PARAM");
                parameter.setProperty("id",entry.first,nullptr);
                parameter.setProperty("value",entry.second,nullptr);
                state.appendChild(parameter,nullptr);
            }
        }
        // Projects saved with one pedal (before #162): slots 2 to 4 empty, order 1-2-3-4.
        for (auto* parameter : getParameters()) {
            const auto* p = dynamic_cast<juce::RangedAudioParameter*>(parameter);
            if (p == nullptr) continue;
            const auto id = p->getParameterID();
            const bool chain = id == plugin_memory::kPedalOrderParam || (id.startsWith("pedal") && !id.startsWith("pedal_"));
            if (!chain || state.getChildWithProperty("id", id).isValid()) continue;
            juce::ValueTree added("PARAM");
            added.setProperty("id", id, nullptr);
            added.setProperty("value", p->convertFrom0to1(p->getDefaultValue()), nullptr);
            state.appendChild(added, nullptr);
        }
        if (edition_ == plugin_edition::Edition::Full) migrateLegacyAmpSelection(state);
        // The loaded values belong to the loaded amp and pedal; no memory is stored
        // or loaded while the parameters follow the new state. Projects saved before
        // issue #68 have no MODEL_MEMORY: the other models then start at factory.
        restoringState_.store(true);
        cancelPendingUpdate();
        modelMemory_.adoptLoadedSelection(state);
        apvts_.replaceState(state);
        modelMemory_.loadedStateApplied();
        restoringState_.store(false);
    }
}

void VintampedAudioProcessor::migrateLegacyAmpSelection(juce::ValueTree& state) {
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
        // Index 5 was "Custom" only in states from before #39 (they still carry
        // preamp_type/poweramp_type); since #108 index 5 is the Tweed '58 1x8.
        const bool wasCustom = legacy && rigIndex >= kLegacyCustom;
        if (wasCustom) rigIndex = static_cast<int>(std::round(valueOf("preamp_type", 0.0f)));
        rigIndex = static_cast<int>(plugin_amp::ampFromIndex(rigIndex));
        rig.setProperty("value", rigIndex, nullptr);

        if (legacy && !param("jcm800_model").isValid()) {
            const bool is2203 = wasCustom &&
                rigIndex == static_cast<int>(dsp::circuits::RigPreset::BritLeadHighGain) &&
                static_cast<int>(std::round(valueOf("poweramp_type", -1.0f))) == kLegacyEL34_100W;
            juce::ValueTree model("PARAM");
            model.setProperty("id", "jcm800_model", nullptr);
            model.setProperty("value", is2203 ? plugin_amp::kBritLead2203 : plugin_amp::kBritLead2204, nullptr);
            state.appendChild(model, nullptr);
        }
    }
    for (const char* id : {"preamp_type", "poweramp_type"}) {
        if (auto old = param(id); old.isValid()) state.removeChild(old, nullptr);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new VintampedAudioProcessor();
}

