#pragma once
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
#include "dsp/circuits/pedals/OrangePhase.h"
#include "dsp/circuits/RigEnums.h"
#include "dsp/utils/SmoothedValue.h"

#include <cstddef>

namespace dsp::circuits {

/**
 * @brief The pedal slot: every pedal circuit, the selected pedal, its footswitch and the
 * smoothed DRIVE / TONE / LEVEL pots.
 *
 * Used by RigManager (pedal in front of the amp, one plugin) and by PedalRig (the pedal
 * plugin on its own). Signals are volts at the guitar jack; the digital level maps
 * 1.0 full scale to kVoltsPerFullScale volts in every plugin.
 */
class PedalBoard {
public:
    /// Guitar pickup level: 1.0 full scale = 0.35 V at the jack (all plugins).
    static constexpr float kVoltsPerFullScale = 0.35f;
    /// Passive guitar pickup DC resistance + cable: the source the amp sees without a pedal.
    static constexpr float kGuitarSourceOhms = 6500.0f;

    /// Pedals whose output network already includes the amp's input network.
    [[nodiscard]] static constexpr bool loadsItsOutput(PedalType p) noexcept {
        return p == PedalType::RoundFuzzGe || p == PedalType::YellowAsymOD || p == PedalType::GreenOD9 ||
               p == PedalType::TrebleBooster || p == PedalType::PlusDist || p == PedalType::BlackOpDist ||
               p == PedalType::GoldTransparentOD || p == PedalType::OrangeDist ||
               p == PedalType::BritFuzzMk2 || p == PedalType::SustainFuzz || p == PedalType::OrangePhase;
    }

    void prepare(double rate) noexcept {
        britBluesOD_.prepare(rate);
        greenOD9_.prepare(rate);
        yellowAsymOD_.prepare(rate);
        roundFuzzGe_.prepare(rate);
        trebleBooster_.prepare(rate);
        plusDist_.prepare(rate);
        blackOpDist_.prepare(rate);
        goldOD_.prepare(rate);
        orangeDist_.prepare(rate);
        britFuzzMk2_.prepare(rate);
        sustainFuzz_.prepare(rate);
        orangePhase_.prepare(rate);
    }

    void prepareSmoothing(double sampleRate, double rampSeconds) noexcept {
        drive_.reset(sampleRate, rampSeconds);
        tone_.reset(sampleRate, rampSeconds);
        level_.reset(sampleRate, rampSeconds);
    }

    void reset() noexcept {
        britBluesOD_.reset();
        greenOD9_.reset();
        yellowAsymOD_.reset();
        roundFuzzGe_.reset();
        trebleBooster_.reset();
        plusDist_.reset();
        blackOpDist_.reset();
        goldOD_.reset();
        orangeDist_.reset();
        britFuzzMk2_.reset();
        sustainFuzz_.reset();
        orangePhase_.reset();
    }

    // --- Selection and footswitch ---
    [[nodiscard]] PedalType getType() const noexcept { return type_; }
    /// Sets the type without applying the pots (the caller applies them).
    void setTypeRaw(PedalType t) noexcept { type_ = t; }
    [[nodiscard]] bool isBypassed() const noexcept { return bypass_; }
    void setBypassRaw(bool b) noexcept { bypass_ = b; }
    /// True when the selected pedal is in the signal path.
    [[nodiscard]] bool isActive() const noexcept { return !bypass_ && type_ != PedalType::None; }
    /// True when the selected, switched-on pedal returns the voltage across its load.
    [[nodiscard]] bool isInternallyLoaded() const noexcept { return !bypass_ && loadsItsOutput(type_); }

