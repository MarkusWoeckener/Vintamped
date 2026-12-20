#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
#include "ClassA30Brilliant.h"
#include "ClassA30VibTrem.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Vox AC30/6 Brilliant channel with Top Boost (JMI OS/065 issue 4, 11-9-64,
 *        plus the OS/010 issue 3 Top Boost unit, 15-2-65).
 *
 * Reference values (see docs/class-a30-reference.md for the full position list):
 *  - V1 ECC83, Brilliant input: 68k grid stopper (R1/R2), 1M (R3), anode R5 220k
 *    from the 290 V node (170 V printed; R5 was 100k before 7-2-61), shared
 *    cathode R4 1k5 || C1 25 uF (1.6 V printed). One triode of the pair carries the
 *    Brilliant signal; the other (Normal channel) idles at the same current, so the
 *    shared cathode is the equivalent 3k || 12.5 uF for the active triode.
 *  - C3 500 pF into VR2 500k log (Brilliant volume = Gain), 100 pF across the
 *    upper pot section (added with the Top Boost unit, OS/010).
 *  - V1a, C3, VR2 and V2 are one nodal solve (ClassA30Brilliant).
 *  - Top Boost V2a: anode 100k from the 290 V Top Boost node, cathode 1k5 ||
 *    25 uF (1.65 V), direct-coupled to the V2b cathode follower, 56k (180 V).
 *  - Treble/Bass network, R9 220k mixer, PI and Cut are solved in PowerampEL84 /
 *    ClassA30PhaseInverter when this preamp drives the AC30 output section
 *    (setDrivesClassA30Poweramp(true)); processSample() then returns the AC voltage of
 *    the V2b cathode. Driving a foreign power amp, the legacy Vox tone-stack model
 *    with a 1M load and a fallback Cut filter remain (hybrid rigs only).
 *
 * Normal channel (OS/065): V1b, the second half of V1 (R6 220k, shared R4/C1, so it
 * sees the same 3k || 12.5 uF equivalent), C2 .047 uF into VR1 500k log; its wiper feeds
 * R7 220k into the mixer, which is part of the phase-inverter solve.
 * Vib/Trem channel (OS/065): ClassA30VibTrem; its VR4 wiper feeds C7 into the second
 * phase-inverter grid, also inside the phase-inverter solve.
 * Input jacks: each channel has two equal inputs (68k each, 1M grid leak). setInput()
 * selects the channel the guitar is plugged into, or a Y cable into two channels.
 *
 * Boundaries: triodes keep the project's Koren 12AX7 law; the load of the
 * Normal channel (C2/VR1) is not fed back into the V1b solve (TriodeStage boundary).
 *
 * Zero-Heap in audio path, noexcept, inline.
 */
class ClassA30Preamp {
public:
    ClassA30Preamp() noexcept {
        toneStack_.setMiddle(1.0f); // Authentic fixed 10k tail resistor in Top Boost stack
        updateCutFilter();
        readOperatingPoint();
    }

