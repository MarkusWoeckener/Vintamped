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
#include "dsp/circuits/pedals/BritDrive.h"
#include "dsp/circuits/pedals/OrangePhase.h"
#include "dsp/circuits/pedals/BlueChorus.h"
#include "dsp/circuits/pedals/AnalogEcho.h"
#include "dsp/circuits/pedals/RedComp.h"
#include "dsp/circuits/pedals/PhotoVibe.h"
#include "dsp/circuits/RigEnums.h"
#include "dsp/utils/SmoothedValue.h"

#include <cstddef>

namespace dsp::circuits {

/**
 * @brief One pedal slot: every pedal circuit, the selected pedal, its footswitch and the
 * smoothed DRIVE / TONE / LEVEL pots (plus BASS and MIDDLE of the pedals with a tone stack).
 *
 * PedalChain puts several slots in series, in front of the amp (RigManager) or in the pedal
 * plugin (PedalRig). Signals are volts at the guitar jack; the digital level maps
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
               p == PedalType::BritFuzzMk2 || p == PedalType::SustainFuzz || p == PedalType::BritDrive ||
               p == PedalType::OrangePhase || p == PedalType::BlueChorus ||
               p == PedalType::AnalogEcho || p == PedalType::RedComp ||
               p == PedalType::PhotoVibe;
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
        britDrive_.prepare(rate);
        orangePhase_.prepare(rate);
        blueChorus_.prepare(rate);
        analogEcho_.prepare(rate);
        redComp_.prepare(rate);
        photoVibe_.prepare(rate);
    }

    void prepareSmoothing(double sampleRate, double rampSeconds) noexcept {
        drive_.reset(sampleRate, rampSeconds);
        tone_.reset(sampleRate, rampSeconds);
        level_.reset(sampleRate, rampSeconds);
        bass_.reset(sampleRate, rampSeconds);
        middle_.reset(sampleRate, rampSeconds);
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
        britDrive_.reset();
        orangePhase_.reset();
        blueChorus_.reset();
        analogEcho_.reset();
        redComp_.reset();
        photoVibe_.reset();
    }

    // --- Selection and footswitch ---
    [[nodiscard]] PedalType getType() const noexcept { return type_; }
    /// Sets the type without applying the pots (the caller applies them).
    void setTypeRaw(PedalType t) noexcept { type_ = t; clearDelayLine(); photoVibe_.setCancel(bypass_); applyLoad(); }
    [[nodiscard]] bool isBypassed() const noexcept { return bypass_; }
    void setBypassRaw(bool b) noexcept { bypass_ = b; photoVibe_.setCancel(b); if (!b) clearDelayLine(); }
    /// Pedals whose footswitch does not take them out of the signal path: the CANCEL switch of
    /// the Photo Vibe only turns its lamp off.
    [[nodiscard]] bool staysInPath() const noexcept { return type_ == PedalType::PhotoVibe; }
    /// True when the selected pedal is in the signal path.
    [[nodiscard]] bool isActive() const noexcept { return type_ != PedalType::None && (!bypass_ || staysInPath()); }
    /// True when the selected pedal is in the signal path and returns the voltage across its load.
    [[nodiscard]] bool isInternallyLoaded() const noexcept { return isActive() && loadsItsOutput(type_); }

    // --- Pots (immediate, target, smoothed) ---
    [[nodiscard]] utils::SmoothedValue<float>& drive() noexcept { return drive_; }
    [[nodiscard]] utils::SmoothedValue<float>& tone() noexcept { return tone_; }
    [[nodiscard]] utils::SmoothedValue<float>& level() noexcept { return level_; }
    [[nodiscard]] utils::SmoothedValue<float>& bass() noexcept { return bass_; }
    [[nodiscard]] utils::SmoothedValue<float>& middle() noexcept { return middle_; }
    [[nodiscard]] const utils::SmoothedValue<float>& drive() const noexcept { return drive_; }
    [[nodiscard]] const utils::SmoothedValue<float>& tone() const noexcept { return tone_; }
    [[nodiscard]] const utils::SmoothedValue<float>& level() const noexcept { return level_; }
    [[nodiscard]] bool isSmoothing() const noexcept {
        return drive_.isSmoothing() || tone_.isSmoothing() || level_.isSmoothing() ||
               bass_.isSmoothing() || middle_.isSmoothing();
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
            case PedalType::BritDrive:         britDrive_.setGain(val); break;
            case PedalType::OrangePhase:       orangePhase_.setSpeed(val); break;
            case PedalType::BlueChorus:        blueChorus_.setRate(val); break;
            case PedalType::AnalogEcho:        analogEcho_.setRepeatRate(val); break;
            case PedalType::RedComp:           redComp_.setSensitivity(val); break;
            case PedalType::PhotoVibe:         photoVibe_.setSpeed(val); break;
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
            case PedalType::BritDrive:         britDrive_.setTreble(val); break;
            case PedalType::AnalogEcho:        analogEcho_.setEcho(val); break;
            case PedalType::PhotoVibe:         photoVibe_.setIntensity(val); break;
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
            case PedalType::BritDrive:         britDrive_.setVolume(val); break;
            case PedalType::OrangePhase:       return false;
            case PedalType::BlueChorus:        blueChorus_.setDepth(val); break;
            case PedalType::AnalogEcho:        analogEcho_.setIntensity(val); break;
            case PedalType::RedComp:           redComp_.setOutput(val); break;
            case PedalType::PhotoVibe:         photoVibe_.setVolume(val); break;
        }
        return true;
    }

    bool applyBass(float val) noexcept {
        if (type_ != PedalType::BritDrive) return false;
        britDrive_.setBass(val);
        return true;
    }

    bool applyMiddle(float val) noexcept {
        if (type_ != PedalType::BritDrive) return false;
        britDrive_.setMiddle(val);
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
    [[nodiscard]] bool getSustainFuzzVersion73() const noexcept {
        return sustainFuzz_.getVersion() == pedals::SustainFuzz::Version::V73;
    }
    void setSustainFuzzVersion73(bool v73) noexcept {
        sustainFuzz_.setVersion(v73 ? pedals::SustainFuzz::Version::V73 : pedals::SustainFuzz::Version::V77);
    }
    void setOrangePhaseVersion77(bool v77) noexcept {
        orangePhase_.setVersion(v77 ? pedals::OrangePhase::Version::V77 : pedals::OrangePhase::Version::V74);
    }

    void setPhotoVibeVibrato(bool vibrato) noexcept {
        photoVibe_.setMode(vibrato ? pedals::PhotoVibe::Mode::Vibrato : pedals::PhotoVibe::Mode::Chorus);
    }
    [[nodiscard]] bool getPhotoVibeVibrato() const noexcept {
        return photoVibe_.getMode() == pedals::PhotoVibe::Mode::Vibrato;
    }

    // --- Electrical interface to the amp input ---
    /// Thevenin source resistance at the pedal output jack (the guitar when off or none).
    [[nodiscard]] float getOutputImpedance() const noexcept {
        if (!isActive()) return kGuitarSourceOhms;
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
            case PedalType::BritDrive:         return britDrive_.getOutputImpedance();
            case PedalType::OrangePhase:       return orangePhase_.getOutputImpedance();
            case PedalType::BlueChorus:        return pedals::BlueChorus::getOutputImpedance();
            case PedalType::AnalogEcho:        return pedals::AnalogEcho::getOutputImpedance();
            case PedalType::RedComp:           return redComp_.getOutputImpedance();
            case PedalType::PhotoVibe:         return photoVibe_.getOutputImpedance();
        }
        return kGuitarSourceOhms;
    }

    /// The input the selected pedal drives: the amp (grid leak, stopper, input C) or the next pedal.
    void setLoad(float rLeak, float rStopper, float cIn) noexcept {
        load_ = {rLeak, rStopper, cIn};
        applyLoad();
    }

    // --- Electrical interface between pedals (PedalChain) ---
    /// Low-impedance inputs that are solved together with the source in front of them.
    [[nodiscard]] bool solvesItsSource() const noexcept {
        return type_ == PedalType::RoundFuzzGe || type_ == PedalType::BritFuzzMk2 || type_ == PedalType::TrebleBooster;
    }
    /// The pedal in front (its output network), nullptr = the guitar.
    void setSource(const pedals::OutputPort* source) noexcept {
        switch (type_) {
            case PedalType::RoundFuzzGe:   roundFuzzGe_.setSource(source); break;
            case PedalType::BritFuzzMk2:   britFuzzMk2_.setSource(source); break;
            case PedalType::TrebleBooster: trebleBooster_.setSource(source); break;
            default: break;
        }
    }
    /// Current drawn from the pedal in front (inputs that solve their source).
    [[nodiscard]] double getSourceCurrent() const noexcept {
        switch (type_) {
            case PedalType::RoundFuzzGe:   return roundFuzzGe_.getSourceCurrent();
            case PedalType::BritFuzzMk2:   return britFuzzMk2_.getSourceCurrent();
            case PedalType::TrebleBooster: return trebleBooster_.getSourceCurrent();
            default: return 0.0;
        }
    }
    /// True when the current drawn at the output also changes the signal inside the pedal.
    [[nodiscard]] bool feelsOutputCurrent() const noexcept { return type_ == PedalType::PhotoVibe; }
    /// Current the next pedal draws while this one runs unloaded behind getOutputPort().
    void setOutputCurrent(double amps) noexcept { photoVibe_.setOutputCurrent(amps); }
    /// The selected pedal's input as a load (inputs that do not solve their source).
    [[nodiscard]] pedals::InputLoad getInputLoad() const noexcept {
        switch (type_) {
            case PedalType::BritBluesOD:       return britBluesOD_.getInputLoad();
            case PedalType::GreenOD9:          return greenOD9_.getInputLoad();
            case PedalType::YellowAsymOD:      return yellowAsymOD_.getInputLoad();
            case PedalType::PlusDist:          return plusDist_.getInputLoad();
            case PedalType::BlackOpDist:       return blackOpDist_.getInputLoad();
            case PedalType::GoldTransparentOD: return goldOD_.getInputLoad();
            case PedalType::OrangeDist:        return orangeDist_.getInputLoad();
            case PedalType::SustainFuzz:       return sustainFuzz_.getInputLoad();
            case PedalType::BritDrive:         return britDrive_.getInputLoad();
            case PedalType::OrangePhase:       return pedals::OrangePhase::getInputLoad();
            case PedalType::BlueChorus:        return pedals::BlueChorus::getInputLoad();
            case PedalType::AnalogEcho:        return pedals::AnalogEcho::getInputLoad();
            case PedalType::RedComp:           return pedals::RedComp::getInputLoad();
            case PedalType::PhotoVibe:         return pedals::PhotoVibe::getInputLoad();
            default:                           return {};
        }
    }
    /// The selected pedal's output network while it is on.
    [[nodiscard]] pedals::OutputPort getOutputPort() const noexcept {
        switch (type_) {
            case PedalType::None:              break;
            case PedalType::BritBluesOD:       return britBluesOD_.getOutputPort();
            case PedalType::GreenOD9:          return greenOD9_.getOutputPort();
            case PedalType::YellowAsymOD:      return yellowAsymOD_.getOutputPort();
            case PedalType::RoundFuzzGe:       return roundFuzzGe_.getOutputPort();
            case PedalType::TrebleBooster:     return trebleBooster_.getOutputPort();
            case PedalType::PlusDist:          return plusDist_.getOutputPort();
            case PedalType::BlackOpDist:       return blackOpDist_.getOutputPort();
            case PedalType::GoldTransparentOD: return goldOD_.getOutputPort();
            case PedalType::OrangeDist:        return orangeDist_.getOutputPort();
            case PedalType::BritFuzzMk2:       return britFuzzMk2_.getOutputPort();
            case PedalType::SustainFuzz:       return sustainFuzz_.getOutputPort();
            case PedalType::BritDrive:         return britDrive_.getOutputPort();
            case PedalType::OrangePhase:       return orangePhase_.getOutputPort();
            case PedalType::BlueChorus:        return pedals::BlueChorus::getOutputPort();
            case PedalType::AnalogEcho:        return pedals::AnalogEcho::getOutputPort();
            case PedalType::RedComp:           return redComp_.getOutputPort();
            case PedalType::PhotoVibe:         return photoVibe_.getOutputPort();
        }
        return {static_cast<double>(kGuitarSourceOhms), 0.0, 1.0e12};
    }
    /// Pedals that keep a buffer in the signal path when their footswitch is off.
    [[nodiscard]] bool hasBufferedBypass() const noexcept {
        return type_ == PedalType::GreenOD9 || type_ == PedalType::YellowAsymOD ||
               type_ == PedalType::OrangeDist || type_ == PedalType::GoldTransparentOD ||
               type_ == PedalType::BlueChorus || type_ == PedalType::AnalogEcho;
    }
    /// Output network of that buffer.
    [[nodiscard]] pedals::OutputPort getBypassPort() const noexcept {
        return type_ == PedalType::GoldTransparentOD ? pedals::GoldTransparentOD::getBypassPort() : getOutputPort();
    }

    /// One sample in volts at the guitar jack; returns the pedal output in volts.
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        if (bypass_ && !staysInPath()) return vIn;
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
            case PedalType::BritDrive:         return britDrive_.processSample(vIn);
            case PedalType::OrangePhase:       return orangePhase_.processSample(vIn);
            case PedalType::BlueChorus:        return blueChorus_.processSample(vIn);
            case PedalType::AnalogEcho:        return analogEcho_.processSample(vIn);
            case PedalType::RedComp:           return redComp_.processSample(vIn);
            case PedalType::PhotoVibe:         return photoVibe_.processSample(vIn);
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
    [[nodiscard]] pedals::BritDrive& britDrive() noexcept { return britDrive_; }
    [[nodiscard]] pedals::OrangePhase& orangePhase() noexcept { return orangePhase_; }
    [[nodiscard]] pedals::BlueChorus& blueChorus() noexcept { return blueChorus_; }
    [[nodiscard]] pedals::AnalogEcho& analogEcho() noexcept { return analogEcho_; }
    [[nodiscard]] pedals::RedComp& redComp() noexcept { return redComp_; }
    [[nodiscard]] pedals::PhotoVibe& photoVibe() noexcept { return photoVibe_; }

private:
    /// A pedal is not processed while it is off: its delay line must not bring back old sound.
    void clearDelayLine() noexcept {
        if (type_ == PedalType::BlueChorus) blueChorus_.reset();
        if (type_ == PedalType::AnalogEcho) analogEcho_.reset();
    }
    struct Load { float rLeak = 1.0e6f, rStopper = 34000.0f, cIn = 200.0e-12f; };
    /// Only the selected pedal is written; the others get the load when they are selected.
    void applyLoad() noexcept {
        const auto& [r, stop, c] = load_;
        switch (type_) {
            case PedalType::None:
            case PedalType::BritBluesOD:       break; // its load is a divider behind the pedal
            case PedalType::GreenOD9:          greenOD9_.setLoadParameters(r, stop, c); break;
            case PedalType::YellowAsymOD:      yellowAsymOD_.setLoadParameters(r, stop, c); break;
            case PedalType::RoundFuzzGe:       roundFuzzGe_.setLoadParameters(r, stop, c); break;
            case PedalType::TrebleBooster:     trebleBooster_.setLoadParameters(r, stop, c); break;
            case PedalType::PlusDist:          plusDist_.setLoadParameters(r, stop, c); break;
            case PedalType::BlackOpDist:       blackOpDist_.setLoadParameters(r, stop, c); break;
            case PedalType::GoldTransparentOD: goldOD_.setLoadParameters(r, stop, c); break;
            case PedalType::OrangeDist:        orangeDist_.setLoadParameters(r, stop, c); break;
            case PedalType::BritFuzzMk2:       britFuzzMk2_.setLoadParameters(r, stop, c); break;
            case PedalType::SustainFuzz:       sustainFuzz_.setLoadParameters(r, stop, c); break;
            case PedalType::BritDrive:         britDrive_.setLoadParameters(r, stop, c); break;
            case PedalType::OrangePhase:       orangePhase_.setLoadParameters(r, stop, c); break;
            case PedalType::BlueChorus:        blueChorus_.setLoadParameters(r, stop, c); break;
            case PedalType::AnalogEcho:        analogEcho_.setLoadParameters(r, stop, c); break;
            case PedalType::RedComp:           redComp_.setLoadParameters(r, stop, c); break;
            case PedalType::PhotoVibe:         photoVibe_.setLoadParameters(r, stop, c); break;
        }
    }

    Load load_;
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
    pedals::BritDrive britDrive_;
    pedals::OrangePhase orangePhase_;
    pedals::BlueChorus blueChorus_;
    pedals::AnalogEcho analogEcho_;
    pedals::RedComp redComp_;
    pedals::PhotoVibe photoVibe_;

    utils::SmoothedValue<float> drive_{0.5f};
    utils::SmoothedValue<float> tone_{0.5f};
    utils::SmoothedValue<float> level_{0.5f};
    utils::SmoothedValue<float> bass_{0.5f};
    utils::SmoothedValue<float> middle_{0.5f};
};

} // namespace dsp::circuits
