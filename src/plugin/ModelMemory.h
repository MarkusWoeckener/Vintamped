#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "AmpModels.h"
#include "dsp/circuits/RigEnums.h"

#include <array>
#include <atomic>
#include <cmath>
#include <string_view>

// Issue #68: every amp and every pedal keeps its own last settings.
//
// The host parameters stay shared (one "gain", one "pedal_drive", ...), so automation
// and old projects keep working: they always act on the active amp / pedal. On a
// switch, the leaving model's values are written to its memory and the new model's
// remembered values (or its factory settings on first use) are loaded. The memory is
// a child of the APVTS state, so it is saved and restored with the project.
//
// Message thread only. Never call from processBlock().
namespace plugin_memory {

/// Controls that belong to an amp (its panel, its built-in reverb and its cabinet).
inline constexpr std::array<const char*, 36> kAmpParams{
    "gain", "bass", "middle", "treble", "presence", "sag_amount", "master",
    "volume_normal", "amp_input", "treble_normal", "bass_normal", "reverb_footswitch",
    "tremolo_speed", "tremolo_intensity", "tremolo_enabled",
    "bassman_power", "bassman_standby_play", "bassman_ground",
    "jcm800_model", "brit_lead_input",
    "cab_type", "reverb_mix",
    "classa30_input", "classa30_normal_volume", "classa30_vibtrem_volume",
    "classa30_vibtrem_speed", "classa30_vibtrem_mode",
    "brilliance", "brit_el34_model",
    "middle_normal", "bright", "bright_normal",
    "classa15_input", "classa15_vibtrem_volume", "classa15_vibtrem_speed", "classa15_vibtrem_mode"};

/// Controls that belong to a pedal. The footswitch (pedal_bypass) is not a pedal
/// setting: it stays as it is when the pedal changes.
inline constexpr std::array<const char*, 7> kPedalParams{
    "pedal_drive", "pedal_tone", "pedal_level", "pedal_ts9_mod", "pedal_bb_version", "pedal_fuzz_version",
    "pedal_sustain_version"};

inline constexpr int kNumPedals = 11; // PedalType::BritBluesOD .. PedalType::SustainFuzz

template <size_t N>
[[nodiscard]] constexpr int indexIn(const std::array<const char*, N>& ids, std::string_view id) noexcept {
    for (size_t i = 0; i < N; ++i) if (std::string_view(ids[i]) == id) return static_cast<int>(i);
    return -1;
}
[[nodiscard]] constexpr int ampParamIndex(std::string_view id) noexcept { return indexIn(kAmpParams, id); }
[[nodiscard]] constexpr int pedalParamIndex(std::string_view id) noexcept { return indexIn(kPedalParams, id); }
/// Forces a parameter index to be resolved (and checked) at compile time.
template <int I> requires (I >= 0) inline constexpr int kIdx = I;

/// Factory setting of one amp control (what applySmartPresetDefaults() used to set).
[[nodiscard]] inline float ampFactoryValue(dsp::circuits::RigPreset amp, std::string_view id) noexcept {
    const auto cfg = dsp::circuits::getPresetConfig(amp);
    if (id == "gain" || id == "volume_normal") return cfg.gain;
    if (id == "bass" || id == "bass_normal") return cfg.bass;
    if (id == "middle" || id == "middle_normal") return cfg.middle;
    if (id == "treble" || id == "treble_normal") return cfg.treble;
    if (id == "presence") return cfg.presence;
    if (id == "sag_amount") return cfg.sag;
    if (id == "master") return cfg.powerampMaster;
    if (id == "amp_input" || id == "brit_lead_input") return 0.0f;
    if (id == "reverb_footswitch") return 1.0f;
    if (id == "tremolo_speed" || id == "tremolo_intensity") return 0.5f;
    // The Vib/Trem of the Class-A 30 and Class-A 15 runs without a footswitch plugged in (SW2 closed).
    if (id == "tremolo_enabled")
        return amp == dsp::circuits::RigPreset::ClassA30Chime || amp == dsp::circuits::RigPreset::ClassA15EF86 ? 1.0f : 0.0f;
    if (id == "classa30_vibtrem_speed" || id == "classa15_vibtrem_speed") return 1.0f; // middle position of SW1
    if (id == "classa30_input" || id == "classa30_normal_volume" || id == "classa30_vibtrem_volume"
        || id == "classa30_vibtrem_mode") return 0.0f;
    if (id == "bassman_power" || id == "bassman_standby_play") return 1.0f;
    if (id == "bassman_ground") return 0.0f;
    if (id == "jcm800_model") return static_cast<float>(plugin_amp::kBritLead2204);
    if (id == "brit_el34_model") return static_cast<float>(plugin_amp::kBritEL341959);
    if (id == "cab_type") return static_cast<float>(cfg.cab);
    if (id == "reverb_mix") return cfg.reverbMix;
    return 0.0f;
}

/// Factory setting of one pedal control: all knobs at noon, mod switches off.
/// The Treble Booster has one BOOST knob that the editor writes as drive with
/// level = 1 (one physical wiper, see PluginEditor), so its level starts at 1.
[[nodiscard]] inline float pedalFactoryValue(dsp::circuits::PedalType pedal, std::string_view id) noexcept {
    if (id == "pedal_level" && pedal == dsp::circuits::PedalType::TrebleBooster) return 1.0f;
    if (id == "pedal_drive" || id == "pedal_tone" || id == "pedal_level") return 0.5f;
    return 0.0f; // pedal_ts9_mod off, pedal_bb_version = production, pedal_fuzz_version = germanium,
                     // pedal_sustain_version = '77
}

class ModelMemory {
public:
    static constexpr const char* kNodeType = "MODEL_MEMORY";