    enum class Input { Brilliant = 0, Normal = 1, VibTrem = 2, BrilliantNormal = 3, BrilliantVibTrem = 4 };

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        brilliant_.prepare(sampleRate_);
        v1bStage_.prepare(sampleRate_);
        vibTrem_.prepare(sampleRate_);
        readOperatingPoint();
        toneStack_.prepare(sampleRate_);
        toneStack_.setMiddle(1.0f);
        updateCutFilter();
        reset();
    }

    void reset() noexcept {
        brilliant_.reset();
        v1bStage_.reset();
        // Node B from the last settled supply, else the printed operating point.
        const double vb = linkedPoweramp_ != nullptr ? linkedPoweramp_->getRails().vibTrem : 0.0;
        vibTrem_.reset(vb > 100.0 ? vb : ClassA30VibTrem::kNominalNodeB);
        toneStack_.reset();
        cut_s1_ = 0.0f;
    }

    // --- Controls ---

    /// Input jack(s) the guitar is plugged into (one channel, or a Y cable into two).
    inline void setInput(Input in) noexcept { input_ = in; }
    [[nodiscard]] inline Input getInput() const noexcept { return input_; }
    /// Normal channel volume VR1 [0..1].
    inline void setNormalVolume(float v) noexcept { normalVolume_ = std::clamp(v, 0.0f, 1.0f); pushChannelVolumes(); }
    /// Vib/Trem channel volume VR4 [0..1].
    inline void setVibTremVolume(float v) noexcept {
        vibTrem_.setVolume(std::clamp(v, 0.0f, 1.0f)); pushChannelVolumes();
    }
    inline void setVibTremSpeed(ClassA30VibTrem::Speed s) noexcept { vibTrem_.setSpeed(s); }
    /// Vib/Trem switch SW3: false = vibrato, true = tremolo.
    inline void setVibTremTremolo(bool trem) noexcept { vibTrem_.setTremolo(trem); }
    /// Footswitch SW2: true = effect running.
    inline void setVibTremFootswitch(bool on) noexcept { vibTrem_.setFootswitch(on); }
    [[nodiscard]] inline float getNormalVolume() const noexcept { return normalVolume_; }
    [[nodiscard]] inline const ClassA30VibTrem& getVibTrem() const noexcept { return vibTrem_; }
    [[nodiscard]] inline ClassA30VibTrem& getVibTrem() noexcept { return vibTrem_; }

    /**
     * @brief Set Preamp Gain [0.0 .. 1.0].
     */
    inline void setGain(float gain) noexcept {
        gain_ = std::clamp(gain, 0.0f, 1.0f);
        brilliant_.setVolume(gain_);
    }

    /**
     * @brief Set Vox Cut Control [0.0 .. 1.0].
     * 0.0 = Bright (no cut), 1.0 = Maximum high frequency roll-off.
     * When linked to PowerampEL84, delegates directly to poweramp.
     */
    inline void setCut(float cut) noexcept {
        cut_ = std::clamp(cut, 0.0f, 1.0f);
        updateCutFilter();
        if (linkedPoweramp_ != nullptr) {
            linkedPoweramp_->setCut(cut_);
        }
    }

    /**
     * @brief Set Treble [0.0 .. 1.0].
     */
    inline void setTreble(float treble) noexcept {
        toneStack_.setTreble(treble);
        if (drivesClassA30_ && linkedPoweramp_ != nullptr) linkedPoweramp_->setToneUnitTreble(toneStack_.getTreble());
    }

    /**
     * @brief Set Bass [0.0 .. 1.0].
     */
    inline void setBass(float bass) noexcept {
        toneStack_.setBass(bass);
        if (drivesClassA30_ && linkedPoweramp_ != nullptr) linkedPoweramp_->setToneUnitBass(toneStack_.getBass());
    }

    /**
     * @brief true when the AC30 output section (PowerampEL84) follows this preamp.
     * The Top Boost network then lives in the power-amp solve.
     */
    inline void setDrivesClassA30Poweramp(bool drives) noexcept {
        drivesClassA30_ = drives;
        cutPassthrough_ = drives;
        if (linkedPoweramp_ != nullptr) {
            linkedPoweramp_->setToneUnitSource(drives, cfOutputResistance_);
            if (drives) {
                linkedPoweramp_->setToneUnitTreble(toneStack_.getTreble());
                linkedPoweramp_->setToneUnitBass(toneStack_.getBass());
                linkedPoweramp_->setCut(cut_);
                linkedPoweramp_->setPreampCurrents(v1Current_, toneUnitCurrent_);
                linkedPoweramp_->setVibTremCurrent(vibTrem_.supplyCurrent());
            }
            pushChannelVolumes();
        }
    }
    [[nodiscard]] inline bool drivesClassA30Poweramp() const noexcept { return drivesClassA30_; }
    [[nodiscard]] inline float getCathodeFollowerOutputResistance() const noexcept { return cfOutputResistance_; }

    /**
     * @brief Link power amp for physical cut control delegation.
     */
    inline void setLinkedPoweramp(poweramps::PowerampEL84* poweramp) noexcept {
        linkedPoweramp_ = poweramp;
        setDrivesClassA30Poweramp(poweramp != nullptr);
    }

    inline void setCutPassthrough(bool passthrough) noexcept {
        cutPassthrough_ = passthrough;
    }

    [[nodiscard]] inline float getGain() const noexcept { return gain_; }
    [[nodiscard]] inline float getCut() const noexcept { return cut_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }
    [[nodiscard]] inline bool isCutPassthrough() const noexcept { return cutPassthrough_; }

    // Diagnostic getters for circuit verification
    [[nodiscard]] inline float getV1aCathodeVoltage() const noexcept { return static_cast<float>(brilliant_.nodeVoltage(ClassA30Brilliant::K1)); }
    [[nodiscard]] inline float getV1aPlateVoltageDC() const noexcept { return static_cast<float>(brilliant_.nodeVoltage(ClassA30Brilliant::A1)); }
    [[nodiscard]] inline float getV2aPlateVoltage() const noexcept { return static_cast<float>(brilliant_.nodeVoltage(ClassA30Brilliant::A2)); }
    [[nodiscard]] inline float getV2bCathodeVoltage() const noexcept { return static_cast<float>(brilliant_.nodeVoltage(ClassA30Brilliant::K3)); }
    /// Samples whose Brilliant channel solve (V1a, V2) missed its tolerance since construction.
    [[nodiscard]] unsigned getV2Failures() const noexcept { return brilliant_.getFailures(); }
    [[nodiscard]] const ClassA30Brilliant& getBrilliant() const noexcept { return brilliant_; }
    [[nodiscard]] inline float getV2bGridCurrent() const noexcept { return static_cast<float>(brilliant_.v2bGridCurrent()); }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        const bool brilliantIn = input_ == Input::Brilliant || input_ == Input::BrilliantNormal || input_ == Input::BrilliantVibTrem;
        if (drivesClassA30_) processSideChannels(vIn);

        // Brilliant channel: V1a, C3, volume pot and V2 in one solve (ClassA30Brilliant).
        const float vCfOut = static_cast<float>(brilliant_.processSample(brilliantIn || !drivesClassA30_ ? vIn : 0.0f));

        // AC30 output section linked: Treble/Bass/R9/PI/Cut are part of its nodal solve.
        if (drivesClassA30_) {
            return vCfOut;
        }

        // Hybrid rigs only: legacy Vox tone-stack model with a 1M load.
        const float vTone = toneStack_.processSample(vCfOut);

        // Vox Cut Control:
        // When linked to PowerampEL84, cut filtering is performed in the poweramp across the
        // LTP differential plates. If running standalone without poweramp, internal filter is applied.
        if (cutPassthrough_) {
            return vTone;
        }

        const float vOut = cut_b0_ * vTone + cut_s1_;
        cut_s1_ = cut_b1_ * vTone - cut_a1_ * vOut;
        return vOut;
    }

