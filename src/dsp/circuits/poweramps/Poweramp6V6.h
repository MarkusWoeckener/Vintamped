#pragma once

#include "PowerampBase.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Fender Deluxe Reverb 22W Push-Pull Power Amp (2x 6V6GT).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AT7/12AX7 Phase Inverter.
 *  - 2x 6V6GT Beam Power Tubes in Class AB push-pull.
 *  - GZ34 / 5AR4 Tube Rectifier Sag (~8%, drop ~15-20V), sweet spongy compression.
 *  - NFB loop (fixed feedback ratio).
 *  - Schumacher style Output Transformer (6.6k to 8 Ohm) with early, warm breakup.
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class Poweramp6V6 {
public:
    Poweramp6V6() noexcept {
        sag_.setNominalVoltage(410.0f);
        sag_.setMaxSagRatio(0.08f); // 8% GZ34/5AR4 tube rectifier sag (drop ~15-20V)
        sag_.setTimeConstants(0.012f, 0.095f);
        transformer_.setPrimaryImpedance(6600.0f);
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(320.0f);
        transformer_.setNominalSupplyVoltage(410.0f);
        constexpr float rFb = 820.0f;
        constexpr float rShunt = 47.0f;
        nfb_.setFeedbackFactor(rShunt / (rFb + rShunt)); // 820 Ohm to 47 Ohm divider in LTP tail (~0.0542)
        nfb_.setPresence(0.0f);
        nfb_.setResonance(0.0f);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        sag_.prepare(sampleRate_);
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        phaseInverter_.reset();
        sag_.reset();
        transformer_.reset();
        nfb_.reset();
        prevSecOut_ = 0.0f;
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return sag_.getSupplyVoltage(); }
    [[nodiscard]] inline float getSagVoltage() const noexcept { return sag_.getSagVoltage(); }

    /**
     * @brief Process a single audio sample (Vin from preamp/master).
     * @param vIn Input signal voltage from preamp.
     * @param backEMF Instantaneous Back-EMF from speaker voice coil (Volts).
     * @return Output secondary voltage across speaker (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn, float backEMF = 0.0f) noexcept {
        // 1. Master volume scaling
        const float vInputMaster = vIn * master_;

        // 2. Compute Negative Feedback voltage (820 Ohm to 47 Ohm divider into LTP tail)
        const float vNfb = nfb_.processSample(prevSecOut_, backEMF);

        // 3. 12AT7 LTP Phase Inverter (82k vs 100k plate asymmetry, 470 + 22k tail)
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Instantaneous B+ voltage (GZ34/5AR4 rectifier sag)
        const float vSupply = sag_.getSupplyVoltage();

        // 5. 2x 6V6GT Push-Pull Anode Currents (Koren beam power tetrode equations with 45V knee)
        const float ip1 = compute6V6Current(drive.drivePos, vSupply);
        const float ip2 = compute6V6Current(drive.driveNeg, vSupply);

        // Current demand for GZ34/5AR4 rectifier sag
        constexpr float kQuiescentTotal = 0.048f; // ~24mA * 2
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.120f);
        sag_.update(currentDemand);

        // 6. Schumacher Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High NFB damping yields controlled +1.0 to +1.8 dB resonance rise
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.32f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterLTP& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetwork& getNFB() const noexcept { return nfb_; }

private:
    /**
     * @brief 6V6GT Beam Power Tube Anode Current transfer function.
     * 
     * Physical Koren Beam Power Tetrode formulation:
     *  - Effective control-to-screen potential E1
     *  - 45V Knee voltage saturation
     *  - Screen grid compression under deep drive
     *  - Zero std::tanh heuristics, unconditionally stable.
     */
    [[nodiscard]] static inline float compute6V6Current(float vDrive, float vSupply) noexcept {
        constexpr float mu = 10.0f;
        constexpr float Kp = 45.0f;
        constexpr float Ex = 1.45f;
        constexpr float Kg1 = 1150.0f;
        constexpr float V_bias = -35.0f;
        constexpr float V_knee = 45.0f;
        constexpr float Za = 1650.0f; // Half-primary dynamic plate load in push-pull class-B / full drive (6.6k / 4)
        constexpr float I_q0 = 0.024f; // ~24 mA quiescent current per tube

        float vgk = vDrive + V_bias;
        if (vgk > 0.0f) {
            // Physical grid conduction loading
            vgk = vgk / (1.0f + vgk * 0.15f);
        }

        const float vg2 = vSupply; // Screen grid voltage tracks B+ sag
        const float arg = Kp * ((1.0f / mu) + (vgk / vg2));

        float logTerm = 0.0f;
        if (arg > 30.0f) {
            logTerm = arg;
        } else if (arg < -30.0f) {
            logTerm = std::exp(arg);
        } else {
            logTerm = std::log1p(std::exp(arg));
        }

        const float E1 = (vg2 / Kp) * logTerm;
        const float Ik = std::pow(E1, Ex) / Kg1;

        // Physical load-line operating point: Ip = Ik * f_knee(Vpk) where Vpk = vSupply - (Ip - I_q0) * Za
        float Ip = std::min(Ik, 0.140f);
        for (int iter = 0; iter < 3; ++iter) {
            const float vpk = std::max(vSupply - (Ip - I_q0) * Za, 1.0f);
            const float denom = std::sqrt(vpk * vpk + V_knee * V_knee);
            const float f_knee = vpk / denom;
            const float df_knee_dvpk = (V_knee * V_knee) / (denom * denom * denom);

            const float F = Ip - Ik * f_knee;
            const float dF_dIp = 1.0f + Ik * df_knee_dvpk * Za;
            Ip = std::max(Ip - F / dF_dIp, 0.0001f);
        }

        return Ip;
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float prevSecOut_ = 0.0f;

    PhaseInverterLTP phaseInverter_{16.0f, 0.065f, 38.0f};
    PowerSupplySag sag_{410.0f, 0.08f, 0.012f, 0.095f};
    OutputTransformer transformer_{6600.0f, 8.0f, 320.0f};
    NFBNetwork nfb_{0.05421f, 0.25f};
};

} // namespace dsp::circuits::poweramps
