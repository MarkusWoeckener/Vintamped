#pragma once

#include <string_view>

// Vintamped ships as three plugins built from the same sources (issue #139):
//   Full   - Vintamped: pedals -> amp -> cabinet in one plugin
//   Pedals - Vintamped Pedals: the pedals only, so other effects can follow it
//   Amp    - Vintamped Amp: amp, its reverb and cabinet, played straight from the guitar
// Every edition keeps the parameter IDs, ranges and defaults of the full plugin for the
// controls it has. The edition of a plugin binary comes from VINTAMPED_EDITION.
namespace plugin_edition {

enum class Edition { Full = 0, Pedals = 1, Amp = 2 };

#ifndef VINTAMPED_EDITION
#define VINTAMPED_EDITION 0
#endif
inline constexpr Edition kBuildEdition = static_cast<Edition>(VINTAMPED_EDITION);

/// Controls of the pedal chain: selection, pots, version switches and footswitch of every
/// slot ("pedal_...", "pedal2_..." to "pedal4_...") and the order of the slots.
[[nodiscard]] constexpr bool isPedalParam(std::string_view id) noexcept { return id.starts_with("pedal"); }

/// Plugin settings every edition has.
[[nodiscard]] constexpr bool isSharedParam(std::string_view id) noexcept {
    return id == "oversampling_enabled";
}

[[nodiscard]] constexpr bool hasParam(Edition e, std::string_view id) noexcept {
    switch (e) {
        case Edition::Full:   return true;
        case Edition::Pedals: return isPedalParam(id) || isSharedParam(id);
        case Edition::Amp:    return !isPedalParam(id);
    }
    return true;
}

[[nodiscard]] constexpr bool hasPedal(Edition e) noexcept { return e != Edition::Amp; }
[[nodiscard]] constexpr bool hasAmp(Edition e) noexcept { return e != Edition::Pedals; }

[[nodiscard]] constexpr const char* pluginName(Edition e) noexcept {
    switch (e) {
        case Edition::Full:   return "Vintamped";
        case Edition::Pedals: return "Vintamped Pedals";
        case Edition::Amp:    return "Vintamped Amp";
    }
    return "Vintamped";
}

/// Root tag of the saved state. A state saved by one edition is never applied to another.
[[nodiscard]] constexpr const char* stateType(Edition e) noexcept {
    switch (e) {
        case Edition::Full:   return "Parameters"; // unchanged: old projects keep loading
        case Edition::Pedals: return "VintampedPedals";
        case Edition::Amp:    return "VintampedAmp";
    }
    return "Parameters";
}

} // namespace plugin_edition
