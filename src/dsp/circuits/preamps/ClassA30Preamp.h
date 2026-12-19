#pragma once

#include "dsp/wdf/AnodeStep.h"
#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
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
 * Boundaries: triodes keep the project's Koren 12AX7 law; the V1 coupling loads
 * (C3/VR2, C2/VR1) are not fed back into the V1 solves (TriodeStage boundary).
 *
 * Zero-Heap in audio path, noexcept, inline.
 */
class ClassA30Preamp {
public:
    ClassA30Preamp() noexcept {
        toneStack_.setMiddle(1.0f); // Authentic fixed 10k tail resistor in Top Boost stack
        updateGain();
        updateCutFilter();
        computeV2OperatingPoint();
    }

    enum class Input { Brilliant = 0, Normal = 1, VibTrem = 2, BrilliantNormal = 3, BrilliantVibTrem = 4 };

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1aStage_.prepare(sampleRate_);
        v1bStage_.prepare(sampleRate_);
        vibTrem_.prepare(sampleRate_);
        v1Current_ = 2.0 * static_cast<double>(v1aStage_.getDCAnodeCurrent()); // both V1 triodes
        computeV2OperatingPoint();
        toneStack_.prepare(sampleRate_);
        toneStack_.setMiddle(1.0f);
        updateGain();
        updateCutFilter();
        reset();
    }

    void reset() noexcept {
        v1aStage_.reset();
        v1bStage_.reset();
        // Node B from the last settled supply, else the printed operating point.
        const double vb = linkedPoweramp_ != nullptr ? linkedPoweramp_->getRails().vibTrem : 0.0;
        vibTrem_.reset(vb > 100.0 ? vb : ClassA30VibTrem::kNominalNodeB);
        vk2a_ = vk2a0_;
        vp2a_ = vp2a0_;
        vk2b_ = vk2b0_;
        s_ck2a_ = vk2a0_;
        ig2b_ = 0.0f;
        vol_s1_ = 0.0f;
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
        updateGain();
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
    [[nodiscard]] inline float getV1aCathodeVoltage() const noexcept { return v1aStage_.getCathodeVoltage(); }
    [[nodiscard]] inline float getV1aPlateVoltageDC() const noexcept { return v1aStage_.getDCPlateVoltage(); }
    [[nodiscard]] inline float getV2aPlateVoltage() const noexcept { return vp2a_; }
    [[nodiscard]] inline float getV2bCathodeVoltage() const noexcept { return vk2b_; }
    /// Samples whose V2a/V2b solve missed its tolerance since construction.
    [[nodiscard]] unsigned getV2Failures() const noexcept { return v2Failures_; }
    [[nodiscard]] inline float getV2bGridCurrent() const noexcept { return ig2b_; }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        const bool brilliantIn = input_ == Input::Brilliant || input_ == Input::BrilliantNormal || input_ == Input::BrilliantVibTrem;
        if (drivesClassA30_) processSideChannels(vIn);

        // 1. V1a Brilliant Input Stage (Rg = 0, Cout = 47nF, Rk = 3k || 25uF, Vk ~ 3.0V)
        const float v1aOut = v1aStage_.processSample(brilliantIn || !drivesClassA30_ ? vIn : 0.0f);

        // 2. 500k Log Volume Potentiometer with 100pF Bright Cap (JMI OS/010 Issue 3)
        const float vGain = vol_b0_ * v1aOut + vol_s1_;
        vol_s1_ = vol_b1_ * v1aOut - vol_a1_ * vGain;

        // 3. V2a Anode direct DC-coupled to V2b Cathode Follower with grid conduction loading (Rk = 56k)
        const float vCfOut = processV2Pair(vGain);

        // 4. AC30 output section linked: Treble/Bass/R9/PI/Cut are part of its nodal solve.
        if (drivesClassA30_) {
            return vCfOut;
        }

        // Hybrid rigs only: legacy Vox tone-stack model with a 1M load.
        const float vTone = toneStack_.processSample(vCfOut);

        // 5. Vox Cut Control:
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

    void updateGain() noexcept {
        const float w = std::clamp(gain_, 0.001f, 1.0f);
        const float wLog = w * w * w;

        // 100pF Bright cap across top of volume pot (JMI OS/010 Issue 3)
        constexpr double Cbright = 100.0e-12;
        constexpr double Rpot = 500000.0;
        const double wEff = static_cast<double>(wLog);
        const double tauNum = Cbright * (1.0 - wEff) * Rpot;
        const double tauDen = Cbright * wEff * (1.0 - wEff) * Rpot;

        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tauDen;
        const double invA0 = 1.0 / a0;

        vol_b0_ = static_cast<float>(wEff * (1.0 + K * tauNum) * invA0);
        vol_b1_ = static_cast<float>(wEff * (1.0 - K * tauNum) * invA0);
        vol_a1_ = static_cast<float>((1.0 - K * tauDen) * invA0);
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

    /**
     * @brief Compute quiescent operating point for direct DC-coupled V2a plate - V2b grid pair.
     */
    void computeV2OperatingPoint() noexcept {
        float vk2a = 1.5f;
        float vp2a = 180.0f;
        float vk2b = 182.0f;

        constexpr float Ra = 100000.0f;
        constexpr float Rk2a = 1500.0f;
        constexpr float Rk2b = 56000.0f;
        constexpr float Vb = 290.0f; // Authentic JMI OS/010 supply voltage
        constexpr float Rg0 = 1000.0f;

        for (int iter = 0; iter < 16; ++iter) {
            const float vgk2a = -vk2a;
            const float vpk2a = vp2a - vk2a;
            float ia2a = 0.0f, gm2a = 0.0f, gp2a = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2a, vpk2a, ia2a, gm2a, gp2a);
            const float ig2a = wdf::Triode2DLUT::computeGridCurrent(vgk2a, Rg0);
            const float gg2a = wdf::Triode2DLUT::computeGridConductance(vgk2a, Rg0);

            const float vgk2b = vp2a - vk2b;
            const float vpk2b = Vb - vk2b;
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2b, vpk2b, ia2b, gm2b, gp2b);
            const float ig2b = wdf::Triode2DLUT::computeGridCurrent(vgk2b, Rg0);
            const float gg2b = wdf::Triode2DLUT::computeGridConductance(vgk2b, Rg0);

            const float F1 = vk2a - Rk2a * (ia2a + ig2a);
            const float F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const float F3 = vk2b - Rk2b * (ia2b + ig2b);

            const float J11 = 1.0f + Rk2a * (gm2a + gp2a + gg2a);
            const float J12 = -Rk2a * gp2a;
            const float J21 = -Ra * (gm2a + gp2a);
            const float J22 = 1.0f + Ra * (gp2a + gg2b);
            const float J23 = -Ra * gg2b;
            const float J32 = -Rk2b * (gm2b + gg2b);
            const float J33 = 1.0f + Rk2b * (gm2b + gp2b + gg2b);

            const float invJ11 = 1.0f / J11;
            const float A = J22 - J21 * J12 * invJ11;
            const float B = J23;
            const float C = J32;
            const float D = J33;

            const float rhs2 = -F2 + (J21 * invJ11) * F1;
            const float rhs3 = -F3;

            const float det = A * D - B * C;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            const float dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const float dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const float dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0f, 5.0f);
            vp2a += std::clamp(dvp2a, -25.0f, 25.0f);
            vk2b += std::clamp(dvk2b, -25.0f, 25.0f);

            if (std::abs(dvk2b) < 1.0e-6f && std::abs(dvp2a) < 1.0e-6f) break;
        }

        {
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vp2a - vk2b, Vb - vk2b, ia2b, gm2b, gp2b);
            const float g = gm2b + gp2b + 1.0f / Rk2b;
            cfOutputResistance_ = (g > 1.0e-9f) ? 1.0f / g : 650.0f;
            toneUnitCurrent_ = static_cast<double>(vk2a / Rk2a + vk2b / Rk2b);
        }
        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        vk2a0_ = vk2a;
        vp2a0_ = vp2a;
        vk2b0_ = vk2b;
        ia2a0_ = vk2a0_ / 1500.0f;
        ig2b_ = 0.0f;
    }

    /**
     * @brief Process V2a Gain Stage direct-coupled to V2b Cathode Follower.
     * V2a has 25uF cathode bypass capacitor across 1.5k resistor (JMI OS/010 Issue 3).
     */
    [[nodiscard]] inline double processV2Pair(double vInF) noexcept {
        // double: node voltages near 185 V; double steps (1.5e-5 V) and the old 1e-4 V
        // dead band made the cathode-follower output jitter above 20 kHz.
        const double vIn = vInF;
        double vk2a = vk2a_;
        double vp2a = vp2a_;
        double vk2b = vk2b_;

        constexpr double Ra = 100000.0;
        constexpr double Rk2a = 1500.0;
        constexpr double Rk2b = 56000.0;
        constexpr double Vb = 290.0; // JMI OS/010 supply voltage
        constexpr double Rg0 = 1000.0;

        // V2a cathode trapezoidal companion model: Ck = 25uF || Rk = 1500 Ohm
        // Port resistance of capacitor under trapezoidal integration: Rck = 1 / (2 * Ck * fs)
        const double Rck = static_cast<float>(1.0 / (2.0 * 25.0e-6 * sampleRate_));
        const double invRck = 1.0 / Rck;
        // Parallel combination of Rk and Rck
        const double Rk2a_eq = (Rk2a * Rck) / (Rk2a + Rck);

        // State current injected into cathode node: i_eq = s_ck / Rck
        const double i_eq = s_ck2a_ * invRck;

        double ig2bFinal = 0.0;
        double entryA = wdf::kAnodeEntry, entryB = wdf::kAnodeEntry;
        bool converged = false;

        for (int iter = 0; iter < kMaxV2Iterations; ++iter) {
            const double vgk2a = vIn - vk2a;
            const double vpk2a = vp2a - vk2a;
            const double ig2a = (vgk2a > 0.0 ? vgk2a * vgk2a / Rg0 : 0.0);
            const double gg2a = (vgk2a > 0.0 ? 2.0 * vgk2a / Rg0 : 0.0);

            const double vgk2b = vp2a - vk2b;
            const double vpk2b = Vb - vk2b;
            double ia2[2], gm2[2], gp2[2];
            lut_.lookupPair({vgk2a, vgk2b}, {vpk2a, vpk2b}, ia2, gm2, gp2);
            const double ia2a = ia2[0], gm2a = gm2[0], gp2a = gp2[0], ia2b = ia2[1], gm2b = gm2[1], gp2b = gp2[1];
            const double ig2b = (vgk2b > 0.0 ? vgk2b * vgk2b / Rg0 : 0.0);
            const double gg2b = (vgk2b > 0.0 ? 2.0 * vgk2b / Rg0 : 0.0);
            ig2bFinal = ig2b;

            // KCL at cathode 2a: (vk2a / Rk2a) + (vk2a - s_ck2a_) / Rck - (ia2a + ig2a) = 0
            // <=> vk2a * (1/Rk2a + 1/Rck) - (ia2a + ig2a + s_ck2a_ / Rck) = 0
            // <=> vk2a / Rk2a_eq - (ia2a + ig2a + i_eq) = 0
            // Residual F1 = vk2a - Rk2a_eq * (ia2a + ig2a + i_eq)
            const double F1 = vk2a - Rk2a_eq * (ia2a + ig2a + i_eq);
            const double F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const double F3 = vk2b - Rk2b * (ia2b + ig2b);

            const double J11 = 1.0 + Rk2a_eq * (gm2a + gp2a + gg2a);
            const double J12 = -Rk2a_eq * gp2a;
            const double J21 = -Ra * (gm2a + gp2a);
            const double J22 = 1.0 + Ra * (gp2a + gg2b);
            const double J23 = -Ra * gg2b;
            const double J32 = -Rk2b * (gm2b + gg2b);
            const double J33 = 1.0 + Rk2b * (gm2b + gp2b + gg2b);

            const double invJ11 = 1.0 / J11;
            const double A = J22 - J21 * J12 * invJ11;
            const double B = J23;
            const double C = J32;
            const double D = J33;

            const double rhs2 = -F2 + (J21 * invJ11) * F1;
            const double rhs3 = -F3;

            const double det = A * D - B * C;
            const double invDet = (std::abs(det) > 1.0e-12) ? (1.0 / det) : 1.0;

            const double dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const double dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const double dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0, 5.0);
            // No current can lift the anode of V2a above the supply. V2b follows it: a limited
            // anode step moves its cathode along, so that its grid-cathode step stays the
            // Newton step (volts of error there are amperes of grid current).
            const double vgkNext = vgk2b + dvp2a - dvk2b;
            vp2a = std::min(Vb, vk2a + wdf::limitAnodeStep(vpk2a, vp2a + dvp2a - vk2a, entryA));
            vk2b = Vb - wdf::limitAnodeStep(vpk2b, Vb - (vp2a - vgkNext), entryB);

            // quadratic convergence: the error left after a 1e-5 V step is of order 1e-10 V
            if (std::abs(dvk2b) < 1.0e-5 && std::abs(dvp2a) < 1.0e-5) { converged = true; break; }
        }
        if (!converged) ++v2Failures_;

        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        ig2b_ = ig2bFinal;

        // Trapezoidal companion state update:
        // s_ck[n+1] = 2 * vk2a[n] - s_ck[n]
        s_ck2a_ = 2.0 * vk2a - s_ck2a_;

        return static_cast<float>(vk2b - vk2b0_);
    }

    static constexpr int kMaxV2Iterations = 60;
    unsigned v2Failures_ = 0;
    double sampleRate_ = 48000.0;
    float gain_ = 0.6f;
    float gainFactor_ = 0.216f;
    float cut_ = 0.0f; // 0.0 = Wide open (brightest)
    bool cutPassthrough_ = false;

    // Cut filter state (standalone fallback)
    float cut_b0_ = 1.0f;
    float cut_b1_ = 0.0f;
    float cut_a1_ = 0.0f;
    float cut_s1_ = 0.0f;

    // V1 (OS/065 issue 4): R5 220k from the 290 V node, shared R4 1k5 || C1 25 uF seen by the
    // active triode as 3k || 12.5 uF, R1/R2 68k grid stopper, C3 500 pF into VR2 500k.
    wdf::TriodeStage v1aStage_{220000.0f, 3000.0f, 12.5e-6f, 68000.0f, 290.0f, 500.0e-12f, 500000.0f};
    // V1b Normal channel (OS/065): R6 220k, same shared cathode, R12/R13 68k, C2 .047 uF into VR1 500k.
    wdf::TriodeStage v1bStage_{220000.0f, 3000.0f, 12.5e-6f, 68000.0f, 290.0f, 0.047e-6f, 500000.0f};
    ClassA30VibTrem vibTrem_;
    Input input_ = Input::Brilliant;
    float normalVolume_ = 0.0f;

    // Volume pot with 100pF bright cap filter state
    float vol_b0_ = 1.0f;
    float vol_b1_ = 0.0f;
    float vol_a1_ = 0.0f;
    float vol_s1_ = 0.0f;

    // Shared 12AX7 2D LUT
    wdf::Triode2DLUT lut_{wdf::TriodeKorenParameters{}};

    // Dynamic states for V2a-V2b pair
    double vk2a_ = 1.5f;
    double vp2a_ = 180.0f;
    double vk2b_ = 182.0f;
    double vk2a0_ = 1.5f;
    double vp2a0_ = 180.0f;
    double vk2b0_ = 182.0f;
    float ia2a0_ = 0.001f;
    double s_ck2a_ = 1.5f; // Trapezoidal companion state for 25uF bypass capacitor
    double ig2b_ = 0.0f;

    // Vox Top Boost Tone Stack (100k slope, 47pF treble, 22nF bass, 22nF mid, 10k fixed mid, 1M treble/bass audio log)
    ToneStack toneStack_{ToneStackType::ClassA30};

    poweramps::PowerampEL84* linkedPoweramp_ = nullptr;
    bool drivesClassA30_ = false;
    float cfOutputResistance_ = 650.0f;
    double v1Current_ = 1.07e-3;       // both V1 triodes (1.6 V across R4 1k5)
    double toneUnitCurrent_ = 4.3e-3;  // V2a + V2b
};

} // namespace dsp::circuits::preamps
