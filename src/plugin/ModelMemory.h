#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "AmpModels.h"
#include "dsp/circuits/PedalChain.h"
#include "dsp/circuits/RigEnums.h"

#include <array>
#include <atomic>
#include <cmath>
#include <string_view>

// Issue #68: every amp and every pedal keeps its own last settings.
//
// The host parameters stay shared (one "gain", one "pedal_drive" per pedal slot, ...), so automation
// and old projects keep working: they always act on the active amp / pedal. On a
// switch, the leaving model's values are written to its memory and the new model's
// remembered values (or its factory settings on first use) are loaded. The memory is
// a child of the APVTS state, so it is saved and restored with the project.
//
// Message thread only. Never call from processBlock().
namespace plugin_memory {

/// Controls that belong to an amp (its panel, its built-in reverb and its cabinet).
inline constexpr std::array<const char*, 32> kAmpParams{
    "gain", "bass", "middle", "treble", "presence", "sag_amount", "master",
    "volume_normal", "amp_input", "treble_normal", "bass_normal", "reverb_footswitch",
    "tremolo_speed", "tremolo_intensity", "tremolo_enabled",
    "bassman_power", "bassman_standby_play", "bassman_ground",
    "jcm800_model", "brit_lead_input",
    "cab_type", "reverb_mix",
    "classa30_input", "classa30_normal_volume", "classa30_vibtrem_volume",
    "classa30_vibtrem_speed", "classa30_vibtrem_mode",
    "brilliance", "brit_el34_model",
    "middle_normal", "bright", "bright_normal"};

/// Controls that belong to a pedal. The footswitch (pedal_bypass) is not a pedal
/// setting: it stays as it is when the pedal changes.
inline constexpr std::array<const char*, 11> kPedalParams{
    "pedal_drive", "pedal_tone", "pedal_level", "pedal_ts9_mod", "pedal_bb_version", "pedal_fuzz_version",
    "pedal_sustain_version", "pedal_bass", "pedal_middle", "pedal_phase_version", "pedal_vibe_mode"};

// Pedal chain (issue #162): the first slot keeps the historical IDs ("pedal_drive"), slots
// 2 to 4 insert their number ("pedal2_drive").
inline constexpr int kNumPedalSlots = dsp::circuits::pedal_order::kSlots;
inline constexpr const char* kPedalOrderParam = "pedal_order";

/// Parameter ID of a slot's control, from the ID of the first slot.
[[nodiscard]] inline juce::String slotParamId(int slot, const char* id) {
    return slot == 0 ? juce::String(id) : "pedal" + juce::String(slot + 1) + juce::String(id).substring(5);
}
/// The same for the pedal controls, without building a string.
[[nodiscard]] inline const std::array<juce::String, kPedalParams.size()>& slotPedalParams(int slot) {
    static const auto table = [] {
        std::array<std::array<juce::String, kPedalParams.size()>, kNumPedalSlots> t;
        for (int k = 0; k < kNumPedalSlots; ++k)
            for (size_t i = 0; i < kPedalParams.size(); ++i) t[static_cast<size_t>(k)][i] = slotParamId(k, kPedalParams[i]);
        return t;
    }();
    return table[static_cast<size_t>(slot)];
}

inline constexpr int kNumPedals = 17; // PedalType::BritBluesOD .. PedalType::PhotoVibe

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
    // The Class-A 30 Vib/Trem runs without a footswitch plugged in (SW2 closed).
    if (id == "tremolo_enabled") return amp == dsp::circuits::RigPreset::ClassA30Chime ? 1.0f : 0.0f;
    if (id == "classa30_vibtrem_speed") return 1.0f; // middle position of SW1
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
/// The Photo Vibe has an audio-taper VOLUME behind a gain of about 2: unity is near 0.9.
[[nodiscard]] inline float pedalFactoryValue(dsp::circuits::PedalType pedal, std::string_view id) noexcept {
    if (id == "pedal_level" && pedal == dsp::circuits::PedalType::TrebleBooster) return 1.0f;
    if (id == "pedal_level" && pedal == dsp::circuits::PedalType::PhotoVibe) return 0.9f;
    if (id == "pedal_drive" || id == "pedal_tone" || id == "pedal_level" ||
        id == "pedal_bass" || id == "pedal_middle") return 0.5f;
    return 0.0f; // pedal_ts9_mod off, pedal_bb_version = production, pedal_fuzz_version = germanium,
                     // pedal_sustain_version = '77, pedal_phase_version = '74, pedal_vibe_mode = chorus
}

class ModelMemory {
public:
    static constexpr const char* kNodeType = "MODEL_MEMORY";

