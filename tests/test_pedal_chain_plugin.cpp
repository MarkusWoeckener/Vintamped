// Pedal chain in the plugins (issue #162): parameters, saved projects, per-slot memory and
// reset, signal order and the chain strip of the editor. The circuits' coupling is tested in
// test_pedal_chain.cpp.
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using dsp::circuits::PedalType;
using plugin_edition::Edition;

namespace {

int g_failed = 0;
int g_passed = 0;

void report(const std::string& name, bool ok, const std::string& msg = "") {
    (ok ? g_passed : g_failed)++;
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", name.c_str(), msg.empty() ? "" : " - ", msg.c_str());
}

using Plugin = std::unique_ptr<VintampedAudioProcessor>;
Plugin make(Edition edition) { return std::make_unique<VintampedAudioProcessor>(edition); }

void set(VintampedAudioProcessor& p, const juce::String& id, float value) {
    auto* param = p.getAPVTS().getParameter(id);
    if (param == nullptr) { report("parameter " + id.toStdString() + " exists", false); return; }
    param->setValueNotifyingHost(param->convertTo0to1(value));
    p.flushPendingModelSwitch();
}
void setType(VintampedAudioProcessor& p, int slot, PedalType type) {
    set(p, plugin_memory::slotParamId(slot, "pedal_type"), static_cast<float>(type));
}
float get(VintampedAudioProcessor& p, const juce::String& id) { return p.getAPVTS().getRawParameterValue(id)->load(); }
bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }

bool isChainParam(const juce::String& id) {
    return id == "pedal_order" || (id.startsWith("pedal") && !id.startsWith("pedal_"));
}

std::vector<float> render(VintampedAudioProcessor& p, int blocks = 60) {
    constexpr int kBlock = 128;
    p.setPlayConfigDetails(1, 2, 48000.0, kBlock);
    p.prepareToPlay(48000.0, kBlock);
    juce::AudioBuffer<float> buffer(2, kBlock);
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (int b = 0; b < blocks; ++b) {
        buffer.clear();
        for (int i = 0; i < kBlock; ++i) {
            const double t = (b * kBlock + i) / 48000.0;
            buffer.setSample(0, i, static_cast<float>(0.2 * std::sin(1036.0 * t) * std::exp(-3.0 * t)));
        }
        p.processBlock(buffer, midi);
        for (int i = 0; i < kBlock; ++i) out.push_back(buffer.getSample(0, i));
    }
    return out;
}

/// The state as a version with one pedal slot saved it.
juce::MemoryBlock withoutChain(const juce::MemoryBlock& state) {
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    for (auto* child = xml->getFirstChildElement(); child != nullptr;) {
        auto* next = child->getNextElement();
        if (isChainParam(child->getStringAttribute("id"))) xml->removeChildElement(child, true);
        child = next;
    }
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary(*xml, old);
    return old;
}
void load(VintampedAudioProcessor& p, const juce::MemoryBlock& state) {
    p.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    p.flushPendingModelSwitch();
}

void testParameters(Edition edition, const std::string& tag) {
    const auto p = make(edition);
    int firstChain = -1, lastChain = -1, lastOther = -1, firstPot = 1 << 20, lastPot = -1, phase = -1, vibe = -1, chain = 0, base = 0;
    for (auto* parameter : p->getParameters()) {
        const auto id = dynamic_cast<juce::RangedAudioParameter*>(parameter)->getParameterID();
        const int index = parameter->getParameterIndex();
        if (isChainParam(id)) { ++chain; if (firstChain < 0) firstChain = index; lastChain = index; }
        else if (id == "pedal_phase_version") phase = index;
        else if (id == "pedal_vibe_mode") vibe = index;
        else if (id == "pedal_bass" || id == "pedal_middle") firstPot = std::min(firstPot, index);
        else lastOther = index;
        if (id.startsWith("pedal_") && !isChainParam(id)) ++base;
        if (id.endsWith("_bass") || id.endsWith("_middle")) if (id.startsWith("pedal")) lastPot = index;
    }
    report(tag + "chain parameters follow the existing ones (host numbering unchanged)", firstChain > lastOther);
    report(tag + "the BASS and MIDDLE pots of slot 1 follow the first chain parameters", firstPot > firstChain && firstPot < (1 << 20), std::to_string(firstPot) + ", chain " + std::to_string(firstChain) + " to " + std::to_string(lastChain));
    report(tag + "the Orange Phase version follows the pots of every slot", phase == lastPot + 1, std::to_string(phase));
    report(tag + "the Photo Vibe mode follows the Orange Phase version of every slot", vibe == phase + plugin_memory::kNumPedalSlots, std::to_string(vibe));
    report(tag + "every control exists in every slot", chain == 3 * base + 1 && base == static_cast<int>(plugin_memory::kPedalParams.size()) + 2,
           std::to_string(base) + " per slot, " + std::to_string(chain) + " new");
    report(tag + "chain parameters can be automated", [&] {
        for (auto* parameter : p->getParameters()) if (!parameter->isAutomatable()) return false;
        return true;
    }());
}

