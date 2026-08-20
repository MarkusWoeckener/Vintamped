#pragma once

#include "dsp/circuits/pedals/MarshallBluesbreaker.h"
#include "dsp/circuits/pedals/TubeScreamerTS9.h"
#include "dsp/circuits/pedals/SuperOverdriveSD1.h"
#include "dsp/circuits/pedals/FuzzFace.h"
#include "dsp/circuits/pedals/TrebleBooster.h"

#include "dsp/circuits/preamps/BluesbreakerPreamp.h"
#include "dsp/circuits/preamps/BassmanPreamp.h"
#include "dsp/circuits/preamps/BlackfacePreamp.h"
#include "dsp/circuits/preamps/JCM800Preamp.h"
#include "dsp/circuits/preamps/AC30Preamp.h"

#include "dsp/circuits/poweramps/PowerampKT66.h"
#include "dsp/circuits/poweramps/Poweramp6L6.h"
#include "dsp/circuits/poweramps/Poweramp6V6.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"

#include "dsp/speaker/KlippelModel.h"
#include "dsp/speaker/ConeBreakup.h"
#include "dsp/convolver/PartitionedConvolver.h"

#include <algorithm>
#include <cstddef>

namespace dsp::circuits {

/**
 * @brief Factory and Custom Rig Presets.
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
 * @brief Available Tube Preamplifier Types.
 */
enum class PreampType {
    JTM45,
    Bassman5F6A,
    BlackfaceAB763,
    JCM800,
    AC30TopBoost
};

/**
 * @brief Available Tube Poweramplifier Types.
 */
enum class PowerampType {
    KT66_30W,
    _6L6_45W,
    _6V6_22W,
    EL34_50W,
    EL84_30W,
    // Aliases for identifier convenience
    SixL6_45W = _6L6_45W,
    SixV6_22W = _6V6_22W
};

/**
 * @brief Modular Rig Manager for authentic and custom guitar signal chains.
 * 
 * Manages full end-to-end signal processing:
 *   Guitar Input -> [Pedal] -> [Preamp + Tone Stack] -> [Poweramp + Sag] -> [Klippel Speaker + Back-EMF] -> [Cone Breakup] -> [Cabinet IR]
 * 
 * Features:
 *  - 5 authentic factory presets ('62 Bluesbreaker, '59 Tweed Bassman, '65 Blackface, '81 JCM800, '63 AC30)
 *  - Arbitrary modular combination of any pedal, preamp, and poweramp
 *  - Real-time bidirectional speaker Back-EMF coupling into active poweramp NFB loop
 *  - Zero heap allocations in audio thread, noexcept, inline execution
 */
class RigManager {
public:
    RigManager() noexcept {
        setRigPreset(RigPreset::Bluesbreaker62);
    }

    /**
     * @brief Prepare all internal DSP stages for real-time audio streaming.
     * @param sampleRate Sampling rate in Hz (e.g. 44100, 48000, 96000).
     * @param maxBlockSize Maximum buffer block size (default 64).
     */
    void prepare(double sampleRate, size_t maxBlockSize = 64) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        maxBlockSize_ = std::max(maxBlockSize, size_t(1));

        // 1. Pedals
        pedalBluesbreaker_.prepare(sampleRate_);
        pedalTS9_.prepare(sampleRate_);
        pedalSD1_.prepare(sampleRate_);
        pedalFuzzFace_.prepare(sampleRate_);
        pedalTrebleBooster_.prepare(sampleRate_);

        // 2. Preamps
        preampBluesbreaker_.prepare(sampleRate_);
        preampBassman_.prepare(sampleRate_);
        preampBlackface_.prepare(sampleRate_);
        preampJCM800_.prepare(sampleRate_);
        preampAC30_.prepare(sampleRate_);

