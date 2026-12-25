#include <thread>
#include "ReleaseInfo.h"
#include "BuildInfo.h"
#include "dsp/circuits/RigEnums.h"
#include "dsp/circuits/RigManager.h"
#include "plugin/PluginProcessor.h"
#include "plugin/AmpModels.h"
#include "plugin/PluginEditor.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <cassert>
#include <thread>

namespace {

int g_failedTests = 0;
int g_passedTests = 0;

void reportResult(const std::string& testName, bool passed, const std::string& message = "") {
    if (passed) {
        ++g_passedTests;
        std::cout << "  [PASS] " << testName;
        if (!message.empty()) {
            std::cout << " (" << message << ")";
        }
        std::cout << "\n";
    } else {
        ++g_failedTests;
        std::cout << "  [FAIL] " << testName << " - ERROR: " << message << "\n";
    }
}

// =============================================================================
// Test 1: Smart Preset Default Parameter Values
// =============================================================================

// Session restoration must survive actual audio processing, not just XML reload.
void testRestoredControlsSurviveAudio() {
    const char* ids[] = {"gain", "bass", "treble", "master", "reverb_mix", "output_db"};
    const float values[] = {0.23f, 0.37f, 0.61f, 0.42f, 0.17f, -9.0f};
    juce::AudioBuffer<float> buffer(2,128);
    juce::MidiBuffer midi;
    auto prepare=[](auto& p){ p.setPlayConfigDetails(1,2,48000,128); p.prepareToPlay(48000,128); };
    auto step=[&](auto& p){ buffer.clear(); midi.clear(); p.processBlock(buffer,midi); };
    auto set=[](auto& p,const char* id,float v){auto* x=p.getAPVTS().getParameter(id);x->setValueNotifyingHost(x->convertTo0to1(v));};
    auto matches=[&](auto& p){for(int i=0;i<6;++i)if(std::abs(p.getAPVTS().getRawParameterValue(ids[i])->load()-values[i])>1e-5f)return false;return true;};
    for(int rig=0;rig<plugin_amp::kNumAmps;++rig){
        auto source=std::make_unique<VintampedAudioProcessor>();prepare(*source);
        set(*source,"rig_preset",float(rig));step(*source);step(*source);
        for(int i=0;i<6;++i) { set(*source,ids[i],values[i]); }
        step(*source);
        juce::MemoryBlock saved;source->getStateInformation(saved);
        for(bool restoreBeforePrepare : {true,false}){
            auto restored=std::make_unique<VintampedAudioProcessor>();
            if(restoreBeforePrepare)restored->setStateInformation(saved.getData(),int(saved.getSize()));
            prepare(*restored);
            if(!restoreBeforePrepare)restored->setStateInformation(saved.getData(),int(saved.getSize()));
            step(*restored);step(*restored);
            reportResult("Saved controls survive audio rig "+std::to_string(rig)+(restoreBeforePrepare?" load-first":" prepare-first"),matches(*restored));
            restored->releaseResources();prepare(*restored);step(*restored);step(*restored);
            reportResult("Controls survive audio restart rig "+std::to_string(rig),matches(*restored));
            const int next=(rig+1)%6;set(*restored,"rig_preset",float(next));step(*restored);step(*restored);
            const auto cfg=dsp::circuits::getPresetConfig(static_cast<dsp::circuits::RigPreset>(next));
            reportResult("Explicit factory selection still loads defaults rig "+std::to_string(next),
                std::abs(restored->getAPVTS().getRawParameterValue("gain")->load()-cfg.gain)<1e-5f &&
                std::abs(restored->getAPVTS().getRawParameterValue("master")->load()-cfg.powerampMaster)<1e-5f);
            restored->releaseResources();
        }
        source->releaseResources();
    }
}

void testSmartPresetDefaults() {
    std::cout << "\n--- Test 1: Smart Default Preset Values ---\n";

    auto processor = std::make_unique<VintampedAudioProcessor>();
    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::BritKT66_62);

    auto* gainParam = processor->getAPVTS().getRawParameterValue("gain");
    auto* trebleParam = processor->getAPVTS().getRawParameterValue("treble");
    auto* masterParam = processor->getAPVTS().getRawParameterValue("master");
    auto* pedalParam = processor->getAPVTS().getRawParameterValue("pedal_type");
    auto* cabParam = processor->getAPVTS().getRawParameterValue("cab_type");

    if (gainParam == nullptr || trebleParam == nullptr || masterParam == nullptr || pedalParam == nullptr || cabParam == nullptr) {
        reportResult("Parameter Pointer Integrity", false, "One or more parameter pointers was null");
        return;
    }

    auto getChoiceIndex = [&processor](const char* id) -> int {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(processor->getAPVTS().getParameter(id))) {
            return choice->getIndex();
        }
        return -1;
    };

    const auto cfgBB = dsp::circuits::getPresetConfig(dsp::circuits::RigPreset::BritKT66_62);
    const bool bbPassed = (std::abs(gainParam->load() - cfgBB.gain) < 0.05f) &&
                          (std::abs(masterParam->load() - cfgBB.powerampMaster) < 0.05f) &&
                          (getChoiceIndex("cab_type") == static_cast<int>(cfgBB.cab));

    reportResult("Bluesbreaker '62 Smart Sweet-Spot Defaults", bbPassed,
                 "Gain=" + std::to_string(cfgBB.gain) + ", Master=" + std::to_string(cfgBB.powerampMaster));

    // 2. Check JCM800 High Gain Defaults
    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::BritLeadHighGain);
    const auto cfgBritLead = dsp::circuits::getPresetConfig(dsp::circuits::RigPreset::BritLeadHighGain);
    const bool britLeadPassed = (std::abs(gainParam->load() - cfgBritLead.gain) < 0.05f) &&
                           (std::abs(masterParam->load() - cfgBritLead.powerampMaster) < 0.05f) &&
                           (getChoiceIndex("cab_type") == static_cast<int>(cfgBritLead.cab));

    reportResult("JCM800 High Gain Smart Sweet-Spot Defaults", britLeadPassed,
                 "Gain=" + std::to_string(cfgBritLead.gain) + ", Master=" + std::to_string(cfgBritLead.powerampMaster));

    // 3. Check Blackface '65 Defaults
    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::Blackface65);
    const auto cfgBF = dsp::circuits::getPresetConfig(dsp::circuits::RigPreset::Blackface65);
    const bool bfPassed = (std::abs(gainParam->load() - cfgBF.gain) < 0.05f) &&
                          (std::abs(masterParam->load() - cfgBF.powerampMaster) < 0.05f) &&
                          (getChoiceIndex("cab_type") == static_cast<int>(cfgBF.cab));

    reportResult("Blackface '65 Smart Sweet-Spot Defaults", bfPassed,
                 "Gain=" + std::to_string(cfgBF.gain) + ", Master=" + std::to_string(cfgBF.powerampMaster));
}

// =============================================================================
// Test 2: Amp selection without free combinations, JCM800 model switch (issue #39)
// =============================================================================
float renderPeak(VintampedAudioProcessor& processor, int blocks = 40) {
    processor.setPlayConfigDetails(1, 2, 48000.0, 256);
    processor.prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < 256; ++i) {
            buffer.setSample(0, i, 0.2f * float(std::sin(2.0 * 3.14159265358979 * 220.0 * (b * 256 + i) / 48000.0)));
            buffer.setSample(1, i, 0.0f);
        }
        processor.processBlock(buffer, midi);
        if (b >= blocks / 2) peak = std::max(peak, buffer.getMagnitude(0, 0, 256));
    }
    processor.releaseResources();
    return peak;
}

std::vector<float> renderBritEL34(int model) {
    auto processor = std::make_unique<VintampedAudioProcessor>();
    auto set = [&](const char* id, float v) { auto* x = processor->getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    set("rig_preset", float(dsp::circuits::RigPreset::BritEL34_69));
    set("brit_el34_model", float(model));
    set("gain", 0.8f);
    processor->setPlayConfigDetails(1, 2, 48000.0, 256);
    processor->prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (int b = 0; b < 40; ++b) {
        for (int i = 0; i < 256; ++i) {
            buffer.setSample(0, i, 0.5f * float(std::sin(2.0 * 3.14159265358979 * 110.0 * (b * 256 + i) / 48000.0)));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
        if (b >= 20) out.insert(out.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + 256);
    }
    processor->releaseResources();
    return out;
}

std::vector<float> renderBritLead(int model, int input = 0) {
    auto processor = std::make_unique<VintampedAudioProcessor>();
    auto set = [&](const char* id, float v) { auto* x = processor->getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    set("rig_preset", float(dsp::circuits::RigPreset::BritLeadHighGain));
    set("jcm800_model", float(model));
    set("brit_lead_input", float(input));
    set("master", 0.9f);
    processor->setPlayConfigDetails(1, 2, 48000.0, 256);
    processor->prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (int b = 0; b < 40; ++b) {
        for (int i = 0; i < 256; ++i) {
            buffer.setSample(0, i, 0.5f * float(std::sin(2.0 * 3.14159265358979 * 110.0 * (b * 256 + i) / 48000.0)));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
        if (b >= 20) out.insert(out.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + 256);
    }
    processor->releaseResources();
    return out;
}

void testAmpSelectionWithoutCustom() {
    std::cout << "\n--- Test 2: Amp Selection & JCM800 Model Switch ---\n";

    auto processor = std::make_unique<VintampedAudioProcessor>();
    auto& apvts = processor->getAPVTS();
    auto* rig = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter("rig_preset"));
    reportResult("Rig selector lists the 13 original amps, no Custom",
                 rig != nullptr && rig->choices.size() == plugin_amp::kNumAmps && plugin_amp::kNumAmps == 13 &&
                 !rig->choices.contains("Custom"));
    reportResult("No separate preamp / power amp selectors",
                 apvts.getParameter("preamp_type") == nullptr && apvts.getParameter("poweramp_type") == nullptr);
    auto* outputDb = dynamic_cast<juce::AudioParameterFloat*>(apvts.getParameter("output_db"));
    reportResult("OUTPUT reaches +24 dB, default -15 dB",
                 outputDb != nullptr && outputDb->range.start == -36.0f && outputDb->range.end == 24.0f &&
                 std::abs(outputDb->get() + 15.0f) < 1e-4f);
    auto* levelMatch = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter("level_match"));
    reportResult("LEVEL MATCH exists and is on by default", levelMatch != nullptr && levelMatch->get());
    auto* model = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter("jcm800_model"));
    reportResult("JCM800 model switch defaults to the 2204 reference",
                 model != nullptr && model->choices.size() == 2 && model->getIndex() == plugin_amp::kBritLead2204);

    reportResult("JCM800 model switch maps to the original output stages",
                 plugin_amp::powerampFor(dsp::circuits::RigPreset::BritLeadHighGain, plugin_amp::kBritLead2204) == dsp::circuits::PowerampType::EL34_50W &&
                 plugin_amp::powerampFor(dsp::circuits::RigPreset::BritLeadHighGain, plugin_amp::kBritLead2203) == dsp::circuits::PowerampType::EL34_100W &&
                 plugin_amp::powerampFor(dsp::circuits::RigPreset::ClassA30Chime, plugin_amp::kBritLead2203) == dsp::circuits::PowerampType::EL84_30W_ClassA);

    // The switch must reach the audio path (the old poweramp dropdown did not in a factory rig).
    const auto a = renderBritLead(plugin_amp::kBritLead2204);
    const auto b = renderBritLead(plugin_amp::kBritLead2203);
    const auto again = renderBritLead(plugin_amp::kBritLead2204);
    double diff = 0.0, ref = 0.0, repeat = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff += double(a[i] - b[i]) * double(a[i] - b[i]);
        ref += double(a[i]) * double(a[i]);
        repeat = std::max(repeat, double(std::abs(a[i] - again[i])));
    }
    const double relDb = 10.0 * std::log10(std::max(diff, 1e-30) / std::max(ref, 1e-30));
    reportResult("JCM800 2204 and 2203 sound different", ref > 0.0 && relDb > -40.0 && repeat == 0.0,
                 "difference " + std::to_string(relDb) + " dB re 2204");

    // Brit EL34: own model switch 1959 / 1987, default 1959, reaches the audio path.
    auto* britEL34Model = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter("brit_el34_model"));
    reportResult("BritEL34 model switch defaults to the 1959",
                 britEL34Model != nullptr && britEL34Model->choices.size() == 2 && britEL34Model->getIndex() == plugin_amp::kBritEL341959);
    reportResult("BritEL34 has one output stage type for both models",
                 plugin_amp::powerampFor(dsp::circuits::RigPreset::BritEL34_69, plugin_amp::kBritLead2204) == dsp::circuits::PowerampType::EL34_Brit69 &&
                 plugin_amp::preampFor(dsp::circuits::RigPreset::BritEL34_69) == dsp::circuits::PreampType::BritEL34);
    {
        const auto p59 = renderBritEL34(plugin_amp::kBritEL341959);
        const auto p87 = renderBritEL34(plugin_amp::kBritEL341987);
        const auto p59b = renderBritEL34(plugin_amp::kBritEL341959);
        double d = 0.0, r = 0.0, rep = 0.0;
        for (size_t i = 0; i < p59.size(); ++i) {
            d += double(p59[i] - p87[i]) * double(p59[i] - p87[i]);
            r += double(p59[i]) * double(p59[i]);
            rep = std::max(rep, double(std::abs(p59[i] - p59b[i])));
        }
        const double db = 10.0 * std::log10(std::max(d, 1e-30) / std::max(r, 1e-30));
        bool finite = true;
        for (float x : p59) finite = finite && std::isfinite(x);
        reportResult("BritEL34 1959 and 1987 sound different", r > 0.0 && finite && db > -40.0 && rep == 0.0,
                     "difference " + std::to_string(db) + " dB re 1959");
    }

    // A factory selection keeps the model switch (it is part of the amp, not a knob default).
    auto set = [&](const char* id, float v) { auto* x = apvts.getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    set("jcm800_model", 1.0f);
    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::BritLeadHighGain);
    reportResult("Factory defaults keep the JCM800 model", apvts.getRawParameterValue("jcm800_model")->load() == 1.0f);
    set("rig_preset", float(dsp::circuits::RigPreset::ClassA30Chime));
    reportResult("Other amps process audio with the switch set", renderPeak(*processor) > 1.0e-5f);
}

