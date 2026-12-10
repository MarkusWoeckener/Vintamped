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
        {"amp-blackface_pedal-ts9", RigPreset::Blackface65, PedalType::TS9},
        {"amp-tweed_pedal-sd1", RigPreset::Tweed59, PedalType::SD1},
        {"amp-jtm45_pedal-bluesbreaker", RigPreset::Bluesbreaker62, PedalType::Bluesbreaker},
        {"amp-ac30_pedal-treblebooster", RigPreset::AC30Chime, PedalType::TrebleBooster},
        {"amp-jcm800_pedal-fuzzface", RigPreset::JCM800HighGain, PedalType::FuzzFace},
        {"amp-blackface_pedal-none", RigPreset::Blackface65, PedalType::None},
    };

    for (const auto& s : shots) {
        WDFGuitarRigAudioProcessor processor;
        auto& apvts = processor.getAPVTS();
        auto set = [&](const char* id, float v) {
            auto* p = apvts.getParameter(id);
            p->setValueNotifyingHost(p->convertTo0to1(v));
        };
        auto editor = std::make_unique<WDFGuitarRigAudioProcessorEditor>(processor);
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
