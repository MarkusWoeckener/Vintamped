#include "ReleaseInfo.h"
#include "BuildInfo.h"
#include "dsp/circuits/RigEnums.h"
#include "dsp/circuits/RigManager.h"
#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <cassert>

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
    for(int rig=0;rig<5;++rig){
        auto source=std::make_unique<WDFGuitarRigAudioProcessor>();prepare(*source);
        set(*source,"rig_preset",float(rig));step(*source);step(*source);
        for(int i=0;i<6;++i) { set(*source,ids[i],values[i]); }
        step(*source);
        juce::MemoryBlock saved;source->getStateInformation(saved);
        for(bool restoreBeforePrepare : {true,false}){
            auto restored=std::make_unique<WDFGuitarRigAudioProcessor>();
            if(restoreBeforePrepare)restored->setStateInformation(saved.getData(),int(saved.getSize()));
            prepare(*restored);
            if(!restoreBeforePrepare)restored->setStateInformation(saved.getData(),int(saved.getSize()));
            step(*restored);step(*restored);
            reportResult("Saved controls survive audio rig "+std::to_string(rig)+(restoreBeforePrepare?" load-first":" prepare-first"),matches(*restored));
            restored->releaseResources();prepare(*restored);step(*restored);step(*restored);
            reportResult("Controls survive audio restart rig "+std::to_string(rig),matches(*restored));
            const int next=(rig+1)%5;set(*restored,"rig_preset",float(next));step(*restored);step(*restored);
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

    auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::Bluesbreaker62);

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

    const auto cfgBB = dsp::circuits::getPresetConfig(dsp::circuits::RigPreset::Bluesbreaker62);
    const bool bbPassed = (std::abs(gainParam->load() - cfgBB.gain) < 0.05f) &&
                          (std::abs(masterParam->load() - cfgBB.powerampMaster) < 0.05f) &&
                          (getChoiceIndex("cab_type") == static_cast<int>(cfgBB.cab));

    reportResult("Bluesbreaker '62 Smart Sweet-Spot Defaults", bbPassed,
                 "Gain=" + std::to_string(cfgBB.gain) + ", Master=" + std::to_string(cfgBB.powerampMaster));

    // 2. Check JCM800 High Gain Defaults
    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::JCM800HighGain);
    const auto cfgJCM = dsp::circuits::getPresetConfig(dsp::circuits::RigPreset::JCM800HighGain);
    const bool jcmPassed = (std::abs(gainParam->load() - cfgJCM.gain) < 0.05f) &&
                           (std::abs(masterParam->load() - cfgJCM.powerampMaster) < 0.05f) &&
                           (getChoiceIndex("cab_type") == static_cast<int>(cfgJCM.cab));

    reportResult("JCM800 High Gain Smart Sweet-Spot Defaults", jcmPassed,
                 "Gain=" + std::to_string(cfgJCM.gain) + ", Master=" + std::to_string(cfgJCM.powerampMaster));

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
// Test 2: Custom Rig Modular Routing Independent Selection
// =============================================================================
void testCustomRigModularRouting() {
    std::cout << "\n--- Test 2: Custom Rig Modular Routing ---\n";

    auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
    auto& apvts = processor->getAPVTS();

    auto setChoice = [&apvts](const char* id, float val) {
        if (auto* param = apvts.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(val));
        }
    };

    // Select Custom mode
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::Custom));

    // Set custom hybrid routing: SD-1 -> AC30 Preamp -> 6L6 Poweramp -> Tweed Cab
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::SD1));
    setChoice("preamp_type", static_cast<float>(dsp::circuits::PreampType::AC30TopBoost));
    setChoice("poweramp_type", static_cast<float>(dsp::circuits::PowerampType::_6L6_45W));
    setChoice("cab_type", static_cast<float>(dsp::circuits::CabType::Tweed4x10));

    // Process a block and verify audio generation (Mono-in -> Stereo-out)
    processor->setPlayConfigDetails(1, 2, 48000.0, 256);
    processor->prepareToPlay(48000.0, 256);

    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;

    for (int b = 0; b < 10; ++b) {
        for (int i = 0; i < 256; ++i) {
            buffer.setSample(0, i, 0.2f * std::sin(2.0 * 3.14159 * 440.0 * (b * 256 + i) / 48000.0));
            buffer.setSample(1, i, 0.0f);
        }
        processor->processBlock(buffer, midi);
    }
    processor->releaseResources();

    float maxSampleL = 0.0f, maxSampleR = 0.0f;
    for (int i = 0; i < 256; ++i) {
        maxSampleL = std::max(maxSampleL, std::abs(buffer.getSample(0, i)));
        maxSampleR = std::max(maxSampleR, std::abs(buffer.getSample(1, i)));
    }

    const bool audioValid = (maxSampleL > 1.0e-5f && maxSampleR > 1.0e-5f);
    reportResult("Custom Hybrid Routing Audio Processing", audioValid,
                 "SD-1 -> AC30 -> 6L6 -> Tweed 4x10 processed cleanly (MaxL=" + std::to_string(maxSampleL) + ", MaxR=" + std::to_string(maxSampleR) + ")");
}