// Issue #94: the Brit Lead's original High / Low input jacks on its own panel.
void testBritLeadInputJack() {
    std::cout << "\n--- Brit Lead input jacks High / Low (issue #94) ---\n";
    using dsp::circuits::RigPreset;
    auto p = std::make_unique<VintampedAudioProcessor>();
    auto& apvts = p->getAPVTS();
    auto* jack = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter("brit_lead_input"));
    reportResult("Brit Lead input parameter: High / Low, High by default",
                 jack != nullptr && jack->choices == juce::StringArray{"High", "Low"} && jack->getIndex() == 0);

    // Low bypasses the first stage: same amp, clearly less drive and level.
    double high = 0.0, low = 0.0;
    for (float v : renderBritLead(plugin_amp::kBritLead2204, 0)) high = std::max(high, double(std::abs(v)));
    for (float v : renderBritLead(plugin_amp::kBritLead2204, 1)) low = std::max(low, double(std::abs(v)));
    reportResult("Low jack reaches the audio path and is quieter than High", high > 0.0 && low > 0.0 && low < 0.9 * high,
                 "peak High " + std::to_string(high) + ", Low " + std::to_string(low));

    // The jack belongs to the amp: other amps start at High, the Brit Lead keeps Low.
    auto set = [&](const char* id, float v) { auto* x = apvts.getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    auto value = [&](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    set("rig_preset", float(int(RigPreset::BritLeadHighGain)));
    set("brit_lead_input", 1.0f);
    set("rig_preset", float(int(RigPreset::Tweed59)));
    const bool otherAmpHigh = value("brit_lead_input") == 0.0f;
    set("rig_preset", float(int(RigPreset::BritLeadHighGain)));
    reportResult("Brit Lead remembers its Low jack, other amps start at High", otherAmpHigh && value("brit_lead_input") == 1.0f);

    // The INPUT box is on the Brit Lead panel only.
    auto shown = [&](VintampedAudioProcessorEditor& e) {
        for (auto* c : e.getChildren())
            if (auto* b = dynamic_cast<juce::ComboBox*>(c)) if (b->getName() == "Brit Lead Input") return b->isVisible() && b->getText() == "Low";
        return false;
    };
    auto e = std::make_unique<VintampedAudioProcessorEditor>(*p);
    e->updateContextualUI();
    const bool onBritLead = shown(*e);
    set("rig_preset", float(int(RigPreset::Blackface65)));
    e->updateContextualUI();
    reportResult("INPUT High/Low shown on the Brit Lead panel only", onBritLead && !shown(*e));
}

// The Tweed '59 4x10 has no POWER, STANDBY and GROUND switches in the plugin. Projects saved
// with POWER off or on STANDBY must play exactly like any other.
void testTweedAlwaysRuns() {
    std::cout << "\n--- Tweed '59 4x10 always on and on PLAY ---\n";
    using dsp::circuits::RigPreset;
    auto set = [](VintampedAudioProcessor& p, const char* id, float v) {
        auto* x = p.getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    auto render = [](VintampedAudioProcessor& p) {
        p.setPlayConfigDetails(1, 2, 48000, 128);
        p.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> buffer(2, 128);
        juce::MidiBuffer midi;
        std::vector<float> out;
        for (int block = 0; block < 190; ++block) { // about 0.5 s
            for (int i = 0; i < 128; ++i) {
                const float x = 0.2f * std::sin(float(block * 128 + i) * 0.0288f);
                buffer.setSample(0, i, x); buffer.setSample(1, i, 0.0f);
            }
            p.processBlock(buffer, midi);
            for (int i = 0; i < 128; ++i) out.push_back(buffer.getSample(0, i));
        }
        p.releaseResources();
        return out;
    };
    auto saved = [&](bool off) {
        auto p = std::make_unique<VintampedAudioProcessor>();
        set(*p, "rig_preset", float(int(RigPreset::Tweed59)));
        if (off) { set(*p, "bassman_power", 0.0f); set(*p, "bassman_standby_play", 0.0f); set(*p, "bassman_ground", 1.0f); }
        juce::MemoryBlock state; p->getStateInformation(state);
        return state;
    };
    auto load = [](const juce::MemoryBlock& state) {
        auto p = std::make_unique<VintampedAudioProcessor>();
        p->setStateInformation(state.getData(), int(state.getSize()));
        return p;
    };
    const auto on = load(saved(false)), off = load(saved(true));
    reportResult("Project saved with POWER off / STANDBY loads",
                 off->getAPVTS().getRawParameterValue("rig_preset")->load() == float(int(RigPreset::Tweed59)) &&
                 off->getAPVTS().getRawParameterValue("bassman_power")->load() == 0.0f);
    const auto a = render(*on), b = render(*off);
    float tail = 0.0f;
    for (size_t i = a.size() / 2; i < a.size(); ++i) tail = std::max(tail, std::abs(b[i]));
    reportResult("It sounds exactly like a project saved with the amp on", tail > 1.0e-3f && a == b,
                 "peak " + std::to_string(tail));

    auto e = std::make_unique<VintampedAudioProcessorEditor>(*off);
    e->updateContextualUI();
    bool found = false;
    for (auto* c : e->getChildren()) {
        if (auto* b2 = dynamic_cast<juce::Button*>(c)) found |= b2->getButtonText().startsWith("POWER") || b2->getButtonText().startsWith("STANDBY");
        if (auto* l = dynamic_cast<juce::Label*>(c)) found |= l->getText() == "GROUND";
    }
    reportResult("No POWER, STANDBY or GROUND control on the panel", !found);
}

// Issue #75: the visible model names are neutral (no trademarks). Hosts store choice
// parameters by ID and index, so a project saved with the old labels must load the
// same amp, pedal, cab and tank.
void testNeutralNamesKeepSavedState() {
    std::cout << "\n--- Test 2c: Neutral Model Names Keep Saved Projects ---\n";
    juce::XmlElement xml("Parameters");
    auto add = [&xml](const char* id, float v) { auto* e = xml.createNewChildElement("PARAM"); e->setAttribute("id", id); e->setAttribute("value", v); };
    add("rig_preset", 3.f);   // was "63 AC30"
    add("pedal_type", 2.f);   // was "TS9"
    add("cab_type", 4.f);     // was "Vintage30 4x12"
    add("reverb_type", 1.f);  // was "Accutronics 9AB3C1B (3-Spring)"
    add("jcm800_model", 1.f); // "2203 100W"
    juce::MemoryBlock saved;
    juce::AudioProcessor::copyXmlToBinary(xml, saved);
    auto processor = std::make_unique<VintampedAudioProcessor>();
    processor->setStateInformation(saved.getData(), int(saved.getSize()));
    auto& apvts = processor->getAPVTS();
    auto choice = [&apvts](const char* id) { return dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(id)); };
    const bool sameIndex = choice("rig_preset")->getIndex() == 3 && choice("pedal_type")->getIndex() == 2 &&
                           choice("cab_type")->getIndex() == 4 && choice("reverb_type")->getIndex() == 1 &&
                           choice("jcm800_model")->getIndex() == 1;
    const bool newNames = choice("rig_preset")->getCurrentChoiceName() == "Class-A 30 Treble '63" &&
                          choice("pedal_type")->getCurrentChoiceName() == "Green OD 9" &&
                          choice("cab_type")->getCurrentChoiceName() == "Brit 60W 4x12" &&
                          choice("reverb_type")->getCurrentChoiceName().startsWith("3-Spring Long Tank");
    reportResult("Old project loads the same amp/pedal/cab/tank under the new names", sameIndex && newNames,
                 choice("rig_preset")->getCurrentChoiceName().toStdString() + " | " +
                 choice("pedal_type")->getCurrentChoiceName().toStdString() + " | " +
                 choice("cab_type")->getCurrentChoiceName().toStdString());

    const juce::StringArray marks{"Fender", "Marshall", "Vox", "VOX", "Bassman", "Deluxe", "JCM", "JTM", "AC30", // trademark-check: allow
                                  "Bluesbreaker", "TS9", "Screamer", "SD1", "SD-1", "Fuzz Face", "FuzzFace", // trademark-check: allow
                                  "Rangemaster", "Greenback", "Vintage30", "Celestion", "Jensen", "Accutronics", "AKG", // trademark-check: allow
                                  "MXR", "Distortion+", "ProCo", "RAT", "Klon", "Centaur", "Boss", "DS-1", "DS1", "Tone Bender", "Sola", "Muff", "Electro-Harmonix"}; // trademark-check: allow
    juce::String visible;
    for (auto* p : processor->getParameters()) {
        visible << p->getName(256) << "\n";
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*>(p)) visible << c->choices.joinIntoString("\n") << "\n";
    }
    juce::String found;
    for (const auto& m : marks) if (visible.contains(m)) found << m << " ";
    reportResult("Parameter names and choices carry no trademark model names", found.isEmpty(), found.toStdString());
}