private:
    /// Normal and Vib/Trem channels: their pot-top voltages go to the phase-inverter solve.
    inline void processSideChannels(float vIn) noexcept {
        const bool normalIn = input_ == Input::Normal || input_ == Input::BrilliantNormal;
        const bool vibIn = input_ == Input::VibTrem || input_ == Input::BrilliantVibTrem;
        // Both channels run at every volume, as in the amp: the pot only sets how much of the
        // pot-top voltage reaches the mixer. Freezing a channel at volume 0 would leave its
        // capacitors out of step with the moving LFO and supply and give a transient when the
        // volume comes up again.
        const double vNormal = v1bStage_.processSample(normalIn ? vIn : 0.0f);
        vibTrem_.setSupplyVoltage(linkedPoweramp_->getRails().vibTrem);
        const double vVib = vibTrem_.processSample(vibIn ? vIn : 0.0f);
        linkedPoweramp_->setChannelSources(vNormal, vVib);
        linkedPoweramp_->setVibTremCurrent(vibTrem_.supplyCurrent());
    }

    inline void pushChannelVolumes() noexcept {
        if (linkedPoweramp_ == nullptr) return;
        if (drivesClassA30_) {
            linkedPoweramp_->setChannelVolumes(normalVolume_, vibTrem_.getVolume());
        } else { // foreign preamp into the AC30 output section: Normal/Vib-Trem not present
            linkedPoweramp_->setChannelVolumes(0.0, 0.0);
            linkedPoweramp_->setChannelSources(0.0, 0.0);
        }
    }

    void updateCutFilter() noexcept {
        // Fallback filter for standalone preamp testing
        const double Rvar = static_cast<double>((1.0f - cut_) * 250000.0f + 1000.0f);
        constexpr double Rs = 50000.0;     // Tone stack effective source impedance
        constexpr double Ccut = 4.7e-9;    // 4.7 nF Cut Cap

        const double tau_num = Rvar * Ccut;
        const double tau_den = (Rs + Rvar) * Ccut;

        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau_den;
        const double invA0 = 1.0 / a0;

        cut_b0_ = static_cast<float>((1.0 + K * tau_num) * invA0);
        cut_b1_ = static_cast<float>((1.0 - K * tau_num) * invA0);
        cut_a1_ = static_cast<float>((1.0 - K * tau_den) * invA0);
    }

    /// Quiescent values the output section and the supply need.
    void readOperatingPoint() noexcept {
        cfOutputResistance_ = static_cast<float>(brilliant_.outputResistance());
        v1Current_ = 2.0 * brilliant_.currentV1();   // both V1 triodes
        toneUnitCurrent_ = brilliant_.currentV2();
    }

    double sampleRate_ = 48000.0;
    float gain_ = 0.6f;
    float cut_ = 0.0f; // 0.0 = Wide open (brightest)
    bool cutPassthrough_ = false;

    // Cut filter state (standalone fallback)
    float cut_b0_ = 1.0f;
    float cut_b1_ = 0.0f;
    float cut_a1_ = 0.0f;
    float cut_s1_ = 0.0f;

    ClassA30Brilliant brilliant_;
    // V1b Normal channel (OS/065): R6 220k, same shared cathode, R12/R13 68k, C2 .047 uF into VR1 500k.
    wdf::TriodeStage v1bStage_{220000.0f, 3000.0f, 12.5e-6f, 68000.0f, 290.0f, 0.047e-6f, 500000.0f};
    ClassA30VibTrem vibTrem_;
    Input input_ = Input::Brilliant;
    float normalVolume_ = 0.0f;

    // Vox Top Boost Tone Stack (100k slope, 47pF treble, 22nF bass, 22nF mid, 10k fixed mid, 1M treble/bass audio log)
    ToneStack toneStack_{ToneStackType::ClassA30};

    poweramps::PowerampEL84* linkedPoweramp_ = nullptr;
    bool drivesClassA30_ = false;
    float cfOutputResistance_ = 650.0f;
    double v1Current_ = 1.07e-3;       // both V1 triodes (1.6 V across R4 1k5)
    double toneUnitCurrent_ = 4.3e-3;  // V2a + V2b
};

} // namespace dsp::circuits::preamps
