#pragma once

#include "dsp/circuits/RigEnums.h"

#include <algorithm>

// Each amp of the rig selector is one original circuit. Its preamp and power amp
// follow from the amp; only amps that existed in several factory versions offer a
// model switch on their own panel (issue #39). There are no free preamp/power-amp
// combinations.
namespace plugin_amp {

inline constexpr int kNumAmps = 12; // RigPreset::Blackface65 .. RigPreset::SolidState85_1x10

/// JCM800 model switch ("jcm800_model"): index 0 = 2204 (50 W, 2x EL34), the
/// project's JCM800 reference; index 1 = 2203 (100 W, 4x EL34).
inline constexpr int kBritLead2204 = 0;
inline constexpr int kBritLead2203 = 1;

/// Brit EL34 model switch ("brit_el34_model"): index 0 = 1959 Super Lead (100 W, 4x EL34),
/// index 1 = 1987 Lead (50 W, 2x EL34).
inline constexpr int kBritEL341959 = 0;
inline constexpr int kBritEL341987 = 1;

[[nodiscard]] inline constexpr dsp::circuits::RigPreset ampFromIndex(int index) noexcept {
    return static_cast<dsp::circuits::RigPreset>(std::clamp(index, 0, kNumAmps - 1));
}

[[nodiscard]] inline constexpr dsp::circuits::PreampType preampFor(dsp::circuits::RigPreset amp) noexcept {
    return dsp::circuits::getPresetConfig(amp).preamp;
}

[[nodiscard]] inline constexpr dsp::circuits::PowerampType powerampFor(dsp::circuits::RigPreset amp,
                                                                       int britLeadModel) noexcept {
    if (amp == dsp::circuits::RigPreset::BritLeadHighGain) {
        return britLeadModel == kBritLead2203 ? dsp::circuits::PowerampType::EL34_100W
                                           : dsp::circuits::PowerampType::EL34_50W;
    }
    return dsp::circuits::getPresetConfig(amp).poweramp;
}

/// Amps drawn with the tweed panel look (lacquered tweed, chrome panel, bakelite knobs).
[[nodiscard]] inline constexpr bool hasTweedLook(dsp::circuits::RigPreset amp) noexcept {
    return amp == dsp::circuits::RigPreset::Tweed59 || amp == dsp::circuits::RigPreset::Tweed58_1x8
        || amp == dsp::circuits::RigPreset::Tweed57_1x12;
}

} // namespace plugin_amp