// Issue #141: AMP and PEDAL menus are grouped by family / pedal type. The menu order is
// display only: the parameter index (stored by hosts, projects and the model memory)
// still selects the same model, and every menu entry writes its own index.
void testGroupedMenusKeepIndices() {
    std::cout << "\n--- Test 2e: Grouped AMP / PEDAL Menus Keep Parameter Indices ---\n";
    auto p = std::make_unique<VintampedAudioProcessor>();
    auto& apvts = p->getAPVTS();
    auto e = std::make_unique<VintampedAudioProcessorEditor>(*p);
    auto choice = [&apvts](const char* id) { return dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(id)); };
    auto findBox = [&](const juce::String& firstItem) -> juce::ComboBox* {
        for (auto* c : e->getChildren())
            if (auto* b = dynamic_cast<juce::ComboBox*>(c)) if (b->getNumItems() > 0 && b->getItemText(0) == firstItem) return b;
        return nullptr;
    };
    auto* ampBox = findBox("Tweed '58 1x8");
    auto* pedalBox = findBox("None");
    reportResult("AMP and PEDAL menus start with Tweed '58 1x8 / None", ampBox != nullptr && pedalBox != nullptr);
    if (ampBox == nullptr || pedalBox == nullptr) return;

    auto menuText = [](juce::ComboBox& box) {
        juce::StringArray lines;
        for (juce::PopupMenu::MenuItemIterator it(*box.getRootMenu()); it.next();) {
            const auto& item = it.getItem();
            lines.add(item.isSectionHeader ? "[" + item.text + "]" : item.text);
        }
        return lines.joinIntoString(" | ");
    };
    const juce::String ampExpected = "[USA Tweed] | Tweed '58 1x8 | Tweed '57 1x12 | Tweed '59 4x10 | "
        "[USA Blackface] | Blackface '65 1x10 | Blackface '65 Reverb | Blackface '65 2x12 | "
        "[USA Solid State] | Solid State '85 1x10 | [UK Class-A] | Class-A 15 '60 | Class-A 30 Treble '63 | "
        "[UK Brit] | Brit KT66 Tremolo '62 | Brit KT66 '65 Head | Brit EL34 '69 | Brit Lead '81";
    const juce::String pedalExpected = "None | [Compressor] | Red Comp | [Boost] | Treble Booster | [Overdrive] | Yellow Asym OD | Green OD 9 | "
        "Brit Blues OD | Gold Transparent OD | [Distortion] | Plus Dist | Black Op Dist | Orange Dist 1 | Brit Drive | "
        "[Fuzz] | Brit Fuzz MkII | Round Fuzz | Sustain Fuzz | [Modulation] | Photo Vibe | Orange Phase | Blue Chorus | [Delay] | Analog Echo";
    reportResult("AMP menu grouped by family", menuText(*ampBox) == ampExpected, menuText(*ampBox).toStdString());
    reportResult("PEDAL menu grouped by type", menuText(*pedalBox) == pedalExpected, menuText(*pedalBox).toStdString());

    auto check = [&](const char* id, juce::ComboBox& box, auto currentModel) {
        auto* param = choice(id);
        bool hostToMenu = true, menuToHost = true;
        juce::String detail;
        for (int i = 0; i < param->choices.size(); ++i) {
            param->setValueNotifyingHost(param->convertTo0to1(float(i)));
            if (box.getText() != param->choices[i] || currentModel() != i) {
                hostToMenu = false; detail << "host " << i << " shows " << box.getText() << "; ";
            }
        }
        for (int i = 0; i < param->choices.size(); ++i) {
            box.setSelectedId(i + 1, juce::sendNotificationSync);
            if (param->getIndex() != i || currentModel() != i) {
                menuToHost = false; detail << "menu " << box.getText() << " sets " << param->getIndex() << "; ";
            }
        }
        reportResult(juce::String(id).toStdString() + ": every index shows its own name and every menu entry sets its own index",
                     hostToMenu && menuToHost, detail.toStdString());
    };
    check("rig_preset", *ampBox, [&] { return int(e->getCurrentRigPreset()); });
    check("pedal_type", *pedalBox, [&] { return int(e->getCurrentPedalType()); });

    // A saved project with any amp / pedal index loads that model and shows its name.
    bool restored = true;
    juce::String detail;
    for (int amp = 0; amp < plugin_amp::kNumAmps; ++amp) {
        const int pedal = amp % (int(dsp::circuits::PedalType::PhotoVibe) + 1);
        juce::XmlElement xml("Parameters");
        auto add = [&xml](const char* id, float v) { auto* x = xml.createNewChildElement("PARAM"); x->setAttribute("id", id); x->setAttribute("value", v); };
        add("rig_preset", float(amp));
        add("pedal_type", float(pedal));
        juce::MemoryBlock saved;
        juce::AudioProcessor::copyXmlToBinary(xml, saved);
        auto q = std::make_unique<VintampedAudioProcessor>();
        q->setStateInformation(saved.getData(), int(saved.getSize()));
        auto qe = std::make_unique<VintampedAudioProcessorEditor>(*q);
        auto* qa = dynamic_cast<juce::AudioParameterChoice*>(q->getAPVTS().getParameter("rig_preset"));
        auto* qp = dynamic_cast<juce::AudioParameterChoice*>(q->getAPVTS().getParameter("pedal_type"));
        if (qa->getIndex() != amp || qp->getIndex() != pedal || int(qe->getCurrentRigPreset()) != amp ||
            int(qe->getCurrentPedalType()) != pedal) {
            restored = false; detail << "amp " << amp << " pedal " << pedal << "; ";
        }
    }
    reportResult("Saved projects load the same amp and pedal with the grouped menus", restored, detail.toStdString());
}

// Issue #78: the plugin shows licence, trademark disclaimer and third-party notices.
void testLegalNoticeVisible() {
    std::cout << "\n--- Test 2d: Licence and Trademark Notice in the Plugin ---\n";
    const auto notice = VintampedAudioProcessorEditor::getLegalNotice();
    const bool content = notice.contains("GNU General Public License version 3") &&
                         notice.contains("WITHOUT ANY") &&
                         notice.contains("All product and manufacturer names mentioned are trademarks of their respective owners") &&
                         notice.contains("not affiliated with or endorsed by") &&
                         notice.contains("JUCE 7.0.12") && notice.contains("VST3 SDK");
    reportResult("Legal notice carries GPLv3, warranty disclaimer, trademark disclaimer and third-party list", content);

    auto p = std::make_unique<VintampedAudioProcessor>();
    auto e = std::make_unique<VintampedAudioProcessorEditor>(*p);
    juce::Component* button = nullptr;
    for (auto* c : e->getChildren()) if (c->getName() == "Legal Info") button = c;
    const bool onScreen = button != nullptr && button->isVisible() && !button->getBounds().isEmpty() &&
                          e->getLocalBounds().contains(button->getBounds());
    juce::String overlaps;
    if (button != nullptr)
        for (auto* c : e->getChildren())
            // The test binaries keep JUCE's default splash overlay; the plugin target
            // disables it (JUCE_DISPLAY_SPLASH_SCREEN=0, GPLv3 option).
            if (c != button && c->isVisible() && dynamic_cast<juce::JUCESplashScreen*>(c) == nullptr &&
                c->getBounds().intersects(button->getBounds()))
                overlaps << c->getName() << " " << c->getBounds().toString() << "; ";
    reportResult("INFO / LICENCE button is visible inside the editor and overlaps no other control",
                 onScreen && overlaps.isEmpty(),
                 (button ? button->getBounds().toString() + " in " + e->getLocalBounds().toString() : juce::String("missing"))
                     .toStdString() + " overlaps: " + overlaps.toStdString());
}

// States saved before issue #39 (rig preset "Custom", preamp_type, poweramp_type).
void testLegacyStateMigration() {
    std::cout << "\n--- Test 2b: Legacy Custom / Poweramp State Migration ---\n";
    struct Case { float rig, preamp, poweramp; int expectRig, expectModel; const char* name; };
    const Case cases[] = {
        {5.f, 4.f, 4.f, 4, 1, "Custom JCM800 + 4x EL34 -> JCM800 2203"},
        {5.f, 4.f, 5.f, 4, 0, "Custom JCM800 + 2x EL34 -> JCM800 2204"},
        {5.f, 3.f, 1.f, 3, 0, "Custom AC30 preamp + 6L6 -> AC30"},
        {5.f, 0.f, 4.f, 0, 0, "Custom AB763 preamp + EL34 -> Blackface"},
        {4.f, 4.f, 4.f, 4, 0, "Factory JCM800 (ignored 2203 dropdown) -> 2204 as it sounded"},
        {1.f, 1.f, 1.f, 1, 0, "Factory Tweed stays Tweed"},
    };
    for (const auto& c : cases) {
        juce::XmlElement xml("Parameters");
        auto add = [&xml](const char* id, float v) { auto* e = xml.createNewChildElement("PARAM"); e->setAttribute("id", id); e->setAttribute("value", v); };
        add("rig_preset", c.rig);
        add("preamp_type", c.preamp);
        add("poweramp_type", c.poweramp);
        add("gain", 0.37f);
        juce::MemoryBlock legacy;
        juce::AudioProcessor::copyXmlToBinary(xml, legacy);

        auto processor = std::make_unique<VintampedAudioProcessor>();
        processor->setStateInformation(legacy.getData(), int(legacy.getSize()));
        auto& apvts = processor->getAPVTS();
        const bool selection = apvts.getRawParameterValue("rig_preset")->load() == float(c.expectRig) &&
                               apvts.getRawParameterValue("jcm800_model")->load() == float(c.expectModel);
        const float peak = renderPeak(*processor);
        const bool keptKnob = std::abs(apvts.getRawParameterValue("gain")->load() - 0.37f) < 1e-6f;
        juce::MemoryBlock resaved;
        processor->getStateInformation(resaved);
        const auto xmlOut = juce::AudioProcessor::getXmlFromBinary(resaved.getData(), int(resaved.getSize()));
        const bool cleaned = xmlOut != nullptr && xmlOut->toString().contains("jcm800_model") &&
                             !xmlOut->toString().contains("preamp_type") && !xmlOut->toString().contains("poweramp_type");
        reportResult(c.name, selection && keptKnob && cleaned && peak > 1.0e-5f,
                     "rig=" + std::to_string(apvts.getRawParameterValue("rig_preset")->load()) +
                     " model=" + std::to_string(apvts.getRawParameterValue("jcm800_model")->load()) +
                     " gain kept=" + std::to_string(keptKnob) + " cleaned=" + std::to_string(cleaned));
    }

    // A new-format state (no preamp_type / poweramp_type) with rig index 5 is the
    // Class-A 15, not a legacy Custom rig.
    {
        juce::XmlElement xml("Parameters");
        auto add = [&xml](const char* id, float v) { auto* e = xml.createNewChildElement("PARAM"); e->setAttribute("id", id); e->setAttribute("value", v); };
        add("rig_preset", float(dsp::circuits::RigPreset::ClassA15EF86));
        add("brilliance", 1.0f);
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary(xml, block);
        auto processor = std::make_unique<VintampedAudioProcessor>();
        processor->setStateInformation(block.getData(), int(block.getSize()));
        reportResult("New-format rig index 5 stays the Class-A 15",
                     processor->getAPVTS().getRawParameterValue("rig_preset")->load() ==
                         float(dsp::circuits::RigPreset::ClassA15EF86) &&
                     processor->getAPVTS().getRawParameterValue("brilliance")->load() == 1.0f);
    }

    // A new-format state keeps its own model switch.
    auto source = std::make_unique<VintampedAudioProcessor>();
    auto set = [&](const char* id, float v) { auto* x = source->getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    set("rig_preset", float(dsp::circuits::RigPreset::BritLeadHighGain));
    set("jcm800_model", 1.0f);
    juce::MemoryBlock saved;
    source->getStateInformation(saved);
    auto restored = std::make_unique<VintampedAudioProcessor>();
    restored->setStateInformation(saved.getData(), int(saved.getSize()));
    reportResult("JCM800 2203 survives save / restore",
                 restored->getAPVTS().getRawParameterValue("rig_preset")->load() == 4.0f &&
                 restored->getAPVTS().getRawParameterValue("jcm800_model")->load() == 1.0f);
}

// =============================================================================
// Test 3: APVTS Full Session State Save / Restore (XML Chunk)
// =============================================================================
void testAPVTSStateSaveRestore() {
    std::cout << "\n--- Test 3: APVTS State Save / Restore ---\n";

    juce::MemoryBlock stateBlock;
    {
        auto proc1 = std::make_unique<VintampedAudioProcessor>();
        auto& apvts1 = proc1->getAPVTS();

        auto setFloat = [&apvts1](const char* id, float val) {
            if (auto* param = apvts1.getParameter(id)) {
                param->setValueNotifyingHost(param->convertTo0to1(val));
            }
        };

        // Configure distinct parameter values in instance 1
        setFloat("gain", 0.88f);
        setFloat("bass", 0.22f);
        setFloat("treble", 0.77f);
        setFloat("presence", 0.91f);
        setFloat("sag_amount", 0.66f);
        setFloat("oversampling_enabled", 1.0f);

        // Save state to memory block
        proc1->getStateInformation(stateBlock);
    }
    assert(stateBlock.getSize() > 0);

    // Restore state in fresh instance 2
    auto proc2 = std::make_unique<VintampedAudioProcessor>();
    proc2->setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));

    auto& apvts2 = proc2->getAPVTS();
    const float g2 = apvts2.getRawParameterValue("gain")->load();
    const float b2 = apvts2.getRawParameterValue("bass")->load();
    const float t2 = apvts2.getRawParameterValue("treble")->load();
    const float p2 = apvts2.getRawParameterValue("presence")->load();
    const float s2 = apvts2.getRawParameterValue("sag_amount")->load();
    const float os2 = apvts2.getRawParameterValue("oversampling_enabled")->load();

    const bool stateMatches = (std::abs(g2 - 0.88f) < 0.02f) &&
                              (std::abs(b2 - 0.22f) < 0.02f) &&
                              (std::abs(t2 - 0.77f) < 0.02f) &&
                              (std::abs(p2 - 0.91f) < 0.02f) &&
                              (std::abs(s2 - 0.66f) < 0.02f) &&
                              (os2 > 0.5f);

    reportResult("APVTS XML Full Session Serialization", stateMatches,
                 "Restored exact gain, bass, treble, presence, sag, and oversampling state");
}

