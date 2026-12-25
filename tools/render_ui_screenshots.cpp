// Renders the plugin editor for every amp and pedal into PNG files, for UI reviews.
// Usage: render_ui_screenshots <output-dir>   (on Linux run under xvfb-run)
// Also lists every visible label that does not fit its bounds at the default, smallest and
// largest window size, and exits with code 3 if there is one.
#include "dsp/circuits/RigEnums.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#include <functional>
#include <iostream>

// A visible label whose text needs more width than its bounds give is squeezed or cut
// with "..." by the look-and-feel; list those.
static int reportClippedLabels(juce::Component& root, const char* shot) {
    int count = 0;
    std::function<void(juce::Component&)> visit = [&](juce::Component& c) {
        if (&c != &root && !c.isVisible()) return;
        if (auto* label = dynamic_cast<juce::Label*>(&c); label != nullptr && label->getText().isNotEmpty()) {
            const auto area = label->getBorderSize().subtractedFrom(label->getLocalBounds());
            const auto font = label->getFont();
            const int lines = std::max(1, static_cast<int>(area.getHeight() / font.getHeight()));
            // Greedy word wrap at full width (no horizontal squeeze).
            const float width = static_cast<float>(area.getWidth());
            int needed = 1;
            float line = 0.0f;
            bool wordTooWide = false;
            for (const auto& word : juce::StringArray::fromTokens(label->getText(), " \n", "")) {
                const float w = font.getStringWidthFloat(word);
                wordTooWide |= w > width;
                if (line == 0.0f) line = w;
                else if (line + font.getStringWidthFloat(" ") + w <= width) line += font.getStringWidthFloat(" ") + w;
                else { ++needed; line = w; }
            }
            const bool cut = label->getMinimumHorizontalScale() < 1.0f && needed > 1 && lines == 1;
            const bool tooWide = wordTooWide || needed > lines || cut;
            if (tooWide) {
                std::cout << "  CLIPPED [" << shot << "] \"" << label->getText() << "\" text "
                          << font.getStringWidthFloat(label->getText()) << " px, needs " << needed << " line(s), area "
                          << area.getWidth() << "x" << area.getHeight() << " px\n";
                ++count;
            }
        }
        for (auto* child : c.getChildren()) visit(*child);
    };
    visit(root);
    return count;
}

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
    using plugin_edition::Edition;
    struct Shot { const char* name; RigPreset rig; PedalType pedal; Edition edition = Edition::Full; bool chain = false; };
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
        {"amp-brit_lead_pedal-brit_drive", RigPreset::BritLeadHighGain, PedalType::BritDrive},
        {"amp-blackface_pedal-orange_phase", RigPreset::Blackface65, PedalType::OrangePhase},
        {"amp-blackface_pedal-blue_chorus", RigPreset::Blackface65, PedalType::BlueChorus},
        {"amp-blackface_pedal-analog_echo", RigPreset::Blackface65, PedalType::AnalogEcho},
        {"amp-blackface_pedal-red_comp", RigPreset::Blackface65, PedalType::RedComp},
        {"amp-blackface_pedal-photo_vibe", RigPreset::Blackface65, PedalType::PhotoVibe},
        {"amp-blackface_pedal-none", RigPreset::Blackface65, PedalType::None},
        {"amp-class_a15_pedal-none", RigPreset::ClassA15EF86, PedalType::None},
        {"amp-brit_el34_pedal-none", RigPreset::BritEL34_69, PedalType::None},
        {"amp-tweed_1x12_pedal-none", RigPreset::Tweed57_1x12, PedalType::None},
        {"amp-blackface_1x10_pedal-none", RigPreset::Blackface65_1x10, PedalType::None},
        {"amp-blackface_2x12_pedal-none", RigPreset::Blackface65_2x12, PedalType::None},
        {"amp-solid_state_1x10_pedal-none", RigPreset::SolidState85_1x10, PedalType::None},
        {"amp-brit_kt66_head_pedal-none", RigPreset::BritKT66_65, PedalType::None},
        // The separate pedal and amp plugins (issue #139).
        {"pedals-plugin_green_od9", RigPreset::Blackface65, PedalType::GreenOD9, Edition::Pedals},
        {"pedals-plugin_brit_blues_od", RigPreset::Blackface65, PedalType::BritBluesOD, Edition::Pedals},
        {"pedals-plugin_treble_booster", RigPreset::Blackface65, PedalType::TrebleBooster, Edition::Pedals},
        {"pedals-plugin_round_fuzz_ge", RigPreset::Blackface65, PedalType::RoundFuzzGe, Edition::Pedals},
        {"pedals-plugin_gold_od", RigPreset::Blackface65, PedalType::GoldTransparentOD, Edition::Pedals},
        {"pedals-plugin_sustain_fuzz", RigPreset::Blackface65, PedalType::SustainFuzz, Edition::Pedals},
        {"pedals-plugin_brit_drive", RigPreset::Blackface65, PedalType::BritDrive, Edition::Pedals},
        {"pedals-plugin_none", RigPreset::Blackface65, PedalType::None, Edition::Pedals},
        {"amp-plugin_blackface", RigPreset::Blackface65, PedalType::None, Edition::Amp},
        {"amp-plugin_tweed", RigPreset::Tweed59, PedalType::None, Edition::Amp},
        {"amp-plugin_class_a30", RigPreset::ClassA30Chime, PedalType::None, Edition::Amp},
        {"amp-plugin_brit_lead", RigPreset::BritLeadHighGain, PedalType::None, Edition::Amp},
        {"amp-plugin_blackface_2x12", RigPreset::Blackface65_2x12, PedalType::None, Edition::Amp},
        {"amp-plugin_class_a15", RigPreset::ClassA15EF86, PedalType::None, Edition::Amp},
        {"chain-tweed", RigPreset::Tweed59, PedalType::BlackOpDist, Edition::Full, true},
        {"chain-pedals-plugin", RigPreset::Blackface65, PedalType::YellowAsymOD, Edition::Pedals, true},
    };

    // Filled pedal chains (issue #162): slots 2 to 4, order 3-1-2-4, slot 2 off, slot 3 selected.
    int clipped = 0;
    for (const auto& s : shots) {
        VintampedAudioProcessor processor(s.edition);
        auto& apvts = processor.getAPVTS();
        auto set = [&](const char* id, float v) {
            if (auto* p = apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v));
        };
        auto editor = std::make_unique<VintampedAudioProcessorEditor>(processor);
        set("rig_preset", static_cast<float>(s.rig));
        editor->updateContextualUI();
        set("pedal_type", static_cast<float>(s.pedal));
        if (s.chain) {
            set("pedal2_type", static_cast<float>(PedalType::SustainFuzz));
            set("pedal2_bypass", 1.0f);
            set("pedal3_type", static_cast<float>(PedalType::TrebleBooster));
            set("pedal4_type", static_cast<float>(PedalType::OrangeDist));
            set("pedal_order", static_cast<float>(dsp::circuits::pedal_order::toIndex({2, 0, 1, 3})));
            editor->selectPedalSlot(2);
            editor->getPedalChainStrip().refresh();
        }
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
        clipped += reportClippedLabels(*editor, s.name);
        // The window is resizable: labels must also fit at the smallest and largest size.
        const auto* limits = editor->getConstrainer();
        for (const auto size : {juce::Point<int>(limits->getMinimumWidth(), limits->getMinimumHeight()),
                                juce::Point<int>(limits->getMaximumWidth(), limits->getMaximumHeight())}) {
            editor->setSize(size.x, size.y);
            const auto tag = juce::String(s.name) + " @ " + juce::String(size.x) + "x" + juce::String(size.y);
            clipped += reportClippedLabels(*editor, tag.toRawUTF8());
        }
    }
    if (clipped > 0) std::cout << clipped << " label(s) do not fit their bounds\n";
    return clipped > 0 ? 3 : 0;
}