    // --- Pots (immediate, target, smoothed) ---
    [[nodiscard]] utils::SmoothedValue<float>& drive() noexcept { return drive_; }
    [[nodiscard]] utils::SmoothedValue<float>& tone() noexcept { return tone_; }
    [[nodiscard]] utils::SmoothedValue<float>& level() noexcept { return level_; }
    [[nodiscard]] const utils::SmoothedValue<float>& drive() const noexcept { return drive_; }
    [[nodiscard]] const utils::SmoothedValue<float>& tone() const noexcept { return tone_; }
    [[nodiscard]] const utils::SmoothedValue<float>& level() const noexcept { return level_; }
    [[nodiscard]] bool isSmoothing() const noexcept {
        return drive_.isSmoothing() || tone_.isSmoothing() || level_.isSmoothing();
    }

    /// Writes a pot into the selected pedal. Returns false when that pedal has no such pot.
    bool applyDrive(float val) noexcept {
        switch (type_) {
            case PedalType::None:              return false;
            case PedalType::BritBluesOD:       britBluesOD_.setDrive(val); break;
            case PedalType::GreenOD9:          greenOD9_.setDrive(val); break;
            case PedalType::YellowAsymOD:      yellowAsymOD_.setDrive(val); break;
            case PedalType::RoundFuzzGe:       roundFuzzGe_.setFuzz(val); break;
            case PedalType::TrebleBooster:     trebleBooster_.setBoost(val); break;
            case PedalType::PlusDist:          plusDist_.setDistortion(val); break;
            case PedalType::BlackOpDist:       blackOpDist_.setDistortion(val); break;
            case PedalType::GoldTransparentOD: goldOD_.setGain(val); break;
            case PedalType::OrangeDist:        orangeDist_.setDist(val); break;
            case PedalType::BritFuzzMk2:       britFuzzMk2_.setAttack(val); break;
            case PedalType::SustainFuzz:       sustainFuzz_.setSustain(val); break;
            case PedalType::OrangePhase:       orangePhase_.setSpeed(val); break;
        }
        return true;
    }

    bool applyTone(float val) noexcept {
        switch (type_) {
            case PedalType::BritBluesOD:       britBluesOD_.setTone(val); break;
            case PedalType::GreenOD9:          greenOD9_.setTone(val); break;
            case PedalType::YellowAsymOD:      yellowAsymOD_.setTone(val); break;
            case PedalType::BlackOpDist:       blackOpDist_.setFilter(val); break;
            case PedalType::GoldTransparentOD: goldOD_.setTreble(val); break;
            case PedalType::OrangeDist:        orangeDist_.setTone(val); break;
            case PedalType::SustainFuzz:       sustainFuzz_.setTone(val); break;
            default:                           return false;
        }
        return true;
    }

    bool applyLevel(float val) noexcept {
        switch (type_) {
            case PedalType::None:              return false;
            case PedalType::BritBluesOD:       britBluesOD_.setVolume(val); break;
            case PedalType::GreenOD9:          greenOD9_.setLevel(val); break;
            case PedalType::YellowAsymOD:      yellowAsymOD_.setLevel(val); break;
            case PedalType::RoundFuzzGe:       roundFuzzGe_.setVolume(val); break;
            case PedalType::TrebleBooster:     trebleBooster_.setLevel(val); break;
            case PedalType::PlusDist:          plusDist_.setOutput(val); break;
            case PedalType::BlackOpDist:       blackOpDist_.setVolume(val); break;
            case PedalType::GoldTransparentOD: goldOD_.setOutput(val); break;
            case PedalType::OrangeDist:        orangeDist_.setLevel(val); break;
            case PedalType::BritFuzzMk2:       britFuzzMk2_.setLevel(val); break;
            case PedalType::SustainFuzz:       sustainFuzz_.setVolume(val); break;
            case PedalType::OrangePhase:       return false;
        }
        return true;
    }