// =============================================================================
// Test 4: Stompbox Pedal Bypass APVTS Parameter & State Persistence
// =============================================================================
void testPedalBypassParameterAndState() {
    std::cout << "\n--- Test 4: Pedal Bypass APVTS Parameter & State Persistence ---\n";

    auto processor = std::make_unique<VintampedAudioProcessor>();
    auto* bypassParam = processor->getAPVTS().getRawParameterValue("pedal_bypass");

    if (bypassParam == nullptr) {
        reportResult("Pedal Bypass Parameter Registration", false, "pedal_bypass parameter not found in APVTS");
        return;
    }

    // Default value must be false (0.0f)
    const bool defaultIsFalse = (bypassParam->load() < 0.5f);
    reportResult("Pedal Bypass Default State (Active)", defaultIsFalse,
                 "Default = " + std::to_string(bypassParam->load()));

    // Verify APVTS State Save/Restore
    juce::MemoryBlock stateBlock;
    {
        auto proc1 = std::make_unique<VintampedAudioProcessor>();
        auto* p = proc1->getAPVTS().getParameter("pedal_bypass");
        if (p != nullptr) {
            p->setValueNotifyingHost(1.0f); // Set bypassed
        }
        proc1->getStateInformation(stateBlock);
    }
    assert(stateBlock.getSize() > 0);

    auto proc2 = std::make_unique<VintampedAudioProcessor>();
    proc2->setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));
    auto* restoredBypass = proc2->getAPVTS().getRawParameterValue("pedal_bypass");
    const bool stateRestored = (restoredBypass != nullptr && restoredBypass->load() > 0.5f);
    reportResult("Pedal Bypass State Persistence Across Sessions", stateRestored,
                 "Restored bypass state = " + std::to_string(restoredBypass ? restoredBypass->load() : -1.0f));
}

