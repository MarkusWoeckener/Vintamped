#pragma once

namespace dsp::circuits {

/**
 * @brief Available Rig Presets (6 authentic historical rigs + Custom modular routing).
 * New amps are appended before Custom: the plugin stores the amp as a choice index.
 */
enum class RigPreset {
    Blackface65,
    Tweed59,
    BritKT66_62,
    ClassA30Chime,
    BritLeadHighGain,
    Tweed58_1x8,      // after the 5F1 schematic (#108)
    ClassA15EF86,    // appended: preserve the saved indices of the amps above
    BritEL34_69,     // after the 1959 / 1987 drawings 70-6-11 / 70-19-11 (#104)
    Tweed57_1x12,     // after the 5E3 drawing (#105)
    Blackface65_1x10, // after the AA1164 drawing (#106)
    Blackface65_2x12, // after the AB763 2x12 drawing (#106)
    SolidState85_1x10, // after the June 1985 solid-state reverb combo drawing (#133)
    BritKT66_65,      // KT66 head without tremolo, after the drtube trem-chassis drawing (#159)
    BritGraphic120_72, // 120 W graphic head, after the 1972 factory drawing (#177)
    Custom
};

/**
 * @brief Available Stompbox / Overdrive Pedal Types.
 */
enum class PedalType {
    None,
    BritBluesOD,
    GreenOD9,
    YellowAsymOD,
    RoundFuzzGe,
    TrebleBooster,
    PlusDist,         // after the MXR Distortion+ (#112); appended: saved pedal IDs stay
    BlackOpDist,      // after the ProCo RAT (#109)
    GoldTransparentOD, // after the Klon Centaur (#113)
    OrangeDist,        // Orange Dist 1, after the Boss DS-1 (#111)
    BritFuzzMk2,      // after the Sola Sound Tone Bender MkII 1966 (#114)
    SustainFuzz        // after the Electro-Harmonix Big Muff Pi, '77 and '73 versions (#110)
};

/**
 * @brief Available Preamplifier Circuit Types.
 */
enum class PreampType {
    BlackfaceAB763,
    Tweed5F6A,
    BritKT66,
    ClassA30ToneUnit,
    BritLead2203,
    BritLead = BritLead2203,
    Tweed5F1,          // V1a/V1b of the 1x8 combo; always solved with its own output stage
    ClassA15EF86,    // complete Class-A 15 Normal channel lives in PowerampClassA15
    BritEL34,       // 1959 / 1987 preamp; always solved with its own output stage (#104)
    Tweed5E3,         // complete 5E3 path (preamp, tone, PI) lives in Tweed5E3Amplifier
    Blackface1x10,    // complete AA1164 path (preamp, reverb, tremolo, PI) lives in Blackface1x10Amplifier
    Blackface2x12,    // complete AB763 2x12 path (both channels, reverb, vibrato, PI) lives in Blackface2x12Amplifier
    SolidState25,     // complete solid-state path (op-amp preamp, reverb, power amp) lives in SolidState25Amplifier
    BritKT66Head,     // '65 KT66 head preamp (two channels, no tremolo); always solved with its own output stage (#159)
    BritGraphic       // complete 1972 graphic head (tone network, F.A.C., boost, cathodyne) lives in BritGraphicAmplifier (#177)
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
    EL34_50W,        // Marshall JCM800 2204 (2x EL34, 3.2k OT), JCM800 reference (#24)
    SingleEnded6V6,   // 5F1: one 6V6GT, cathode bias, single-ended OT (#108)
    EL84_15W_ClassA15, // Vox AC15 (2x EL84, EF86 Normal channel, OA/031)
    EL34_Brit69,        // Marshall 1959 (4x EL34) / 1987 (2x EL34), model switch on the panel (#104)
    PushPull6V6_5E3,   // 5E3: 2x 6V6GT, common cathode bias, no feedback (#105)
    PushPull6V6_1x10,  // AA1164: 2x 6V6GT, fixed bias with bias-vary tremolo, 2.7k feedback (#106)
    PushPull6L6_2x12,  // AB763 2x12: 4x 6L6GC, fixed bias, 820 R feedback into the PI tail (#106)
    SolidState25W,     // discrete transistor class AB, quasi-complementary, unregulated +/- rails (#133)
    KT66_Head65,       // '65 KT66 head: 2x KT66, GZ34, 8k OT, 27k feedback (#159)
    EL34_Graphic72     // 1972 graphic head: 4x EL34, fixed bias, 15k feedback into the V2a cathode (#177)
};

/**
 * @brief Available Cabinet Impulse Response Types.
 */
enum class CabType {
    Blackface1x12,
    Tweed4x10,
    Brit25W4x12,
    BlueAlnico2x12,
    Brit60W4x12,
    OpenBackAlnico2x12, // appended: preserve existing saved cabinet IDs
    Tweed1x8,            // appended (#108): Jensen P8R proxy
    BlueAlnico1x12,     // appended: one Celestion Blue (Class-A 15 combo)
    Tweed1x12,          // appended (#105): Jensen P12R proxy
    Blackface1x10,      // appended (#106): Jensen C10R proxy
    Blackface2x12,      // appended (#106): two Jensen C12N in parallel, 4 ohm
    SolidState1x10,     // appended (#116): Jensen C10R in the 1985 solid-state 1x10 combo box
    BritG12H4x12        // appended (#177): four 30 W ceramic G12H drivers, closed back
};

/**
 * @brief Unified configuration definition for factory amplifier rig sweet-spots.
 */
struct PresetConfig {
    PedalType pedal = PedalType::None;
    PreampType preamp = PreampType::BlackfaceAB763;
    PowerampType poweramp = PowerampType::_6V6_22W;
    CabType cab = CabType::Blackface1x12;