    explicit ModelMemory(juce::AudioProcessorValueTreeState& apvts) : apvts_(apvts) {
        for (size_t i = 0; i < kAmpParams.size(); ++i) ampBoundary_.raw[i] = apvts_.getRawParameterValue(kAmpParams[i]);
        for (size_t i = 0; i < kPedalParams.size(); ++i) pedalBoundary_.raw[i] = apvts_.getRawParameterValue(kPedalParams[i]);
    }

    // ---- Any thread (lock-free), from the processor's parameter listener -----
    // A host may switch the amp/pedal and then automate its controls before the
    // message thread loads the new model. The leaving model's controls are captured
    // at the switch itself, and controls changed afterwards belong to the incoming
    // model: they are neither saved for the old model nor overwritten by the memory.

    /// rig_preset or pedal_type just changed (called before the switch is handled).
    void selectionChanged() {
        // Back on the model that still holds the controls (A -> B -> A before the
        // message thread ran): nothing to save or load, forget the boundary.
        if (activeAmpIndex() != lastAmp_.load(std::memory_order_acquire)) ampBoundary_.capture();
        else ampBoundary_.clear();
        if (activePedalIndex() != lastPedal_.load(std::memory_order_acquire)) pedalBoundary_.capture();
        else pedalBoundary_.clear();
    }

    /// A model control just changed (any thread).
    void controlChanged(const juce::String& id) {
        if (loading_.load(std::memory_order_acquire)) return;
        if (activeAmpIndex() != lastAmp_.load(std::memory_order_acquire)) ampBoundary_.markAutomated(kAmpParams, id);
        if (activePedalIndex() != lastPedal_.load(std::memory_order_acquire)) pedalBoundary_.markAutomated(kPedalParams, id);
    }

    /// True if a control of the incoming (not yet loaded) model was set after the switch.
    [[nodiscard]] bool ampControlAutomated(int index) const noexcept {
        return ampBoundary_.automated[static_cast<size_t>(index)].load(std::memory_order_relaxed);
    }
    [[nodiscard]] bool pedalControlAutomated(int index) const noexcept {
        return pedalBoundary_.automated[static_cast<size_t>(index)].load(std::memory_order_relaxed);
    }