// =============================================================================
// Test 5: Dynamic Contextual Potentiometer Labels & Authentic Chassis Styling (Issue 22)
// =============================================================================
void testContextualLabelsAndStyling() {
    std::cout << "\n--- Test 5: Contextual Labels & Authentic Chassis Styling ---\n";

    auto processor = std::make_unique<VintampedAudioProcessor>();
    auto editor = std::make_unique<VintampedAudioProcessorEditor>(*processor);
    auto& apvts = processor->getAPVTS();

    auto setChoice = [&apvts, &editor](const char* id, float val) {
        if (auto* param = apvts.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(val));
        }
        editor->updateContextualUI();
    };

    // 1. Test Pedal Contextual Labels
    // TS9: DRIVE / TONE / LEVEL
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::GreenOD9));
    reportResult("TS9 Contextual Labels",
                 editor->getDriveKnobLabel() == "DRIVE" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "LEVEL",
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // SD-1: DRIVE / TONE / LEVEL
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::YellowAsymOD));
    reportResult("SD-1 Contextual Labels",
                 editor->getDriveKnobLabel() == "DRIVE" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "LEVEL");

    // Bluesbreaker: GAIN / TONE / VOLUME
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::BritBluesOD));
    reportResult("Bluesbreaker Contextual Labels",
                 editor->getDriveKnobLabel() == "GAIN" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "VOLUME",
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Fuzz Face: FUZZ / - / VOLUME
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::RoundFuzzGe));
    reportResult("Fuzz Face Contextual Labels",
                 editor->getDriveKnobLabel() == "FUZZ" &&
                 editor->getToneKnobLabel() == "-" &&
                 editor->getLevelKnobLabel() == "VOLUME",
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Treble Booster: BOOST / - / LEVEL
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::TrebleBooster));
    reportResult("Treble Booster Contextual Labels",
                 editor->getDriveKnobLabel() == "BOOST" &&
                 editor->getToneKnobLabel() == "-" &&
                 editor->getLevelKnobLabel() == "LEVEL",
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Round Fuzz: the GE / SI switch reaches the DSP (silicon renders differently, germanium default).
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::RoundFuzzGe));
    {
        auto renderFuzz = [](float version) {
            const auto pOwner = std::make_unique<VintampedAudioProcessor>(); auto& p = *pOwner;
            auto set = [&](const char* id, float v) { auto* x = p.getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
            set("pedal_type", float(dsp::circuits::PedalType::RoundFuzzGe));
            set("pedal_fuzz_version", version);
            return renderPeak(p);
        };
        const auto freshOwner = std::make_unique<VintampedAudioProcessor>(); auto& fresh = *freshOwner;
        const float ge = renderFuzz(0.0f), si = renderFuzz(1.0f);
        reportResult("Round Fuzz version switch: germanium default, silicon reaches the DSP",
                     fresh.getAPVTS().getRawParameterValue("pedal_fuzz_version")->load() == 0.0f &&
                     std::abs(si - ge) > 1.0e-4f,
                     "peak Ge " + std::to_string(ge) + ", Si " + std::to_string(si));

        // A state saved before the switch existed has no pedal_fuzz_version: loading it into
        // an instance set to silicon must give the germanium circuit it was saved with.
        juce::MemoryBlock oldState;
        {
            const auto saverOwner = std::make_unique<VintampedAudioProcessor>(); auto& saver = *saverOwner;
            juce::MemoryBlock block;
            saver.getStateInformation(block);
            auto xml = juce::AudioProcessor::getXmlFromBinary(block.getData(), static_cast<int>(block.getSize()));
            auto tree = juce::ValueTree::fromXml(*xml);
            tree.removeChild(tree.getChildWithProperty("id", "pedal_fuzz_version"), nullptr);
            juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), oldState);
        }
        const auto siInstanceOwner = std::make_unique<VintampedAudioProcessor>(); auto& siInstance = *siInstanceOwner;
        siInstance.getAPVTS().getParameter("pedal_fuzz_version")->setValueNotifyingHost(1.0f);
        siInstance.setStateInformation(oldState.getData(), static_cast<int>(oldState.getSize()));
        reportResult("Round Fuzz: a state from before the version switch loads as germanium",
                     siInstance.getAPVTS().getRawParameterValue("pedal_fuzz_version")->load() == 0.0f);
    }

    // Sustain Fuzz: the '77 / '73 switch reaches the DSP ('77 default); old states load as '77.
    {
        auto renderSustain = [](float version) {
            const auto pOwner = std::make_unique<VintampedAudioProcessor>(); auto& p = *pOwner;
            auto set = [&](const char* id, float v) { auto* x = p.getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
            set("pedal_type", float(dsp::circuits::PedalType::SustainFuzz));
            set("pedal_sustain_version", version);
            return renderPeak(p);
        };
        const auto freshOwner = std::make_unique<VintampedAudioProcessor>(); auto& fresh = *freshOwner;
        const float v77 = renderSustain(0.0f), v73 = renderSustain(1.0f);
        reportResult("Sustain Fuzz version switch: '77 default, '73 reaches the DSP",
                     fresh.getAPVTS().getRawParameterValue("pedal_sustain_version")->load() == 0.0f &&
                     std::abs(v73 - v77) > 1.0e-4f,
                     "peak '77 " + std::to_string(v77) + ", '73 " + std::to_string(v73));
        juce::MemoryBlock oldState;
        {
            const auto saverOwner = std::make_unique<VintampedAudioProcessor>(); auto& saver = *saverOwner;
            juce::MemoryBlock block;
            saver.getStateInformation(block);
            auto xml = juce::AudioProcessor::getXmlFromBinary(block.getData(), static_cast<int>(block.getSize()));
            auto tree = juce::ValueTree::fromXml(*xml);
            tree.removeChild(tree.getChildWithProperty("id", "pedal_sustain_version"), nullptr);
            juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), oldState);
        }
        const auto v73InstanceOwner = std::make_unique<VintampedAudioProcessor>(); auto& v73Instance = *v73InstanceOwner;
        v73Instance.getAPVTS().getParameter("pedal_sustain_version")->setValueNotifyingHost(1.0f);
        v73Instance.setStateInformation(oldState.getData(), static_cast<int>(oldState.getSize()));
        reportResult("Sustain Fuzz: a state from before the version switch loads as '77",
                     v73Instance.getAPVTS().getRawParameterValue("pedal_sustain_version")->load() == 0.0f);
    }

    // Orange Phase: the '74 / '77 switch reaches the DSP ('74 default); old states load as '74.
    {
        auto renderPhase = [](float version) {
            const auto pOwner = std::make_unique<VintampedAudioProcessor>(); auto& p = *pOwner;
            auto set = [&](const char* id, float v) { auto* x = p.getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
            set("pedal_type", float(dsp::circuits::PedalType::OrangePhase));
            set("pedal_phase_version", version);
            return renderPeak(p);
        };
        const auto freshOwner = std::make_unique<VintampedAudioProcessor>(); auto& fresh = *freshOwner;
        const float v74 = renderPhase(0.0f), v77 = renderPhase(1.0f);
        reportResult("Orange Phase version switch: '74 default, '77 reaches the DSP",
                     fresh.getAPVTS().getRawParameterValue("pedal_phase_version")->load() == 0.0f &&
                     std::abs(v77 - v74) > 1.0e-4f,
                     "peak '74 " + std::to_string(v74) + ", '77 " + std::to_string(v77));
        juce::MemoryBlock block, oldState;
        fresh.getStateInformation(block);
        auto xml = juce::AudioProcessor::getXmlFromBinary(block.getData(), static_cast<int>(block.getSize()));
        auto tree = juce::ValueTree::fromXml(*xml);
        tree.removeChild(tree.getChildWithProperty("id", "pedal_phase_version"), nullptr);
        juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), oldState);
        fresh.getAPVTS().getParameter("pedal_phase_version")->setValueNotifyingHost(1.0f);
        fresh.setStateInformation(oldState.getData(), static_cast<int>(oldState.getSize()));
        reportResult("Orange Phase: a state from before the version switch loads as '74",
                     fresh.getAPVTS().getRawParameterValue("pedal_phase_version")->load() == 0.0f);
    }

    // Plus Dist: DISTORTION / - / OUTPUT, two original knobs only
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::PlusDist));
    reportResult("Plus Dist Contextual Labels and two knobs",
                 editor->getDriveKnobLabel() == "DISTORTION" &&
                 editor->getToneKnobLabel() == "-" &&
                 editor->getLevelKnobLabel() == "OUTPUT" &&
                 !editor->getPedalToneSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Brit Fuzz MkII: ATTACK / - / LEVEL, two original knobs only
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::BritFuzzMk2));
    reportResult("Brit Fuzz MkII Contextual Labels and two knobs",
                 editor->getDriveKnobLabel() == "ATTACK" &&
                 editor->getLevelKnobLabel() == "LEVEL" &&
                 !editor->getPedalToneSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Sustain Fuzz: SUSTAIN / TONE / VOLUME
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::SustainFuzz));
    reportResult("Sustain Fuzz Contextual Labels",
                 editor->getDriveKnobLabel() == "SUSTAIN" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "VOLUME" &&
                 editor->getPedalToneSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Brit Drive: five original knobs, GAIN / BASS / MIDDLE / TREBLE / VOLUME
    reportResult("Pedals without a tone stack hide BASS and MIDDLE",
                 !editor->getPedalBassSlider().isVisible() && !editor->getPedalMiddleSlider().isVisible());
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::BritDrive));
    reportResult("Brit Drive Contextual Labels and five knobs",
                 editor->getDriveKnobLabel() == "GAIN" &&
                 editor->getToneKnobLabel() == "TREBLE" &&
                 editor->getLevelKnobLabel() == "VOLUME" &&
                 editor->getPedalToneSlider().isVisible() &&
                 editor->getPedalBassSlider().isVisible() && editor->getPedalMiddleSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());
    {
        auto renderDrive = [](const char* id, float value) {
            const auto pOwner = std::make_unique<VintampedAudioProcessor>(); auto& p = *pOwner;
            auto set = [&](const char* name, float v) { auto* x = p.getAPVTS().getParameter(name); x->setValueNotifyingHost(x->convertTo0to1(v)); };
            set("pedal_type", float(dsp::circuits::PedalType::BritDrive));
            p.flushPendingModelSwitch();
            if (id != nullptr) set(id, value);
            return renderPeak(p);
        };
        const float noon = renderDrive(nullptr, 0.0f), bass = renderDrive("pedal_bass", 0.0f), middle = renderDrive("pedal_middle", 0.0f);
        reportResult("Brit Drive: BASS and MIDDLE reach the DSP",
                     std::abs(bass - noon) > 1.0e-4f && std::abs(middle - noon) > 1.0e-4f,
                     "peak noon " + std::to_string(noon) + ", bass 0 " + std::to_string(bass) + ", middle 0 " + std::to_string(middle));
    }

    // Orange Phase: SPEED is the only original knob
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::OrangePhase));
    reportResult("Orange Phase: one SPEED knob",
                 editor->getDriveKnobLabel() == "SPEED" &&
                 !editor->getPedalToneSlider().isVisible() && !editor->getPedalLevelSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString());

    // Blue Chorus: RATE and DEPTH
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::BlueChorus));
    reportResult("Blue Chorus: RATE and DEPTH",
                 editor->getDriveKnobLabel() == "RATE" && editor->getLevelKnobLabel() == "DEPTH" &&
                 !editor->getPedalToneSlider().isVisible() && editor->getPedalLevelSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Analog Echo: REPEAT RATE, ECHO and INTENSITY
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::AnalogEcho));
    reportResult("Analog Echo: REPEAT RATE, ECHO and INTENSITY",
                 editor->getDriveKnobLabel() == "REPEAT RATE" && editor->getToneKnobLabel() == "ECHO" &&
                 editor->getLevelKnobLabel() == "INTENSITY" &&
                 editor->getPedalToneSlider().isVisible() && editor->getPedalLevelSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Red Comp: SENSITIVITY and OUTPUT
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::RedComp));
    reportResult("Red Comp: SENSITIVITY and OUTPUT",
                 editor->getDriveKnobLabel() == "SENSITIVITY" && editor->getLevelKnobLabel() == "OUTPUT" &&
                 !editor->getPedalToneSlider().isVisible() && editor->getPedalLevelSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Photo Vibe: SPEED, INTENSITY, VOLUME and the CHORUS / VIBRATO switch
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::PhotoVibe));
    reportResult("Photo Vibe: SPEED, INTENSITY and VOLUME",
                 editor->getDriveKnobLabel() == "SPEED" && editor->getToneKnobLabel() == "INTENSITY" &&
                 editor->getLevelKnobLabel() == "VOLUME" &&
                 editor->getPedalToneSlider().isVisible() && editor->getPedalLevelSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());
    {
        auto renderVibe = [](const char* id, float value) {
            const auto pOwner = std::make_unique<VintampedAudioProcessor>(); auto& p = *pOwner;
            auto set = [&](const char* name, float v) { auto* x = p.getAPVTS().getParameter(name); x->setValueNotifyingHost(x->convertTo0to1(v)); };
            set("pedal_type", float(dsp::circuits::PedalType::PhotoVibe));
            p.flushPendingModelSwitch();
            if (id != nullptr) set(id, value);
            return renderPeak(p);
        };
        const float chorus = renderVibe(nullptr, 0.0f), vibrato = renderVibe("pedal_vibe_mode", 1.0f), cancel = renderVibe("pedal_bypass", 1.0f);
        reportResult("Photo Vibe: the CHORUS / VIBRATO and CANCEL switches reach the DSP",
                     std::abs(vibrato - chorus) > 1.0e-4f && std::abs(cancel - chorus) > 1.0e-4f,
                     "peak chorus " + std::to_string(chorus) + ", vibrato " + std::to_string(vibrato) + ", cancelled " + std::to_string(cancel));
        const auto freshOwner = std::make_unique<VintampedAudioProcessor>(); auto& fresh = *freshOwner;
        juce::MemoryBlock block, oldState;
        fresh.getStateInformation(block);
        auto xml = juce::AudioProcessor::getXmlFromBinary(block.getData(), static_cast<int>(block.getSize()));
        auto tree = juce::ValueTree::fromXml(*xml);
        tree.removeChild(tree.getChildWithProperty("id", "pedal_vibe_mode"), nullptr);
        juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), oldState);
        fresh.getAPVTS().getParameter("pedal_vibe_mode")->setValueNotifyingHost(1.0f);
        fresh.setStateInformation(oldState.getData(), static_cast<int>(oldState.getSize()));
        reportResult("Photo Vibe: a state from before the switch loads as CHORUS",
                     fresh.getAPVTS().getRawParameterValue("pedal_vibe_mode")->load() == 0.0f);
    }

    // Orange Dist 1: DIST / TONE / LEVEL
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::OrangeDist));
    reportResult("Orange Dist 1 Contextual Labels",
                 editor->getDriveKnobLabel() == "DIST" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "LEVEL" &&
                 editor->getPedalToneSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Gold Transparent OD: GAIN / TREBLE / OUTPUT
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::GoldTransparentOD));
    reportResult("Gold Transparent OD Contextual Labels",
                 editor->getDriveKnobLabel() == "GAIN" &&
                 editor->getToneKnobLabel() == "TREBLE" &&
                 editor->getLevelKnobLabel() == "OUTPUT" &&
                 editor->getPedalToneSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Black Op Dist: DISTORTION / FILTER / VOLUME
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::BlackOpDist));
    reportResult("Black Op Dist Contextual Labels",
                 editor->getDriveKnobLabel() == "DISTORTION" &&
                 editor->getToneKnobLabel() == "FILTER" &&
                 editor->getLevelKnobLabel() == "VOLUME" &&
                 editor->getPedalToneSlider().isVisible(),
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // 2. Test Preamp Contextual Labels
    // AC30 Top Boost: BRILLIANT VOLUME / BASS / CUT / TREBLE (original panel, no master)
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::ClassA30Chime));
    reportResult("AC30 Cut & Top Boost Contextual Labels",
                 editor->getGainKnobLabel() == "BRILLIANT VOLUME" &&   // OS/065: Brilliant channel volume (VR2)
                 editor->getMiddleKnobLabel() == "CUT",
                 "Gain=" + editor->getGainKnobLabel().toStdString() + ", Middle=" + editor->getMiddleKnobLabel().toStdString());

    // Blackface: VOLUME / BASS / MIDDLE / TREBLE
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::Blackface65));
    reportResult("Blackface Volume & Tone Contextual Labels",
                 editor->getGainKnobLabel() == "VOLUME" &&
                 editor->getMiddleKnobLabel() == "MIDDLE",
                 "Gain=" + editor->getGainKnobLabel().toStdString() + ", Middle=" + editor->getMiddleKnobLabel().toStdString());

    // JCM800: PRE-AMP / BASS / MIDDLE / TREBLE
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::BritLeadHighGain));
    reportResult("JCM800 Pre-Amp Contextual Labels",
                 editor->getGainKnobLabel() == "PRE-AMP" &&
                 editor->getMiddleKnobLabel() == "MIDDLE",
                 "Gain=" + editor->getGainKnobLabel().toStdString() + ", Middle=" + editor->getMiddleKnobLabel().toStdString());

    // 3. Test Authentic Colors & Section Accents
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::GreenOD9));
    const auto greenOD9Accent = editor->getPedalSectionAccent();
    reportResult("TS9 Seafoam Accent Color", greenOD9Accent == juce::Colour(0xff4a7c59));

    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::YellowAsymOD));
    const auto yellowAsymODAccent = editor->getPedalSectionAccent();
    reportResult("SD-1 Warm Yellow Accent Color", yellowAsymODAccent == juce::Colour(0xffe5a912));

    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::ClassA30Chime));
    const auto classA30Accent = editor->getPreampSectionAccent();
    reportResult("AC30 Oxblood Maroon Accent Color", classA30Accent == juce::Colour(0xff8a2327));

    // 4. Test Unified Amplifier Chassis Titles & Authentic Badges (Issue 28)
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::Blackface65));
    reportResult("Blackface '65 Unified Amp Title & Subtitle",
                 editor->getAmpSectionTitle() == "2. AMPLIFIER: '65 BLACKFACE REVERB (AB763)" &&
                 editor->getAmpSectionSubtitle().contains("SPRING REVERB"),
                 editor->getAmpSectionTitle().toStdString() + " | " + editor->getAmpSectionSubtitle().toStdString());

    reportResult("Blackface '65 Polished Silver Chassis Accent",
                 editor->getAmpChassisAccent() == juce::Colour(0xffdbe2ec));

    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::ClassA30Chime));
    reportResult("AC30 '63 Unified Amp Title & Subtitle",
                 editor->getAmpSectionTitle() == "2. AMPLIFIER: '63 CLASS-A 30 TREBLE" &&
                 editor->getAmpSectionSubtitle().contains("CHIME"),
                 editor->getAmpSectionTitle().toStdString() + " | " + editor->getAmpSectionSubtitle().toStdString());

    reportResult("AC30 Deep Oxblood Maroon Chassis Accent",
                 editor->getAmpChassisAccent() == juce::Colour(0xff9a262a));

    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::BritKT66_62));
    reportResult("Bluesbreaker '62 Unified Amp Title & Gold Accent",
                 editor->getAmpSectionTitle() == "2. AMPLIFIER: '62 BRIT KT66 TREMOLO" &&
                 editor->getAmpChassisAccent() == juce::Colour(0xffd4af37));

    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::BritKT66_62);
    reportResult("Bluesbreaker original open Alnico 2x12 default",
        processor->getAPVTS().getRawParameterValue("cab_type")->load() == 5.f);

    // 5. Test Issue 29: Authentic Faceplate & Knob Skin Colors
    // Tweed 5F6-A: Mirrored chrome faceplate top/bottom, dark bakelite knob cap & black typography
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::Tweed59));
    reportResult("Tweed '59 Chrome Faceplate & Bakelite Knobs",
                 editor->getAmpBgTop() == juce::Colour(0xffdcdfe5) &&
                 editor->getAmpLabelColour() == juce::Colour(0xff121316) &&
                 editor->getAmpKnobCap() == juce::Colour(0xff151619) &&
                 editor->getAmpValueBoxBg() == juce::Colour(0xfff0f2f6));

    // Blackface AB763: Deep matte black faceplate, silver fluted skirt bezel & silver spun center cap
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::Blackface65));
    reportResult("Blackface '65 Jet-Black Faceplate & Silver Skirt Knobs",
                 editor->getAmpBgTop() == juce::Colour(0xff14161a) &&
                 editor->getAmpLabelColour() == juce::Colour(0xfff0f4fa) &&
                 editor->getAmpKnobBezel() == juce::Colour(0xff606875) &&
                 editor->getAmpKnobCap() == juce::Colour(0xffd5dce6));

    // AC30: Rich Vox burgundy/oxblood faceplate, vintage cream typography & dark pointer
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::ClassA30Chime));
    reportResult("AC30 '63 Oxblood Faceplate & Cream Typography",
                 editor->getAmpBgTop() == juce::Colour(0xff481318) &&
                 editor->getAmpLabelColour() == juce::Colour(0xfff5e6b8) &&
                 editor->getAmpBorderColour() == juce::Colour(0xffcfb53b));

    // JCM800: Brushed brass/gold anodized faceplate, black block font & gold fluted cap
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::BritLeadHighGain));
    reportResult("JCM800 '81 Anodized Gold Faceplate & Gold Knobs",
                 editor->getAmpBgTop() == juce::Colour(0xffb89642) &&
                 editor->getAmpLabelColour() == juce::Colour(0xff161308) &&
                 editor->getAmpKnobCap() == juce::Colour(0xffd4af37));

    // Issue #39: the JCM800 panel names the selected original model.
    setChoice("jcm800_model", 0.0f);
    reportResult("JCM800 2204 subtitle and power stage",
                 editor->getAmpSectionSubtitle() == "2204 50W / 2x EL34" &&
                 editor->getCurrentPowerampType() == dsp::circuits::PowerampType::EL34_50W,
                 editor->getAmpSectionSubtitle().toStdString());
    setChoice("jcm800_model", 1.0f);
    reportResult("JCM800 2203 subtitle and power stage",
                 editor->getAmpSectionSubtitle() == "2203 100W / 4x EL34" &&
                 editor->getCurrentPowerampType() == dsp::circuits::PowerampType::EL34_100W,
                 editor->getAmpSectionSubtitle().toStdString());
}