    explicit ModelMemory(juce::AudioProcessorValueTreeState& apvts) : apvts_(apvts) {
        for (size_t i = 0; i < kAmpParams.size(); ++i) ampBoundary_.raw[i] = apvts_.getRawParameterValue(kAmpParams[i]);
        for (int k = 0; k < kNumPedalSlots; ++k) {
            auto& slot = pedalSlots_[static_cast<size_t>(k)];
            slot.type = apvts_.getRawParameterValue(slotParamId(k, "pedal_type"));
            for (size_t i = 0; i < kPedalParams.size(); ++i)
                slot.boundary.raw[i] = apvts_.getRawParameterValue(slotPedalParams(k)[i]);
        }
    }

    // ---- Any thread (lock-free), from the processor's parameter listener -----
    // A host may switch the amp/pedal and then automate its controls before the
    // message thread loads the new model. The leaving model's controls are captured
    // at the switch itself, and controls changed afterwards belong to the incoming
    // model: they are neither saved for the old model nor overwritten by the memory.

    /// rig_preset or the pedal_type of a slot just changed (called before the switch is handled).
    void selectionChanged() {
        // Back on the model that still holds the controls (A -> B -> A before the
        // message thread ran): nothing to save or load, forget the boundary.
        if (activeAmpIndex() != lastAmp_.load(std::memory_order_acquire)) ampBoundary_.capture();
        else ampBoundary_.clear();
        for (auto& slot : pedalSlots_) {
            if (slot.active() != slot.last.load(std::memory_order_acquire)) slot.boundary.capture();
            else slot.boundary.clear();
        }
    }

    /// A model control just changed (any thread).
    void controlChanged(const juce::String& id) {
        if (loading_.load(std::memory_order_acquire)) return;
        if (activeAmpIndex() != lastAmp_.load(std::memory_order_acquire)) ampBoundary_.markAutomated(kAmpParams, id);
        for (int k = 0; k < kNumPedalSlots; ++k) {
            auto& slot = pedalSlots_[static_cast<size_t>(k)];
            if (slot.active() != slot.last.load(std::memory_order_acquire)) slot.boundary.markAutomated(slotPedalParams(k), id);
        }
    }

    /// True if a control of the incoming (not yet loaded) model was set after the switch.
    [[nodiscard]] bool ampControlAutomated(int index) const noexcept {
        return ampBoundary_.automated[static_cast<size_t>(index)].load(std::memory_order_relaxed);
    }
    [[nodiscard]] bool pedalControlAutomated(int index, int slot = 0) const noexcept {
        return pedalSlots_[static_cast<size_t>(slot)].boundary.automated[static_cast<size_t>(index)].load(std::memory_order_relaxed);
    }

    /// A fresh instance starts with the factory settings of its amp and pedal.
    void loadFactorySettingsForActiveModels() {
        writeFactory(kAmpParams, [amp = activeAmp()](const char* id) { return ampFactoryValue(amp, id); });
        for (int k = 0; k < kNumPedalSlots; ++k) writePedalFactory(k);
        refreshTargets();
        lastAmp_.store(activeAmpIndex());
        for (auto& slot : pedalSlots_) slot.last.store(slot.active());
    }

