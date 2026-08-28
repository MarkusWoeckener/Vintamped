#pragma once

namespace dsp::circuits {

/**
 * @brief Available Rig Presets (5 authentic historical rigs + Custom modular routing).
 */
enum class RigPreset {
    Bluesbreaker62,
    Tweed59,
    Blackface65,
    JCM800HighGain,
    AC30Chime,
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
    JTM45,
    Tweed5F6A,
    Bassman5F6A = Tweed5F6A,
    BlackfaceAB763,
    JCM800_2203,
    JCM800 = JCM800_2203,
    AC30TopBoost
};

/**
 * @brief Available Poweramplifier Stage Types.
 */
enum class PowerampType {
    KT66_30W,
    _6L6_45W,
    SixL6_45W = _6L6_45W,
    _6V6_22W,
    SixV6_22W = _6V6_22W,
    EL34_50W,
    EL84_30W_ClassA,
    EL84_30W = EL84_30W_ClassA
};

/**
 * @brief Available Cabinet Impulse Response Types.
 */
enum class CabType {
    Greenback4x12,
    Tweed4x10,
    Deluxe1x12,
    Vintage30_4x12,
    BlueAlnico2x12
};

} // namespace dsp::circuits