        // 3. Poweramps
        powerampKT66_.prepare(sampleRate_);
        poweramp6L6_.prepare(sampleRate_);
        poweramp6V6_.prepare(sampleRate_);
        powerampEL34_.prepare(sampleRate_);
        powerampEL84_.prepare(sampleRate_);

        // 4. Speaker, Breakup, Cabinet Convolver
        speaker_.prepare(sampleRate_);
        coneBreakup_.prepare(sampleRate_);
        cabConvolver_.prepare(maxBlockSize_, 8192);

        reset();
    }

    /**
     * @brief Reset all internal state buffers without deallocating memory.
     */
    void reset() noexcept {
        pedalBluesbreaker_.reset();
        pedalTS9_.reset();
        pedalSD1_.reset();
        pedalFuzzFace_.reset();
        pedalTrebleBooster_.reset();

        preampBluesbreaker_.reset();
        preampBassman_.reset();
        preampBlackface_.reset();
        preampJCM800_.reset();
        preampAC30_.reset();

        powerampKT66_.reset();
        poweramp6L6_.reset();
        poweramp6V6_.reset();
        powerampEL34_.reset();
        powerampEL84_.reset();

        speaker_.reset();
        coneBreakup_.reset();
        cabConvolver_.reset();

        backEMF_ = 0.0f;
    }

    /**
     * @brief Switch to one of the 5 authentic factory presets or Custom mode.
     */
    void setRigPreset(RigPreset preset) noexcept {
        currentPreset_ = preset;

        switch (preset) {
            case RigPreset::Bluesbreaker62: {
                pedalType_ = PedalType::None;
                preampType_ = PreampType::JTM45;
                powerampType_ = PowerampType::KT66_30W;

                preampBluesbreaker_.setGain(0.70f);
                preampBluesbreaker_.setVolume(1.0f);
                preampBluesbreaker_.setBass(0.60f);
                preampBluesbreaker_.setMiddle(0.60f);
                preampBluesbreaker_.setTreble(0.60f);
                preampBluesbreaker_.setBrightChannel(true);

                powerampKT66_.setMaster(0.85f);
                powerampKT66_.setPresence(0.50f);
                powerampKT66_.setSagAmount(1.0f);

                coneBreakup_.setAmount(0.40f);
                coneBreakup_.setDrive(1.80f);
                break;
            }

            case RigPreset::Tweed59: {
                pedalType_ = PedalType::None;
                preampType_ = PreampType::Bassman5F6A;
                powerampType_ = PowerampType::_6L6_45W;

                preampBassman_.setVolume(0.75f);
                preampBassman_.setBass(0.60f);
                preampBassman_.setMiddle(0.65f);
                preampBassman_.setTreble(0.60f);
                preampBassman_.setBright(true);

                poweramp6L6_.setMaster(0.80f);
                poweramp6L6_.setPresence(0.50f);

                coneBreakup_.setAmount(0.45f);
                coneBreakup_.setDrive(2.00f);
                break;
            }

            case RigPreset::Blackface65: {
                pedalType_ = PedalType::None;
                preampType_ = PreampType::BlackfaceAB763;
                powerampType_ = PowerampType::_6V6_22W;

                preampBlackface_.setVolume(0.55f);
                preampBlackface_.setBass(0.50f);
                preampBlackface_.setTreble(0.70f);
                preampBlackface_.setBrightSwitch(true);

                poweramp6V6_.setMaster(0.75f);

                coneBreakup_.setAmount(0.30f);
                coneBreakup_.setDrive(1.50f);
                break;
            }

            case RigPreset::JCM800HighGain: {
                pedalType_ = PedalType::None;
                preampType_ = PreampType::JCM800;
                powerampType_ = PowerampType::EL34_50W;

                preampJCM800_.setPreampGain(0.85f);
                preampJCM800_.setMasterVolume(0.85f);
                preampJCM800_.setBass(0.60f);
                preampJCM800_.setMiddle(0.70f);
                preampJCM800_.setTreble(0.65f);

                powerampEL34_.setMaster(0.85f);
                powerampEL34_.setPresence(0.60f);
                powerampEL34_.setResonance(0.50f);

                coneBreakup_.setAmount(0.50f);
                coneBreakup_.setDrive(2.50f);
                break;
            }

            case RigPreset::AC30Chime: {
                pedalType_ = PedalType::None;
                preampType_ = PreampType::AC30TopBoost;
                powerampType_ = PowerampType::EL84_30W;

                preampAC30_.setGain(0.65f);
                preampAC30_.setBass(0.50f);
                preampAC30_.setTreble(0.75f);
                preampAC30_.setCut(0.20f);

                powerampEL84_.setMaster(0.85f);
                powerampEL84_.setCut(0.20f);

                coneBreakup_.setAmount(0.50f);
                coneBreakup_.setDrive(2.20f);
                break;
            }

            case RigPreset::Custom:
                // Keep currently active types and settings
                break;
        }
    }