void testTrebleBoosterOriginalControlAndRelease() {
    auto processor=std::make_unique<VintampedAudioProcessor>();
    auto& state=processor->getAPVTS();
    auto set=[&](const char* id,float value){auto* p=state.getParameter(id);p->setValueNotifyingHost(p->convertTo0to1(value));};
    set("pedal_type",5);set("pedal_drive",.4f);set("pedal_level",.6f);
    auto editor=std::make_unique<VintampedAudioProcessorEditor>(*processor);
    editor->updateContextualUI();
    auto& boost=editor->getTrebleBoosterBoostSlider();
    reportResult("Rangemaster opens at legacy physical wiper without changing sound",
        boost.isVisible() && std::abs(boost.getValue()-.24)<1e-6 &&
        std::abs(state.getRawParameterValue("pedal_drive")->load()-.4f)<1e-6 &&
        std::abs(state.getRawParameterValue("pedal_level")->load()-.6f)<1e-6);
    int visiblePedalKnobs=0;
    for(auto* c:editor->getChildren()) if(auto* slider=dynamic_cast<juce::Slider*>(c))
        if(slider->isVisible() && slider->getSliderStyle()==juce::Slider::RotaryHorizontalVerticalDrag && slider->getX()<editor->getWidth()*0.27f) ++visiblePedalKnobs;
    reportResult("Rangemaster has exactly one visible original knob",visiblePedalKnobs==1,std::to_string(visiblePedalKnobs));
    boost.setValue(.7,juce::sendNotificationSync);
    reportResult("Single BOOST reaches full physical wiper range",std::abs(state.getRawParameterValue("pedal_drive")->load()-.7f)<1e-6 && state.getRawParameterValue("pedal_level")->load()==1.0f);
    for(float endpoint:{0.0f,1.0f}){boost.setValue(endpoint,juce::sendNotificationSync);reportResult("BOOST endpoint "+std::to_string(endpoint),state.getRawParameterValue("pedal_drive")->load()*state.getRawParameterValue("pedal_level")->load()==endpoint);}
    juce::MemoryBlock saved;processor->getStateInformation(saved);
    auto restored=std::make_unique<VintampedAudioProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));
    reportResult("Original BOOST survives save and restore",restored->getAPVTS().getRawParameterValue("pedal_drive")->load()*restored->getAPVTS().getRawParameterValue("pedal_level")->load()==1.0f);
    set("pedal_type",4);editor->updateContextualUI();
    visiblePedalKnobs=0;
    for(auto* c:editor->getChildren()) if(auto* slider=dynamic_cast<juce::Slider*>(c))
        if(slider->isVisible() && slider->getSliderStyle()==juce::Slider::RotaryHorizontalVerticalDrag && slider->getX()<editor->getWidth()*0.27f) ++visiblePedalKnobs;
    reportResult("Switching back restores both Fuzz Face knobs",!boost.isVisible() && visiblePedalKnobs==2);
    reportResult("Loaded editor exposes version, git state and build time",editor->getReleaseIdentity().contains(WDF_RELEASE_VERSION) && editor->getReleaseIdentity().contains(juce::String::fromUTF8(wdf::build::gitBranch())) && editor->getReleaseIdentity().contains(juce::String::fromUTF8(wdf::build::gitCommit())) && editor->getReleaseIdentity().contains(juce::String::fromUTF8(wdf::build::buildTime())) && editor->getBuildBadge().contains(juce::String::fromUTF8(wdf::build::gitCommit())));
    reportResult("Build info line names the product Vintamped, not WDF",editor->getReleaseIdentity().startsWith("Loaded: Vintamped "));
}

// Issue #67: an amp change sets only the amp; the pedal stays as it is, and the
// factory controls are never set from processBlock (not realtime safe).
void testAmpChangeKeepsPedal() {
    std::cout << "\n--- Test: Amp change keeps the pedal (#67) ---\n";
    auto p = std::make_unique<VintampedAudioProcessor>();
    auto& state = p->getAPVTS();
    auto set = [&](const char* id, float v) { auto* a = state.getParameter(id); a->setValueNotifyingHost(a->convertTo0to1(v)); };
    auto val = [&](const char* id) { return state.getRawParameterValue(id)->load(); };
    p->setPlayConfigDetails(1, 2, 48000, 128);
    p->prepareToPlay(48000, 128);
    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    auto step = [&] { buffer.clear(); midi.clear(); p->processBlock(buffer, midi); };

    set("pedal_type", static_cast<float>(dsp::circuits::PedalType::GreenOD9));
    set("pedal_bypass", 0.0f);
    set("pedal_drive", 0.7f);
    set("pedal_tone", 0.35f);
    set("pedal_level", 0.6f);
    set("pedal_ts9_mod", 1.0f);
    set("pedal_bb_version", 1.0f);
    step();
    auto pedalUnchanged = [&] {
        return val("pedal_type") == static_cast<float>(dsp::circuits::PedalType::GreenOD9) &&
               val("pedal_bypass") == 0.0f && std::abs(val("pedal_drive") - 0.7f) < 1e-6f &&
               std::abs(val("pedal_tone") - 0.35f) < 1e-6f && std::abs(val("pedal_level") - 0.6f) < 1e-6f &&
               val("pedal_ts9_mod") == 1.0f && val("pedal_bb_version") == 1.0f;
    };
    using RP = dsp::circuits::RigPreset;
    for (auto amp : {RP::Blackface65, RP::Tweed59, RP::BritLeadHighGain, RP::ClassA30Chime, RP::BritKT66_62, RP::ClassA15EF86,
                     RP::BritEL34_69, RP::Tweed57_1x12, RP::Blackface65_1x10, RP::Blackface65_2x12, RP::SolidState85_1x10, RP::BritKT66_65}) {
        set("gain", 0.11f);
        set("rig_preset", static_cast<float>(amp));
        step(); step();
        const auto cfg = dsp::circuits::getPresetConfig(amp);
        const std::string name = "amp " + std::to_string(static_cast<int>(amp));
        reportResult("Amp change keeps pedal type, bypass, knobs and switches, " + name, pedalUnchanged());
        if (amp != RP::Blackface65) {
            reportResult("Amp change still loads the amp's factory controls, cab and reverb, " + name,
                std::abs(val("gain") - cfg.gain) < 1e-5f && std::abs(val("master") - cfg.powerampMaster) < 1e-5f &&
                val("cab_type") == static_cast<float>(cfg.cab) && std::abs(val("reverb_mix") - cfg.reverbMix) < 1e-5f);
        }
    }

    // Host automation of rig_preset arrives on the audio thread. processBlock must
    // not notify the host of any parameter change; the defaults follow on the
    // message thread.
    struct Counter : juce::AudioProcessorListener {
        std::atomic<int> changes{0};
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++changes; }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
    } counter;
    set("gain", 0.11f);
    std::thread audio([&] {
        auto* rig = state.getParameter("rig_preset");
        rig->setValueNotifyingHost(rig->convertTo0to1(static_cast<float>(RP::Tweed59)));
        p->addListener(&counter);
        for (int i = 0; i < 4; ++i) step();
        p->removeListener(&counter);
    });
    audio.join();
    reportResult("processBlock sets no parameter after an amp change from the audio thread",
                 counter.changes.load() == 0, std::to_string(counter.changes.load()) + " host notifications");
    reportResult("Amp change off the message thread leaves the controls until the message thread runs",
                 std::abs(val("gain") - 0.11f) < 1e-6f);
    // Until the message thread sets them, the DSP runs the new amp with its factory
    // controls: an automated amp change renders the same as one made in the menu
    // (up to the parameter range round trip of the factory values, ~-100 dB).
    {
        auto render = [](bool fromAudioThread) {
            auto q = std::make_unique<VintampedAudioProcessor>();
            auto& st = q->getAPVTS();
            auto setQ = [&](const char* id, float v) { auto* a = st.getParameter(id); a->setValueNotifyingHost(a->convertTo0to1(v)); };
            q->setPlayConfigDetails(1, 2, 48000, 128);
            q->prepareToPlay(48000, 128);
            for (const char* id : {"gain", "bass", "treble", "master", "reverb_mix", "volume_normal"}) setQ(id, 0.13f);
            setQ("cab_type", 3.0f);
            const float target = static_cast<float>(dsp::circuits::RigPreset::BritLeadHighGain);
            std::vector<float> out;
            std::thread t([&] {
                if (fromAudioThread) setQ("rig_preset", target);
            });
            t.join();
            if (!fromAudioThread) setQ("rig_preset", target);
            juce::AudioBuffer<float> b(2, 128);
            juce::MidiBuffer m;
            for (int blk = 0; blk < 40; ++blk) {
                for (int i = 0; i < 128; ++i) {
                    const float x = 0.3f * std::sin(2.0f * 3.14159265f * 196.0f * float(blk * 128 + i) / 48000.0f);
                    b.setSample(0, i, x); b.setSample(1, i, x);
                }
                q->processBlock(b, m);
                for (int i = 0; i < 128; ++i) out.push_back(b.getSample(0, i));
            }
            q->releaseResources();
            return out;
        };
        const auto viaMenu = render(false);
        const auto viaAutomation = render(true);
        double diff = 0.0, ref = 0.0;
        for (size_t i = 0; i < viaMenu.size(); ++i) {
            diff = std::max(diff, double(std::abs(viaMenu[i] - viaAutomation[i])));
            ref = std::max(ref, double(std::abs(viaMenu[i])));
        }
        reportResult("Automated amp change renders with the new amp's factory controls before the message thread runs",
                     ref > 1e-4 && diff < 1e-4 * ref, "max diff " + std::to_string(diff) + ", peak " + std::to_string(ref));
    }