    /// Call before a loaded state replaces the APVTS state: the loaded amp/pedal
    /// become the active ones without storing or loading any memory.
    void adoptLoadedSelection(const juce::ValueTree& loadedState) {
        lastAmp_.store(choiceIn(loadedState, "rig_preset", 0, plugin_amp::kNumAmps - 1));
        for (int k = 0; k < kNumPedalSlots; ++k)
            pedalSlots_[static_cast<size_t>(k)].last.store(choiceIn(loadedState, slotParamId(k, "pedal_type"), 0, kNumPedals));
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
            load(ampKey(amp), kAmpParams, kAmpParams, ampBoundary_, [newAmp](const char* id) { return ampFactoryValue(newAmp, id); });
            ampBoundary_.clear();
            lastAmp_.store(amp, std::memory_order_release);
        }
        for (int k = 0; k < kNumPedalSlots; ++k) syncPedalSlot(k);
    }

    /// Resets only the active amp to its factory settings; other amps keep theirs.
    void resetActiveAmp() {
        syncActiveModels();
        const auto amp = activeAmp();
        removeEntry(ampKey(activeAmpIndex()));
        refreshTargets();
        writeFactory(kAmpParams, [amp](const char* id) { return ampFactoryValue(amp, id); });
    }

    /// Resets only the active pedal of a slot to its factory settings; other pedals keep theirs.
    void resetActivePedal(int slot = 0) {
        syncActiveModels();
        const int pedal = pedalSlots_[static_cast<size_t>(slot)].active();
        if (pedal <= 0) return;
        removeEntry(pedalKey(pedal, slot));
        refreshTargets();
        writePedalFactory(slot);
    }

    // ---- Audio thread (lock-free) --------------------------------------------
    // Between a switch (host automation of rig_preset / pedal_type) and the message
    // thread loading the new model's controls, processBlock() runs the new model
    // with the controls it is about to get (its memory, else factory), so the
    // rendered sound does not depend on message-thread timing.

    /// Amp / pedal whose controls the parameters currently hold.
    [[nodiscard]] int ampWithControls() const noexcept { return lastAmp_.load(std::memory_order_acquire); }
    [[nodiscard]] int pedalWithControls(int slot = 0) const noexcept { return pedalSlots_[static_cast<size_t>(slot)].last.load(std::memory_order_acquire); }
    /// Value a model's control gets when that model is selected (index into kAmpParams / kPedalParams).
    [[nodiscard]] float ampTarget(int amp, int index) const noexcept {
        return ampTargets_[static_cast<size_t>(juce::jlimit(0, plugin_amp::kNumAmps - 1, amp))][static_cast<size_t>(index)]
            .load(std::memory_order_relaxed);
    }
    [[nodiscard]] float pedalTarget(int pedal, int index, int slot = 0) const noexcept {
        return pedalSlots_[static_cast<size_t>(slot)].targets[static_cast<size_t>(juce::jlimit(0, kNumPedals, pedal))][static_cast<size_t>(index)]
            .load(std::memory_order_relaxed);
    }

    /// Remembered value of an inactive model, for tests and diagnostics.
    [[nodiscard]] bool rememberedAmpValue(int amp, const char* id, float& value) const {
        return remembered(ampKey(amp), id, value);
    }
    [[nodiscard]] bool rememberedPedalValue(int pedal, const char* id, float& value, int slot = 0) const {
        return remembered(pedalKey(pedal, slot), id, value);
    }

private:
    [[nodiscard]] static juce::String ampKey(int amp) { return "AMP_" + juce::String(amp); }
    [[nodiscard]] static juce::String pedalKey(int pedal, int slot) {
        return "PEDAL" + (slot == 0 ? juce::String() : juce::String(slot + 1)) + "_" + juce::String(pedal);
    }