// =============================================================================
// Test 3: APVTS Full Session State Save / Restore (XML Chunk)
// =============================================================================
void testAPVTSStateSaveRestore() {
    std::cout << "\n--- Test 3: APVTS State Save / Restore ---\n";

    juce::MemoryBlock stateBlock;
    {
        auto proc1 = std::make_unique<WDFGuitarRigAudioProcessor>();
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
    auto proc2 = std::make_unique<WDFGuitarRigAudioProcessor>();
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

    auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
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
        auto proc1 = std::make_unique<WDFGuitarRigAudioProcessor>();
        auto* p = proc1->getAPVTS().getParameter("pedal_bypass");
        if (p != nullptr) {
            p->setValueNotifyingHost(1.0f); // Set bypassed
        }
        proc1->getStateInformation(stateBlock);
    }
    assert(stateBlock.getSize() > 0);

    auto proc2 = std::make_unique<WDFGuitarRigAudioProcessor>();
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

    auto processor = std::make_unique<WDFGuitarRigAudioProcessor>();
    auto editor = std::make_unique<WDFGuitarRigAudioProcessorEditor>(*processor);
    auto& apvts = processor->getAPVTS();

    auto setChoice = [&apvts, &editor](const char* id, float val) {
        if (auto* param = apvts.getParameter(id)) {
            param->setValueNotifyingHost(param->convertTo0to1(val));
        }
        editor->updateContextualUI();
    };

    // 1. Test Pedal Contextual Labels
    // TS9: DRIVE / TONE / LEVEL
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::TS9));
    reportResult("TS9 Contextual Labels",
                 editor->getDriveKnobLabel() == "DRIVE" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "LEVEL",
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // SD-1: DRIVE / TONE / LEVEL
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::SD1));
    reportResult("SD-1 Contextual Labels",
                 editor->getDriveKnobLabel() == "DRIVE" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "LEVEL");

    // Bluesbreaker: GAIN / TONE / VOLUME
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::Bluesbreaker));
    reportResult("Bluesbreaker Contextual Labels",
                 editor->getDriveKnobLabel() == "GAIN" &&
                 editor->getToneKnobLabel() == "TONE" &&
                 editor->getLevelKnobLabel() == "VOLUME",
                 editor->getDriveKnobLabel().toStdString() + "/" + editor->getToneKnobLabel().toStdString() + "/" + editor->getLevelKnobLabel().toStdString());

    // Fuzz Face: FUZZ / - / VOLUME
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::FuzzFace));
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

    // 2. Test Preamp Contextual Labels
    // AC30 Top Boost: VOLUME / BASS / CUT / TREBLE (original panel, no master)
    setChoice("preamp_type", static_cast<float>(dsp::circuits::PreampType::AC30TopBoost));
    reportResult("AC30 Cut & Top Boost Contextual Labels",
                 editor->getGainKnobLabel() == "VOLUME" &&   // OS/010: Brilliant/Top Boost channel "Volume" (VR2)
                 editor->getMiddleKnobLabel() == "CUT",
                 "Gain=" + editor->getGainKnobLabel().toStdString() + ", Middle=" + editor->getMiddleKnobLabel().toStdString());

    // Blackface: VOLUME / BASS / MIDDLE / TREBLE
    setChoice("preamp_type", static_cast<float>(dsp::circuits::PreampType::BlackfaceAB763));
    reportResult("Blackface Volume & Tone Contextual Labels",
                 editor->getGainKnobLabel() == "VOLUME" &&
                 editor->getMiddleKnobLabel() == "MIDDLE",
                 "Gain=" + editor->getGainKnobLabel().toStdString() + ", Middle=" + editor->getMiddleKnobLabel().toStdString());

    // JCM800: PRE-AMP / BASS / MIDDLE / TREBLE
    setChoice("preamp_type", static_cast<float>(dsp::circuits::PreampType::JCM800_2203));
    reportResult("JCM800 Pre-Amp Contextual Labels",
                 editor->getGainKnobLabel() == "PRE-AMP" &&
                 editor->getMiddleKnobLabel() == "MIDDLE",
                 "Gain=" + editor->getGainKnobLabel().toStdString() + ", Middle=" + editor->getMiddleKnobLabel().toStdString());

    // 3. Test Authentic Colors & Section Accents
    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::TS9));
    const auto ts9Accent = editor->getPedalSectionAccent();
    reportResult("TS9 Seafoam Accent Color", ts9Accent == juce::Colour(0xff4a7c59));

    setChoice("pedal_type", static_cast<float>(dsp::circuits::PedalType::SD1));
    const auto sd1Accent = editor->getPedalSectionAccent();
    reportResult("SD-1 Warm Yellow Accent Color", sd1Accent == juce::Colour(0xffe5a912));

    setChoice("preamp_type", static_cast<float>(dsp::circuits::PreampType::AC30TopBoost));
    const auto ac30Accent = editor->getPreampSectionAccent();
    reportResult("AC30 Oxblood Maroon Accent Color", ac30Accent == juce::Colour(0xff8a2327));

    // 4. Test Unified Amplifier Chassis Titles & Authentic Badges (Issue 28)
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::Blackface65));
    reportResult("Blackface '65 Unified Amp Title & Subtitle",
                 editor->getAmpSectionTitle() == "2. AMPLIFIER: '65 BLACKFACE DELUXE REVERB" &&
                 editor->getAmpSectionSubtitle().contains("SPRING REVERB"),
                 editor->getAmpSectionTitle().toStdString() + " | " + editor->getAmpSectionSubtitle().toStdString());

    reportResult("Blackface '65 Polished Silver Chassis Accent",
                 editor->getAmpChassisAccent() == juce::Colour(0xffdbe2ec));

    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::AC30Chime));
    reportResult("AC30 '63 Unified Amp Title & Subtitle",
                 editor->getAmpSectionTitle() == "2. AMPLIFIER: '63 AC30 TOP BOOST" &&
                 editor->getAmpSectionSubtitle().contains("CHIME"),
                 editor->getAmpSectionTitle().toStdString() + " | " + editor->getAmpSectionSubtitle().toStdString());

    reportResult("AC30 Deep Oxblood Maroon Chassis Accent",
                 editor->getAmpChassisAccent() == juce::Colour(0xff9a262a));

    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::Bluesbreaker62));
    reportResult("Bluesbreaker '62 Unified Amp Title & Gold Accent",
                 editor->getAmpSectionTitle() == "2. AMPLIFIER: BLUESBREAKER 1962" &&
                 editor->getAmpChassisAccent() == juce::Colour(0xffd4af37));

    processor->applySmartPresetDefaults(dsp::circuits::RigPreset::Bluesbreaker62);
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
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::AC30Chime));
    reportResult("AC30 '63 Oxblood Faceplate & Cream Typography",
                 editor->getAmpBgTop() == juce::Colour(0xff481318) &&
                 editor->getAmpLabelColour() == juce::Colour(0xfff5e6b8) &&
                 editor->getAmpBorderColour() == juce::Colour(0xffcfb53b));

    // JCM800: Brushed brass/gold anodized faceplate, black block font & gold fluted cap
    setChoice("rig_preset", static_cast<float>(dsp::circuits::RigPreset::JCM800HighGain));
    reportResult("JCM800 '81 Anodized Gold Faceplate & Gold Knobs",
                 editor->getAmpBgTop() == juce::Colour(0xffb89642) &&
                 editor->getAmpLabelColour() == juce::Colour(0xff161308) &&
                 editor->getAmpKnobCap() == juce::Colour(0xffd4af37));
}