#if JUCE_MODAL_LOOPS_PERMITTED
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    reportResult("Amp change from the audio thread applies the defaults on the message thread",
                 std::abs(val("gain") - dsp::circuits::getPresetConfig(RP::Tweed59).gain) < 1e-5f && pedalUnchanged());
#endif
    p->releaseResources();
}

void testOriginalDualChannels() {
    for(int model: {1,2}) {
        auto p=std::make_unique<VintampedAudioProcessor>(); auto& state=p->getAPVTS();
        p->applySmartPresetDefaults(static_cast<dsp::circuits::RigPreset>(model));
        auto set=[&](const char* id,float v){auto* a=state.getParameter(id);a->setValueNotifyingHost(a->convertTo0to1(v));};
        set("rig_preset",float(model));set("volume_normal",.73f);set("amp_input",4);
        set("tremolo_speed",.23f);set("tremolo_intensity",.87f);set("tremolo_enabled",1);
        auto e=std::make_unique<VintampedAudioProcessorEditor>(*p);e->updateContextualUI();
        int knobs=0;bool master=false,normal=false,jack=false;
        for(auto* c:e->getChildren()) {
            if(auto* k=dynamic_cast<juce::Slider*>(c)) if(k->isVisible() && k->getSliderStyle()==juce::Slider::RotaryHorizontalVerticalDrag && k->getX()>e->getWidth()*.27f)++knobs;
            if(auto* l=dynamic_cast<juce::Label*>(c)) if(l->isVisible()){master|=l->getText()=="MASTER";normal|=l->getText()=="NORMAL VOLUME"||l->getText()=="LOUDNESS II";}
            if(auto* b=dynamic_cast<juce::ComboBox*>(c)) if(b->isVisible()&&b->getText()=="Normal Low")jack=true;
        }
        reportResult("Dual amp has original amp pots (Bassman 6, Bluesbreaker 8), no extra master, selectable jack "+std::to_string(model),knobs==(model==2?8:6)&&!master&&normal&&jack);
        juce::MemoryBlock saved;p->getStateInformation(saved);
        auto q=std::make_unique<VintampedAudioProcessor>();q->setStateInformation(saved.getData(),int(saved.getSize()));q->prepareToPlay(48000,128);
        juce::AudioBuffer<float> audio(2,128);audio.clear();juce::MidiBuffer midi;q->processBlock(audio,midi);
        reportResult("Tremolo controls survive state restore and audio "+std::to_string(model),std::abs(q->getAPVTS().getRawParameterValue("tremolo_speed")->load()-.23f)<1e-6&&std::abs(q->getAPVTS().getRawParameterValue("tremolo_intensity")->load()-.87f)<1e-6&&q->getAPVTS().getRawParameterValue("tremolo_enabled")->load()==1);
        reportResult("Normal volume and jack survive restore and audio "+std::to_string(model),std::abs(q->getAPVTS().getRawParameterValue("volume_normal")->load()-.73f)<1e-6&&q->getAPVTS().getRawParameterValue("amp_input")->load()==4);
    }
}