void testOldProject(Edition edition, const std::string& tag) {
    const auto source = make(edition);
    setType(*source, 0, PedalType::GreenOD9);
    set(*source, "pedal_drive", 0.81f);
    setType(*source, 0, PedalType::RoundFuzzGe);
    set(*source, "pedal_drive", 0.63f);
    juce::MemoryBlock state;
    source->getStateInformation(state);

    // Loaded into an instance whose chain is full and reordered.
    const auto target = make(edition);
    for (int k = 0; k < 4; ++k) setType(*target, k, PedalType::SustainFuzz);
    set(*target, "pedal3_bypass", 1.0f);
    set(*target, "pedal_order", 17.0f);
    load(*target, withoutChain(state));
    bool empty = true;
    for (int k = 1; k < 4; ++k)
        empty &= get(*target, plugin_memory::slotParamId(k, "pedal_type")) == 0.0f &&
                 get(*target, plugin_memory::slotParamId(k, "pedal_bypass")) == 0.0f;
    report(tag + "project with one pedal loads into slot 1",
           get(*target, "pedal_type") == static_cast<float>(PedalType::RoundFuzzGe) && near(get(*target, "pedal_drive"), 0.63f));
    report(tag + "slots 2 to 4 are empty, order 1-2-3-4", empty && get(*target, "pedal_order") == 0.0f);
    float remembered = -1.0f;
    report(tag + "its remembered pedal settings stay",
           target->getModelMemory().rememberedPedalValue(static_cast<int>(PedalType::GreenOD9), "pedal_drive", remembered) && near(remembered, 0.81f));
    report(tag + "it renders bit-identical", render(*source) == render(*target));
}

void testSaveMemoryReset(Edition edition, const std::string& tag) {
    const auto p = make(edition);
    setType(*p, 0, PedalType::GreenOD9);
    set(*p, "pedal_drive", 0.11f);
    setType(*p, 1, PedalType::GreenOD9);
    set(*p, "pedal2_drive", 0.92f);
    setType(*p, 1, PedalType::OrangeDist);
    set(*p, "pedal2_drive", 0.33f);
    setType(*p, 3, PedalType::BritBluesOD);
    set(*p, "pedal4_bb_version", 1.0f);
    set(*p, "pedal4_bypass", 1.0f);
    set(*p, "pedal_order", 9.0f);
    report(tag + "slots do not share controls", near(get(*p, "pedal_drive"), 0.11f) && near(get(*p, "pedal2_drive"), 0.33f));

    juce::MemoryBlock state;
    p->getStateInformation(state);
    const auto q = make(edition);
    load(*q, state);
    bool same = true;
    for (auto* parameter : p->getParameters()) {
        const auto id = dynamic_cast<juce::RangedAudioParameter*>(parameter)->getParameterID();
        same &= near(get(*p, id), get(*q, id));
    }
    report(tag + "the chain and its order are saved and restored", same && get(*q, "pedal_order") == 9.0f);

    setType(*q, 1, PedalType::GreenOD9);
    report(tag + "each slot remembers its own pedal settings",
           near(get(*q, "pedal2_drive"), 0.92f) && near(get(*q, "pedal_drive"), 0.11f));
    q->resetActivePedal(1);
    q->flushPendingModelSwitch();
    const float factory = plugin_memory::pedalFactoryValue(PedalType::GreenOD9, "pedal_drive");
    report(tag + "reset acts on its slot only",
           near(get(*q, "pedal2_drive"), factory) && near(get(*q, "pedal_drive"), 0.11f) && get(*q, "pedal4_bb_version") == 1.0f);
}