void testRangemasterOriginalControlAndRelease() {
    auto processor=std::make_unique<WDFGuitarRigAudioProcessor>();
    auto& state=processor->getAPVTS();
    auto set=[&](const char* id,float value){auto* p=state.getParameter(id);p->setValueNotifyingHost(p->convertTo0to1(value));};
    set("pedal_type",5);set("pedal_drive",.4f);set("pedal_level",.6f);
    auto editor=std::make_unique<WDFGuitarRigAudioProcessorEditor>(*processor);
    editor->updateContextualUI();
    auto& boost=editor->getRangemasterBoostSlider();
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
    auto restored=std::make_unique<WDFGuitarRigAudioProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));
    reportResult("Original BOOST survives save and restore",restored->getAPVTS().getRawParameterValue("pedal_drive")->load()*restored->getAPVTS().getRawParameterValue("pedal_level")->load()==1.0f);
    set("pedal_type",4);editor->updateContextualUI();
    visiblePedalKnobs=0;
    for(auto* c:editor->getChildren()) if(auto* slider=dynamic_cast<juce::Slider*>(c))
        if(slider->isVisible() && slider->getSliderStyle()==juce::Slider::RotaryHorizontalVerticalDrag && slider->getX()<editor->getWidth()*0.27f) ++visiblePedalKnobs;
    reportResult("Switching back restores both Fuzz Face knobs",!boost.isVisible() && visiblePedalKnobs==2);
    reportResult("Loaded editor exposes version, git state and build time",editor->getReleaseIdentity().contains(WDF_RELEASE_VERSION) && editor->getReleaseIdentity().contains(juce::String::fromUTF8(wdf::build::gitBranch())) && editor->getReleaseIdentity().contains(juce::String::fromUTF8(wdf::build::gitCommit())) && editor->getReleaseIdentity().contains(juce::String::fromUTF8(wdf::build::buildTime())) && editor->getBuildBadge().contains(juce::String::fromUTF8(wdf::build::gitCommit())));
    const auto report=editor->getImplementationReport();
    reportResult("Progress exposes scope and open components for all ten models",report.contains("Keine Bauteilquote") && report.contains("[OFFEN] Alle Bauteile") && report.contains("Rangemaster") && report.contains("JCM800"));
}