    [[nodiscard]] int choiceIndex(const char* id, int maxIndex) const {
        const auto* raw = apvts_.getRawParameterValue(id);
        const int index = raw != nullptr ? static_cast<int>(std::round(raw->load())) : 0;
        return juce::jlimit(0, maxIndex, index);
    }
    [[nodiscard]] int activeAmpIndex() const { return choiceIndex("rig_preset", plugin_amp::kNumAmps - 1); }
    [[nodiscard]] dsp::circuits::RigPreset activeAmp() const { return plugin_amp::ampFromIndex(activeAmpIndex()); }

    static int choiceIn(const juce::ValueTree& state, const juce::String& id, int lo, int hi) {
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
        template <typename Ids>
        void markAutomated(const Ids& ids, const juce::String& id) {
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

    /// ids name the values in the memory entry, params the parameters they are loaded into.
    template <size_t N, typename Params, typename Factory>
    void load(const juce::String& key, const std::array<const char*, N>& ids, const Params& params, const Boundary<N>& boundary, Factory factory) {
        const auto entry = node().getChildWithName(key);
        loading_.store(true, std::memory_order_release);
        for (size_t i = 0; i < N; ++i) {
            if (boundary.automated[i].load(std::memory_order_relaxed)) continue; // host already set it
            const char* id = ids[i];
            const float value = entry.isValid() && entry.hasProperty(id)
                ? static_cast<float>(entry.getProperty(id)) : factory(id);
            set(params[i], value);
        }
        loading_.store(false, std::memory_order_release);
    }

    template <size_t N, typename Factory>
    void writeFactory(const std::array<const char*, N>& ids, Factory factory) {
        for (const char* id : ids) set(id, factory(id));
    }

    void writePedalFactory(int slot) {
        const auto type = static_cast<dsp::circuits::PedalType>(pedalSlots_[static_cast<size_t>(slot)].active());
        for (size_t i = 0; i < kPedalParams.size(); ++i) set(slotPedalParams(slot)[i], pedalFactoryValue(type, kPedalParams[i]));
    }

    void syncPedalSlot(int k) {
        auto& slot = pedalSlots_[static_cast<size_t>(k)];
        const int pedal = slot.active();
        const int last = slot.last.load();
        if (last == pedal) return;
        if (last > 0) store(pedalKey(last, k), kPedalParams, slot.boundary);
        refreshTargets();
        if (pedal > 0) {
            const auto newPedal = static_cast<dsp::circuits::PedalType>(pedal);
            load(pedalKey(pedal, k), kPedalParams, slotPedalParams(k), slot.boundary,
                 [newPedal](const char* id) { return pedalFactoryValue(newPedal, id); });
        }
        slot.boundary.clear();
        slot.last.store(pedal, std::memory_order_release);
    }

    void set(const juce::String& id, float value) {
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
            for (int k = 0; k < kNumPedalSlots; ++k)
                fill(pedalSlots_[static_cast<size_t>(k)].targets[static_cast<size_t>(p)], pedalKey(p, k), kPedalParams,
                     [type](const char* id) { return pedalFactoryValue(type, id); });
        }
        std::atomic_thread_fence(std::memory_order_release);
    }

    juce::AudioProcessorValueTreeState& apvts_;
    std::array<std::array<std::atomic<float>, kAmpParams.size()>, plugin_amp::kNumAmps> ampTargets_{};
    Boundary<kAmpParams.size()> ampBoundary_;
    /// One pedal slot: its selected pedal, the pedal its controls belong to, and their memory.
    struct PedalSlot {
        std::atomic<float>* type = nullptr;
        std::atomic<int> last{0};
        Boundary<kPedalParams.size()> boundary;
        std::array<std::array<std::atomic<float>, kPedalParams.size()>, kNumPedals + 1> targets{};
        [[nodiscard]] int active() const noexcept {
            return type != nullptr ? juce::jlimit(0, kNumPedals, static_cast<int>(std::round(type->load()))) : 0;
        }
    };
    std::array<PedalSlot, kNumPedalSlots> pedalSlots_;
    std::atomic<bool> loading_{false};
    std::atomic<int> lastAmp_{-1};
};

} // namespace plugin_memory
