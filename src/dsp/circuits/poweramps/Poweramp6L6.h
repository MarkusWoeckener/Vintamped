#pragma once

#include "PowerampBase.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Fender 5F6-A Bassman / Twin 45W/85W Push-Pull Power Amp (6L6GC / 5881).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AX7/12AY7 Phase Inverter.
 *  - 2x/4x 6L6GC Beam Power Tubes in Class AB push-pull.
 *  - 5AR4 Rectifier Sag (~8%), high dynamic headroom.
 *  - NFB loop with Presence control (~4 kHz).
 *  - Triad style Output Transformer (4.2k to 8 Ohm) with deep bass clarity and glassy highs.
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 *  - Presence [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class Poweramp6L6 {
public:
    Poweramp6L6() noexcept {
        sag_.setNominalVoltage(470.0f);
        sag_.setMaxSagRatio(0.08f); // 8% 5AR4 tube rectifier sag
        sag_.setTimeConstants(0.008f, 0.080f); // 8ms attack, 80ms release
        transformer_.setPrimaryImpedance(4200.0f);
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(460.0f);
        nfb_.setFeedbackFactor(0.085f);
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

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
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

        // 2. Compute Negative Feedback voltage
        const float vNfb = nfb_.processSample(prevSecOut_, backEMF);

        // 3. LTP Phase Inverter
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Instantaneous B+ voltage
        const float vSupply = sag_.getSupplyVoltage();

        // 5. 6L6GC Push-Pull Anode Currents (wide linear headroom, beam power curve)
        const float ip1 = compute6L6Current(drive.drivePos, vSupply);
        const float ip2 = compute6L6Current(drive.driveNeg, vSupply);

        // Current demand for sag
        constexpr float kQuiescentTotal = 0.070f;
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.150f);
        sag_.update(currentDemand);

        // 6. Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High NFB damping yields controlled +1.0 to +1.8 dB resonance rise
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.28f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterLTP& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetwork& getNFB() const noexcept { return nfb_; }

private:
    /**
     * @brief 6L6GC Beam Power Tube Anode Current transfer function.
     */
    [[nodiscard]] static inline float compute6L6Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -42.0f;
        constexpr float V_cutoff = 50.0f;
        constexpr float I_max = 0.220f; // 220 mA peak per 6L6 tube

        float vgk = vDrive + V_bias;

        if (vgk > 0.0f) {
            vgk = vgk / (1.0f + vgk * 0.10f);
        }

        const float vNorm = (vgk + V_cutoff) / V_cutoff;
        const float u = (vNorm > 0.0f) ? (vNorm + 0.05f * std::log1p(std::exp(-vNorm / 0.05f))) : (0.05f * std::exp(vNorm / 0.05f));
        const float uPow = std::pow(u, 1.48f);
        const float satScale = vSupply / 470.0f;

        return 0.002f + I_max * satScale * (uPow / (1.0f + 0.32f * uPow));
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float prevSecOut_ = 0.0f;

    PhaseInverterLTP phaseInverter_{25.0f, 0.06f, 38.0f};
    PowerSupplySag sag_{470.0f, 0.08f, 0.008f, 0.080f};
    OutputTransformer transformer_{4200.0f, 8.0f, 460.0f};
    NFBNetwork nfb_{0.085f, 0.25f};
};

} // namespace dsp::circuits::poweramps