    /**
     * @brief Configure a custom modular hybrid rig.
     * @param pedal Active pedal type (or PedalType::None).
     * @param preamp Active preamp model.
     * @param poweramp Active poweramp model.
     */
    void setCustomRig(PedalType pedal, PreampType preamp, PowerampType poweramp) noexcept {
        pedalType_ = pedal;
        preampType_ = preamp;
        powerampType_ = poweramp;
        currentPreset_ = RigPreset::Custom;
    }

    // --- Component Routing Selectors ---
    inline void setPedalType(PedalType pedal) noexcept {
        pedalType_ = pedal;
        currentPreset_ = RigPreset::Custom;
    }

    inline void setPreampType(PreampType preamp) noexcept {
        preampType_ = preamp;
        currentPreset_ = RigPreset::Custom;
    }

    inline void setPowerampType(PowerampType poweramp) noexcept {
        powerampType_ = poweramp;
        currentPreset_ = RigPreset::Custom;
    }

    [[nodiscard]] inline RigPreset getRigPreset() const noexcept { return currentPreset_; }
    [[nodiscard]] inline PedalType getPedalType() const noexcept { return pedalType_; }
    [[nodiscard]] inline PreampType getPreampType() const noexcept { return preampType_; }
    [[nodiscard]] inline PowerampType getPowerampType() const noexcept { return powerampType_; }

    // --- Public Rig Parameter Controls ---
    inline void setPedalDrive(float val) noexcept {
        pedalBluesbreaker_.setDrive(val);
        pedalTS9_.setDrive(val);
        pedalSD1_.setDrive(val);
        pedalFuzzFace_.setFuzz(val);
        pedalTrebleBooster_.setBoost(val);
    }

    inline void setPedalTone(float val) noexcept {
        pedalBluesbreaker_.setTone(val);
        pedalTS9_.setTone(val);
        pedalSD1_.setTone(val);
    }

    inline void setPedalLevel(float val) noexcept {
        pedalBluesbreaker_.setVolume(val);
        pedalTS9_.setLevel(val);
        pedalSD1_.setLevel(val);
        pedalFuzzFace_.setVolume(val);
    }

    inline void setGain(float val) noexcept {
        preampBluesbreaker_.setGain(val);
        preampBassman_.setVolume(val);
        preampBlackface_.setVolume(val);
        preampJCM800_.setPreampGain(val);
        preampAC30_.setGain(val);
    }

    inline void setBass(float val) noexcept {
        preampBluesbreaker_.setBass(val);
        preampBassman_.setBass(val);
        preampBlackface_.setBass(val);
        preampJCM800_.setBass(val);
        preampAC30_.setBass(val);
    }

    inline void setMiddle(float val) noexcept {
        preampBluesbreaker_.setMiddle(val);
        preampBassman_.setMiddle(val);
        preampBlackface_.setMiddle(val);
        preampJCM800_.setMiddle(val);
    }

