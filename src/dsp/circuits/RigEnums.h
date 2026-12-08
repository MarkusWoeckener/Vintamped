#pragma once

namespace dsp::circuits {

/**
 * @brief Available Rig Presets (5 authentic historical rigs + Custom modular routing).
 */
enum class RigPreset {
    Blackface65,
    Tweed59,
    Bluesbreaker62,
    AC30Chime,
    JCM800HighGain,
    Custom
};

/**
 * @brief Available Stompbox / Overdrive Pedal Types.
 */
enum class PedalType {
    None,
    Bluesbreaker,
    TS9,
    SD1,
    FuzzFace,
    TrebleBooster
};

/**
 * @brief Available Preamplifier Circuit Types.
 */
enum class PreampType {
    BlackfaceAB763,
    Tweed5F6A,
    Bassman5F6A = Tweed5F6A,
    JTM45,
    AC30TopBoost,
    JCM800_2203,
    JCM800 = JCM800_2203
};

/**
 * @brief Available Poweramplifier Stage Types.
 */
enum class PowerampType {
    _6V6_22W,
    SixV6_22W = _6V6_22W,
    _6L6_45W,
    SixL6_45W = _6L6_45W,
    KT66_30W,
    EL84_30W_ClassA,
    EL84_30W = EL84_30W_ClassA,
    EL34_100W,       // Marshall JCM800 2203 (4x EL34, 1.75k OT)
    EL34_50W         // Marshall JCM800 2204 (2x EL34, 3.2k OT), JCM800 reference (#24)
};

/**
 * @brief Available Cabinet Impulse Response Types.
 */
enum class CabType {
    Deluxe1x12,
    Tweed4x10,
    Greenback4x12,
    BlueAlnico2x12,
    Vintage30_4x12,
    BluesbreakerAlnico2x12 // appended: preserve existing saved cabinet IDs
};

/**
 * @brief Available Physical Spring Reverb Tank Types.
 */
enum class ReverbType {
    Accutronics_4AB3C1B, // Classic 2-Spring Vintage Tank (Fender Blackface)
    Accutronics_9AB3C1B  // Lush 3-Spring Tank
};

/**
 * @brief Unified configuration definition for factory amplifier rig sweet-spots.
 */
struct PresetConfig {
    PedalType pedal = PedalType::None;
    PreampType preamp = PreampType::BlackfaceAB763;
    PowerampType poweramp = PowerampType::_6V6_22W;
    CabType cab = CabType::Deluxe1x12;

    float gain = 0.28f;
    float bass = 0.50f;
    float middle = 0.50f;
    float treble = 0.60f;
    float presence = 0.30f;
    float sag = 0.25f;
    float powerampMaster = 0.75f;
    float masterDb = 0.0f;

    float reverbMix = 0.0f;
    float reverbDwell = 0.50f;
    ReverbType reverbType = ReverbType::Accutronics_4AB3C1B;
};

[[nodiscard]] inline constexpr PresetConfig getPresetConfig(RigPreset preset) noexcept {
    switch (preset) {
        case RigPreset::Blackface65:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::BlackfaceAB763,
                .poweramp = PowerampType::_6V6_22W,
                .cab = CabType::Deluxe1x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f,
                .reverbMix = 0.25f, .reverbDwell = 0.50f, .reverbType = ReverbType::Accutronics_4AB3C1B
            };
        case RigPreset::Tweed59:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::Tweed5F6A,
                .poweramp = PowerampType::_6L6_45W,
                .cab = CabType::Tweed4x10,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::Bluesbreaker62:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::JTM45,
                .poweramp = PowerampType::KT66_30W,
                .cab = CabType::BluesbreakerAlnico2x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::AC30Chime:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::AC30TopBoost,
                .poweramp = PowerampType::EL84_30W_ClassA,
                .cab = CabType::BlueAlnico2x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::JCM800HighGain:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::JCM800_2203,
                .poweramp = PowerampType::EL34_50W,
                .cab = CabType::Vintage30_4x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::Custom:
        default:
            return {};
    }
}

} // namespace dsp::circuits