    /// A fresh instance starts with the factory settings of its amp and pedal.
    void loadFactorySettingsForActiveModels() {
        writeFactory(kAmpParams, [amp = activeAmp()](const char* id) { return ampFactoryValue(amp, id); });
        writeFactory(kPedalParams, [p = activePedal()](const char* id) { return pedalFactoryValue(p, id); });
        refreshTargets();
        lastAmp_.store(activeAmpIndex());
        lastPedal_.store(activePedalIndex());
    }

    /// Call before a loaded state replaces the APVTS state: the loaded amp/pedal
    /// become the active ones without storing or loading any memory.
    void adoptLoadedSelection(const juce::ValueTree& loadedState) {
        lastAmp_.store(choiceIn(loadedState, "rig_preset", 0, plugin_amp::kNumAmps - 1));
        lastPedal_.store(choiceIn(loadedState, "pedal_type", 0, kNumPedals));
    }

    /// Call after the loaded state is in place: publishes its memories to the audio thread.
    void loadedStateApplied() { refreshTargets(); }

    /// Compares the selected amp and pedal with the last ones and, where they
    /// changed, saves the leaving model and loads the new one. Idempotent.
    /// The new model is published as "with controls" only after its controls are
    /// set; until then the audio thread takes them from the lock-free targets.
    void syncActiveModels() {
        const int amp = activeAmpIndex();
        if (const int last = lastAmp_.load(); last != amp) {
            if (last >= 0) store(ampKey(last), kAmpParams, ampBoundary_);
            refreshTargets();
            const auto newAmp = plugin_amp::ampFromIndex(amp);
            load(ampKey(amp), kAmpParams, ampBoundary_, [newAmp](const char* id) { return ampFactoryValue(newAmp, id); });
            ampBoundary_.clear();
            lastAmp_.store(amp, std::memory_order_release);
        }
        const int pedal = activePedalIndex();
        if (const int last = lastPedal_.load(); last != pedal) {
            if (last > 0) store(pedalKey(last), kPedalParams, pedalBoundary_);
            refreshTargets();
            if (pedal > 0) {
                const auto newPedal = static_cast<dsp::circuits::PedalType>(pedal);
                load(pedalKey(pedal), kPedalParams, pedalBoundary_, [newPedal](const char* id) { return pedalFactoryValue(newPedal, id); });
            }
            pedalBoundary_.clear();
            lastPedal_.store(pedal, std::memory_order_release);
        }
    }

    /// Resets only the active amp to its factory settings; other amps keep theirs.
    void resetActiveAmp() {
        syncActiveModels();
        const auto amp = activeAmp();
        removeEntry(ampKey(activeAmpIndex()));
        refreshTargets();
        writeFactory(kAmpParams, [amp](const char* id) { return ampFactoryValue(amp, id); });
    }

    /// Resets only the active pedal to its factory settings; other pedals keep theirs.
    void resetActivePedal() {
        syncActiveModels();
        const int pedal = activePedalIndex();
        if (pedal <= 0) return;
        removeEntry(pedalKey(pedal));
        refreshTargets();
        const auto type = static_cast<dsp::circuits::PedalType>(pedal);
        writeFactory(kPedalParams, [type](const char* id) { return pedalFactoryValue(type, id); });
    }

    // ---- Audio thread (lock-free) --------------------------------------------
    // Between a switch (host automation of rig_preset / pedal_type) and the message
    // thread loading the new model's controls, processBlock() runs the new model
    // with the controls it is about to get (its memory, else factory), so the
    // rendered sound does not depend on message-thread timing.