    inline void setTreble(float val) noexcept {
        preampBluesbreaker_.setTreble(val);
        preampBassman_.setTreble(val);
        preampBlackface_.setTreble(val);
        preampJCM800_.setTreble(val);
        preampAC30_.setTreble(val);
    }

    inline void setPresence(float val) noexcept {
        powerampKT66_.setPresence(val);
        poweramp6L6_.setPresence(val);
        powerampEL34_.setPresence(val);
    }

    inline void setSagAmount(float val) noexcept {
        powerampKT66_.setSagAmount(val);
    }

    inline void setMaster(float val) noexcept {
        powerampKT66_.setMaster(val);
        poweramp6L6_.setMaster(val);
        poweramp6V6_.setMaster(val);
        powerampEL34_.setMaster(val);
        powerampEL84_.setMaster(val);
    }

    inline void setCabBypass(bool bypass) noexcept {
        cabBypass_ = bypass;
    }

    [[nodiscard]] inline bool getCabBypass() const noexcept { return cabBypass_; }

    // --- Real-time Audio Processing ---

    /**
     * @brief Process a single audio sample through the entire active rig (Zero-Heap, noexcept, inline).
     * @param in Input audio voltage from guitar.
     * @return Processed output audio sample after speaker & cab.
     */
    [[nodiscard]] inline float processSample(float in) noexcept {
        // 1. Pedal Stage
        float vPedal = in;
        switch (pedalType_) {
            case PedalType::None:
                vPedal = in;
                break;
            case PedalType::Bluesbreaker:
                vPedal = pedalBluesbreaker_.processSample(in);
                break;
            case PedalType::TS9:
                vPedal = pedalTS9_.processSample(in);
                break;
            case PedalType::SD1:
                vPedal = pedalSD1_.processSample(in);
                break;
            case PedalType::FuzzFace:
                vPedal = pedalFuzzFace_.processSample(in);
                break;
            case PedalType::TrebleBooster:
                vPedal = pedalTrebleBooster_.processSample(in);
                break;
        }

        // 2. Preamp Stage
        float vPreamp = vPedal;
        switch (preampType_) {
            case PreampType::JTM45:
                vPreamp = preampBluesbreaker_.processSample(vPedal);
                break;
            case PreampType::Bassman5F6A:
                vPreamp = preampBassman_.processSample(vPedal);
                break;
            case PreampType::BlackfaceAB763:
                vPreamp = preampBlackface_.processSample(vPedal);
                break;
            case PreampType::JCM800:
                vPreamp = preampJCM800_.processSample(vPedal);
                break;
            case PreampType::AC30TopBoost:
                vPreamp = preampAC30_.processSample(vPedal);
                break;
        }

        // 3. Poweramp Stage with bidirectional Speaker Back-EMF
        float vPoweramp = 0.0f;
        switch (powerampType_) {
            case PowerampType::KT66_30W:
                vPoweramp = powerampKT66_.processSample(vPreamp, backEMF_);
                break;
            case PowerampType::_6L6_45W:
                vPoweramp = poweramp6L6_.processSample(vPreamp, backEMF_);
                break;
            case PowerampType::_6V6_22W:
                vPoweramp = poweramp6V6_.processSample(vPreamp, backEMF_);
                break;
            case PowerampType::EL34_50W:
                vPoweramp = powerampEL34_.processSample(vPreamp, backEMF_);
                break;
            case PowerampType::EL84_30W:
                vPoweramp = powerampEL84_.processSample(vPreamp, backEMF_);
                break;
        }

        // 4. Klippel Loudspeaker & Back-EMF update
        const float pSpeaker = speaker_.processSample(vPoweramp);
        backEMF_ = speaker_.getBackEMF();

        // 5. Paper Cone Breakup Modal Filter
        const float pBreakup = coneBreakup_.processSample(pSpeaker);

        // 6. Partitioned Convolver Cabinet Impulse Response
        const float out = cabBypass_ ? pBreakup : cabConvolver_.processSample(pBreakup);

        return out;
    }