    // --- Version switches ---
    void setGreenOD9CleanMod(bool enabled) noexcept { greenOD9_.setCleanMod(enabled); }
    [[nodiscard]] bool getGreenOD9CleanMod() const noexcept { return greenOD9_.getCleanMod(); }
    void setBritBluesODFirstVersion(bool first) noexcept {
        britBluesOD_.setVersion(first ? pedals::BritBluesOD::Version::First : pedals::BritBluesOD::Version::Series);
    }
    [[nodiscard]] bool getBritBluesODFirstVersion() const noexcept {
        return britBluesOD_.getVersion() == pedals::BritBluesOD::Version::First;
    }
    void setRoundFuzzSilicon(bool silicon) noexcept { roundFuzzGe_.setSilicon(silicon); }
    [[nodiscard]] bool getRoundFuzzSilicon() const noexcept { return roundFuzzGe_.getSilicon(); }
    void setSustainFuzzVersion73(bool v73) noexcept {
        sustainFuzz_.setVersion(v73 ? pedals::SustainFuzz::Version::V73 : pedals::SustainFuzz::Version::V77);
    }
    void setOrangePhaseVersion77(bool v77) noexcept {
        orangePhase_.setVersion(v77 ? pedals::OrangePhase::Version::V77 : pedals::OrangePhase::Version::V74);
    }

    // --- Electrical interface to the amp input ---
    /// Thevenin source resistance at the pedal output jack (the guitar when off or none).
    [[nodiscard]] float getOutputImpedance() const noexcept {
        if (bypass_) return kGuitarSourceOhms;
        switch (type_) {
            case PedalType::None:              return kGuitarSourceOhms;
            case PedalType::BritBluesOD:       return britBluesOD_.getOutputImpedance();
            case PedalType::GreenOD9:          return greenOD9_.getOutputImpedance();
            case PedalType::YellowAsymOD:      return yellowAsymOD_.getOutputImpedance();
            case PedalType::RoundFuzzGe:       return roundFuzzGe_.getOutputImpedance();
            case PedalType::TrebleBooster:     return trebleBooster_.getOutputImpedance();
            case PedalType::PlusDist:          return plusDist_.getOutputImpedance();
            case PedalType::BlackOpDist:       return blackOpDist_.getOutputImpedance();
            case PedalType::GoldTransparentOD: return goldOD_.getOutputImpedance();
            case PedalType::OrangeDist:        return orangeDist_.getOutputImpedance();
            case PedalType::BritFuzzMk2:       return britFuzzMk2_.getOutputImpedance();
            case PedalType::SustainFuzz:       return sustainFuzz_.getOutputImpedance();
            case PedalType::OrangePhase:       return orangePhase_.getOutputImpedance();
        }
        return kGuitarSourceOhms;
    }

    /// The amp input the internally loaded pedals drive (grid leak, stopper, input C).
    void setLoad(float rLeak, float rStopper, float cIn) noexcept {
        trebleBooster_.setLoadParameters(rLeak, rStopper, cIn);
        roundFuzzGe_.setLoadParameters(rLeak, rStopper, cIn);
        yellowAsymOD_.setLoadParameters(rLeak, rStopper, cIn);
        greenOD9_.setLoadParameters(rLeak, rStopper, cIn);
        plusDist_.setLoadParameters(rLeak, rStopper, cIn);
        blackOpDist_.setLoadParameters(rLeak, rStopper, cIn);
        goldOD_.setLoadParameters(rLeak, rStopper, cIn);
        orangeDist_.setLoadParameters(rLeak, rStopper, cIn);
        britFuzzMk2_.setLoadParameters(rLeak, rStopper, cIn);
        sustainFuzz_.setLoadParameters(rLeak, rStopper, cIn);
        orangePhase_.setLoadParameters(rLeak, rStopper, cIn);
    }

