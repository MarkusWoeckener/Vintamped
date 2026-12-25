#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "AmpModels.h"
#include "dsp/circuits/RigEnums.h"

#include <array>

// Issue #141: display order of the AMP and PEDAL menus.
//
// The "rig_preset" and "pedal_type" choice parameters keep their historical index order:
// hosts, saved projects and the per-model memory store that index, and the RigPreset /
// PedalType enums are cast from it. New models are still appended at the end of the
// parameter lists. Only the tables below decide where an entry appears in the menu and
// under which (non-selectable) heading. The combo box item ID is always the parameter
// index + 1, so the menu position never leaks into the stored value.
namespace plugin_menu {

struct Entry {
    const char* heading; ///< section heading that starts before this entry, or nullptr
    int index;           ///< parameter choice index
};

using dsp::circuits::PedalType;
using dsp::circuits::RigPreset;

/// Amps by family, within a family from small to large.
inline constexpr std::array<Entry, plugin_amp::kNumAmps> kAmpMenu{{
    { "USA Tweed", static_cast<int>(RigPreset::Tweed58_1x8) },
    { nullptr, static_cast<int>(RigPreset::Tweed57_1x12) },
    { nullptr, static_cast<int>(RigPreset::Tweed59) },
    { "USA Blackface", static_cast<int>(RigPreset::Blackface65_1x10) },
    { nullptr, static_cast<int>(RigPreset::Blackface65) },
    { nullptr, static_cast<int>(RigPreset::Blackface65_2x12) },
    { "USA Solid State", static_cast<int>(RigPreset::SolidState85_1x10) },
    { "UK Class-A", static_cast<int>(RigPreset::ClassA15EF86) },
    { nullptr, static_cast<int>(RigPreset::ClassA30Chime) },
    { "UK Brit", static_cast<int>(RigPreset::BritKT66_62) },
    { nullptr, static_cast<int>(RigPreset::BritKT66_65) },
    { nullptr, static_cast<int>(RigPreset::BritEL34_69) },
    { nullptr, static_cast<int>(RigPreset::BritLeadHighGain) },
}};

/// Pedals by type, within a type by the year of the original. "None" stays first.
inline constexpr std::array<Entry, static_cast<int>(PedalType::PhotoVibe) + 1> kPedalMenu{{
    { nullptr, static_cast<int>(PedalType::None) },
    { "Compressor", static_cast<int>(PedalType::RedComp) },
    { "Boost", static_cast<int>(PedalType::TrebleBooster) },
    { "Overdrive", static_cast<int>(PedalType::YellowAsymOD) },
    { nullptr, static_cast<int>(PedalType::GreenOD9) },
    { nullptr, static_cast<int>(PedalType::BritBluesOD) },
    { nullptr, static_cast<int>(PedalType::GoldTransparentOD) },
    { "Distortion", static_cast<int>(PedalType::PlusDist) },
    { nullptr, static_cast<int>(PedalType::BlackOpDist) },
    { nullptr, static_cast<int>(PedalType::OrangeDist) },
    { nullptr, static_cast<int>(PedalType::BritDrive) },
    { "Fuzz", static_cast<int>(PedalType::BritFuzzMk2) },
    { nullptr, static_cast<int>(PedalType::RoundFuzzGe) },
    { nullptr, static_cast<int>(PedalType::SustainFuzz) },
    { "Modulation", static_cast<int>(PedalType::PhotoVibe) },
    { nullptr, static_cast<int>(PedalType::OrangePhase) },
    { nullptr, static_cast<int>(PedalType::BlueChorus) },
    { "Delay", static_cast<int>(PedalType::AnalogEcho) },
}};

/// Every parameter index appears exactly once in a menu table.
template <std::size_t N>
[[nodiscard]] constexpr bool coversEveryIndexOnce(const std::array<Entry, N>& menu) noexcept {
    for (std::size_t i = 0; i < N; ++i) {
        int count = 0;
        for (const auto& e : menu) count += (e.index == static_cast<int>(i)) ? 1 : 0;
        if (count != 1) return false;
    }
    return true;
}
static_assert(coversEveryIndexOnce(kAmpMenu), "every amp must appear exactly once in the AMP menu");
static_assert(coversEveryIndexOnce(kPedalMenu), "every pedal must appear exactly once in the PEDAL menu");

/// Fills a combo box from a choice parameter in menu order: item ID = choice index + 1.
template <std::size_t N>
inline void fill(juce::ComboBox& box, const juce::AudioParameterChoice& param, const std::array<Entry, N>& menu) {
    jassert(param.choices.size() == static_cast<int>(N));
    box.clear(juce::dontSendNotification);
    for (const auto& e : menu) {
        if (e.heading != nullptr) box.addSectionHeading(e.heading);
        box.addItem(param.choices[e.index], e.index + 1);
    }
}

/// Binds a combo box filled by fill() to its choice parameter by item ID (the stock
/// ComboBoxAttachment maps by item position, which is the menu order here).
class ChoiceIdAttachment : private juce::ComboBox::Listener {
public:
    ChoiceIdAttachment(juce::RangedAudioParameter& param, juce::ComboBox& box)
        : box_(box),
          attachment_(param, [this](float value) { setSelected(value); }, nullptr) {
        attachment_.sendInitialUpdate();
        box_.addListener(this);
    }
    ~ChoiceIdAttachment() override { box_.removeListener(this); }

private:
    void setSelected(float value) {
        const juce::ScopedValueSetter<bool> guard(ignoreCallbacks_, true);
        box_.setSelectedId(juce::roundToInt(value) + 1, juce::sendNotificationSync);
    }
    void comboBoxChanged(juce::ComboBox*) override {
        if (ignoreCallbacks_) return;
        const int id = box_.getSelectedId();
        if (id > 0) attachment_.setValueAsCompleteGesture(static_cast<float>(id - 1));
    }

    juce::ComboBox& box_;
    juce::ParameterAttachment attachment_;
    bool ignoreCallbacks_ = false;
};

} // namespace plugin_menu