    /**
     * @brief Process an audio block in-place (Zero-Heap, noexcept, inline).
     */
    inline void processBlock(float* buffer, size_t numSamples) noexcept {
        if (buffer == nullptr || numSamples == 0) return;
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = processSample(buffer[i]);
        }
    }

    /**
     * @brief Process an audio block out-of-place (Zero-Heap, noexcept, inline).
     */
    inline void processBlock(const float* in, float* out, size_t numSamples) noexcept {
        if (in == nullptr || out == nullptr || numSamples == 0) return;
        for (size_t i = 0; i < numSamples; ++i) {
            out[i] = processSample(in[i]);
        }
    }

    // --- Sub-component Accessors ---

    // Pedals
    [[nodiscard]] inline pedals::MarshallBluesbreaker& getBluesbreakerPedal() noexcept { return pedalBluesbreaker_; }
    [[nodiscard]] inline const pedals::MarshallBluesbreaker& getBluesbreakerPedal() const noexcept { return pedalBluesbreaker_; }

    [[nodiscard]] inline pedals::TubeScreamerTS9& getTS9Pedal() noexcept { return pedalTS9_; }
    [[nodiscard]] inline const pedals::TubeScreamerTS9& getTS9Pedal() const noexcept { return pedalTS9_; }

    [[nodiscard]] inline pedals::SuperOverdriveSD1& getSD1Pedal() noexcept { return pedalSD1_; }
    [[nodiscard]] inline const pedals::SuperOverdriveSD1& getSD1Pedal() const noexcept { return pedalSD1_; }

    [[nodiscard]] inline pedals::FuzzFace& getFuzzFacePedal() noexcept { return pedalFuzzFace_; }
    [[nodiscard]] inline const pedals::FuzzFace& getFuzzFacePedal() const noexcept { return pedalFuzzFace_; }

    [[nodiscard]] inline pedals::TrebleBooster& getTrebleBoosterPedal() noexcept { return pedalTrebleBooster_; }
    [[nodiscard]] inline const pedals::TrebleBooster& getTrebleBoosterPedal() const noexcept { return pedalTrebleBooster_; }

    // Preamps
    [[nodiscard]] inline preamps::BluesbreakerPreamp& getBluesbreakerPreamp() noexcept { return preampBluesbreaker_; }
    [[nodiscard]] inline const preamps::BluesbreakerPreamp& getBluesbreakerPreamp() const noexcept { return preampBluesbreaker_; }

    [[nodiscard]] inline preamps::BassmanPreamp& getBassmanPreamp() noexcept { return preampBassman_; }
    [[nodiscard]] inline const preamps::BassmanPreamp& getBassmanPreamp() const noexcept { return preampBassman_; }

    [[nodiscard]] inline preamps::BlackfacePreamp& getBlackfacePreamp() noexcept { return preampBlackface_; }
    [[nodiscard]] inline const preamps::BlackfacePreamp& getBlackfacePreamp() const noexcept { return preampBlackface_; }

    [[nodiscard]] inline preamps::JCM800Preamp& getJCM800Preamp() noexcept { return preampJCM800_; }
    [[nodiscard]] inline const preamps::JCM800Preamp& getJCM800Preamp() const noexcept { return preampJCM800_; }

    [[nodiscard]] inline preamps::AC30Preamp& getAC30Preamp() noexcept { return preampAC30_; }
    [[nodiscard]] inline const preamps::AC30Preamp& getAC30Preamp() const noexcept { return preampAC30_; }

    // Poweramps
    [[nodiscard]] inline poweramps::PowerampKT66& getKT66Poweramp() noexcept { return powerampKT66_; }
    [[nodiscard]] inline const poweramps::PowerampKT66& getKT66Poweramp() const noexcept { return powerampKT66_; }

    [[nodiscard]] inline poweramps::Poweramp6L6& get6L6Poweramp() noexcept { return poweramp6L6_; }
    [[nodiscard]] inline const poweramps::Poweramp6L6& get6L6Poweramp() const noexcept { return poweramp6L6_; }

    [[nodiscard]] inline poweramps::Poweramp6V6& get6V6Poweramp() noexcept { return poweramp6V6_; }
    [[nodiscard]] inline const poweramps::Poweramp6V6& get6V6Poweramp() const noexcept { return poweramp6V6_; }

    [[nodiscard]] inline poweramps::PowerampEL34& getEL34Poweramp() noexcept { return powerampEL34_; }
    [[nodiscard]] inline const poweramps::PowerampEL34& getEL34Poweramp() const noexcept { return powerampEL34_; }

    [[nodiscard]] inline poweramps::PowerampEL84& getEL84Poweramp() noexcept { return powerampEL84_; }
    [[nodiscard]] inline const poweramps::PowerampEL84& getEL84Poweramp() const noexcept { return powerampEL84_; }

    // Speaker, Breakup, Cabinet Convolver
    [[nodiscard]] inline speaker::KlippelModel& getSpeaker() noexcept { return speaker_; }
    [[nodiscard]] inline const speaker::KlippelModel& getSpeaker() const noexcept { return speaker_; }

    [[nodiscard]] inline speaker::ConeBreakup& getConeBreakup() noexcept { return coneBreakup_; }
    [[nodiscard]] inline const speaker::ConeBreakup& getConeBreakup() const noexcept { return coneBreakup_; }

    [[nodiscard]] inline convolver::PartitionedConvolver& getCabConvolver() noexcept { return cabConvolver_; }
    [[nodiscard]] inline const convolver::PartitionedConvolver& getCabConvolver() const noexcept { return cabConvolver_; }

    inline void loadCabinetIR(const float* irData, size_t irLength) noexcept {
        cabConvolver_.loadImpulseResponse(irData, irLength);
    }

    inline void loadDeltaImpulse() noexcept {
        cabConvolver_.loadDeltaImpulse();
    }

    [[nodiscard]] inline float getBackEMF() const noexcept { return backEMF_; }
    inline void setBackEMF(float emf) noexcept { backEMF_ = emf; }

