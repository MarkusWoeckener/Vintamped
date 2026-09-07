#pragma once

#include "PowerampBase.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Marshall JTM45 / 1962 Bluesbreaker 30W Push-Pull Power Amp (2x KT66).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AX7 Phase Inverter with NFB loop.
 *  - 2x KT66 Beam Tetrodes in Class AB push-pull.
 *  - GZ34 Tube Rectifier Sag: up to 15% voltage sag under sustained overdrive.
 *  - NFB loop with Presence control (~4.5 kHz).
 *  - Drake 784-103 style Output Transformer (6.6k to 8 Ohm) with core saturation.
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 *  - Presence [0.0 .. 1.0]
 *  - Sag Amount [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class PowerampKT66 {
public:
    PowerampKT66() noexcept {
        sag_.setNominalVoltage(400.0f);
        sag_.setMaxSagRatio(0.15f); // 15% GZ34 tube rectifier sag
        sag_.setTimeConstants(0.015f, 0.100f); // 15ms attack, 100ms release
        transformer_.setPrimaryImpedance(8000.0f); // 8k:8 Ohm
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(380.0f);
        nfb_.setFeedbackFactor(0.075f);
        nfb_.setPresence(0.5f);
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

    inline void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        nfb_.setPresence(presence_);
    }

    inline void setSagAmount(float sag) noexcept {
        sagAmount_ = std::clamp(sag, 0.0f, 1.0f);
        sag_.setSagAmount(sagAmount_);
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
    [[nodiscard]] inline float getSagAmount() const noexcept { return sagAmount_; }
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return sag_.getSupplyVoltage(); }
    [[nodiscard]] inline float getSagVoltage() const noexcept { return sag_.getSagVoltage(); }

    /**
     * @brief Process a single audio sample (Vin from preamp/master).
     * @param vIn Input signal voltage from preamp (typically -20V .. +20V peak).
     * @param backEMF Instantaneous Back-EMF from speaker voice coil (Volts).
     * @return Output secondary voltage across speaker (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn, float backEMF = 0.0f) noexcept {
        // 1. Master volume scaling
        const float vInputMaster = vIn * master_;

        // 2. Compute Negative Feedback voltage from previous sample's secondary output & Back-EMF
        const float vNfb = nfb_.processSample(prevSecOut_, backEMF);

        // 3. LTP Phase Inverter
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Instantaneous B+ voltage from Sag model
        const float vSupply = sag_.getSupplyVoltage();

        // 5. 2x KT66 Push-Pull Anode Currents (Beam Tetrode transfer)
        const float ip1 = computeKT66Current(drive.drivePos, vSupply);
        const float ip2 = computeKT66Current(drive.driveNeg, vSupply);

        // Current demand for GZ34 sag detector
        constexpr float kQuiescentTotal = 0.065f;
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.075f);
        sag_.update(currentDemand);

        // 6. Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High impedance at resonance reduces coil current, lifting terminal voltage
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.50f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterLTP& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetwork& getNFB() const noexcept { return nfb_; }

private:
    /**
     * @brief KT66 Beam Tetrode Anode Current transfer function.
     * Produces warm, smooth compression with musical even (k2) and odd harmonics.
     */
    [[nodiscard]] static inline float computeKT66Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -38.0f;
        constexpr float V_cutoff = 44.0f;
        constexpr float I_max = 0.180f;

        float vgk = vDrive + V_bias;

        if (vgk > 0.0f) {
            vgk = vgk / (1.0f + vgk * 0.10f);
        }

        const float vNorm = (vgk + V_cutoff) / V_cutoff;
        const float u = (vNorm > 0.0f) ? (vNorm + 0.05f * std::log1p(std::exp(-vNorm / 0.05f))) : (0.05f * std::exp(vNorm / 0.05f));
        const float uPow = std::pow(u, 1.32f);
        const float satScale = vSupply / 400.0f;

        return 0.002f + I_max * satScale * (uPow / (1.0f + 0.22f * uPow));
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float sagAmount_ = 1.0f;
    float prevSecOut_ = 0.0f;

    PhaseInverterLTP phaseInverter_{26.0f, 0.07f, 38.0f};
    PowerSupplySag sag_{400.0f, 0.15f, 0.015f, 0.100f};
    OutputTransformer transformer_{8000.0f, 8.0f, 380.0f};
    NFBNetwork nfb_{0.075f, 0.25f};
};

} // namespace dsp::circuits::poweramps
