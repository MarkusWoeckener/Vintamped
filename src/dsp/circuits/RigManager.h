#pragma once
#include "dsp/convolver/OpenBackAlnicoCabinet.h"
#include "dsp/convolver/Tweed4x10Cabinet.h"
#include "dsp/convolver/DriverProxyCabinet.h"
#include "dsp/convolver/SimCabinet.h"
#include <vector>

#include "dsp/circuits/pedals/BritBluesOD.h"
#include "dsp/circuits/pedals/GreenOD9.h"
#include "dsp/circuits/pedals/YellowAsymOD.h"
#include "dsp/circuits/pedals/RoundFuzzGe.h"
#include "dsp/circuits/pedals/TrebleBooster.h"
#include "dsp/circuits/pedals/PlusDist.h"
#include "dsp/circuits/pedals/BlackOpDist.h"
#include "dsp/circuits/pedals/GoldTransparentOD.h"
#include "dsp/circuits/pedals/OrangeDist.h"
#include "dsp/circuits/pedals/BritFuzzMk2.h"
#include "dsp/circuits/pedals/SustainFuzz.h"

#include "dsp/circuits/preamps/BritKT66Preamp.h"
#include "dsp/circuits/preamps/TweedPreamp.h"
#include "dsp/circuits/preamps/BlackfacePreamp.h"
#include "dsp/circuits/preamps/BritLeadPreamp.h"
#include "dsp/circuits/preamps/ClassA30Preamp.h"

#include "dsp/circuits/poweramps/PowerampKT66.h"
#include "dsp/circuits/poweramps/Poweramp6L6.h"
#include "dsp/circuits/TweedAmplifier.h"
#include "dsp/circuits/AB763Amplifier.h"
#include "dsp/circuits/Tweed1x8Amplifier.h"
#include "dsp/circuits/Tweed5E3Amplifier.h"
#include "dsp/circuits/Blackface1x10Amplifier.h"
#include "dsp/circuits/Blackface2x12Amplifier.h"
#include "dsp/circuits/SolidState25Amplifier.h"
#include "dsp/circuits/poweramps/Poweramp6V6.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"
#include "dsp/circuits/poweramps/PowerampEL34_2204.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
#include "dsp/circuits/poweramps/PowerampClassA15.h"
#include "dsp/circuits/poweramps/PowerampBritEL34.h"

#include "dsp/speaker/KlippelModel.h"
#include "dsp/speaker/ConeBreakup.h"
#include "dsp/convolver/PartitionedConvolver.h"
#include "dsp/convolver/EmbeddedCabinetIRs.h"
#include "dsp/convolver/WavLoader.h"
#include "dsp/wdf/Oversampler4x.h"
#include "dsp/utils/SmoothedValue.h"
#include "dsp/circuits/RigEnums.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <numbers>

namespace dsp::circuits {

/**
 * @brief 4th-Order Butterworth Subsonic Highpass Filter (24 dB/octave).
 * Cascaded two 2nd-order biquads in Direct Form II Transposed with 64-bit double precision.
 * Completely eliminates sub-audible mechanical rumblings (< 35 Hz), DC bias pumping, and motorboating.
 */
class SubsonicFilter4thOrder {
public:
    void prepare(double sampleRate, double fc = 35.0) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        fc_ = fc;
        updateCoefficients();
        reset();
    }

    void reset() noexcept {
        s1_1_ = 0.0; s2_1_ = 0.0;
        s1_2_ = 0.0; s2_2_ = 0.0;
    }

    [[nodiscard]] inline float processSample(float in) noexcept {
        const double x = static_cast<double>(in);
        // Stage 1 (Q = 0.54119610)
        const double y1 = b0_1_ * x + s1_1_;
        s1_1_ = b1_1_ * x - a1_1_ * y1 + s2_1_;
        s2_1_ = b2_1_ * x - a2_1_ * y1;

        // Stage 2 (Q = 1.30656296)
        const double y2 = b0_2_ * y1 + s1_2_;
        s1_2_ = b1_2_ * y1 - a1_2_ * y2 + s2_2_;
        s2_2_ = b2_2_ * y1 - a2_2_ * y2;

        return static_cast<float>(y2);
    }

private:
    void updateCoefficients() noexcept {
        const double w0 = 2.0 * std::numbers::pi * fc_ / sampleRate_;
        const double cosw0 = std::cos(w0);
        const double sinw0 = std::sin(w0);

        // 4th-order Butterworth pole Qs: Q1 = 1 / (2 * cos(pi/8)), Q2 = 1 / (2 * cos(3*pi/8))
        constexpr double q1 = 0.541196100146197;
        constexpr double q2 = 1.3065629648763765;

        // Stage 1
        {
            const double alpha = sinw0 / (2.0 * q1);
            const double a0 = 1.0 + alpha;
            const double invA0 = 1.0 / a0;
            b0_1_ = ((1.0 + cosw0) * 0.5) * invA0;
            b1_1_ = -(1.0 + cosw0) * invA0;
            b2_1_ = ((1.0 + cosw0) * 0.5) * invA0;
            a1_1_ = (-2.0 * cosw0) * invA0;
            a2_1_ = (1.0 - alpha) * invA0;
        }

        // Stage 2
        {
            const double alpha = sinw0 / (2.0 * q2);
            const double a0 = 1.0 + alpha;
            const double invA0 = 1.0 / a0;
            b0_2_ = ((1.0 + cosw0) * 0.5) * invA0;
            b1_2_ = -(1.0 + cosw0) * invA0;
            b2_2_ = ((1.0 + cosw0) * 0.5) * invA0;
            a1_2_ = (-2.0 * cosw0) * invA0;
            a2_2_ = (1.0 - alpha) * invA0;
        }
    }

    double sampleRate_ = 48000.0;
    double fc_ = 35.0;

    double b0_1_ = 1.0, b1_1_ = 0.0, b2_1_ = 0.0, a1_1_ = 0.0, a2_1_ = 0.0;
    double b0_2_ = 1.0, b1_2_ = 0.0, b2_2_ = 0.0, a1_2_ = 0.0, a2_2_ = 0.0;

    double s1_1_ = 0.0, s2_1_ = 0.0;
    double s1_2_ = 0.0, s2_2_ = 0.0;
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
    static constexpr size_t kSubsampleInterval = 16;
    void setTweedPowerSwitches(bool power,bool play,int ground) noexcept {tweedAmplifier_.setSwitches(power,play,ground);}
    bool isCompleteTweed()const noexcept {return preampType_==PreampType::Tweed5F6A&&powerampType_==PowerampType::_6L6_45W;}
    const TweedAmplifier& getTweedAmplifier()const noexcept{return tweedAmplifier_;}
    // AB763 preamp + 6V6 output stage = complete AB763 Deluxe Reverb path (coupled preamp,
    // 12AT7 PI, 6V6 pair, AB763 supply); every other combination keeps the modular stages.
    bool isCompleteAB763()const noexcept {return preampType_==PreampType::BlackfaceAB763&&powerampType_==PowerampType::_6V6_22W;}
    const AB763Amplifier& getAB763Amplifier()const noexcept{return ab763Amplifier_;}
    // The 1x8 combo (5F1) has one fixed circuit: preamp, single-ended 6V6 and its supply.
    bool isCompleteTweed1x8()const noexcept {return preampType_==PreampType::Tweed5F1;}
    const Tweed1x8Amplifier& getTweed1x8Amplifier()const noexcept{return tweed1x8Amplifier_;}
    // The Brit EL34 preamp always runs with its own phase inverter / output stage / supply.
    bool isCompleteBritEL34()const noexcept {return preampType_==PreampType::BritEL34;}
    Tweed1x8Amplifier& getTweed1x8AmplifierMutable()noexcept{return tweed1x8Amplifier_;}
    // The 1x12 combo (5E3): preamp, tone, PI, output stage and supply are one fixed circuit.
    bool isCompleteTweed5E3()const noexcept {return preampType_==PreampType::Tweed5E3;}
    const Tweed5E3Amplifier& getTweed5E3Amplifier()const noexcept{return tweed5E3Amplifier_;}
    Tweed5E3Amplifier& getTweed5E3AmplifierMutable()noexcept{return tweed5E3Amplifier_;}
    // The 1x10 combo (AA1164): preamp, reverb, tremolo, PI, output stage and supply are one circuit.
    bool isCompleteBlackface1x10()const noexcept {return preampType_==PreampType::Blackface1x10;}
    const Blackface1x10Amplifier& getBlackface1x10Amplifier()const noexcept{return blackface1x10Amplifier_;}
    Blackface1x10Amplifier& getBlackface1x10AmplifierMutable()noexcept{return blackface1x10Amplifier_;}
    // The 2x12 combo (AB763 2x12): both channels, reverb, vibrato, PI, output stage and supply are one circuit.
    bool isCompleteBlackface2x12()const noexcept {return preampType_==PreampType::Blackface2x12;}
    const Blackface2x12Amplifier& getBlackface2x12Amplifier()const noexcept{return blackface2x12Amplifier_;}
    Blackface2x12Amplifier& getBlackface2x12AmplifierMutable()noexcept{return blackface2x12Amplifier_;}
    // The solid-state reverb combo: op-amp preamp, reverb, power amplifier and supply are one circuit.
    bool isCompleteSolidState25()const noexcept {return preampType_==PreampType::SolidState25;}
    const SolidState25Amplifier& getSolidState25Amplifier()const noexcept{return solidState25Amplifier_;}
    SolidState25Amplifier& getSolidState25AmplifierMutable()noexcept{return solidState25Amplifier_;}

    [[nodiscard]] inline float getCouplingB0() const noexcept { return couplingB0_; }
    [[nodiscard]] inline float reviewCouplingB0() const noexcept { return getCouplingB0(); }
    inline void reviewAdvance(size_t n) noexcept { advanceAndApplySmoothing(n); }

    RigManager() noexcept {
        setRigPreset(RigPreset::BritKT66_62);
    }

    /**
     * @brief Prepare all internal DSP stages for real-time audio streaming.
     * @param sampleRate Sampling rate in Hz (e.g. 44100, 48000, 96000).
     * @param maxBlockSize Maximum buffer block size (default 64).
     */
    void prepare(double sampleRate, size_t maxBlockSize = 64) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        maxBlockSize_ = std::max(maxBlockSize, size_t(1));
        outputGainRamp_ = static_cast<float>(1.0 - std::exp(-1.0 / (sampleRate_ * 0.020)));
        currentOutputGain_ = targetOutputGain_;
        const double ampRate = oversamplingEnabled_ ? (sampleRate_ * dsp::wdf::Oversampler4x::factorForRate(sampleRate_)) : sampleRate_;

        // 1. Pedals
        pedalBritBluesOD_.prepare(ampRate);
        pedalGreenOD9_.prepare(ampRate);
        pedalYellowAsymOD_.prepare(ampRate);
        pedalRoundFuzzGe_.prepare(ampRate);
        pedalTrebleBooster_.prepare(ampRate);
        pedalPlusDist_.prepare(ampRate);
        pedalBlackOpDist_.prepare(ampRate);
        pedalGoldOD_.prepare(ampRate);
        pedalOrangeDist_.prepare(ampRate);
        pedalBritFuzzMk2_.prepare(ampRate);
        pedalSustainFuzz_.prepare(ampRate);

        // 2. Preamps
        preampBritKT66_.prepare(ampRate);
        preampTweed_.prepare(ampRate);
        preampBlackface_.prepare(ampRate);
        preampBritLead_.prepare(ampRate);
        preampClassA30_.prepare(ampRate);

        // 3. Poweramps
        powerampKT66_.prepare(ampRate);
        poweramp6L6_.prepare(ampRate);
        tweedAmplifier_.prepare(ampRate);
        ab763Amplifier_.prepare(ampRate);
        tweed1x8Amplifier_.prepare(ampRate);
        tweed5E3Amplifier_.prepare(ampRate);
        blackface1x10Amplifier_.prepare(ampRate);
        blackface2x12Amplifier_.prepare(ampRate);
        solidState25Amplifier_.prepare(ampRate);
        poweramp6V6_.prepare(ampRate);
        powerampEL34_.prepare(ampRate);
        powerampEL34_2204_.prepare(ampRate);
        powerampEL84_.prepare(ampRate);
        classA15_.prepare(ampRate);
        britEL34Power_.prepare(ampRate);
        britEL34Preamp_.prepare(ampRate);
        preampClassA30_.setLinkedPoweramp(&powerampEL84_);
        applyClassA30Linking();

        subBlockPhase_ = 0;

        // 4. Speaker, Breakup, Cabinet Convolver (Stereo L & R)
        openBackAlnicoCabLength_=convolver::OpenBackAlnicoCabinet::generate(sampleRate_,openBackAlnicoCabIR_.data());
        tweed4x10CabLength_=convolver::Tweed4x10Cabinet::generate(sampleRate_,tweed4x10CabIR_.data());
        for(std::size_t i=0;i<kDriverProxyCabs.size();++i)
            driverProxyCabLength_[i]=convolver::DriverProxyCabinet::generate(kDriverProxyCabs[i],sampleRate_,driverProxyCabIR_[i].data());
        simCabIR_.assign(11 * 3 * convolver::SimCabinet::capacity, 0.f); // #116 test build
        for(std::size_t c=0;c<11;++c) for(int m=0;m<convolver::SimCabinet::kMics;++m)
            simCabLength_[c][std::size_t(m)]=convolver::SimCabinet::generate(static_cast<CabType>(c),m,sampleRate_,simIR(c,std::size_t(m)));
        speaker_.prepare(sampleRate_);
        coneBreakup_.prepare(sampleRate_);
        cabConvolverL_.prepare(maxBlockSize_, 8192);
        cabConvolverR_.prepare(maxBlockSize_, 8192);

        oversampler_.prepare(sampleRate_, maxBlockSize_);
        ampBuffer1x_.resize(maxBlockSize_);

        // 5. Sub-sampled parameter smoothers (20 ms default ramp time)
        constexpr double kDefaultRampTimeSec = 0.020;
        smoothedPedalDrive_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedPedalTone_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedPedalLevel_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedGain_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedNormalVolume_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedBass_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedMiddle_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedTreble_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedPresence_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedSagAmount_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedPowerampMaster_.reset(sampleRate_, kDefaultRampTimeSec);
        smoothedReverbMix_.reset(sampleRate_, kDefaultRampTimeSec);

        isCabPrepared_ = false;
        dcBlockerR_ = static_cast<float>(1.0 - 2.0 * std::numbers::pi * 25.0 / ampRate);
        envDecay_ = static_cast<float>(1.0 - std::exp(-1.0 / (sampleRate_ * 0.050)));
        fadeStep_ = static_cast<float>(1.0 / (sampleRate_ * 0.050));
        subsonicFilterL_.prepare(sampleRate_, 50.0);
        subsonicFilterR_.prepare(sampleRate_, 50.0);
        setCabType(cabType_);