    float gain = 0.28f;
    float bass = 0.50f;
    float middle = 0.50f;
    float treble = 0.60f;
    float presence = 0.30f;
    float sag = 0.25f;
    float powerampMaster = 0.75f;
    float masterDb = 0.0f;

    float reverbMix = 0.0f; // REVERB pot; only amps with a reverb in the original circuit use it
};

[[nodiscard]] inline constexpr PresetConfig getPresetConfig(RigPreset preset) noexcept {
    switch (preset) {
        case RigPreset::Blackface65:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::BlackfaceAB763,
                .poweramp = PowerampType::_6V6_22W,
                .cab = CabType::Blackface1x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f,
                .reverbMix = 0.25f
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
        case RigPreset::BritKT66_62:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::BritKT66,
                .poweramp = PowerampType::KT66_30W,
                .cab = CabType::OpenBackAlnico2x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::ClassA30Chime:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::ClassA30ToneUnit,
                .poweramp = PowerampType::EL84_30W_ClassA,
                .cab = CabType::BlueAlnico2x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::BritLeadHighGain:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::BritLead2203,
                .poweramp = PowerampType::EL34_50W,
                .cab = CabType::Brit60W4x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::Tweed58_1x8:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::Tweed5F1,
                .poweramp = PowerampType::SingleEnded6V6,
                .cab = CabType::Tweed1x8,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::ClassA15EF86:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::ClassA15EF86,
                .poweramp = PowerampType::EL84_15W_ClassA15,
                .cab = CabType::BlueAlnico1x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::BritEL34_69:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::BritEL34,
                .poweramp = PowerampType::EL34_Brit69,
                .cab = CabType::Brit25W4x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::Tweed57_1x12:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::Tweed5E3,
                .poweramp = PowerampType::PushPull6V6_5E3,
                .cab = CabType::Tweed1x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::Blackface65_1x10:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::Blackface1x10,
                .poweramp = PowerampType::PushPull6V6_1x10,
                .cab = CabType::Blackface1x10,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f,
                .reverbMix = 0.25f
            };
        case RigPreset::Blackface65_2x12:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::Blackface2x12,
                .poweramp = PowerampType::PushPull6L6_2x12,
                .cab = CabType::Blackface2x12,
                .gain = 0.40f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f,
                .reverbMix = 0.25f
            };
        case RigPreset::SolidState85_1x10:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::SolidState25,
                .poweramp = PowerampType::SolidState25W,
                .cab = CabType::SolidState1x10,  // own open-back box, Jensen C10R (#116)
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.50f, .masterDb = 0.0f,
                .reverbMix = 0.25f
            };
        case RigPreset::BritKT66_65:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::BritKT66Head,
                .poweramp = PowerampType::KT66_Head65,
                .cab = CabType::Brit25W4x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::BritGraphic120_72:
            return {
                .pedal = PedalType::None,
                .preamp = PreampType::BritGraphic,
                .poweramp = PowerampType::EL34_Graphic72,
                .cab = CabType::BritG12H4x12,
                .gain = 0.50f, .bass = 0.50f, .middle = 0.50f, .treble = 0.50f,
                .presence = 0.50f, .sag = 0.50f, .powerampMaster = 0.80f, .masterDb = 0.0f
            };
        case RigPreset::Custom:
        default:
            return {};
    }
}

} // namespace dsp::circuits
