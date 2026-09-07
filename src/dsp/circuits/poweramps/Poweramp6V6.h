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
 *  - 5U4GB / GZ34 Tube Rectifier Sag (~10%), sweet spongy compression.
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
        sag_.setMaxSagRatio(0.10f); // 10% tube rectifier sag
        sag_.setTimeConstants(0.010f, 0.090f);
        transformer_.setPrimaryImpedance(6600.0f);
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(320.0f);
        nfb_.setFeedbackFactor(0.080f);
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

        // 2. Compute Negative Feedback voltage
        const float vNfb = nfb_.processSample(prevSecOut_, backEMF);

        // 3. LTP Phase Inverter
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Instantaneous B+ voltage
        const float vSupply = sag_.getSupplyVoltage();

        // 5. 2x 6V6GT Push-Pull Anode Currents (compact headroom, warm saturation)
        const float ip1 = compute6V6Current(drive.drivePos, vSupply);
        const float ip2 = compute6V6Current(drive.driveNeg, vSupply);

        // Current demand for sag
        constexpr float kQuiescentTotal = 0.050f;
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.100f);
        sag_.update(currentDemand);

        // 6. Output Transformer with core saturation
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
     */
    [[nodiscard]] static inline float compute6V6Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -35.0f;
        constexpr float V_cutoff = 38.0f;
        constexpr float I_max = 0.140f; // 140 mA peak per 6V6 tube

        float vgk = vDrive + V_bias;

        if (vgk > 0.0f) {
            vgk = vgk / (1.0f + vgk * 0.14f);
        }

        const float vNorm = (vgk + V_cutoff) / V_cutoff;
        const float u = (vNorm > 0.0f) ? (vNorm + 0.05f * std::log1p(std::exp(-vNorm / 0.05f))) : (0.05f * std::exp(vNorm / 0.05f));
        const float uPow = std::pow(u, 1.44f);
        const float satScale = vSupply / 410.0f;

        return 0.002f + I_max * satScale * (uPow / (1.0f + 0.36f * uPow));
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float prevSecOut_ = 0.0f;

    PhaseInverterLTP phaseInverter_{25.0f, 0.06f, 38.0f};
    PowerSupplySag sag_{410.0f, 0.10f, 0.010f, 0.090f};
    OutputTransformer transformer_{6600.0f, 8.0f, 320.0f};
    NFBNetwork nfb_{0.080f, 0.25f};
};

} // namespace dsp::circuits::poweramps