void testOrder(Edition edition, const std::string& tag) {
    const auto rig = [&](PedalType first, PedalType second, float order) {
        auto p = make(edition);
        setType(*p, 0, first);
        setType(*p, 1, second);
        set(*p, "pedal_order", order);
        return render(*p);
    };
    const auto a = rig(PedalType::GreenOD9, PedalType::RoundFuzzGe, 0.0f);
    const auto b = rig(PedalType::RoundFuzzGe, PedalType::GreenOD9, 6.0f); // 2-1-3-4
    const auto c = rig(PedalType::GreenOD9, PedalType::RoundFuzzGe, 6.0f);
    report(tag + "order parameter equals the pedals placed in that order", a == b);
    report(tag + "swapping two pedals changes the sound", a != c);
}

juce::MouseEvent mouse(juce::Component& c, juce::Point<float> at, juce::Point<float> down) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
            1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, 1, at != down};
}

void testEditor(Edition edition, const std::string& tag) {
    const auto p = make(edition);
    setType(*p, 0, PedalType::GreenOD9);
    setType(*p, 1, PedalType::TrebleBooster);
    setType(*p, 2, PedalType::BritBluesOD);
    set(*p, "pedal2_drive", 0.4f);
    set(*p, "pedal3_drive", 0.7f);
    auto editor = std::make_unique<VintampedAudioProcessorEditor>(*p);
    auto& strip = editor->getPedalChainStrip();
    strip.refresh();
    const auto drag = [&](juce::Point<float> from, juce::Point<float> to) {
        strip.mouseDown(mouse(strip, from, from));
        if (to != from) strip.mouseDrag(mouse(strip, to, from));
        strip.mouseUp(mouse(strip, to, from));
        p->flushPendingModelSwitch();
    };
    const auto values = [&] {
        std::vector<float> v;
        for (auto* parameter : p->getParameters()) v.push_back(parameter->getValue());
        return v;
    };

    const auto before = values();
    for (const int pos : {1, 2, 3, 0, 2}) drag(strip.tileBounds(pos).getCentre(), strip.tileBounds(pos).getCentre());
    report(tag + "clicking a pedal selects it", editor->getSelectedPedalSlot() == 2 && editor->getCurrentPedalType() == PedalType::BritBluesOD);
    report(tag + "selecting pedals changes no parameter", values() == before);

    editor->getPedalToneSlider().setValue(0.9, juce::sendNotificationSync);
    report(tag + "the knobs act on the selected slot", near(get(*p, "pedal3_tone"), 0.9f) && !near(get(*p, "pedal_tone"), 0.9f));
    editor->selectPedalSlot(1);
    editor->getTrebleBoosterBoostSlider().setValue(0.3, juce::sendNotificationSync);
    report(tag + "the Treble Booster knob acts on the selected slot",
           near(get(*p, "pedal2_drive") * get(*p, "pedal2_level"), 0.3f) && near(get(*p, "pedal3_drive"), 0.7f));

    drag(strip.lampBounds(0).getCentre(), strip.lampBounds(0).getCentre());
    report(tag + "clicking the lamp switches the pedal", get(*p, "pedal_bypass") == 1.0f && editor->getSelectedPedalSlot() == 1);
    drag(strip.tileBounds(2).getCentre(), strip.tileBounds(0).getCentre());
    report(tag + "dragging a pedal changes the order",
           dsp::circuits::pedal_order::fromIndex(static_cast<int>(get(*p, "pedal_order"))) == dsp::circuits::pedal_order::Order{2, 0, 1, 3});
    drag(strip.tileBounds(0).getCentre(), strip.tileBounds(0).getCentre());
    report(tag + "the first pedal is now slot 3", editor->getSelectedPedalSlot() == 2);

    editor.reset();
    editor = std::make_unique<VintampedAudioProcessorEditor>(*p);
    report(tag + "reopening the editor shows the same slot", editor->getSelectedPedalSlot() == 2 && editor->getCurrentPedalType() == PedalType::BritBluesOD);
}

} // namespace

int main() {
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    for (const auto edition : {Edition::Full, Edition::Pedals}) {
        const std::string tag = edition == Edition::Full ? "Vintamped: " : "Pedals: ";
        testParameters(edition, tag);
        testOldProject(edition, tag);
        testSaveMemoryReset(edition, tag);
        testOrder(edition, tag);
        testEditor(edition, tag);
    }
    std::printf("SUMMARY: %d PASSED, %d FAILED\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
