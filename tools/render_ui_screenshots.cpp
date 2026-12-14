// Renders the plugin editor for every amp and pedal into PNG files, for UI reviews.
// Usage: render_ui_screenshots <output-dir>   (on Linux run under xvfb-run)
#include "dsp/circuits/RigEnums.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#include <iostream>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: render_ui_screenshots <output-dir>\n";
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    outDir.createDirectory();

    using dsp::circuits::PedalType;
    using dsp::circuits::RigPreset;
    struct Shot { const char* name; RigPreset rig; PedalType pedal; };
    // Every amp once and every pedal once.
    const Shot shots[] = {
        {"amp-blackface_pedal-green_od9", RigPreset::Blackface65, PedalType::GreenOD9},
        {"amp-tweed_pedal-yellow_asym_od", RigPreset::Tweed59, PedalType::YellowAsymOD},
        {"amp-brit_kt66_pedal-brit_blues_od", RigPreset::BritKT66_62, PedalType::BritBluesOD},
        {"amp-class_a30_pedal-treblebooster", RigPreset::ClassA30Chime, PedalType::TrebleBooster},
        {"amp-brit_lead_pedal-round_fuzz_ge", RigPreset::BritLeadHighGain, PedalType::RoundFuzzGe},
        {"amp-tweed_1x8_pedal-plus_dist", RigPreset::Tweed58_1x8, PedalType::PlusDist},
        {"amp-blackface_pedal-black_op_dist", RigPreset::Blackface65, PedalType::BlackOpDist},
        {"amp-tweed_pedal-gold_od", RigPreset::Tweed59, PedalType::GoldTransparentOD},
        {"amp-brit_lead_pedal-orange_dist", RigPreset::BritLeadHighGain, PedalType::OrangeDist},
        {"amp-brit_el34_pedal-brit_fuzz_mk2", RigPreset::BritEL34_69, PedalType::BritFuzzMk2},
        {"amp-brit_el34_pedal-sustain_fuzz", RigPreset::BritEL34_69, PedalType::SustainFuzz},
        {"amp-blackface_pedal-none", RigPreset::Blackface65, PedalType::None},
        {"amp-class_a15_pedal-none", RigPreset::ClassA15EF86, PedalType::None},
        {"amp-brit_el34_pedal-none", RigPreset::BritEL34_69, PedalType::None},
        {"amp-tweed_1x12_pedal-none", RigPreset::Tweed57_1x12, PedalType::None},
        {"amp-blackface_1x10_pedal-none", RigPreset::Blackface65_1x10, PedalType::None},
        {"amp-blackface_2x12_pedal-none", RigPreset::Blackface65_2x12, PedalType::None},
    };

    for (const auto& s : shots) {
        VintampedAudioProcessor processor;
        auto& apvts = processor.getAPVTS();
        auto set = [&](const char* id, float v) {
            auto* p = apvts.getParameter(id);
            p->setValueNotifyingHost(p->convertTo0to1(v));
        };
        auto editor = std::make_unique<VintampedAudioProcessorEditor>(processor);
        set("rig_preset", static_cast<float>(s.rig));
        editor->updateContextualUI();
        set("pedal_type", static_cast<float>(s.pedal));
        editor->updateContextualUI();
        editor->resized();

        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
        const auto file = outDir.getChildFile(juce::String(s.name) + ".png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat png;
        if (!out.openedOk() || !png.writeImageToStream(image, out)) {
            std::cerr << "failed to write " << file.getFullPathName() << "\n";
            return 1;
        }
        std::cout << file.getFullPathName() << "\n";
    }
    return 0;
}