    /// Amp / pedal whose controls the parameters currently hold.
    [[nodiscard]] int ampWithControls() const noexcept { return lastAmp_.load(std::memory_order_acquire); }
    [[nodiscard]] int pedalWithControls() const noexcept { return lastPedal_.load(std::memory_order_acquire); }
    /// Value a model's control gets when that model is selected (index into kAmpParams / kPedalParams).
    [[nodiscard]] float ampTarget(int amp, int index) const noexcept {
        return ampTargets_[static_cast<size_t>(juce::jlimit(0, plugin_amp::kNumAmps - 1, amp))][static_cast<size_t>(index)]
            .load(std::memory_order_relaxed);
    }
    [[nodiscard]] float pedalTarget(int pedal, int index) const noexcept {
        return pedalTargets_[static_cast<size_t>(juce::jlimit(0, kNumPedals, pedal))][static_cast<size_t>(index)]
            .load(std::memory_order_relaxed);
    }

    /// Remembered value of an inactive model, for tests and diagnostics.
    [[nodiscard]] bool rememberedAmpValue(int amp, const char* id, float& value) const {
        return remembered(ampKey(amp), id, value);
    }
    [[nodiscard]] bool rememberedPedalValue(int pedal, const char* id, float& value) const {
        return remembered(pedalKey(pedal), id, value);
    }

private:
    [[nodiscard]] static juce::String ampKey(int amp) { return "AMP_" + juce::String(amp); }
    [[nodiscard]] static juce::String pedalKey(int pedal) { return "PEDAL_" + juce::String(pedal); }

    [[nodiscard]] int choiceIndex(const char* id, int maxIndex) const {
        const auto* raw = apvts_.getRawParameterValue(id);
        const int index = raw != nullptr ? static_cast<int>(std::round(raw->load())) : 0;
        return juce::jlimit(0, maxIndex, index);
    }
    [[nodiscard]] int activeAmpIndex() const { return choiceIndex("rig_preset", plugin_amp::kNumAmps - 1); }
    [[nodiscard]] int activePedalIndex() const { return choiceIndex("pedal_type", kNumPedals); }
    [[nodiscard]] dsp::circuits::RigPreset activeAmp() const { return plugin_amp::ampFromIndex(activeAmpIndex()); }
    [[nodiscard]] dsp::circuits::PedalType activePedal() const {
        return static_cast<dsp::circuits::PedalType>(activePedalIndex());
    }

    static int choiceIn(const juce::ValueTree& state, const char* id, int lo, int hi) {
        const auto p = state.getChildWithProperty("id", id);
        const int v = p.isValid() ? static_cast<int>(std::round(static_cast<float>(p.getProperty("value", 0.0f)))) : 0;
        return juce::jlimit(lo, hi, v);
    }

    juce::ValueTree node() {
        auto n = apvts_.state.getChildWithName(kNodeType);
        if (!n.isValid()) {
            n = juce::ValueTree(kNodeType);
            apvts_.state.appendChild(n, nullptr);
        }
        return n;
    }

    [[nodiscard]] bool remembered(const juce::String& key, const char* id, float& value) const {
        const auto entry = apvts_.state.getChildWithName(kNodeType).getChildWithName(key);
        if (!entry.isValid() || !entry.hasProperty(id)) return false;
        value = static_cast<float>(entry.getProperty(id));
        return true;
    }

    void removeEntry(const juce::String& key) {
        auto n = node();
        if (auto entry = n.getChildWithName(key); entry.isValid()) n.removeChild(entry, nullptr);
    }

    template <size_t N>
    struct Boundary {
        std::array<std::atomic<float>*, N> raw{};
        std::array<std::atomic<float>, N> outgoing{};   // leaving model's controls at the switch
        std::array<std::atomic<bool>, N> automated{};   // set after the switch: incoming model's
        std::atomic<bool> captured{false};

        void capture() {
            if (captured.load(std::memory_order_acquire)) return; // first switch of a pending chain
            for (size_t i = 0; i < N; ++i) {
                outgoing[i].store(raw[i] != nullptr ? raw[i]->load(std::memory_order_relaxed) : 0.0f, std::memory_order_relaxed);
                automated[i].store(false, std::memory_order_relaxed);
            }
            captured.store(true, std::memory_order_release);
        }
        void markAutomated(const std::array<const char*, N>& ids, const juce::String& id) {
            for (size_t i = 0; i < N; ++i)
                if (id == ids[i]) { automated[i].store(true, std::memory_order_relaxed); return; }
        }
        void clear() {
            for (auto& a : automated) a.store(false, std::memory_order_relaxed);
            captured.store(false, std::memory_order_release);
        }
    };