    /// One sample in volts at the guitar jack; returns the pedal output in volts.
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        if (bypass_) return vIn;
        switch (type_) {
            case PedalType::None:              return vIn;
            case PedalType::BritBluesOD:       return britBluesOD_.processSample(vIn);
            case PedalType::GreenOD9:          return greenOD9_.processSample(vIn);
            case PedalType::YellowAsymOD:      return yellowAsymOD_.processSample(vIn);
            case PedalType::RoundFuzzGe:       return roundFuzzGe_.processSample(vIn);
            case PedalType::TrebleBooster:     return trebleBooster_.processSample(vIn);
            case PedalType::PlusDist:          return plusDist_.processSample(vIn);
            case PedalType::BlackOpDist:       return blackOpDist_.processSample(vIn);
            case PedalType::GoldTransparentOD: return goldOD_.processSample(vIn);
            case PedalType::OrangeDist:        return orangeDist_.processSample(vIn);
            case PedalType::BritFuzzMk2:       return britFuzzMk2_.processSample(vIn);
            case PedalType::SustainFuzz:       return sustainFuzz_.processSample(vIn);
            case PedalType::OrangePhase:       return orangePhase_.processSample(vIn);
        }
        return vIn;
    }

    // --- Circuit access (tests) ---
    [[nodiscard]] pedals::BritBluesOD& britBluesOD() noexcept { return britBluesOD_; }
    [[nodiscard]] const pedals::BritBluesOD& britBluesOD() const noexcept { return britBluesOD_; }
    [[nodiscard]] pedals::GreenOD9& greenOD9() noexcept { return greenOD9_; }
    [[nodiscard]] const pedals::GreenOD9& greenOD9() const noexcept { return greenOD9_; }
    [[nodiscard]] pedals::YellowAsymOD& yellowAsymOD() noexcept { return yellowAsymOD_; }
    [[nodiscard]] const pedals::YellowAsymOD& yellowAsymOD() const noexcept { return yellowAsymOD_; }
    [[nodiscard]] pedals::RoundFuzzGe& roundFuzzGe() noexcept { return roundFuzzGe_; }
    [[nodiscard]] const pedals::RoundFuzzGe& roundFuzzGe() const noexcept { return roundFuzzGe_; }
    [[nodiscard]] pedals::TrebleBooster& trebleBooster() noexcept { return trebleBooster_; }
    [[nodiscard]] const pedals::TrebleBooster& trebleBooster() const noexcept { return trebleBooster_; }
    [[nodiscard]] pedals::PlusDist& plusDist() noexcept { return plusDist_; }
    [[nodiscard]] const pedals::PlusDist& plusDist() const noexcept { return plusDist_; }
    [[nodiscard]] pedals::BlackOpDist& blackOpDist() noexcept { return blackOpDist_; }
    [[nodiscard]] pedals::GoldTransparentOD& goldOD() noexcept { return goldOD_; }
    [[nodiscard]] pedals::OrangeDist& orangeDist() noexcept { return orangeDist_; }
    [[nodiscard]] pedals::BritFuzzMk2& britFuzzMk2() noexcept { return britFuzzMk2_; }
    [[nodiscard]] pedals::SustainFuzz& sustainFuzz() noexcept { return sustainFuzz_; }
    [[nodiscard]] pedals::OrangePhase& orangePhase() noexcept { return orangePhase_; }

private:
    PedalType type_ = PedalType::None;
    bool bypass_ = false;

    pedals::BritBluesOD britBluesOD_;
    pedals::GreenOD9 greenOD9_;
    pedals::YellowAsymOD yellowAsymOD_;
    pedals::RoundFuzzGe roundFuzzGe_;
    pedals::TrebleBooster trebleBooster_;
    pedals::PlusDist plusDist_;
    pedals::BlackOpDist blackOpDist_;
    pedals::GoldTransparentOD goldOD_;
    pedals::OrangeDist orangeDist_;
    pedals::BritFuzzMk2 britFuzzMk2_;
    pedals::SustainFuzz sustainFuzz_;
    pedals::OrangePhase orangePhase_;

    utils::SmoothedValue<float> drive_{0.5f};
    utils::SmoothedValue<float> tone_{0.5f};
    utils::SmoothedValue<float> level_{0.5f};
};

} // namespace dsp::circuits