void testOriginalDualChannels() {
    for(int model: {1,2}) {
        auto p=std::make_unique<WDFGuitarRigAudioProcessor>(); auto& state=p->getAPVTS();
        p->applySmartPresetDefaults(static_cast<dsp::circuits::RigPreset>(model));
        auto set=[&](const char* id,float v){auto* a=state.getParameter(id);a->setValueNotifyingHost(a->convertTo0to1(v));};
        set("rig_preset",float(model));set("volume_normal",.73f);set("amp_input",4);
        set("tremolo_speed",.23f);set("tremolo_intensity",.87f);set("tremolo_enabled",1);
        auto e=std::make_unique<WDFGuitarRigAudioProcessorEditor>(*p);e->updateContextualUI();
        int knobs=0;bool master=false,normal=false,jack=false;
        for(auto* c:e->getChildren()) {
            if(auto* k=dynamic_cast<juce::Slider*>(c)) if(k->isVisible() && k->getSliderStyle()==juce::Slider::RotaryHorizontalVerticalDrag && k->getX()>e->getWidth()*.27f)++knobs;
            if(auto* l=dynamic_cast<juce::Label*>(c)) if(l->isVisible()){master|=l->getText()=="MASTER";normal|=l->getText()=="NORMAL VOL"||l->getText()=="LOUDNESS II";}
            if(auto* b=dynamic_cast<juce::ComboBox*>(c)) if(b->isVisible()&&b->getText()=="Normal Low")jack=true;
        }
        reportResult("Dual amp has original amp pots (Bassman 6, Bluesbreaker 8), no extra master, selectable jack "+std::to_string(model),knobs==(model==2?8:6)&&!master&&normal&&jack);
        juce::MemoryBlock saved;p->getStateInformation(saved);
        auto q=std::make_unique<WDFGuitarRigAudioProcessor>();q->setStateInformation(saved.getData(),int(saved.getSize()));q->prepareToPlay(48000,128);
        juce::AudioBuffer<float> audio(2,128);audio.clear();juce::MidiBuffer midi;q->processBlock(audio,midi);
        reportResult("Tremolo controls survive state restore and audio "+std::to_string(model),std::abs(q->getAPVTS().getRawParameterValue("tremolo_speed")->load()-.23f)<1e-6&&std::abs(q->getAPVTS().getRawParameterValue("tremolo_intensity")->load()-.87f)<1e-6&&q->getAPVTS().getRawParameterValue("tremolo_enabled")->load()==1);
        reportResult("Normal volume and jack survive restore and audio "+std::to_string(model),std::abs(q->getAPVTS().getRawParameterValue("volume_normal")->load()-.73f)<1e-6&&q->getAPVTS().getRawParameterValue("amp_input")->load()==4);
    }
}

} // namespace

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - UI & SMART PRESETS TEST SUITE    \n";
    std::cout << "====================================================\n";

    try {
        std::cout << "Running testSmartPresetDefaults()..." << std::endl;
        testSmartPresetDefaults();
        std::cout << "testSmartPresetDefaults() done." << std::endl;

        std::cout << "Running testCustomRigModularRouting()..." << std::endl;
        testCustomRigModularRouting();
        std::cout << "testCustomRigModularRouting() done." << std::endl;

        std::cout << "Running testAPVTSStateSaveRestore()..." << std::endl;
        testAPVTSStateSaveRestore();
        testRestoredControlsSurviveAudio();
        testRangemasterOriginalControlAndRelease();
        testOriginalDualChannels();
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