        ampRate_ = ampRate;
        updateInputCoupling();

        reset();
    }

    /**
     * @brief Reset all internal state buffers without deallocating memory.
     */
    void reset() noexcept {
        pedalBritBluesOD_.reset();
        pedalGreenOD9_.reset();
        pedalYellowAsymOD_.reset();
        pedalRoundFuzzGe_.reset();
        pedalTrebleBooster_.reset();
        pedalPlusDist_.reset();
        pedalBlackOpDist_.reset();
        pedalGoldOD_.reset();
        pedalOrangeDist_.reset();
        pedalBritFuzzMk2_.reset();
        pedalSustainFuzz_.reset();

        preampBritKT66_.reset();
        preampTweed_.reset();
        preampBlackface_.reset();
        preampBritLead_.reset();
        preampClassA30_.reset();

        powerampKT66_.reset();
        poweramp6L6_.reset();
        tweedAmplifier_.reset();
        // Settles the AB763 supply and re-solves the preamp/PI quiescent points at its rails.
        ab763Amplifier_.reset(preampBlackface_);
        tweed1x8Amplifier_.reset();
        tweed5E3Amplifier_.reset();
        blackface1x10Amplifier_.reset();
        blackface2x12Amplifier_.reset();
        solidState25Amplifier_.reset();
        poweramp6V6_.reset();
        powerampEL34_.reset();
        powerampEL34_2204_.reset();
        powerampEL84_.reset();
        classA15_.reset();
        britEL34Power_.reset();
        britEL34Preamp_.reset(britEL34Power_.getIdlePIRail());

        subBlockPhase_ = 0;

        speaker_.reset();
        coneBreakup_.reset();
        cabConvolverL_.reset();
        cabConvolverR_.reset();
        oversampler_.reset();
        subsonicFilterL_.reset();
        subsonicFilterR_.reset();

        backEMF_ = 0.0f;
        dcBlockerPreX_ = 0.0f;
        dcBlockerPreY_ = 0.0f;
        dcBlockerPowX_ = 0.0f;
        dcBlockerPowY_ = 0.0f;
        inputEnv_ = 0.0f;
        fadeGain_ = 1.0f;
        couplingS1_ = 0.0f;
    }

    /**
     * @brief Switch to one of the 5 authentic factory presets or Custom mode.
     */
    void setRigPreset(RigPreset preset) noexcept {
        currentPreset_ = preset;
        updateTargetOutputGain();
        if (preset == RigPreset::Custom) return;

        const auto cfg = getPresetConfig(preset);
        pedalType_ = cfg.pedal;
        preampType_ = cfg.preamp;
        powerampType_ = cfg.poweramp;
        updateBritLeadPreampSupply();
        setCabType(cfg.cab);

        setGain(cfg.gain);
        setBass(cfg.bass);
        setMiddle(cfg.middle);
        setTreble(cfg.treble);
        setPresence(cfg.presence);
        setSagAmount(cfg.sag);
        setMaster(cfg.powerampMaster);
        setReverbMix(cfg.reverbMix);
        applyAllCurrentParams();
        updateInputCoupling();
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
        updateTargetOutputGain();
        setMaster(0.85f);
        applyAllCurrentParams();
        updateInputCoupling();
    }

    // --- Component Routing Selectors ---
    inline void setPedalType(PedalType pedal) noexcept {
        if (pedalType_ != pedal) {
            pedalType_ = pedal;
            applyPedalDrive(smoothedPedalDrive_.getCurrentValue());
            applyPedalTone(smoothedPedalTone_.getCurrentValue());
            applyPedalLevel(smoothedPedalLevel_.getCurrentValue());
            updateInputCoupling();
        }
    }

    inline void setPedalBypass(bool bypass) noexcept {
        if (pedalBypass_ != bypass) {
            pedalBypass_ = bypass;
            updateInputCoupling();
        }
    }

    [[nodiscard]] inline bool isPedalBypassed() const noexcept { return pedalBypass_; }
    [[nodiscard]] inline bool getPedalBypass() const noexcept { return pedalBypass_; }

    inline void setGreenOD9CleanMod(bool enabled) noexcept {
        pedalGreenOD9_.setCleanMod(enabled);
    }
    [[nodiscard]] inline bool getGreenOD9CleanMod() const noexcept {
        return pedalGreenOD9_.getCleanMod();
    }

    /// Bluesbreaker factory version: false = later series, true = very first run (issue #61).
    inline void setBritBluesODFirstVersion(bool first) noexcept {
        pedalBritBluesOD_.setVersion(first ? pedals::BritBluesOD::Version::First
                                            : pedals::BritBluesOD::Version::Series);
    }
    [[nodiscard]] inline bool getBritBluesODFirstVersion() const noexcept {
        return pedalBritBluesOD_.getVersion() == pedals::BritBluesOD::Version::First;
    }

    /// Round Fuzz factory version: false = germanium, true = silicon BC108C (issue #115).
    inline void setRoundFuzzSilicon(bool silicon) noexcept { pedalRoundFuzzGe_.setSilicon(silicon); }
    /// Sustain Fuzz factory version: false = '77, true = '73.
    inline void setSustainFuzzVersion73(bool v73) noexcept {
        pedalSustainFuzz_.setVersion(v73 ? pedals::SustainFuzz::Version::V73 : pedals::SustainFuzz::Version::V77);
    }
    [[nodiscard]] inline bool getRoundFuzzSilicon() const noexcept { return pedalRoundFuzzGe_.getSilicon(); }

    inline void setPreampType(PreampType preamp) noexcept {
        preampType_ = preamp;
        currentPreset_ = RigPreset::Custom;
        updateTargetOutputGain();
        applyAllCurrentParams();
        updateInputCoupling();
    }

    inline void setPowerampType(PowerampType poweramp) noexcept {
        powerampType_ = poweramp;
        updateBritLeadPreampSupply();
        currentPreset_ = RigPreset::Custom;
        updateTargetOutputGain();
        applyAllCurrentParams();
    }

    [[nodiscard]] inline float getLoadImpedance() const noexcept {
        switch (powerampType_) {
            case PowerampType::KT66_30W: return powerampKT66_.getLoadImpedance();
            case PowerampType::_6L6_45W: return isCompleteTweed()?0.f:poweramp6L6_.getLoadImpedance();
            case PowerampType::_6V6_22W: return poweramp6V6_.getLoadImpedance();
            case PowerampType::EL34_100W: return powerampEL34_.getLoadImpedance();
            case PowerampType::EL34_50W: return powerampEL34_2204_.getLoadImpedance();
            case PowerampType::EL84_30W: return powerampEL84_.getLoadImpedance();
            // The 1x8 solve returns the speaker terminal voltage (voice coil and back-EMF inside).
            case PowerampType::SingleEnded6V6: return isCompleteTweed1x8()?0.f:poweramp6V6_.getLoadImpedance();
            case PowerampType::EL84_15W_ClassA15: return classA15_.getLoadImpedance();
            case PowerampType::EL34_Brit69: return britEL34Power_.getLoadImpedance();
            // The 5E3 solve returns the speaker terminal voltage (voice coil and back-EMF inside).
            case PowerampType::PushPull6V6_5E3: return 0.f;
            // The 1x10 solve returns the speaker terminal voltage as well.
            case PowerampType::PushPull6V6_1x10: return 0.f;
            case PowerampType::PushPull6L6_2x12: return 0.f;
            // The solid-state power amplifier drives the voice coil directly (solved inside).
            case PowerampType::SolidState25W: return 0.f;
        }
        return 0.40f;
    }


    // --- REVERB control: the AB763's own 100k reverb pot. Amps without a reverb in the
    // original circuit ignore it. ---
    inline void setReverbMix(float mix) noexcept {
        targetReverbMix_ = std::clamp(mix, 0.0f, 1.0f);
        smoothedReverbMix_.setCurrentAndTargetValue(targetReverbMix_);
        preampBlackface_.setReverb(targetReverbMix_);
        blackface1x10Amplifier_.setReverb(targetReverbMix_);
        blackface2x12Amplifier_.setReverb(targetReverbMix_);
        solidState25Amplifier_.setReverb(targetReverbMix_);
    }

    inline void setTargetReverbMix(float mix) noexcept {
        targetReverbMix_ = std::clamp(mix, 0.0f, 1.0f);
        smoothedReverbMix_.setTargetValue(targetReverbMix_);
    }

    inline void setReverbMixInstant(float mix) noexcept {
        targetReverbMix_ = std::clamp(mix, 0.0f, 1.0f);
        preampBlackface_.setReverb(targetReverbMix_);
        blackface1x10Amplifier_.setReverb(targetReverbMix_);
        blackface2x12Amplifier_.setReverb(targetReverbMix_);
        solidState25Amplifier_.setReverb(targetReverbMix_);
        smoothedReverbMix_.setCurrentAndTargetValue(targetReverbMix_);
    }

    [[nodiscard]] inline float getReverbMix() const noexcept { return targetReverbMix_; }

    void setCabType(CabType cab) noexcept {
        if (cab == cabType_ && isCabPrepared_) {
            return;
        }
        cabType_ = cab;
        isCabPrepared_ = true;

        switch (cab) {
            case CabType::OpenBackAlnico2x12: {
                // Two matched 15-ohm Alnico drivers in parallel. Re=11.8/2;
                // aggregate moving mass/damping/stiffness doubled, Fs=75Hz.
                // Modern Blue Re/Fs proxy; other parameters remain nominal.
                speaker_.setParameters({5.9f,.0004f,14.1421356f,.044f,2.6f,9770.9084f,
                    14500.f,21000.f,3.2e10f,105.f,2.f,.85f,.00393f});
                // Linear cone resonances already belong to the response curve.
                // Do not add the old arbitrary high-Q modal peaks a second time.
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Brit25W4x12: {
                speaker_.setParameters({ 6.5f, 0.00045f, 11.0f, 0.025f, 1.4f, 5500.0f, 15000.0f, 20000.0f, 3.0e10f, 100.0f, 2.0f, 1.8f, 0.00393f });
                // Manufacturer driver curve already holds the cone resonances/breakup
                // region; the former arbitrary modal peaks would count them twice.
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Tweed4x10: {
                // Modern P10Q manufacturer proxy. Full Bassman uses four drivers
                // inside its electrical solve; this load serves hybrid rigs only.
                speaker_.setParameters({5.57f,.00052f,6.07f,.0197f,1.117239927f,6289.308176f,
                    0.f,0.f,0.f,0.f,1.f,0.f,0.f});
                // Published SPL already contains the driver's broad resonances.
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Blackface1x12: {
                speaker_.setParameters({ 7.0f, 0.00050f, 10.5f, 0.028f, 1.6f, 5200.0f, 14000.0f, 19000.0f, 2.8e10f, 95.0f, 2.0f, 1.9f, 0.00393f });
                // Manufacturer driver curve already holds the cone resonances/breakup
                // region; the former arbitrary modal peaks would count them twice.
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Brit60W4x12: {
                speaker_.setParameters({ 6.5f, 0.00055f, 12.5f, 0.030f, 1.8f, 6200.0f, 15000.0f, 20000.0f, 3.0e10f, 100.0f, 2.0f, 1.8f, 0.00393f });
                // Manufacturer driver curve already holds the cone resonances/breakup
                // region; the former arbitrary modal peaks would count them twice.
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Tweed1x8: {
                // Jensen P8R 4 ohm T/S (docs/tweed-1x8-reference.md): Re 3.0, Le 0.21 mH,
                // Bl 3.72, Mms 9.3 g, Rms = 2 pi Fs Mms / Qms, Kms = 1 / Cms (164 um/N).
                speaker_.setParameters({3.0f,.00021f,3.72f,.0093f,.8694f,6097.561f,
                    0.f,0.f,0.f,0.f,1.f,0.f,0.f});
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Tweed1x12: {
                // Jensen P12R 8 ohm T/S (docs/reference-data/tweed-1x12-cabinet): Re 6.05,
                // Le 0.5 mH, Bl 5.53, Mms 25.2 g, Rms = 2 pi Fs Mms / Qms (80 Hz, 13.07),
                // Kms = 1 / Cms (157 um/N).
                speaker_.setParameters({6.05f,.0005f,5.53f,.0252f,.96915f,6369.4268f,
                    0.f,0.f,0.f,0.f,1.f,0.f,0.f});
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Blackface1x10: {
                // Jensen C10R 8 ohm T/S (docs/reference-data/blackface-1x10-cabinet): Re 6.7,
                // Le 0.53 mH, Bl 6.42, Mms 17.6 g, Rms = 2 pi Fs Mms / Qms (96.6 Hz, 9.0),
                // Kms = 1 / Cms (154 um/N).
                speaker_.setParameters({6.7f,.00053f,6.42f,.0176f,1.18691f,6493.5065f,
                    0.f,0.f,0.f,0.f,1.f,0.f,0.f});
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::Blackface2x12: {
                // Two Jensen C12N 8 ohm in parallel (4 ohm), as one equivalent driver: the
                // T/S table of docs/reference-data/deluxe-cabinet/thiele-small.json with Re and
                // Le halved and Mms, Rms, Kms doubled (each cone carries half the current):
                // Re 3.025, Le 0.45 mH, Bl 10.46, Mms 2 x 29.9 g,
                // Rms = 2 x 2 pi Fs Mms / Qms (113 Hz, 7.52), Kms = 2 / Cms (66 um/N).
                speaker_.setParameters({3.025f,.00045f,10.46f,.0598f,5.64626f,30303.0303f,
                    0.f,0.f,0.f,0.f,1.f,0.f,0.f});
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::BlueAlnico1x12: {
                // One 15-ohm Alnico driver: the single-driver values behind the
                // OpenBackAlnico2x12 pair (Re 11.8, Le 0.8 mH, Bl 10, mass/damping/
                // stiffness not doubled). It sits on the 15 R output tap.
                speaker_.setParameters({11.8f,.0008f,10.0f,.022f,1.3f,4885.4542f,
                    14500.f,21000.f,3.2e10f,105.f,2.f,.85f,.00393f});
                coneBreakup_.setAmount(0.f);
                break;
            }
            case CabType::BlueAlnico2x12: {
                speaker_.setParameters({ 6.2f, 0.00040f, 10.0f, 0.022f, 1.3f, 5800.0f, 14500.0f, 21000.0f, 3.2e10f, 105.0f, 2.0f, 1.7f, 0.00393f });
                // Manufacturer driver curve already holds the cone resonances/breakup
                // region; the former arbitrary modal peaks would count them twice.
                coneBreakup_.setAmount(0.f);
                break;
            }
        }
        // #116 test build: simulated cabinet -> load of the same driver/cabinet model
        // (linear T/S equivalent of the N drivers as wired; no Bl(x)/Kms(x)/thermal terms).
        if (simActive(cab)) {
            const auto& l = convolver::SimCabinet::load(cab);
            speaker_.setParameters({l.Re,l.Le,l.Bl,l.Mms,l.Rms,l.Kms,0.f,0.f,0.f,0.f,1.f,0.f,0.f});
            coneBreakup_.setAmount(0.f);
            // The complete Bassman solves its own four-driver load: give it the same model per driver.
            if (cab == CabType::Tweed4x10)
                tweedAmplifier_.setSpeakerDriver({l.Re*4.f,l.Le*4.f,l.Bl,l.Mms/4.f,l.Rms/4.f,l.Kms/4.f,0.f,0.f,0.f,0.f,1.f,0.f,0.f});
        } else if (cab == CabType::Tweed4x10) {
            tweedAmplifier_.setSpeakerDriver({5.57f,.00052f,6.07f,.0197f,1.117239927f,6289.308176f,0.f,0.f,0.f,0.f,1.f,0.f,0.f});
        }
        // AC30 output stage solves its own secondary current into this voice coil.
        powerampEL84_.setSpeakerLoad(static_cast<double>(speaker_.getParameters().Re0),
                                     static_cast<double>(speaker_.getParameters().Le0));
        tweed1x8Amplifier_.setSpeakerLoad(static_cast<double>(speaker_.getParameters().Re0),
                                          static_cast<double>(speaker_.getParameters().Le0));
        classA15_.setSpeakerLoad(static_cast<double>(speaker_.getParameters().Re0),
                                 static_cast<double>(speaker_.getParameters().Le0));
        tweed5E3Amplifier_.setSpeakerLoad(static_cast<double>(speaker_.getParameters().Re0),
                                          static_cast<double>(speaker_.getParameters().Le0));
        blackface1x10Amplifier_.setSpeakerLoad(static_cast<double>(speaker_.getParameters().Re0),
                                               static_cast<double>(speaker_.getParameters().Le0));
        blackface2x12Amplifier_.setSpeakerLoad(static_cast<double>(speaker_.getParameters().Re0),
                                               static_cast<double>(speaker_.getParameters().Le0));
        solidState25Amplifier_.setSpeakerLoad(static_cast<double>(speaker_.getParameters().Re0),
                                              static_cast<double>(speaker_.getParameters().Le0));
        generateAndLoadCabinetIR(cab);
    }

    /// #116 test build: 0 = proxy (old), 1..3 = simulated cabinet, mic close r4cm / close axis / 1 m.
    void setCabSource(int source) noexcept {
        source = std::clamp(source, 0, convolver::SimCabinet::kMics);
        if (source == cabSource_) return;
        cabSource_ = source; isCabPrepared_ = false; setCabType(cabType_);
    }
    [[nodiscard]] bool simActive(CabType cab) const noexcept { return cabSource_ > 0 && !simCabIR_.empty() && convolver::SimCabinet::available(cab); }

    void generateAndLoadCabinetIR(CabType cab) noexcept {
        builtinCab_=true; // every factory cabinet is one mono proxy response
        if(simActive(cab)) {
            const auto c=static_cast<std::size_t>(cab); const auto m=static_cast<std::size_t>(cabSource_-1);
            cabConvolverL_.loadImpulseResponse(simIR(c,m),simCabLength_[c][m],false);
            cabConvolverR_.loadImpulseResponse(simIR(c,m),simCabLength_[c][m],false);
            return;
        }
        if(cab==CabType::Tweed4x10) {
            cabConvolverL_.loadImpulseResponse(tweed4x10CabIR_.data(),tweed4x10CabLength_,false);
            cabConvolverR_.loadImpulseResponse(tweed4x10CabIR_.data(),tweed4x10CabLength_,false);
            return;
        }
        if(cab==CabType::OpenBackAlnico2x12) {
            cabConvolverL_.loadImpulseResponse(openBackAlnicoCabIR_.data(),openBackAlnicoCabLength_,false);
            cabConvolverR_.loadImpulseResponse(openBackAlnicoCabIR_.data(),openBackAlnicoCabLength_,false);
            return; // one mono combo; no invented dual-microphone delay
        }
        for(std::size_t i=0;i<kDriverProxyCabs.size();++i) if(kDriverProxyCabs[i]==cab) {
            cabConvolverL_.loadImpulseResponse(driverProxyCabIR_[i].data(),driverProxyCabLength_[i],false);
            cabConvolverR_.loadImpulseResponse(driverProxyCabIR_[i].data(),driverProxyCabLength_[i],false);
            return;
        }
    }

    // Acoustic output calibration (issues #56/#57). The line output follows what
    // the original radiates, not the terminal voltage: on-axis SPL at 1 m
    //   = S1k + 10 log10(N) + 10 log10(P),  P = V^2 / Zload
    // (N identical drivers in phase sharing the power P). The gain applied to the
    // speaker voltage is therefore 10^((S1k + 10 log10 N - kAcousticReferenceDb)/20)
    // * sqrt(8 / Zload): one 100 dB/1 W/1 m driver on an 8-ohm load keeps the former
    // line scale. S1k = 1 kHz level of the manufacturer curve the cabinet proxy is
    // built from (docs/reference-data/*-cabinet/), N = drivers in the original box.
    // Zload = nominal load of the active output stage (6L6/5881: Bassman 4x 8-ohm P10Q
    // in parallel = 2 ohm; all other stages drive their 8-ohm tap). User IRs carry no
    // sensitivity: they count as one 100 dB driver. Relative levels only, no
    // absolute SPL; a 2203 at full power stays below the safety limiter knee.
    static constexpr double kAcousticReferenceDb = 100.0;
    struct CabAcoustics { double sensitivityDb; int drivers; };
    [[nodiscard]] static constexpr CabAcoustics cabAcoustics(CabType cab) noexcept {
        switch (cab) {
            case CabType::Blackface1x12:             return {101.34900579220958, 1}; // Jensen C12N
            case CabType::Tweed4x10:              return {97.151924540322767, 4}; // Jensen P10Q
            case CabType::Brit25W4x12:          return {98.115047044985147, 4}; // Celestion G12M
            case CabType::BlueAlnico2x12:         return {99.094033130592209, 2}; // Celestion Blue (AC30)
            case CabType::Brit60W4x12:         return {100.85271680406393, 4}; // Celestion V30
            case CabType::OpenBackAlnico2x12: return {99.094033130592209, 2}; // Celestion Blue
            case CabType::Tweed1x8:              return {convolver::driver_data::tweed1x8P8RReferenceDb, 1}; // Jensen P8R
            case CabType::BlueAlnico1x12:     return {99.094033130592209, 1}; // Celestion Blue (AC15)
            case CabType::Tweed1x12:          return {convolver::driver_data::tweed1x12P12RReferenceDb, 1}; // Jensen P12R
            case CabType::Blackface1x10:      return {convolver::driver_data::blackface1x10C10RReferenceDb, 1}; // Jensen C10R
            case CabType::Blackface2x12:      return {101.34900579220958, 2}; // two Jensen C12N
        }
        return {kAcousticReferenceDb, 1};
    }
    [[nodiscard]] static float cabAcousticGain(CabType cab) noexcept {
        const auto a = cabAcoustics(cab);
        return static_cast<float>(std::pow(10.0, (a.sensitivityDb + 10.0 * std::log10(static_cast<double>(a.drivers))
                                                  - kAcousticReferenceDb) / 20.0));
    }
    /// Nominal speaker load of the active output stage (ohm): the 6L6/5881 stage
    /// (complete Bassman and modular Poweramp6L6 alike) drives a 2-ohm secondary,
    /// every other stage its 8-ohm tap.
    /// The Class-A 15 drives its single 15-ohm driver from the 15 R tap.
    [[nodiscard]] float ampLoadOhms() const noexcept {
        if (powerampType_ == PowerampType::_6L6_45W) return 2.0f;
        if (powerampType_ == PowerampType::SingleEnded6V6) return 4.0f; // 5F1: one 4-ohm P8R
        if (powerampType_ == PowerampType::EL84_15W_ClassA15) return 15.0f;
        if (powerampType_ == PowerampType::PushPull6L6_2x12) return 4.0f; // two 8-ohm C12N in parallel
        return 8.0f;
    }
    /// Gain from speaker terminal voltage to line output, without the fixed 0.05 * 0.15 line scale.
    [[nodiscard]] float acousticOutputGain() const noexcept {
        const float cabGain = builtinCab_ ? cabGain_[static_cast<std::size_t>(cabType_)] : 1.0f;
        return cabGain * std::sqrt(8.0f / ampLoadOhms());
    }

    [[nodiscard]] inline RigPreset getRigPreset() const noexcept { return currentPreset_; }
    [[nodiscard]] inline PedalType getPedalType() const noexcept { return pedalType_; }
    [[nodiscard]] inline PreampType getPreampType() const noexcept { return preampType_; }
    [[nodiscard]] inline PowerampType getPowerampType() const noexcept { return powerampType_; }
    [[nodiscard]] inline CabType getCabType() const noexcept { return cabType_; }

    // --- Public Rig Parameter Controls (Immediate & Target) ---
    inline void setPedalDrive(float val) noexcept {
        smoothedPedalDrive_.setCurrentAndTargetValue(val);
        applyPedalDrive(val);
    }
    inline void setTargetPedalDrive(float val) noexcept { smoothedPedalDrive_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedPedalDrive() const noexcept { return smoothedPedalDrive_.getCurrentValue(); }

    inline void setPedalTone(float val) noexcept {
        smoothedPedalTone_.setCurrentAndTargetValue(val);
        applyPedalTone(val);
    }
    inline void setTargetPedalTone(float val) noexcept { smoothedPedalTone_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedPedalTone() const noexcept { return smoothedPedalTone_.getCurrentValue(); }

    inline void setPedalLevel(float val) noexcept {
        smoothedPedalLevel_.setCurrentAndTargetValue(val);
        applyPedalLevel(val);
    }
    inline void setTargetPedalLevel(float val) noexcept { smoothedPedalLevel_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedPedalLevel() const noexcept { return smoothedPedalLevel_.getCurrentValue(); }

    inline void setGain(float val) noexcept {
        smoothedGain_.setCurrentAndTargetValue(val);
        applyGain(val);
    }
    inline void setTremolo(float speed,float intensity,bool enabled) noexcept {
        preampBritKT66_.setTremolo(speed,intensity,enabled); preampBlackface_.setTremolo(speed,intensity,enabled); preampClassA30_.setVibTremFootswitch(enabled);
        // 1x10: SPEED and INTENSITY pots; the VIBRATO pedal (open = running) follows the footswitch.
        blackface1x10Amplifier_.setSpeed(speed); blackface1x10Amplifier_.setIntensity(intensity); blackface1x10Amplifier_.setVibratoPedal(enabled);
        blackface2x12Amplifier_.setSpeed(speed); blackface2x12Amplifier_.setIntensity(intensity); blackface2x12Amplifier_.setVibratoPedal(enabled);
    }
    /**
     * Class-A 30 channel controls (OS/065): input jack(s) (0 Brilliant, 1 Normal, 2 Vib/Trem,
     * 3 Y into Brilliant + Normal, 4 Y into Brilliant + Vib/Trem), Normal volume VR1,
     * Vib/Trem volume VR4, speed switch SW1 (0 slow .. 2 fast), Vib/Trem switch SW3.
     * The footswitch SW2 follows setTremolo()'s enabled flag.
     */
    inline void setClassA30Channels(int input, float normalVolume, float vibTremVolume, int speed, bool tremolo) noexcept {
        input = std::clamp(input, 0, 4);
        if (input != classA30Input_) {
            classA30Input_ = input;
            preampClassA30_.setInput(static_cast<preamps::ClassA30Preamp::Input>(input));
            updateInputCoupling();
        }
        if (normalVolume != preampClassA30_.getNormalVolume()) preampClassA30_.setNormalVolume(normalVolume);
        if (static_cast<double>(vibTremVolume) != preampClassA30_.getVibTrem().getVolume()) preampClassA30_.setVibTremVolume(vibTremVolume);
        preampClassA30_.setVibTremSpeed(static_cast<preamps::ClassA30VibTrem::Speed>(std::clamp(speed, 0, 2)));
        preampClassA30_.setVibTremTremolo(tremolo);
    }
    // AB763 Normal channel tone controls (issue #30); the Normal volume shares setNormalVolume().
    inline void setNormalTreble(float val) noexcept { preampBlackface_.setNormalTreble(val); blackface2x12Amplifier_.setNormalTreble(val); }
    inline void setNormalBass(float val) noexcept { preampBlackface_.setNormalBass(val); blackface2x12Amplifier_.setNormalBass(val); }
    // AB763 2x12: Normal MIDDLE and the BRIGHT switches of both channels.
    inline void setNormalMiddle(float val) noexcept { blackface2x12Amplifier_.setNormalMiddle(val); }
    inline void setBrightSwitches(bool vibrato, bool normal) noexcept { blackface2x12Amplifier_.setVibratoBright(vibrato); blackface2x12Amplifier_.setNormalBright(normal); }
    inline void setReverbFootswitch(bool reverbOn) noexcept { preampBlackface_.setReverbFootswitch(reverbOn); blackface1x10Amplifier_.setReverbPedal(reverbOn); blackface2x12Amplifier_.setReverbPedal(reverbOn); solidState25Amplifier_.setReverbPedal(reverbOn); }
    inline void setNormalVolume(float val) noexcept { smoothedNormalVolume_.setCurrentAndTargetValue(val); applyNormalVolume(val); }
    inline void setTargetNormalVolume(float val) noexcept { smoothedNormalVolume_.setTargetValue(val); }
    inline void setInputChannel(int channel) noexcept {
        channel=std::clamp(channel,0,4);
        if(channel==inputChannel_) return;
        inputChannel_=channel;
        preampTweed_.setInputChannel(channel); preampBritKT66_.setInputChannel(channel); preampBlackface_.setInputChannel(channel);
        britEL34Preamp_.setInput(channel);
        tweed5E3Amplifier_.setInputJack(channel);
        blackface1x10Amplifier_.setInputJack(channel>=3 ? 1 : 0);   // INPUT 1 = choice 0, INPUT 2 = choice 3
        blackface2x12Amplifier_.setInputChannel(channel);            // same five jack choices as the AB763
        solidState25Amplifier_.setInputJack(channel>=3 ? 1 : 0);     // INPUT 1 = choice 0, INPUT 2 = choice 3
        updateInputCoupling();
    }
    // Brit Lead preamp supply nodes follow the MODEL switch (2204 / 2203 voltage table).
    inline void updateBritLeadPreampSupply() noexcept {
        using preamps::BritLeadPreamp;
        if (powerampType_ == PowerampType::EL34_100W)
            preampBritLead_.setSupplyVoltages(BritLeadPreamp::kV1Node2203, BritLeadPreamp::kV2Node2203);
        else if (powerampType_ == PowerampType::EL34_50W)
            preampBritLead_.setSupplyVoltages(BritLeadPreamp::kV1Node2204, BritLeadPreamp::kV2Node2204);
    }
    // Brit Lead input jack: false = High (J1), true = Low (J2, bypasses the first stage).
    inline void setBritLeadLowInput(bool low) noexcept {
        if(low==preampBritLead_.isLowInput()) return;
        preampBritLead_.setLowInput(low);
        updateInputCoupling();
    }
    [[nodiscard]] inline bool getBritLeadLowInput() const noexcept { return preampBritLead_.isLowInput(); }
    /// State of the pedal-to-amp input coupling filter (tests).
    [[nodiscard]] inline float getInputCouplingHistory() const noexcept { return couplingS1_; }
    inline void setTargetGain(float val) noexcept { smoothedGain_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedGain() const noexcept { return smoothedGain_.getCurrentValue(); }

    inline void setBass(float val) noexcept {
        smoothedBass_.setCurrentAndTargetValue(val);
        applyBass(val);
    }
    inline void setTargetBass(float val) noexcept { smoothedBass_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedBass() const noexcept { return smoothedBass_.getCurrentValue(); }

    inline void setMiddle(float val) noexcept {
        smoothedMiddle_.setCurrentAndTargetValue(val);
        applyMiddle(val);
    }
    inline void setTargetMiddle(float val) noexcept { smoothedMiddle_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedMiddle() const noexcept { return smoothedMiddle_.getCurrentValue(); }

    inline void setTreble(float val) noexcept {
        smoothedTreble_.setCurrentAndTargetValue(val);
        applyTreble(val);
    }
    inline void setTargetTreble(float val) noexcept { smoothedTreble_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedTreble() const noexcept { return smoothedTreble_.getCurrentValue(); }

    inline void setPresence(float val) noexcept {
        smoothedPresence_.setCurrentAndTargetValue(val);
        applyPresence(val);
    }
    inline void setTargetPresence(float val) noexcept { smoothedPresence_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedPresence() const noexcept { return smoothedPresence_.getCurrentValue(); }

    inline void setSagAmount(float val) noexcept {
        smoothedSagAmount_.setCurrentAndTargetValue(val);
        applySagAmount(val);
    }
    inline void setTargetSagAmount(float val) noexcept { smoothedSagAmount_.setTargetValue(val); }
    [[nodiscard]] inline float getSmoothedSagAmount() const noexcept { return smoothedSagAmount_.getCurrentValue(); }

    inline void setMaster(float val) noexcept {
        val = std::clamp(val, 0.0f, 1.0f);
        smoothedPowerampMaster_.setCurrentAndTargetValue(val);
        applyMaster(val);
    }
    inline void setTargetMaster(float val) noexcept {
        smoothedPowerampMaster_.setTargetValue(std::clamp(val, 0.0f, 1.0f));
    }
    [[nodiscard]] inline float getSmoothedMaster() const noexcept { return smoothedPowerampMaster_.getCurrentValue(); }
    [[nodiscard]] inline float getMaster() const noexcept { return smoothedPowerampMaster_.getCurrentValue(); }

    // Backward-compatibility aliases
    inline void setMasterGain(float val) noexcept { setMaster(val); }
    inline void setTargetMasterGain(float val) noexcept { setTargetMaster(val); }
    [[nodiscard]] inline float getSmoothedMasterGain() const noexcept { return getSmoothedMaster(); }
    [[nodiscard]] inline float getMasterGain() const noexcept { return getMaster(); }

    // Digital recording level only; outside all physical amp/cab/reverb feedback.
    static constexpr float kOutputLevelMinDb = -36.0f, kOutputLevelMaxDb = 24.0f;
    inline void setOutputLevelDb(float db) noexcept {
        db = std::clamp(db, kOutputLevelMinDb, kOutputLevelMaxDb);
        if (db == outputLevelDb_) return;
        outputLevelDb_ = db;
        updateTargetOutputGain();
    }

    // Level match (on by default in the plugin): a fixed trim per amp after the speaker, so
    // every amp at its factory settings is about as loud as the Brit Lead '81 when the amp
    // is switched. Off = the calibrated radiated level (acousticOutputGain), i.e. the real
    // loudness differences between the originals. Values: chord E2/B2/E3/B3 at 0.1 full scale
    // per note (35 mV at the jack, 1.0 = 0.35 V; a DAW input around -20 dBFS peak), factory controls and cabinet, RMS of the line
    // output relative to the Brit Lead '81 (test_output_calibration). The circuit itself is
    // not changed; turned up further, a clean amp gets louder as the original does.
    [[nodiscard]] static constexpr float levelMatchDb(RigPreset amp) noexcept {
        switch (amp) {
            case RigPreset::Blackface65:      return 11.5f;
            case RigPreset::Tweed59:          return 2.2f;
            case RigPreset::BritKT66_62:      return 6.6f;
            case RigPreset::ClassA30Chime:    return 3.7f;
            case RigPreset::BritLeadHighGain: return 0.0f;
            case RigPreset::Tweed58_1x8:      return 26.8f;
            case RigPreset::ClassA15EF86:     return 11.4f;
            case RigPreset::BritEL34_69:      return 1.3f;
            case RigPreset::Tweed57_1x12:     return 15.2f;
            case RigPreset::Blackface65_1x10: return 16.9f;
            case RigPreset::Blackface65_2x12: return 12.6f;
            case RigPreset::SolidState85_1x10: return 11.7f;
            case RigPreset::Custom:           return 0.0f;
        }
        return 0.0f;
    }
    inline void setLevelMatch(bool on) noexcept {
        if (on == levelMatch_) return;
        levelMatch_ = on;
        updateTargetOutputGain();
    }
    [[nodiscard]] bool getLevelMatch() const noexcept { return levelMatch_; }
    [[nodiscard]] float getTargetOutputGain() const noexcept { return targetOutputGain_; }

    inline void setCabBypass(bool bypass) noexcept {
        cabBypass_ = bypass;
    }

    [[nodiscard]] inline bool getCabBypass() const noexcept { return cabBypass_; }

    inline void setOversamplingEnabled(bool enabled) noexcept {
        if (oversamplingEnabled_ != enabled) {
            oversamplingEnabled_ = enabled;
            prepare(sampleRate_, maxBlockSize_);
        }
    }

    [[nodiscard]] inline bool isOversamplingEnabled() const noexcept {
        return oversamplingEnabled_;
    }

    [[nodiscard]] inline float getLatencyInSamples() const noexcept {
        return oversamplingEnabled_ ? dsp::wdf::Oversampler4x::getLatencyInSamples(dsp::wdf::Oversampler4x::factorForRate(sampleRate_)) : 0.0f;
    }

    // --- Physical Pedal-to-Amp Coupling Specs ---
    struct AmpInputSpec {
        float rLeak;     // Grid leak resistance to ground (Ohms)
        float rStopper;  // Grid stopper series resistance (Ohms)
        float cIn;       // Input capacitance: Miller + cable (Farads)
    };

    [[nodiscard]] inline AmpInputSpec getPreampInputSpec() const noexcept {
        switch (preampType_) {
            case PreampType::BritKT66:
                return { inputChannel_>=3 ? 136000.0f : inputChannel_==2 ? 500000.0f : 1000000.0f, 34000.0f, 200.0e-12f };
            case PreampType::Tweed5F6A:
                return { inputChannel_>=3 ? 136000.0f : inputChannel_==2 ? 500000.0f : 1000000.0f, 34000.0f, 160.0e-12f };
            case PreampType::BlackfaceAB763:
                // Input 1: 1M; Input 2: 68k/68k divider (136k); Y cable into both Input 1: 500k.
                return { inputChannel_>=3 ? 136000.0f : inputChannel_==2 ? 500000.0f : 1000000.0f, 34000.0f, 200.0e-12f };
            case PreampType::BritLead:
                // High: R2 1M at the jack, R3 68k to the first grid. Low: the jack sees
                // R5 470k (|| C4) in series with VR1 1M; no grid at the jack.
                return preampBritLead_.isLowInput() ? AmpInputSpec{ 1470000.0f, 0.0f, 0.0f }
                                                    : AmpInputSpec{ 1000000.0f, 68000.0f, 210.0e-12f };
            case PreampType::ClassA30ToneUnit:
                // One input: 1M grid leak; Y cable into two channels: two 1M leaks in parallel.
                return { classA30Input_>=3 ? 500000.0f : 1000000.0f, 0.0f, 200.0e-12f };
            case PreampType::Tweed5F1:
                // INPUT 1: 1M, both 68k in parallel (34k); INPUT 2: 68k/68k divider (136k).
                // Cin: V1a Miller capacitance, Cgk + Cgp (1 + |A|) with |A| ~ 33 (1.5k unbypassed).
                return { inputChannel_>=3 ? 136000.0f : 1000000.0f, 34000.0f, 60.0e-12f };
            case PreampType::ClassA15EF86:
                // R7 1M across input 1; the 68k || 68k grid feed is in ClassA15Network.
                return { 1000000.0f, 0.0f, 200.0e-12f };
            case PreampType::BritEL34:
                // Input I: 1M, 68k || 68k (34k, in BritEL34Preamp); input II: 68k / 68k divider;
                // Y cable into both input I jacks: two 1M in parallel.
                return { inputChannel_>=3 ? 136000.0f : inputChannel_==2 ? 500000.0f : 1000000.0f, 34000.0f, 200.0e-12f };
            case PreampType::Tweed5E3:
                // As the Bassman: high 1M, Y cable 500k, low 68k + 68k (136k). The 68k grid
                // feed and the V1 grid capacitances are in Tweed5E3Network.
                return { inputChannel_>=3 ? 136000.0f : inputChannel_==2 ? 500000.0f : 1000000.0f, 0.0f, 200.0e-12f };
            case PreampType::Blackface1x10:
                // INPUT 1: 1M; INPUT 2: 68k + 68k (136k). The 68k grid feed and the V1A grid
                // capacitances are in Blackface1x10Amplifier.
                return { inputChannel_>=3 ? 136000.0f : 1000000.0f, 0.0f, 200.0e-12f };
            case PreampType::Blackface2x12:
                // As the AB763: Input 1 1M, Y cable 500k, Input 2 136k. The 68k || 68k grid feed
                // and the V1A/V2A grid capacitances are in Blackface2x12Amplifier.
                return { inputChannel_>=3 ? 136000.0f : inputChannel_==2 ? 500000.0f : 1000000.0f, 0.0f, 200.0e-12f };
            case PreampType::SolidState25:
                // INPUT 1: R1 || R2 (16.5k) + R3 470k; INPUT 2: R2 33k + (R1 || R3). The 16.5k
                // source resistance and the divider are in SolidState25Amplifier.
                return { inputChannel_>=3 ? 64000.0f : 486500.0f, 0.0f, 200.0e-12f };
        }
        return { 1000000.0f, 34000.0f, 200.0e-12f };
    }

    [[nodiscard]] inline float getCurrentPedalOutputImpedance() const noexcept {
        if (pedalBypass_) {
            return 6500.0f; // Direct passive guitar pickup DC resistance + cable
        }
        switch (pedalType_) {
            case PedalType::None:
                return 6500.0f; // Direct passive guitar pickup DC resistance + cable
            case PedalType::BritBluesOD:
                return pedalBritBluesOD_.getOutputImpedance();
            case PedalType::GreenOD9:
                return pedalGreenOD9_.getOutputImpedance();
            case PedalType::YellowAsymOD:
                return pedalYellowAsymOD_.getOutputImpedance();
            case PedalType::RoundFuzzGe:
                return pedalRoundFuzzGe_.getOutputImpedance();
            case PedalType::TrebleBooster:
                return pedalTrebleBooster_.getOutputImpedance();
            case PedalType::PlusDist:
                return pedalPlusDist_.getOutputImpedance();
            case PedalType::BlackOpDist:
                return pedalBlackOpDist_.getOutputImpedance();
            case PedalType::GoldTransparentOD:
                return pedalGoldOD_.getOutputImpedance();
            case PedalType::OrangeDist:
                return pedalOrangeDist_.getOutputImpedance();
            case PedalType::BritFuzzMk2:
                return pedalBritFuzzMk2_.getOutputImpedance();
            case PedalType::SustainFuzz:
                return pedalSustainFuzz_.getOutputImpedance();
        }
        return 6500.0f;
    }

    // --- Real-time Audio Processing ---

    /**
     * @brief Process a single sample through the non-linear amplifier core (Pedal, Preamp, Poweramp, DC-Blockers).
     */
    [[nodiscard]] inline float processAmpSample(float in, float backEMF) noexcept {
        // 1. Pedal Stage (authentic guitar pickup voltage: 1.0 FS maps to 0.35V peak transient)
        constexpr float kPickupVoltageScaling = 0.35f;
        const float vIn = in * kPickupVoltageScaling;
        float vPedal = vIn;
        if (!pedalBypass_) {
            switch (pedalType_) {
                case PedalType::None:
                    vPedal = vIn;
                    break;
                case PedalType::BritBluesOD:
                    vPedal = pedalBritBluesOD_.processSample(vIn);
                    break;
                case PedalType::GreenOD9:
                    vPedal = pedalGreenOD9_.processSample(vIn);
                    break;
                case PedalType::YellowAsymOD:
                    vPedal = pedalYellowAsymOD_.processSample(vIn);
                    break;
                case PedalType::RoundFuzzGe:
                    vPedal = pedalRoundFuzzGe_.processSample(vIn);
                    break;
                case PedalType::TrebleBooster:
                    vPedal = pedalTrebleBooster_.processSample(vIn);
                    break;
                case PedalType::PlusDist:
                    vPedal = pedalPlusDist_.processSample(vIn);
                    break;
                case PedalType::BlackOpDist:
                    vPedal = pedalBlackOpDist_.processSample(vIn);
                    break;
                case PedalType::GoldTransparentOD:
                    vPedal = pedalGoldOD_.processSample(vIn);
                    break;
                case PedalType::OrangeDist:
                    vPedal = pedalOrangeDist_.processSample(vIn);
                    break;
                case PedalType::BritFuzzMk2:
                    vPedal = pedalBritFuzzMk2_.processSample(vIn);
                    break;
                case PedalType::SustainFuzz:
                    vPedal = pedalSustainFuzz_.processSample(vIn);
                    break;
            }
        }

        // 1.5. Physical Pedal-to-Amp Input Coupling Filter
        // Simulates authentic loading: Rleak (1M) attenuation and Rthev * Cin (Miller + cable) HF roll-off
        const float vGrid = couplingB0_ * vPedal + couplingS1_;
        couplingS1_ = couplingB1_ * vPedal - couplingA1_ * vGrid;

        float vPoweramp=0.0f;
        if(preampType_==PreampType::Tweed5F6A && powerampType_==PowerampType::_6L6_45W){
            vPoweramp=tweedAmplifier_.processSample(vGrid,poweramp6L6_.getPresence(),preampTweed_);
        }else if(isCompleteAB763()){
            vPoweramp=ab763Amplifier_.processSample(vGrid,backEMF,preampBlackface_);
            ab763RailDriven_=true;
        }else if(isCompleteTweed1x8()){
            // INPUT 2 is the 68k/68k divider (V/2, Thevenin 34k as the stopper), as the AB763.
            vPoweramp=tweed1x8Amplifier_.processSample(inputChannel_>=3 ? 0.5f*vGrid : vGrid,backEMF);
        }else if(isCompleteBritEL34()){
            // Preamp V2 / V1 nodes hang off the phase inverter node of the HT supply
            // (one-sample coupling in both directions).
            britEL34Preamp_.setRailVoltage(britEL34Power_.getPIRail());
            const float vPI = static_cast<float>(britEL34Preamp_.processSample(vGrid));
            britEL34Power_.setPreampLoad(britEL34Preamp_.supplyCurrent());
            vPoweramp = britEL34Power_.processSample(vPI, backEMF);
        }else if(isCompleteTweed5E3()){
            // The jack voltage; jack routing and the 68k dividers are in Tweed5E3Network.
            vPoweramp=tweed5E3Amplifier_.processSample(vGrid,backEMF);
        }else if(isCompleteBlackface1x10()){
            // The jack voltage; the jack divider and 68k feed are in Blackface1x10Amplifier.
            vPoweramp=blackface1x10Amplifier_.processSample(vGrid,backEMF);
        }else if(isCompleteBlackface2x12()){
            // The jack voltage; jack routing and the 68k feeds are in Blackface2x12Amplifier.
            vPoweramp=blackface2x12Amplifier_.processSample(vGrid,backEMF);
        }else if(isCompleteSolidState25()){
            // The jack voltage; the jack divider is in SolidState25Amplifier.
            vPoweramp=solidState25Amplifier_.processSample(vGrid,backEMF);
        }else{
        // 2. Preamp Stage
        float vPreamp = vGrid;
        switch (preampType_) {
            case PreampType::BritKT66:
                vPreamp = preampBritKT66_.processSample(vGrid);
                break;
            case PreampType::Tweed5F6A:
                vPreamp = preampTweed_.processSample(vGrid);
                break;
            case PreampType::BlackfaceAB763:
                // Modular routing: the PI grid node is terminated by its own 1M to ground.
                preampBlackface_.setPICoupled(false);
                if (ab763RailDriven_) {
                    // Leaving the complete path: the modular preamp runs on its
                    // nominal node D again, not on the last sagged AB763 rail.
                    preampBlackface_.setSupplyVoltage(preampBlackface_.getNominalSupplyVoltage());
                    preampBlackface_.setSupplyVoltageB(415.0);
                    ab763RailDriven_ = false;
                }
                vPreamp = preampBlackface_.processSample(vGrid);
                break;
            case PreampType::BritLead:
                vPreamp = preampBritLead_.processSample(vGrid);
                break;
            case PreampType::ClassA30ToneUnit:
                vPreamp = preampClassA30_.processSample(vGrid);
                break;
            case PreampType::Tweed5F1:
                break; // always the complete 1x8 path (isCompleteTweed1x8)
            case PreampType::ClassA15EF86:
                vPreamp = vGrid; // the input jack: the whole channel is solved in PowerampClassA15
                break;
            case PreampType::BritEL34:
                break; // always the complete BritEL34 path (isCompleteBritEL34)
            case PreampType::Tweed5E3:
                break; // always the complete 1x12 path (isCompleteTweed5E3)
            case PreampType::Blackface1x10:
                break; // always the complete 1x10 path (isCompleteBlackface1x10)
            case PreampType::Blackface2x12:
                break; // always the complete 2x12 path (isCompleteBlackface2x12)
            case PreampType::SolidState25:
                break; // always the complete solid-state path (isCompleteSolidState25)
        }

        // DC Blocker after Preamp Stage
        const float vPreDc = vPreamp - dcBlockerPreX_ + dcBlockerR_ * dcBlockerPreY_;
        dcBlockerPreX_ = vPreamp;
        dcBlockerPreY_ = vPreDc;
        // The Bassman now has its original20n PI input capacitor. Do not
        // insert an additional unpinned25Hz high-pass between its stages.
        if (!(preampType_==PreampType::Tweed5F6A && powerampType_==PowerampType::_6L6_45W)
            && preampType_ != PreampType::ClassA15EF86)
            vPreamp = vPreDc;

        // Note: Preamp BlackfaceAB763 provides the complete modular dry path.

        // 3. Poweramp Stage with bidirectional Speaker Back-EMF

        switch (powerampType_) {
            case PowerampType::KT66_30W:
                vPoweramp = powerampKT66_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::_6L6_45W:
                vPoweramp = poweramp6L6_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::_6V6_22W:
                vPoweramp = poweramp6V6_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::EL34_100W:
                vPoweramp = powerampEL34_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::EL34_50W:
                vPoweramp = powerampEL34_2204_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::EL84_30W:
                vPoweramp = powerampEL84_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::SingleEnded6V6:
                // Modular fallback only; the 1x8 output stage needs its own preamp network.
                vPoweramp = poweramp6V6_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::EL84_15W_ClassA15:
                vPoweramp = classA15_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::EL34_Brit69:
                // Modular fallback only: the preamp's own supply nodes are not coupled here.
                vPoweramp = britEL34Power_.processSample(vPreamp, backEMF);
                break;
            case PowerampType::PushPull6V6_5E3:
                // Only reachable with another preamp (not a factory rig): its own network
                // is the whole 5E3, so the jack voltage goes in.
                vPoweramp = tweed5E3Amplifier_.processSample(vGrid, backEMF);
                break;
            case PowerampType::PushPull6V6_1x10:
                // Same for the 1x10: its network is the whole amplifier.
                vPoweramp = blackface1x10Amplifier_.processSample(vGrid, backEMF);
                break;
            case PowerampType::PushPull6L6_2x12:
                vPoweramp = blackface2x12Amplifier_.processSample(vGrid, backEMF);
                break;
            case PowerampType::SolidState25W:
                vPoweramp = solidState25Amplifier_.processSample(vGrid, backEMF);
                break;
        }

        }

        // Poweramps return loaded terminal voltage for their internal NFB.
        // Remove its held back-EMF term here: the acoustic stage adds that term
        // once at base rate, after decimation. Adding it in both places creates
        // excess positive feedback (especially with the zero-NFB AC30).
        vPoweramp -= getLoadImpedance() * backEMF;

        // DC Blocker after Poweramp Stage
        const float vPowDc = vPoweramp - dcBlockerPowX_ + dcBlockerR_ * dcBlockerPowY_;
        dcBlockerPowX_ = vPoweramp;
        dcBlockerPowY_ = vPowDc;

        return vPowDc;
    }

    /**
     * @brief Smooth safety soft-limiter capped strictly at -0.1 dBFS (0.988 lin).
     */
    [[nodiscard]] static inline float applySafetyLimiter(float x) noexcept {
        if (std::isnan(x) || std::isinf(x)) [[unlikely]] {
            return 0.0f;
        }
        constexpr float kLimit = 0.988f; // -0.1 dBFS
        constexpr float kKnee = 0.70f;
        const float absX = std::abs(x);
        if (absX <= kKnee) {
            return x;
        }
        const float excess = absX - kKnee;
        const float maxExcess = kLimit - kKnee;
        const float compressed = kKnee + maxExcess * std::tanh(excess / maxExcess);
        const float result = std::min(compressed, kLimit);
        return (x >= 0.0f) ? result : -result;
    }
    [[nodiscard]] inline bool isAnySmoothingActive() const noexcept {
        return smoothedPedalDrive_.isSmoothing() ||
               smoothedPedalTone_.isSmoothing()  ||
               smoothedPedalLevel_.isSmoothing() ||
               smoothedGain_.isSmoothing()       || smoothedNormalVolume_.isSmoothing() ||
               smoothedBass_.isSmoothing()       ||
               smoothedMiddle_.isSmoothing()     ||
               smoothedTreble_.isSmoothing()     ||
               smoothedPresence_.isSmoothing()   ||
               smoothedSagAmount_.isSmoothing()  ||
               smoothedPowerampMaster_.isSmoothing() ||
               smoothedReverbMix_.isSmoothing();
    }

    inline void advanceAndApplySmoothing(size_t numSamples) noexcept {
        if (smoothedPedalDrive_.isSmoothing()) {
            smoothedPedalDrive_.skip(numSamples);
            applyPedalDrive(smoothedPedalDrive_.getCurrentValue());
        }
        if (smoothedPedalTone_.isSmoothing()) {
            smoothedPedalTone_.skip(numSamples);
            applyPedalTone(smoothedPedalTone_.getCurrentValue());
        }
        if (smoothedPedalLevel_.isSmoothing()) {
            smoothedPedalLevel_.skip(numSamples);
            applyPedalLevel(smoothedPedalLevel_.getCurrentValue());
        }
        if (smoothedNormalVolume_.isSmoothing()) {
            smoothedNormalVolume_.skip(numSamples);
            applyNormalVolume(smoothedNormalVolume_.getCurrentValue());
        }
        if (smoothedGain_.isSmoothing()) {
            smoothedGain_.skip(numSamples);
            applyGain(smoothedGain_.getCurrentValue());
        }
        if (smoothedBass_.isSmoothing()) {
            smoothedBass_.skip(numSamples);
            applyBass(smoothedBass_.getCurrentValue());
        }
        if (smoothedMiddle_.isSmoothing()) {
            smoothedMiddle_.skip(numSamples);
            applyMiddle(smoothedMiddle_.getCurrentValue());
        }
        if (smoothedTreble_.isSmoothing()) {
            smoothedTreble_.skip(numSamples);
            applyTreble(smoothedTreble_.getCurrentValue());
        }
        if (smoothedPresence_.isSmoothing()) {
            smoothedPresence_.skip(numSamples);
            applyPresence(smoothedPresence_.getCurrentValue());
        }
        if (smoothedSagAmount_.isSmoothing()) {
            smoothedSagAmount_.skip(numSamples);
            applySagAmount(smoothedSagAmount_.getCurrentValue());
        }
        if (smoothedPowerampMaster_.isSmoothing()) {
            smoothedPowerampMaster_.skip(numSamples);
            applyMaster(smoothedPowerampMaster_.getCurrentValue());
        }
        if (smoothedReverbMix_.isSmoothing()) {
            smoothedReverbMix_.skip(numSamples);
            targetReverbMix_ = smoothedReverbMix_.getCurrentValue();
            // AB763: the REVERB knob is the amp's own 100k reverb pot (issue #32).
            preampBlackface_.setReverb(targetReverbMix_);
            blackface1x10Amplifier_.setReverb(targetReverbMix_);   // its own 100k REVERB pot
            blackface2x12Amplifier_.setReverb(targetReverbMix_);
            solidState25Amplifier_.setReverb(targetReverbMix_);
        }
    }

    /**
     * @brief Process a sub-block of samples through the amplifier and acoustic stages.
     */
    inline void processSubBlock(float* buffer, size_t numSamples) noexcept {
        if (buffer == nullptr || numSamples == 0) return;

        if (ampBuffer1x_.size() < numSamples) {
            ampBuffer1x_.resize(numSamples);
        }
        float* ampOut = ampBuffer1x_.data();

        if (oversamplingEnabled_) {
            auto& buf4x = oversampler_.getOversampledBuffer(numSamples);
            oversampler_.upsample(buffer, buf4x.data(), numSamples);
            const size_t numSamples4x = numSamples * static_cast<size_t>(oversampler_.getFactor());
            for (size_t i = 0; i < numSamples4x; ++i) {
                buf4x[i] = processAmpSample(buf4x[i], backEMF_);
            }
            oversampler_.downsample(buf4x.data(), ampOut, numSamples);
        } else {
            for (size_t i = 0; i < numSamples; ++i) {
                ampOut[i] = processAmpSample(buffer[i], backEMF_);
            }
        }

        const float kLoad = getLoadImpedance();

        // Output stage: speaker, envelope tracking, breakup, convolver, subsonic filter, reverb, limiter
        for (size_t i = 0; i < numSamples; ++i) {
            if (fadeGain_ < 1.0f) [[unlikely]] {
                fadeGain_ = std::min(1.0f, fadeGain_ + fadeStep_);
            }
            const float inSample = buffer[i];
            const float vThev = ampOut[i];

            // Real-time continuous sample-by-sample acoustic terminal coupling
            float vPoweramp = vThev + kLoad * backEMF_;

            // Safety check against NaN / Inf in poweramp output
            if (!std::isfinite(vPoweramp)) [[unlikely]] {
                vPoweramp = 0.0f;
            }

            // Output stage: speaker, envelope tracking, breakup, convolver, limiter
            const float absIn = std::max(std::abs(inSample), springTailLevel());
            if (absIn > inputEnv_) {
                inputEnv_ = absIn;
            } else {
                inputEnv_ += envDecay_ * (absIn - inputEnv_);
            }
            const float gateGain = std::min(1.0f, inputEnv_ * 10000.0f);

            float rawOut = 0.0f;
            if (cabBypass_) {
                // Cab bypass: scale down poweramp output directly to line level
                rawOut = vPoweramp * 0.0015f * gateGain * fadeGain_;
            } else {
                // Full physical acoustic chain:
                // 1. Voice coil dynamics & non-linear electro-mechanical Back-EMF into poweramp
                if(!isCompleteTweed())(void)speaker_.processSample(vPoweramp);
                // Acoustic feedback runs at base sample rate; holding it for 16 samples
                // produces fs/16 modulation sidebands in every cabinet-enabled rig.
                backEMF_ = isCompleteTweed()?0.f:speaker_.getBackEMF() * gateGain;

                // 2. Dynamic cone breakup & non-linear membrane saturation on poweramp drive
                constexpr float kDriveScale = 0.05f;
                const float pBreakup = coneBreakup_.processSample(vPoweramp * kDriveScale);

                // 3. Cabinet impulse response convolution (authentic speaker & cabinet acoustics)
                const float pOut = cabConvolverL_.processSample(pBreakup) * gateGain;
                if(!builtinCab_) (void)cabConvolverR_.processSample(pBreakup);

                // Radiated level, not terminal voltage (acousticOutputGain, #56).
                const float kOutputCalibration = 0.15f * acousticOutputGain();
                rawOut = pOut * kOutputCalibration * fadeGain_;
            }

            // 5. 4th-Order Subsonic Filtering (< 35 Hz rumble cutoff)
            const float outClean = subsonicFilterL_.processSample(rawOut);

            currentOutputGain_ += outputGainRamp_ * (targetOutputGain_ - currentOutputGain_);
            buffer[i] = applySafetyLimiter(currentOutputGain_ * outClean);
        }
    }

    /**
     * @brief Process a sub-block of samples through mono amplifier into stereo acoustic soundstage.
     */
    inline void processSubBlockStereo(const float* inMono, float* outL, float* outR, size_t numSamples) noexcept {
        if (inMono == nullptr || outL == nullptr || outR == nullptr || numSamples == 0) return;

        if (ampBuffer1x_.size() < numSamples) {
            ampBuffer1x_.resize(numSamples);
        }
        float* ampOut = ampBuffer1x_.data();

        if (oversamplingEnabled_) {
            auto& buf4x = oversampler_.getOversampledBuffer(numSamples);
            oversampler_.upsample(inMono, buf4x.data(), numSamples);
            const size_t numSamples4x = numSamples * static_cast<size_t>(oversampler_.getFactor());
            for (size_t i = 0; i < numSamples4x; ++i) {
                buf4x[i] = processAmpSample(buf4x[i], backEMF_);
            }
            oversampler_.downsample(buf4x.data(), ampOut, numSamples);
        } else {
            for (size_t i = 0; i < numSamples; ++i) {
                ampOut[i] = processAmpSample(inMono[i], backEMF_);
            }
        }

        const float kLoad = getLoadImpedance();

        for (size_t i = 0; i < numSamples; ++i) {
            if (fadeGain_ < 1.0f) [[unlikely]] {
                fadeGain_ = std::min(1.0f, fadeGain_ + fadeStep_);
            }
            const float inSample = inMono[i];
            const float vThev = ampOut[i];

            // Real-time continuous sample-by-sample acoustic terminal coupling
            float vPoweramp = vThev + kLoad * backEMF_;

            if (!std::isfinite(vPoweramp)) [[unlikely]] {
                vPoweramp = 0.0f;
            }

            const float absIn = std::max(std::abs(inSample), springTailLevel());
            if (absIn > inputEnv_) {
                inputEnv_ = absIn;
            } else {
                inputEnv_ += envDecay_ * (absIn - inputEnv_);
            }
            const float gateGain = std::min(1.0f, inputEnv_ * 10000.0f);

            float rawOutL = 0.0f;
            float rawOutR = 0.0f;
            if (cabBypass_) {
                rawOutL = vPoweramp * 0.0015f * gateGain * fadeGain_;
                rawOutR = rawOutL;
            } else {
                // 1. Voice coil dynamics & electro-mechanical Back-EMF into poweramp
                if(!isCompleteTweed())(void)speaker_.processSample(vPoweramp);
                // Acoustic feedback runs at base sample rate; holding it for 16 samples
                // produces fs/16 modulation sidebands in every cabinet-enabled rig.
                backEMF_ = isCompleteTweed()?0.f:speaker_.getBackEMF() * gateGain;

                // 2. Dynamic cone breakup & non-linear membrane saturation on poweramp drive
                constexpr float kDriveScale = 0.05f;
                const float pBreakup = coneBreakup_.processSample(vPoweramp * kDriveScale);

                // 3. Cabinet impulse response convolution (authentic stereo speaker soundstage)
                const float pOutL = cabConvolverL_.processSample(pBreakup) * gateGain;
                const float pOutR = builtinCab_ ? pOutL : cabConvolverR_.processSample(pBreakup) * gateGain;

                // Radiated level, not terminal voltage (acousticOutputGain, #56).
                const float kOutputCalibration = 0.15f * acousticOutputGain();
                rawOutL = pOutL * kOutputCalibration * fadeGain_;
                rawOutR = pOutR * kOutputCalibration * fadeGain_;
            }

            // 5. 4th-Order Subsonic Filtering (< 35 Hz rumble cutoff)
            const float outCleanL = subsonicFilterL_.processSample(rawOutL);
            const float outCleanR = subsonicFilterR_.processSample(rawOutR);

            currentOutputGain_ += outputGainRamp_ * (targetOutputGain_ - currentOutputGain_);
            outL[i] = applySafetyLimiter(currentOutputGain_ * outCleanL);
            outR[i] = applySafetyLimiter(currentOutputGain_ * outCleanR);
        }
    }

    /**
     * @brief Process an audio block in-place with sub-sampled parameter smoothing (Zero-Heap, noexcept, inline).
     */
    inline void processBlock(float* buffer, size_t numSamples) noexcept {
        if (buffer == nullptr || numSamples == 0) return;

        size_t samplesRemaining = numSamples;
        size_t offset = 0;

        while (samplesRemaining > 0) {
            if (subBlockPhase_ == 0 && isAnySmoothingActive()) {
                advanceAndApplySmoothing(kSubsampleInterval);
            }
            const size_t roomInRaster = kSubsampleInterval - subBlockPhase_;
            const size_t chunkSize = isCompleteTweed() ? std::min(samplesRemaining, roomInRaster) : std::min({samplesRemaining, roomInRaster, size_t{1}});
            processSubBlock(buffer + offset, chunkSize);
            offset += chunkSize;
            samplesRemaining -= chunkSize;
            subBlockPhase_ = (subBlockPhase_ + chunkSize) % kSubsampleInterval;
        }
    }

    /**
     * @brief Process mono guitar input into realistic stereo acoustic soundstage.
     */
    inline void processBlockStereo(const float* inMono, float* outL, float* outR, size_t numSamples) noexcept {
        if (inMono == nullptr || outL == nullptr || outR == nullptr || numSamples == 0) return;

        size_t samplesRemaining = numSamples;
        size_t offset = 0;

        while (samplesRemaining > 0) {
            if (subBlockPhase_ == 0 && isAnySmoothingActive()) {
                advanceAndApplySmoothing(kSubsampleInterval);
            }
            const size_t roomInRaster = kSubsampleInterval - subBlockPhase_;
            const size_t chunkSize = isCompleteTweed() ? std::min(samplesRemaining, roomInRaster) : std::min({samplesRemaining, roomInRaster, size_t{1}});
            processSubBlockStereo(inMono + offset, outL + offset, outR + offset, chunkSize);
            offset += chunkSize;
            samplesRemaining -= chunkSize;
            subBlockPhase_ = (subBlockPhase_ + chunkSize) % kSubsampleInterval;
        }
    }

    /**
     * @brief In-place stereo block processing (channel 0 = Left / Mono input, channel 1 = Right).
     */
    inline void processBlockStereo(float* left, float* right, size_t numSamples) noexcept {
        processBlockStereo(left, left, right, numSamples);
    }

    /**
     * @brief Process a single audio sample (Zero-Heap, noexcept, inline).
     */
    [[nodiscard]] inline float processSample(float in) noexcept {
        float sample = in;
        processBlock(&sample, 1);
        return sample;
    }

    /**
     * @brief Process an audio block out-of-place (Zero-Heap, noexcept, inline).
     */
    inline void processBlock(const float* in, float* out, size_t numSamples) noexcept {
        if (in == nullptr || out == nullptr || numSamples == 0) return;
        if (in != out) {
            std::copy(in, in + numSamples, out);
        }
        processBlock(out, numSamples);
    }

    // --- Sub-component Accessors ---

    // Pedals
    [[nodiscard]] inline pedals::BritBluesOD& getBritBluesODPedal() noexcept { return pedalBritBluesOD_; }
    [[nodiscard]] inline const pedals::BritBluesOD& getBritBluesODPedal() const noexcept { return pedalBritBluesOD_; }

    [[nodiscard]] inline pedals::GreenOD9& getGreenOD9Pedal() noexcept { return pedalGreenOD9_; }
    [[nodiscard]] inline const pedals::GreenOD9& getGreenOD9Pedal() const noexcept { return pedalGreenOD9_; }

    [[nodiscard]] inline pedals::YellowAsymOD& getYellowAsymODPedal() noexcept { return pedalYellowAsymOD_; }
    [[nodiscard]] inline const pedals::YellowAsymOD& getYellowAsymODPedal() const noexcept { return pedalYellowAsymOD_; }

    [[nodiscard]] inline pedals::RoundFuzzGe& getRoundFuzzGePedal() noexcept { return pedalRoundFuzzGe_; }
    [[nodiscard]] inline const pedals::RoundFuzzGe& getRoundFuzzGePedal() const noexcept { return pedalRoundFuzzGe_; }

    [[nodiscard]] inline pedals::TrebleBooster& getTrebleBoosterPedal() noexcept { return pedalTrebleBooster_; }
    [[nodiscard]] inline const pedals::TrebleBooster& getTrebleBoosterPedal() const noexcept { return pedalTrebleBooster_; }
    [[nodiscard]] inline pedals::PlusDist& getPlusDistPedal() noexcept { return pedalPlusDist_; }
    [[nodiscard]] inline const pedals::PlusDist& getPlusDistPedal() const noexcept { return pedalPlusDist_; }
    [[nodiscard]] inline pedals::BlackOpDist& getBlackOpDistPedal() noexcept { return pedalBlackOpDist_; }
    [[nodiscard]] inline pedals::GoldTransparentOD& getGoldODPedal() noexcept { return pedalGoldOD_; }
    [[nodiscard]] inline pedals::OrangeDist& getOrangeDistPedal() noexcept { return pedalOrangeDist_; }
    [[nodiscard]] inline pedals::BritFuzzMk2& getBritFuzzMk2Pedal() noexcept { return pedalBritFuzzMk2_; }
    [[nodiscard]] inline pedals::SustainFuzz& getSustainFuzzPedal() noexcept { return pedalSustainFuzz_; }

    // Preamps
    [[nodiscard]] inline preamps::BritKT66Preamp& getBritKT66Preamp() noexcept { return preampBritKT66_; }
    [[nodiscard]] inline const preamps::BritKT66Preamp& getBritKT66Preamp() const noexcept { return preampBritKT66_; }

    [[nodiscard]] inline preamps::TweedPreamp& getTweedPreamp() noexcept { return preampTweed_; }
    [[nodiscard]] inline const preamps::TweedPreamp& getTweedPreamp() const noexcept { return preampTweed_; }

    [[nodiscard]] inline preamps::BlackfacePreamp& getBlackfacePreamp() noexcept { return preampBlackface_; }
    [[nodiscard]] inline const preamps::BlackfacePreamp& getBlackfacePreamp() const noexcept { return preampBlackface_; }

    [[nodiscard]] inline preamps::BritLeadPreamp& getBritLeadPreamp() noexcept { return preampBritLead_; }
    [[nodiscard]] inline const preamps::BritLeadPreamp& getBritLeadPreamp() const noexcept { return preampBritLead_; }

    [[nodiscard]] inline preamps::ClassA30Preamp& getClassA30Preamp() noexcept { return preampClassA30_; }
    [[nodiscard]] inline const preamps::ClassA30Preamp& getClassA30Preamp() const noexcept { return preampClassA30_; }

    // Poweramps
    [[nodiscard]] inline poweramps::PowerampKT66& getKT66Poweramp() noexcept { return powerampKT66_; }
    [[nodiscard]] inline const poweramps::PowerampKT66& getKT66Poweramp() const noexcept { return powerampKT66_; }

    [[nodiscard]] inline poweramps::Poweramp6L6& get6L6Poweramp() noexcept { return poweramp6L6_; }
    [[nodiscard]] inline const poweramps::Poweramp6L6& get6L6Poweramp() const noexcept { return poweramp6L6_; }

    [[nodiscard]] inline poweramps::Poweramp6V6& get6V6Poweramp() noexcept { return poweramp6V6_; }
    [[nodiscard]] inline const poweramps::Poweramp6V6& get6V6Poweramp() const noexcept { return poweramp6V6_; }

    [[nodiscard]] inline poweramps::PowerampEL34& getEL34Poweramp() noexcept { return powerampEL34_; }
    [[nodiscard]] inline const poweramps::PowerampEL34& getEL34Poweramp() const noexcept { return powerampEL34_; }
    [[nodiscard]] inline poweramps::PowerampEL34_2204& getEL34Poweramp2204() noexcept { return powerampEL34_2204_; }
    [[nodiscard]] inline const poweramps::PowerampEL34_2204& getEL34Poweramp2204() const noexcept { return powerampEL34_2204_; }

    [[nodiscard]] inline poweramps::PowerampEL84& getEL84Poweramp() noexcept { return powerampEL84_; }
    [[nodiscard]] inline poweramps::PowerampClassA15& getClassA15() noexcept { return classA15_; }
    [[nodiscard]] inline const poweramps::PowerampBritEL34& getBritEL34Poweramp() const noexcept { return britEL34Power_; }
    [[nodiscard]] inline const preamps::BritEL34Preamp& getBritEL34Preamp() const noexcept { return britEL34Preamp_; }
    /// Brit EL34 model switch on its panel: false = 1959 (100 W, 4x EL34), true = 1987
    /// (50 W, 2x EL34). Re-solves the idle point of the selected circuit.
    inline void setBritEL34Fifty(bool fifty) noexcept {
        const auto v = fifty ? poweramps::PowerampBritEL34::Variant::Fifty : poweramps::PowerampBritEL34::Variant::Hundred;
        if (v == britEL34Power_.getVariant()) return;
        britEL34Power_.setVariant(v);
        britEL34Power_.setPresence(smoothedPresence_.getCurrentValue());
        britEL34Preamp_.setNormalCathodeCapacitance(poweramps::PowerampBritEL34::spec(v).normalCathodeC);
        britEL34Preamp_.reset(britEL34Power_.getIdlePIRail());
    }
    [[nodiscard]] inline bool getBritEL34Fifty() const noexcept {
        return britEL34Power_.getVariant() == poweramps::PowerampBritEL34::Variant::Fifty;
    }
    [[nodiscard]] inline const poweramps::PowerampClassA15& getClassA15() const noexcept { return classA15_; }
    /// Brilliance switch SW5 of the Class-A 15 (original control; other amps ignore it).
    inline void setBrilliance(bool on) noexcept { if (classA15_.getBrilliance() != on) classA15_.setBrilliance(on); }
    [[nodiscard]] inline const poweramps::PowerampEL84& getEL84Poweramp() const noexcept { return powerampEL84_; }

    // Speaker, Breakup, Cabinet Convolver
    [[nodiscard]] inline speaker::KlippelModel& getSpeaker() noexcept { return speaker_; }
    [[nodiscard]] inline const speaker::KlippelModel& getSpeaker() const noexcept { return speaker_; }

    [[nodiscard]] inline speaker::ConeBreakup& getConeBreakup() noexcept { return coneBreakup_; }
    [[nodiscard]] inline const speaker::ConeBreakup& getConeBreakup() const noexcept { return coneBreakup_; }

    [[nodiscard]] inline convolver::PartitionedConvolver& getCabConvolver() noexcept { return cabConvolverL_; }
    [[nodiscard]] inline const convolver::PartitionedConvolver& getCabConvolver() const noexcept { return cabConvolverL_; }
    [[nodiscard]] inline convolver::PartitionedConvolver& getCabConvolverL() noexcept { return cabConvolverL_; }
    [[nodiscard]] inline const convolver::PartitionedConvolver& getCabConvolverL() const noexcept { return cabConvolverL_; }
    [[nodiscard]] inline convolver::PartitionedConvolver& getCabConvolverR() noexcept { return cabConvolverR_; }
    [[nodiscard]] inline const convolver::PartitionedConvolver& getCabConvolverR() const noexcept { return cabConvolverR_; }

    inline void loadCabinetIR(const float* irData, size_t irLength) noexcept {
        builtinCab_ = false;
        cabConvolverL_.loadImpulseResponse(irData, irLength);
        cabConvolverR_.loadImpulseResponse(irData, irLength);
    }

    inline void loadStereoCabinetIR(const float* irL, const float* irR, size_t irLength) noexcept {
        builtinCab_ = false;
        if (irL != nullptr) cabConvolverL_.loadImpulseResponse(irL, irLength);
        if (irR != nullptr) cabConvolverR_.loadImpulseResponse(irR, irLength);
    }

    inline bool loadWavIR(const std::string& wavFilePath) {
        auto wavData = convolver::WavLoader::loadWav(wavFilePath);
        if (!wavData) return false;
        builtinCab_ = false;
        cabConvolverL_.loadImpulseResponse(wavData->samplesLeft.data(), wavData->samplesLeft.size());
        cabConvolverR_.loadImpulseResponse(wavData->samplesRight.data(), wavData->samplesRight.size());
        return true;
    }

    inline void loadDeltaImpulse() noexcept {
        builtinCab_ = false;
        cabConvolverL_.loadDeltaImpulse();
        cabConvolverR_.loadDeltaImpulse();
    }

    [[nodiscard]] inline float getBackEMF() const noexcept { return backEMF_; }
    inline void setBackEMF(float emf) noexcept { backEMF_ = emf; }

private:
    double sampleRate_ = 48000.0;
    size_t maxBlockSize_ = 64;

    RigPreset currentPreset_ = RigPreset::BritKT66_62;
    PedalType pedalType_ = PedalType::None;
    PreampType preampType_ = PreampType::BritKT66;
    PowerampType powerampType_ = PowerampType::KT66_30W;
    CabType cabType_ = CabType::Brit25W4x12;
    int inputChannel_ = 0;
    int classA30Input_ = 0;
    bool isCabPrepared_ = false;

    // Pedals
    pedals::BritBluesOD pedalBritBluesOD_;
    pedals::GreenOD9 pedalGreenOD9_;
    pedals::YellowAsymOD pedalYellowAsymOD_;
    pedals::RoundFuzzGe pedalRoundFuzzGe_;
    pedals::TrebleBooster pedalTrebleBooster_;
    pedals::PlusDist pedalPlusDist_;
    pedals::BlackOpDist pedalBlackOpDist_;
    pedals::GoldTransparentOD pedalGoldOD_;
    pedals::OrangeDist pedalOrangeDist_;
    pedals::BritFuzzMk2 pedalBritFuzzMk2_;
    pedals::SustainFuzz pedalSustainFuzz_;

    // Preamps
    preamps::BritKT66Preamp preampBritKT66_;
    preamps::TweedPreamp preampTweed_;
    preamps::BlackfacePreamp preampBlackface_;
    bool ab763RailDriven_ = false;
    preamps::BritLeadPreamp preampBritLead_;
    preamps::ClassA30Preamp preampClassA30_;

    // Poweramps
    poweramps::PowerampKT66 powerampKT66_;
    poweramps::Poweramp6L6 poweramp6L6_;
    TweedAmplifier tweedAmplifier_;
    AB763Amplifier ab763Amplifier_;
    Tweed1x8Amplifier tweed1x8Amplifier_;
    Tweed5E3Amplifier tweed5E3Amplifier_;
    Blackface1x10Amplifier blackface1x10Amplifier_;
    Blackface2x12Amplifier blackface2x12Amplifier_;
    SolidState25Amplifier solidState25Amplifier_;
    poweramps::Poweramp6V6 poweramp6V6_;
    poweramps::PowerampEL34 powerampEL34_;
    poweramps::PowerampEL34_2204 powerampEL34_2204_;
    poweramps::PowerampEL84 powerampEL84_;
    poweramps::PowerampClassA15 classA15_;
    poweramps::PowerampBritEL34 britEL34Power_;
    preamps::BritEL34Preamp britEL34Preamp_;

    // Speaker, Breakup, Dual Convolvers (Stereo L & R)
    std::array<float,convolver::OpenBackAlnicoCabinet::capacity> openBackAlnicoCabIR_{};
    size_t openBackAlnicoCabLength_=0;
    std::array<float,convolver::Tweed4x10Cabinet::capacity> tweed4x10CabIR_{};
    size_t tweed4x10CabLength_=0;
    static constexpr std::array<CabType,9> kDriverProxyCabs{CabType::Blackface1x12,CabType::Brit25W4x12,CabType::BlueAlnico2x12,CabType::Brit60W4x12,CabType::Tweed1x8,CabType::BlueAlnico1x12,CabType::Tweed1x12,CabType::Blackface1x10,CabType::Blackface2x12};
    std::array<std::array<float,convolver::DriverProxyCabinet::capacity>,9> driverProxyCabIR_{};
    std::array<size_t,9> driverProxyCabLength_{};
    // #116 test build: simulated IRs per CabType and mic position
    std::vector<float> simCabIR_; // [cab][mic][capacity], heap (allocated in prepare)
    float* simIR(std::size_t c, std::size_t m) noexcept { return simCabIR_.data() + (c * 3 + m) * convolver::SimCabinet::capacity; }
    std::array<std::array<size_t,3>,11> simCabLength_{};
    int cabSource_=0;
    bool builtinCab_=false;
    // cabAcousticGain per CabType, evaluated once (std::pow is not constexpr).
    inline static const std::array<float, 11> cabGain_ = [] {
        std::array<float, 11> g{};
        for (std::size_t i = 0; i < g.size(); ++i) g[i] = cabAcousticGain(static_cast<CabType>(i));
        return g;
    }();
    speaker::KlippelModel speaker_;
    speaker::ConeBreakup coneBreakup_;
    convolver::PartitionedConvolver cabConvolverL_;
    convolver::PartitionedConvolver cabConvolverR_;
    SubsonicFilter4thOrder subsonicFilterL_;
    SubsonicFilter4thOrder subsonicFilterR_;

    // REVERB pot position (AB763 only).
    float targetReverbMix_ = 0.0f;
    size_t subBlockPhase_ = 0;

    // The output gate follows the guitar input. On the AB763 the spring tank is part of the
    // amp: its return above the idle level (input-referred like the pickup, 1.0 = 0.35 V) keeps
    // the gate open while the tail rings, unless the reverb pedal grounds the recovery grid.
    [[nodiscard]] inline float springTailLevel() const noexcept {
        if (preampType_ == PreampType::Blackface1x10) {
            // Same tank and send circuit as the AB763 (ReverbDriverTank); a closed pedal
            // grounds the recovery grid, which getTankOutput() already reflects.
            if (blackface1x10Amplifier_.getReverb() <= 0.0) return 0.0f;
            constexpr float kIdleReturn1x10 = 2.0e-4f;
            const float v = static_cast<float>(std::abs(blackface1x10Amplifier_.getTankOutput())) - kIdleReturn1x10;
            return v > 0.0f ? v * (1.0f / 0.35f) : 0.0f;
        }
        if (preampType_ == PreampType::Blackface2x12) {
            if (blackface2x12Amplifier_.getReverb() <= 0.0) return 0.0f;
            constexpr float kIdleReturn2x12 = 2.0e-4f;
            const float v = static_cast<float>(std::abs(blackface2x12Amplifier_.getTankOutput())) - kIdleReturn2x12;
            return v > 0.0f ? v * (1.0f / 0.35f) : 0.0f;
        }
        if (preampType_ == PreampType::SolidState25) {
            // The recovery op-amp output is about 3x the tank output; a closed pedal grounds
            // the REVERB pot, so the tail level follows the pot and the pedal.
            if (solidState25Amplifier_.getReverb() <= 0.0 || !solidState25Amplifier_.getReverbPedal()) return 0.0f;
            constexpr float kIdleReturnSS = 2.0e-4f;
            const float v = static_cast<float>(std::abs(solidState25Amplifier_.getTankOutput())) - kIdleReturnSS;
            return v > 0.0f ? v * (1.0f / 0.35f) : 0.0f;
        }
        if (preampType_ != PreampType::BlackfaceAB763 || !preampBlackface_.getReverbFootswitch() ||
            preampBlackface_.getReverb() <= 0.0f) return 0.0f;
        // 0.2 mV: above the idle return (supply ripple through V3/TR4, ~20-45 uV), so the gate
        // still hides the idle floor; a tail starting at 10-40 mV rings for ~2 s before it closes.
        constexpr float kIdleReturn = 2.0e-4f;
        const float v = static_cast<float>(std::abs(preampBlackface_.getTankOutputVoltage())) - kIdleReturn;
        return v > 0.0f ? v * (1.0f / 0.35f) : 0.0f;
    }

    float backEMF_ = 0.0f;
    bool cabBypass_ = false;
    bool pedalBypass_ = false;

    // Physical Pedal-to-Amp Input Coupling Filter State & Specs
    double ampRate_ = 192000.0;
    float couplingB0_ = 1.0f;
    float couplingB1_ = 1.0f;
    float couplingA1_ = 0.0f;
    float couplingS1_ = 0.0f;

    /// Pedals whose output network already includes the amp's input network.
    [[nodiscard]] static constexpr bool pedalLoadsItsOutput(PedalType p) noexcept {
        return p == PedalType::RoundFuzzGe || p == PedalType::YellowAsymOD || p == PedalType::GreenOD9 ||
               p == PedalType::TrebleBooster || p == PedalType::PlusDist || p == PedalType::BlackOpDist ||
               p == PedalType::GoldTransparentOD || p == PedalType::OrangeDist ||
               p == PedalType::BritFuzzMk2 || p == PedalType::SustainFuzz;
    }

    inline void updateInputCoupling() noexcept {
        const float rOut = getCurrentPedalOutputImpedance();
        const auto spec = getPreampInputSpec();
        tweed1x8Amplifier_.setInputStopper(spec.rStopper);
        const bool internallyLoadedPedal=!pedalBypass_ && pedalLoadsItsOutput(pedalType_);
        if(isCompleteTweed() && !internallyLoadedPedal) {
            // Raw Thevenin source enters the original jack/grid network. Both
            // capacitor histories and nonlinear grid loading live in V1 now.
            preampTweed_.enablePhysicalInput(rOut);
            couplingB0_=1.f;couplingB1_=couplingA1_=couplingS1_=0.f;
            return;
        }
        // These pedals currently return the already loaded grid voltage.
        // Preserve their established boundary rather than load it twice.
        preampTweed_.disablePhysicalInput();

        pedalTrebleBooster_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalRoundFuzzGe_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalYellowAsymOD_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalGreenOD9_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalPlusDist_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalBlackOpDist_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalGoldOD_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalOrangeDist_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalBritFuzzMk2_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);
        pedalSustainFuzz_.setLoadParameters(spec.rLeak, spec.rStopper, spec.cIn);

        if (internallyLoadedPedal) {
            // FuzzFace, SD-1, TS9, and Rangemaster internal output networks directly model the entire passive network
            // (including series stopper, coupling cap, pull-down and connected preamp grid load).
            // Pass-through coupling avoids double-counting the load filter.
            couplingB0_ = 1.0f;
            couplingB1_ = 0.0f;
            couplingA1_ = 0.0f;
            couplingS1_ = 0.0f;
            return;
        }

        const float rSum = rOut + spec.rLeak;
        const float hDiv = spec.rLeak / std::max(rSum, 1.0f);
        const float rParallel = (rOut * spec.rLeak) / std::max(rSum, 1.0f);
        const float rThev = spec.rStopper + rParallel;
        const double tau = static_cast<double>(rThev) * static_cast<double>(spec.cIn);
        if (!(tau > 0.0)) {
            // No input capacitance (Brit Lead Low jack): a plain resistive divider. The
            // bilinear form would put its pole at z = -1 and keep stale history alive.
            couplingB0_ = hDiv;
            couplingB1_ = couplingA1_ = couplingS1_ = 0.0f;
            return;
        }

        const double rate = (ampRate_ > 1000.0) ? ampRate_ : (oversamplingEnabled_ ? (sampleRate_ * dsp::wdf::Oversampler4x::factorForRate(sampleRate_)) : sampleRate_);
        const double K = 2.0 * rate;
        const double a0 = 1.0 + K * tau;
        const double invA0 = 1.0 / a0;

        couplingB0_ = static_cast<float>(static_cast<double>(hDiv) * invA0);
        couplingB1_ = couplingB0_;
        couplingA1_ = static_cast<float>((1.0 - K * tau) * invA0);
    }

    // DC Blocker states (5 Hz cutoff)
    float dcBlockerPreX_ = 0.0f;
    float dcBlockerPreY_ = 0.0f;
    float dcBlockerPowX_ = 0.0f;
    float dcBlockerPowY_ = 0.0f;
    float dcBlockerR_ = 0.99935f;

    // Zero-signal noise floor management
    float inputEnv_ = 0.0f;
    float targetOutputGain_ = 1.0f;
    float currentOutputGain_ = 1.0f;
    float outputGainRamp_ = 0.001f;
    float outputLevelDb_ = 0.0f;
    bool levelMatch_ = false;
    inline void updateTargetOutputGain() noexcept {
        const float trim = levelMatch_ ? levelMatchDb(currentPreset_) : 0.0f;
        targetOutputGain_ = std::pow(10.0f, (outputLevelDb_ + trim) / 20.0f);
    }
    float envDecay_ = 0.000416f;

    // 50 ms Soft-Start Fade-In ramp
    float fadeGain_ = 0.0f;
    float fadeStep_ = 0.000416f;

    // 4x Minimum-Phase Oversampling
    dsp::wdf::Oversampler4x oversampler_;
    bool oversamplingEnabled_ = true;
    std::vector<float> ampBuffer1x_;

    // Sub-sampled Parameter Smoothing
    dsp::utils::SmoothedValue<float> smoothedPedalDrive_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedPedalTone_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedPedalLevel_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedGain_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedNormalVolume_{0.0f};
    dsp::utils::SmoothedValue<float> smoothedBass_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedMiddle_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedTreble_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedPresence_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedSagAmount_{0.5f};
    dsp::utils::SmoothedValue<float> smoothedPowerampMaster_{0.80f};
    dsp::utils::SmoothedValue<float> smoothedReverbMix_{0.0f};

    // Internal circuit parameter applicators
    inline void applyPedalDrive(float val) noexcept {
        switch (pedalType_) {
            case PedalType::None:          return;
            case PedalType::BritBluesOD:  pedalBritBluesOD_.setDrive(val); break;
            case PedalType::GreenOD9:           pedalGreenOD9_.setDrive(val); break;
            case PedalType::YellowAsymOD:           pedalYellowAsymOD_.setDrive(val); break;
            case PedalType::RoundFuzzGe:      pedalRoundFuzzGe_.setFuzz(val); break;
            case PedalType::TrebleBooster: pedalTrebleBooster_.setBoost(val); break;
            case PedalType::PlusDist:      pedalPlusDist_.setDistortion(val); break;
            case PedalType::BlackOpDist:   pedalBlackOpDist_.setDistortion(val); break;
            case PedalType::GoldTransparentOD: pedalGoldOD_.setGain(val); break;
            case PedalType::OrangeDist:    pedalOrangeDist_.setDist(val); break;
            case PedalType::BritFuzzMk2:   pedalBritFuzzMk2_.setAttack(val); break;
            case PedalType::SustainFuzz:   pedalSustainFuzz_.setSustain(val); break;
        }
        updateInputCoupling();
    }

    inline void applyPedalTone(float val) noexcept {
        switch (pedalType_) {
            case PedalType::BritBluesOD:  pedalBritBluesOD_.setTone(val); break;
            case PedalType::GreenOD9:           pedalGreenOD9_.setTone(val); break;
            case PedalType::YellowAsymOD:           pedalYellowAsymOD_.setTone(val); break;
            case PedalType::BlackOpDist:   pedalBlackOpDist_.setFilter(val); break;
            case PedalType::GoldTransparentOD: pedalGoldOD_.setTreble(val); break;
            case PedalType::OrangeDist:    pedalOrangeDist_.setTone(val); break;
            case PedalType::SustainFuzz:   pedalSustainFuzz_.setTone(val); break;
            default:                       return;
        }
        updateInputCoupling();
    }

    inline void applyPedalLevel(float val) noexcept {
        switch (pedalType_) {
            case PedalType::None:          return;
            case PedalType::BritBluesOD:  pedalBritBluesOD_.setVolume(val); break;
            case PedalType::GreenOD9:           pedalGreenOD9_.setLevel(val); break;
            case PedalType::YellowAsymOD:           pedalYellowAsymOD_.setLevel(val); break;
            case PedalType::RoundFuzzGe:      pedalRoundFuzzGe_.setVolume(val); break;
            case PedalType::TrebleBooster: pedalTrebleBooster_.setLevel(val); break;
            case PedalType::PlusDist:      pedalPlusDist_.setOutput(val); break;
            case PedalType::BlackOpDist:   pedalBlackOpDist_.setVolume(val); break;
            case PedalType::GoldTransparentOD: pedalGoldOD_.setOutput(val); break;
            case PedalType::OrangeDist:    pedalOrangeDist_.setLevel(val); break;
            case PedalType::BritFuzzMk2:   pedalBritFuzzMk2_.setLevel(val); break;
            case PedalType::SustainFuzz:   pedalSustainFuzz_.setVolume(val); break;
        }
        updateInputCoupling();
    }

    inline void applyNormalVolume(float val) noexcept { preampTweed_.setNormalVolume(val); preampBritKT66_.setNormalVolume(val); preampBlackface_.setNormalVolume(val); britEL34Preamp_.setLoudness2(val); tweed5E3Amplifier_.setNormalVolume(val); blackface2x12Amplifier_.setNormalVolume(val); solidState25Amplifier_.setGain(val); }

    inline void applyGain(float val) noexcept {
        switch (preampType_) {
            case PreampType::BritKT66:          preampBritKT66_.setGain(val); break;
            case PreampType::Tweed5F6A:     preampTweed_.setVolume(val); break;
            case PreampType::BlackfaceAB763:  preampBlackface_.setVolume(val); break;
            case PreampType::BritLead:          preampBritLead_.setPreampGain(val); break;
            case PreampType::ClassA30ToneUnit:    preampClassA30_.setGain(val); break;
            case PreampType::Tweed5F1:          tweed1x8Amplifier_.setVolume(val); break; // the only control
            case PreampType::ClassA15EF86:        classA15_.setVolume(val); break; // VR1
            case PreampType::BritEL34:         britEL34Preamp_.setLoudness1(val); break; // High Treble
            case PreampType::Tweed5E3:            tweed5E3Amplifier_.setBrightVolume(val); break; // Bright volume
            case PreampType::Blackface1x10:       blackface1x10Amplifier_.setVolume(val); break;   // VOLUME
            case PreampType::Blackface2x12:       blackface2x12Amplifier_.setVibratoVolume(val); break; // Vibrato VOLUME
            case PreampType::SolidState25:        solidState25Amplifier_.setVolume(val); break;   // VOLUME R8
        }
    }

    inline void applyBass(float val) noexcept {
        switch (preampType_) {
            case PreampType::BritKT66:          preampBritKT66_.setBass(val); break;
            case PreampType::Tweed5F6A:     preampTweed_.setBass(val); break;
            case PreampType::BlackfaceAB763:  preampBlackface_.setBass(val); break;
            case PreampType::BritLead:          preampBritLead_.setBass(val); break;
            case PreampType::ClassA30ToneUnit:    preampClassA30_.setBass(val); break;
            case PreampType::Tweed5F1:          break; // no tone controls in the original
            case PreampType::ClassA15EF86:        break; // no Bass control on the Normal channel
            case PreampType::BritEL34:         britEL34Preamp_.setBass(val); break;
            case PreampType::Tweed5E3:            break; // one Tone control only
            case PreampType::Blackface1x10:       blackface1x10Amplifier_.setBass(val); break;
            case PreampType::Blackface2x12:       blackface2x12Amplifier_.setVibratoBass(val); break;
            case PreampType::SolidState25:        solidState25Amplifier_.setBass(val); break;
        }
    }

    inline void applyMiddle(float val) noexcept {
        switch (preampType_) {
            case PreampType::BritKT66:          preampBritKT66_.setMiddle(val); break;
            case PreampType::Tweed5F6A:     preampTweed_.setMiddle(val); break;
            case PreampType::BlackfaceAB763:  preampBlackface_.setMiddle(val); break;
            case PreampType::BritLead:          preampBritLead_.setMiddle(val); break;
            // The AC30 has no Middle; this slot is its Cut control (VR3, clockwise = more cut).
            case PreampType::ClassA30ToneUnit:    preampClassA30_.setCut(val); break;
            case PreampType::Tweed5F1:          break;
            // Same for the Class-A 15: its Cut (VR3) is on the Middle slot.
            case PreampType::ClassA15EF86:        classA15_.setCut(val); break;
            case PreampType::BritEL34:         britEL34Preamp_.setMiddle(val); break;
            case PreampType::Tweed5E3:            break;
            case PreampType::Blackface1x10:       break; // fixed 6.8k mid resistor
            case PreampType::Blackface2x12:       blackface2x12Amplifier_.setVibratoMiddle(val); break; // 10k MIDDLE
            case PreampType::SolidState25:        solidState25Amplifier_.setMiddle(val); break;
        }
    }

    inline void applyTreble(float val) noexcept {
        switch (preampType_) {
            case PreampType::BritKT66:          preampBritKT66_.setTreble(val); break;
            case PreampType::Tweed5F6A:     preampTweed_.setTreble(val); break;
            case PreampType::BlackfaceAB763:  preampBlackface_.setTreble(val); break;
            case PreampType::BritLead:          preampBritLead_.setTreble(val); break;
            case PreampType::ClassA30ToneUnit:    preampClassA30_.setTreble(val); break;
            case PreampType::Tweed5F1:          break;
            case PreampType::ClassA15EF86:        break; // no Treble control on the Normal channel
            case PreampType::BritEL34:         britEL34Preamp_.setTreble(val); break;
            case PreampType::Tweed5E3:            tweed5E3Amplifier_.setTone(val); break; // TONE
            case PreampType::Blackface1x10:       blackface1x10Amplifier_.setTreble(val); break;
            case PreampType::Blackface2x12:       blackface2x12Amplifier_.setVibratoTreble(val); break;
            case PreampType::SolidState25:        solidState25Amplifier_.setTreble(val); break;
        }
    }

    inline void applyPresence(float val) noexcept {
        switch (powerampType_) {
            case PowerampType::KT66_30W:  powerampKT66_.setPresence(val); break;
            case PowerampType::_6L6_45W:  poweramp6L6_.setPresence(val); break;
            case PowerampType::_6V6_22W:  break;
            case PowerampType::SingleEnded6V6: break;
            case PowerampType::EL34_100W:  powerampEL34_.setPresence(val); break;
            case PowerampType::EL34_50W:   powerampEL34_2204_.setPresence(val); break;
            case PowerampType::EL84_30W:
                // With the AC30 preamp the Cut sits on the Middle slot (applyMiddle).
                if (preampType_ != PreampType::ClassA30ToneUnit) powerampEL84_.setCut(1.0f - val);
                break;
            case PowerampType::EL84_15W_ClassA15: break; // no presence control
            case PowerampType::EL34_Brit69: britEL34Power_.setPresence(val); break;
            case PowerampType::PushPull6V6_5E3: break;
            case PowerampType::PushPull6V6_1x10: break;
            case PowerampType::PushPull6L6_2x12: break;
            case PowerampType::SolidState25W: solidState25Amplifier_.setPresence(val); break;   // PRESENCE R27
        }
    }

    inline void applySagAmount(float val) noexcept {
        if (powerampType_ == PowerampType::KT66_30W) {
            powerampKT66_.setSagAmount(val);
        }
    }

    inline void applyMaster(float val) noexcept {
        if (preampType_ == PreampType::Tweed5F6A || preampType_ == PreampType::BritKT66 ||
            preampType_ == PreampType::BlackfaceAB763 || preampType_ == PreampType::ClassA30ToneUnit ||
            preampType_ == PreampType::Tweed5F1 ||
            preampType_ == PreampType::ClassA15EF86 || preampType_ == PreampType::BritEL34 ||
            preampType_ == PreampType::Tweed5E3 || preampType_ == PreampType::Blackface1x10 ||
            preampType_ == PreampType::Blackface2x12)
            val = 1.0f; // No original master pot.
        solidState25Amplifier_.setMaster(val);   // MASTER R30 (original on this amp)
        if (preampType_ == PreampType::BritLead) {
            preampBritLead_.setMasterVolume(val);
            // Preamp owns the Master Volume pot (VR2 1M Log) at the poweramp interface
            powerampEL34_.setMaster(1.0f);
            powerampEL34_2204_.setMaster(1.0f);
            powerampKT66_.setMaster(1.0f);
            poweramp6L6_.setMaster(1.0f);
            poweramp6V6_.setMaster(1.0f);
            powerampEL84_.setMaster(1.0f);
        } else {
            preampBritLead_.setMasterVolume(1.0f);
            switch (powerampType_) {
                case PowerampType::KT66_30W:  powerampKT66_.setMaster(val); break;
                case PowerampType::_6L6_45W:  poweramp6L6_.setMaster(val); break;
                case PowerampType::_6V6_22W:  poweramp6V6_.setMaster(val); break;
                case PowerampType::EL34_100W:  powerampEL34_.setMaster(val); break;
                case PowerampType::EL34_50W:   powerampEL34_2204_.setMaster(val); break;
                case PowerampType::EL84_30W:  powerampEL84_.setMaster(val); break;
                case PowerampType::SingleEnded6V6: poweramp6V6_.setMaster(val); break;
                case PowerampType::EL84_15W_ClassA15: break; // no master in the original
                case PowerampType::EL34_Brit69: break;        // no master in the original
                case PowerampType::PushPull6V6_5E3: break;
                case PowerampType::PushPull6V6_1x10: break;
                case PowerampType::PushPull6L6_2x12: break;
                case PowerampType::SolidState25W: break;   // MASTER is in SolidState25Amplifier
            }
        }
    }

    /// The Top Boost network, R9 mixer and Cut are one nodal circuit with the AC30
    /// phase inverter. They are only solved there when both halves of the AC30 run.
    inline void applyClassA30Linking() noexcept {
        const bool linked = preampType_ == PreampType::ClassA30ToneUnit
                         && powerampType_ == PowerampType::EL84_30W;
        if (linked != preampClassA30_.drivesClassA30Poweramp()) {
            preampClassA30_.setDrivesClassA30Poweramp(linked); // PI rebuilds its matrices; no settle in the audio path
        }
    }

    inline void applyAllCurrentParams() noexcept {
        applyClassA30Linking();
        applyPedalDrive(smoothedPedalDrive_.getCurrentValue());
        applyPedalTone(smoothedPedalTone_.getCurrentValue());
        applyPedalLevel(smoothedPedalLevel_.getCurrentValue());
        applyGain(smoothedGain_.getCurrentValue());
        applyNormalVolume(smoothedNormalVolume_.getCurrentValue());
        applyBass(smoothedBass_.getCurrentValue());
        applyMiddle(smoothedMiddle_.getCurrentValue());
        applyTreble(smoothedTreble_.getCurrentValue());
        applyPresence(smoothedPresence_.getCurrentValue());
        applySagAmount(smoothedSagAmount_.getCurrentValue());
        applyMaster(smoothedPowerampMaster_.getCurrentValue());
        setReverbMix(smoothedReverbMix_.getCurrentValue());
    }
};

} // namespace dsp::circuits