    template <size_t N>
    void store(const juce::String& key, const std::array<const char*, N>& ids, const Boundary<N>& boundary) {
        auto n = node();
        auto entry = n.getChildWithName(key);
        if (!entry.isValid()) {
            entry = juce::ValueTree(key);
            n.appendChild(entry, nullptr);
        }
        const bool captured = boundary.captured.load(std::memory_order_acquire);
        for (size_t i = 0; i < N; ++i) {
            const float v = captured ? boundary.outgoing[i].load(std::memory_order_relaxed)
                                     : (boundary.raw[i] != nullptr ? boundary.raw[i]->load() : 0.0f);
            entry.setProperty(ids[i], v, nullptr);
        }
    }

    template <size_t N, typename Factory>
    void load(const juce::String& key, const std::array<const char*, N>& ids, const Boundary<N>& boundary, Factory factory) {
        const auto entry = node().getChildWithName(key);
        loading_.store(true, std::memory_order_release);
        for (size_t i = 0; i < N; ++i) {
            if (boundary.automated[i].load(std::memory_order_relaxed)) continue; // host already set it
            const char* id = ids[i];
            const float value = entry.isValid() && entry.hasProperty(id)
                ? static_cast<float>(entry.getProperty(id)) : factory(id);
            set(id, value);
        }
        loading_.store(false, std::memory_order_release);
    }

    template <size_t N, typename Factory>
    void writeFactory(const std::array<const char*, N>& ids, Factory factory) {
        for (const char* id : ids) set(id, factory(id));
    }

    void set(const char* id, float value) {
        auto* param = apvts_.getParameter(id);
        if (param == nullptr) return;
        const float normalised = param->convertTo0to1(value);
        if (std::abs(param->getValue() - normalised) < 1.0e-6f) return;
        param->beginChangeGesture();
        param->setValueNotifyingHost(normalised);
        param->endChangeGesture();
    }

    void refreshTargets() {
        const auto n = apvts_.state.getChildWithName(kNodeType);
        auto fill = [&n](auto& table, const juce::String& key, const auto& ids, auto factory) {
            const auto entry = n.getChildWithName(key);
            for (size_t i = 0; i < ids.size(); ++i) {
                const float v = entry.isValid() && entry.hasProperty(ids[i])
                    ? static_cast<float>(entry.getProperty(ids[i])) : factory(ids[i]);
                table[i].store(v, std::memory_order_relaxed);
            }
        };
        for (int a = 0; a < plugin_amp::kNumAmps; ++a) {
            const auto amp = plugin_amp::ampFromIndex(a);
            fill(ampTargets_[static_cast<size_t>(a)], ampKey(a), kAmpParams,
                 [amp](const char* id) { return ampFactoryValue(amp, id); });
        }
        for (int p = 0; p <= kNumPedals; ++p) {
            const auto type = static_cast<dsp::circuits::PedalType>(p);
            fill(pedalTargets_[static_cast<size_t>(p)], pedalKey(p), kPedalParams,
                 [type](const char* id) { return pedalFactoryValue(type, id); });
        }
        std::atomic_thread_fence(std::memory_order_release);
    }

    juce::AudioProcessorValueTreeState& apvts_;
    std::array<std::array<std::atomic<float>, kAmpParams.size()>, plugin_amp::kNumAmps> ampTargets_{};
    std::array<std::array<std::atomic<float>, kPedalParams.size()>, kNumPedals + 1> pedalTargets_{};
    Boundary<kAmpParams.size()> ampBoundary_;
    Boundary<kPedalParams.size()> pedalBoundary_;
    std::atomic<bool> loading_{false};
    std::atomic<int> lastAmp_{-1};
    std::atomic<int> lastPedal_{0};
};

} // namespace plugin_memory