// =============================================================================
// Issue #68: every amp and every pedal keeps its last settings; reset per model
// =============================================================================
void testPerModelMemory() {
    std::cout << "\n--- Per-model memory & reset (issue #68) ---\n";
    using dsp::circuits::RigPreset;
    using dsp::circuits::PedalType;
    auto value = [](VintampedAudioProcessor& p, const char* id) { return p.getAPVTS().getRawParameterValue(id)->load(); };
    auto set = [](VintampedAudioProcessor& p, const char* id, float v) {
        auto* x = p.getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
    auto near = [](float a, float b) { return std::abs(a - b) < 1e-5f; };
    auto amp = [&](VintampedAudioProcessor& p, RigPreset r) { set(p, "rig_preset", float(int(r))); };
    auto pedal = [&](VintampedAudioProcessor& p, PedalType t) { set(p, "pedal_type", float(int(t))); };

    auto p = std::make_unique<VintampedAudioProcessor>();
    const auto bf = dsp::circuits::getPresetConfig(RigPreset::Blackface65);
    reportResult("Fresh instance starts at the active amp's factory settings",
                 near(value(*p, "reverb_mix"), bf.reverbMix) && near(value(*p, "master"), bf.powerampMaster));

    // Bassman Gain 8 -> AC30 -> Bassman: gain is 8 again.
    amp(*p, RigPreset::Tweed59);
    set(*p, "gain", 0.8f); set(*p, "treble", 0.31f); set(*p, "cab_type", 2.0f); set(*p, "bassman_ground", 1.0f);
    // An active pedal with its own settings: amp switching must not touch it.
    pedal(*p, PedalType::GreenOD9);
    set(*p, "pedal_drive", 0.9f); set(*p, "pedal_level", 0.6f); set(*p, "pedal_ts9_mod", 1.0f); set(*p, "pedal_bypass", 0.0f);
    amp(*p, RigPreset::ClassA30Chime);
    const auto ac = dsp::circuits::getPresetConfig(RigPreset::ClassA30Chime);
    reportResult("First visit of an amp loads its factory settings",
                 near(value(*p, "gain"), ac.gain) && near(value(*p, "cab_type"), float(int(ac.cab))));
    set(*p, "gain", 0.2f);
    amp(*p, RigPreset::BritLeadHighGain);
    set(*p, "jcm800_model", float(plugin_amp::kBritLead2203));
    amp(*p, RigPreset::Tweed59);
    reportResult("Bassman Gain 8 -> AC30 -> Bassman restores gain 8",
                 near(value(*p, "gain"), 0.8f) && near(value(*p, "treble"), 0.31f) &&
                 near(value(*p, "cab_type"), 2.0f) && near(value(*p, "bassman_ground"), 1.0f));
    reportResult("Amp switches leave the pedal unchanged",
                 near(value(*p, "pedal_type"), float(int(PedalType::GreenOD9))) && near(value(*p, "pedal_drive"), 0.9f) &&
                 near(value(*p, "pedal_level"), 0.6f) && near(value(*p, "pedal_ts9_mod"), 1.0f) && near(value(*p, "pedal_bypass"), 0.0f));
    amp(*p, RigPreset::ClassA30Chime);
    reportResult("AC30 shows its own last settings", near(value(*p, "gain"), 0.2f));
    amp(*p, RigPreset::BritLeadHighGain);
    reportResult("JCM800 keeps its model switch (2203)", near(value(*p, "jcm800_model"), float(plugin_amp::kBritLead2203)));
    amp(*p, RigPreset::Tweed59);

    // TS9 Drive 9 -> Fuzz Face (own values) -> TS9: drive is 9 again.
    const float gainBefore = value(*p, "gain");
    pedal(*p, PedalType::RoundFuzzGe);
    reportResult("First visit of a pedal loads its factory settings",
                 near(value(*p, "pedal_drive"), 0.5f) && near(value(*p, "pedal_ts9_mod"), 0.0f));
    set(*p, "pedal_drive", 0.15f);
    pedal(*p, PedalType::TrebleBooster);
    reportResult("Treble Booster starts at its one-wiper form (level 1)", near(value(*p, "pedal_level"), 1.0f));
    pedal(*p, PedalType::GreenOD9);
    reportResult("TS9 Drive 9 -> Fuzz Face -> TS9 restores drive 9",
                 near(value(*p, "pedal_drive"), 0.9f) && near(value(*p, "pedal_level"), 0.6f) && near(value(*p, "pedal_ts9_mod"), 1.0f));
    reportResult("Pedal switches leave the amp unchanged",
                 near(value(*p, "gain"), gainBefore) && near(value(*p, "rig_preset"), float(int(RigPreset::Tweed59))));
    pedal(*p, PedalType::None);
    pedal(*p, PedalType::RoundFuzzGe);
    reportResult("Pedal memory survives a detour over None", near(value(*p, "pedal_drive"), 0.15f));
    pedal(*p, PedalType::GreenOD9);

    // Reset only touches the active model.
    p->resetActivePedal();
    reportResult("Pedal reset sets the active pedal to factory",
                 near(value(*p, "pedal_drive"), 0.5f) && near(value(*p, "pedal_ts9_mod"), 0.0f) && near(value(*p, "pedal_bypass"), 0.0f));
    p->resetActiveAmp();
    const auto tw = dsp::circuits::getPresetConfig(RigPreset::Tweed59);
    reportResult("Amp reset sets the active amp to factory",
                 near(value(*p, "gain"), tw.gain) && near(value(*p, "cab_type"), float(int(tw.cab))) && near(value(*p, "bassman_ground"), 0.0f));
    float remembered = 0.0f;
    reportResult("Reset keeps the other models' memories",
                 p->getModelMemory().rememberedAmpValue(int(RigPreset::ClassA30Chime), "gain", remembered) && near(remembered, 0.2f) &&
                 p->getModelMemory().rememberedPedalValue(int(PedalType::RoundFuzzGe), "pedal_drive", remembered) && near(remembered, 0.15f));

    // Save/load restores all memories and the active selection.
    set(*p, "gain", 0.66f); set(*p, "pedal_drive", 0.77f);
    juce::MemoryBlock saved; p->getStateInformation(saved);
    auto q = std::make_unique<VintampedAudioProcessor>();
    amp(*q, RigPreset::BritLeadHighGain); pedal(*q, PedalType::YellowAsymOD); set(*q, "gain", 0.11f);
    q->setStateInformation(saved.getData(), int(saved.getSize()));
    reportResult("Loading restores the active amp, pedal and their values exactly",
                 near(value(*q, "rig_preset"), float(int(RigPreset::Tweed59))) && near(value(*q, "pedal_type"), float(int(PedalType::GreenOD9))) &&
                 near(value(*q, "gain"), 0.66f) && near(value(*q, "pedal_drive"), 0.77f));
    amp(*q, RigPreset::ClassA30Chime); pedal(*q, PedalType::RoundFuzzGe);
    reportResult("Loading restores the memories of the other models",
                 near(value(*q, "gain"), 0.2f) && near(value(*q, "pedal_drive"), 0.15f));
    amp(*q, RigPreset::Tweed59); pedal(*q, PedalType::GreenOD9);
    reportResult("Loaded active model keeps its values after a round trip",
                 near(value(*q, "gain"), 0.66f) && near(value(*q, "pedal_drive"), 0.77f));

    // A project saved before #68 has no memory: active models take the loaded values,
    // every other model starts at its factory settings.
    {
        std::unique_ptr<juce::XmlElement> xml(juce::AudioProcessor::getXmlFromBinary(saved.getData(), int(saved.getSize())));
        if (auto* mem = xml->getChildByName(plugin_memory::ModelMemory::kNodeType)) xml->removeChildElement(mem, true);
        juce::MemoryBlock legacy; juce::AudioProcessor::copyXmlToBinary(*xml, legacy);
        auto r = std::make_unique<VintampedAudioProcessor>();
        r->setStateInformation(legacy.getData(), int(legacy.getSize()));
        const bool active = near(value(*r, "gain"), 0.66f) && near(value(*r, "pedal_drive"), 0.77f);
        amp(*r, RigPreset::ClassA30Chime); pedal(*r, PedalType::RoundFuzzGe);
        reportResult("Old project without memory loads; others start at factory",
                     active && near(value(*r, "gain"), ac.gain) && near(value(*r, "pedal_drive"), 0.5f));
    }

    // An automated switch renders with the new model's remembered controls before the
    // message thread loads them, exactly like the same switch made in the menu.
    {
        auto render = [&](bool fromAudioThread) {
            auto q = std::make_unique<VintampedAudioProcessor>();
            q->setPlayConfigDetails(1, 2, 48000, 128);
            q->prepareToPlay(48000, 128);
            amp(*q, RigPreset::BritLeadHighGain); set(*q, "gain", 0.9f); set(*q, "cab_type", 1.0f); set(*q, "master", 0.3f);
            pedal(*q, PedalType::GreenOD9); set(*q, "pedal_drive", 0.85f); set(*q, "pedal_bypass", 0.0f);
            pedal(*q, PedalType::YellowAsymOD); set(*q, "pedal_drive", 0.1f);
            amp(*q, RigPreset::Blackface65); set(*q, "gain", 0.2f);
            auto switchBoth = [&] { amp(*q, RigPreset::BritLeadHighGain); pedal(*q, PedalType::GreenOD9); };
            if (fromAudioThread) { std::thread t(switchBoth); t.join(); } else { switchBoth(); }
            juce::AudioBuffer<float> b(2, 128); juce::MidiBuffer m; std::vector<float> out;
            for (int blk = 0; blk < 40; ++blk) {
                for (int i = 0; i < 128; ++i) {
                    const float x = 0.3f * std::sin(2.0f * 3.14159265f * 196.0f * float(blk * 128 + i) / 48000.0f);
                    b.setSample(0, i, x); b.setSample(1, i, x);
                }
                q->processBlock(b, m);
                for (int i = 0; i < 128; ++i) out.push_back(b.getSample(0, i));
            }
            const bool stillPending = fromAudioThread ? !near(value(*q, "gain"), 0.9f) : true;
            q->releaseResources();
            return std::pair{out, stillPending};
        };
        const auto [viaMenu, unused] = render(false);
        const auto [viaAutomation, pending] = render(true);
        double diff = 0.0, ref = 0.0;
        for (size_t i = 0; i < viaMenu.size(); ++i) {
            diff = std::max(diff, double(std::abs(viaMenu[i] - viaAutomation[i])));
            ref = std::max(ref, double(std::abs(viaMenu[i])));
        }
        juce::ignoreUnused(unused);
        reportResult("Automated switch renders with the remembered amp and pedal controls",
                     pending && ref > 1e-4 && diff < 1e-4 * ref, "max diff " + std::to_string(diff) + ", peak " + std::to_string(ref));
    }

    // Host switches the pedal/amp and automates a control before the message thread
    // runs: the automated value belongs to the incoming model (Codex review #70).
    {
        auto r = std::make_unique<VintampedAudioProcessor>();
        pedal(*r, PedalType::GreenOD9); set(*r, "pedal_drive", 0.9f);
        amp(*r, RigPreset::ClassA30Chime); set(*r, "gain", 0.7f);
        std::thread host([&] {
            pedal(*r, PedalType::YellowAsymOD); set(*r, "pedal_drive", 0.2f);
            amp(*r, RigPreset::BritLeadHighGain); set(*r, "master", 0.33f);
        });
        host.join();
        r->flushPendingModelSwitch();
        float remembered = 0.0f;
        reportResult("Control automated after a deferred pedal switch stays with the new pedal",
                     near(value(*r, "pedal_drive"), 0.2f) &&
                     r->getModelMemory().rememberedPedalValue(int(PedalType::GreenOD9), "pedal_drive", remembered) && near(remembered, 0.9f));
        const auto britLead = dsp::circuits::getPresetConfig(RigPreset::BritLeadHighGain);
        reportResult("Control automated after a deferred amp switch stays with the new amp",
                     near(value(*r, "master"), 0.33f) && near(value(*r, "gain"), britLead.gain) &&
                     r->getModelMemory().rememberedAmpValue(int(RigPreset::ClassA30Chime), "gain", remembered) && near(remembered, 0.7f) &&
                     r->getModelMemory().rememberedAmpValue(int(RigPreset::ClassA30Chime), "master", remembered) &&
                     near(remembered, dsp::circuits::getPresetConfig(RigPreset::ClassA30Chime).powerampMaster));
        // A -> B -> A before the message thread runs: nothing is saved or loaded.
        set(*r, "pedal_drive", 0.44f);
        std::thread back([&] { pedal(*r, PedalType::BritBluesOD); pedal(*r, PedalType::YellowAsymOD); });
        back.join();
        r->flushPendingModelSwitch();
        reportResult("Switch away and back before the message thread keeps the controls",
                     near(value(*r, "pedal_drive"), 0.44f) &&
                     !r->getModelMemory().rememberedPedalValue(int(PedalType::BritBluesOD), "pedal_drive", remembered));
    }

    // Switching via host automation on a non-message thread is applied later on the
    // message thread, never inside processBlock().
    {
        auto r = std::make_unique<VintampedAudioProcessor>();
        r->setPlayConfigDetails(1, 2, 48000.0, 128); r->prepareToPlay(48000.0, 128);
        amp(*r, RigPreset::Tweed59); set(*r, "gain", 0.8f); amp(*r, RigPreset::Blackface65);
        std::thread host([&] { amp(*r, RigPreset::Tweed59); });
        host.join();
        juce::AudioBuffer<float> buffer(2, 128); juce::MidiBuffer midi; buffer.clear();
        r->processBlock(buffer, midi);
        const bool untouchedByAudio = !near(value(*r, "gain"), 0.8f);
        r->flushPendingModelSwitch();
        reportResult("Automated amp switch loads memory on the message thread only",
                     untouchedByAudio && near(value(*r, "gain"), 0.8f));
        r->releaseResources();
    }
}

} // namespace


// LEVEL MATCH in the real processor: switching it changes the output by the amp's trim.
void testLevelMatchInPlugin() {
    std::cout << "\n--- Level match in the plugin (#108) ---\n";
    auto run = [](int rig, bool match, float gain) {
        auto p = std::make_unique<VintampedAudioProcessor>();
        p->setPlayConfigDetails(1, 2, 48000, 128);
        p->prepareToPlay(48000, 128);
        auto set = [&](const char* id, float v) { auto* x = p->getAPVTS().getParameter(id); x->setValueNotifyingHost(x->convertTo0to1(v)); };
        juce::AudioBuffer<float> buffer(2, 128);
        juce::MidiBuffer midi;
        set("rig_preset", float(rig));
        for (int k = 0; k < 4; ++k) { buffer.clear(); p->processBlock(buffer, midi); }
        set("level_match", match ? 1.f : 0.f);
        set("gain", gain);
        double s = 0; int n = 0;
        for (int k = 0; k < 375; ++k) {
            for (int i = 0; i < 128; ++i)
                buffer.setSample(0, i, float(0.1 * std::sin(2 * juce::MathConstants<double>::pi * 196.0 * (k * 128 + i) / 48000.0)));
            buffer.clear(1, 0, 128);
            p->processBlock(buffer, midi);
            if (k > 200) for (int i = 0; i < 128; ++i) { s += double(buffer.getSample(0, i)) * buffer.getSample(0, i); ++n; }
        }
        return 10 * std::log10(s / n + 1e-30);
    };
    for (int rig : {0, 1, 5}) {
        const double on = run(rig, true, 1.f), off = run(rig, false, 1.f);
        const double trim = dsp::circuits::RigManager::levelMatchDb(static_cast<dsp::circuits::RigPreset>(rig));
        reportResult("LEVEL MATCH raises amp " + std::to_string(rig) + " by its trim (" + std::to_string(on - off) + " dB vs " + std::to_string(trim) + ")",
                     std::abs(on - off - trim) < 0.5);
    }
}

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    std::cout << "====================================================\n";
    std::cout << "  VINTAMPED - UI & SMART PRESETS TEST SUITE    \n";
    std::cout << "====================================================\n";

    try {
        std::cout << "Running testSmartPresetDefaults()..." << std::endl;
        testSmartPresetDefaults();
        std::cout << "testSmartPresetDefaults() done." << std::endl;

        std::cout << "Running testAmpSelectionWithoutCustom()..." << std::endl;
        testAmpSelectionWithoutCustom();
        testBritLeadInputJack();
        testTweedAlwaysRuns();
        testLegacyStateMigration();
        testNeutralNamesKeepSavedState();
        testLegalNoticeVisible();
        testGroupedMenusKeepIndices();
        std::cout << "testAmpSelectionWithoutCustom() done." << std::endl;

        std::cout << "Running testAPVTSStateSaveRestore()..." << std::endl;
        testAPVTSStateSaveRestore();
        testRestoredControlsSurviveAudio();
        testTrebleBoosterOriginalControlAndRelease();
        testOriginalDualChannels();
        testAmpChangeKeepsPedal();
        testPerModelMemory();
        testLevelMatchInPlugin();
        std::cout << "testAPVTSStateSaveRestore() done." << std::endl;

        std::cout << "Running testPedalBypassParameterAndState()..." << std::endl;
        testPedalBypassParameterAndState();
        std::cout << "testPedalBypassParameterAndState() done." << std::endl;

        std::cout << "Running testContextualLabelsAndStyling()..." << std::endl;
        testContextualLabelsAndStyling();
        std::cout << "testContextualLabelsAndStyling() done." << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Exception in tests: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "\n====================================================\n";
    std::cout << "  UI & PRESETS SUMMARY: " << g_passedTests << " PASSED, "
              << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