private:
    double sampleRate_ = 48000.0;
    size_t maxBlockSize_ = 64;

    RigPreset currentPreset_ = RigPreset::Bluesbreaker62;
    PedalType pedalType_ = PedalType::None;
    PreampType preampType_ = PreampType::JTM45;
    PowerampType powerampType_ = PowerampType::KT66_30W;

    // Pedals
    pedals::MarshallBluesbreaker pedalBluesbreaker_;
    pedals::TubeScreamerTS9 pedalTS9_;
    pedals::SuperOverdriveSD1 pedalSD1_;
    pedals::FuzzFace pedalFuzzFace_;
    pedals::TrebleBooster pedalTrebleBooster_;

    // Preamps
    preamps::BluesbreakerPreamp preampBluesbreaker_;
    preamps::BassmanPreamp preampBassman_;
    preamps::BlackfacePreamp preampBlackface_;
    preamps::JCM800Preamp preampJCM800_;
    preamps::AC30Preamp preampAC30_;

    // Poweramps
    poweramps::PowerampKT66 powerampKT66_;
    poweramps::Poweramp6L6 poweramp6L6_;
    poweramps::Poweramp6V6 poweramp6V6_;
    poweramps::PowerampEL34 powerampEL34_;
    poweramps::PowerampEL84 powerampEL84_;

    // Speaker, Breakup, Convolver
    speaker::KlippelModel speaker_;
    speaker::ConeBreakup coneBreakup_;
    convolver::PartitionedConvolver cabConvolver_;

    float backEMF_ = 0.0f;
    bool cabBypass_ = false;
};

} // namespace dsp::circuits
