#pragma once

#include "PowerampBase.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Marshall JCM800 50W/100W Push-Pull Power Amp (EL34 Pentodes).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AX7 Phase Inverter.
 *  - 2x/4x EL34 Power Pentodes in Class AB push-pull.
 *  - Silicon Diode Rectifier: Stiff power supply with low sag (~4%), punchy transient attack.
 *  - NFB loop with Presence (~5 kHz) and Resonance / Deep (~80 Hz) controls.
 *  - Dagnall / Drake style Output Transformer (3.4k to 8 Ohm) with aggressive British bite.
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 *  - Presence [0.0 .. 1.0]
 *  - Resonance [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class PowerampEL34 {
public:
    PowerampEL34() noexcept {
        sag_.setNominalVoltage(460.0f);
        sag_.setMaxSagRatio(0.04f); // 4% stiff diode rectifier sag
        sag_.setTimeConstants(0.005f, 0.050f); // 5ms attack, 50ms release
        transformer_.setPrimaryImpedance(3400.0f);
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(360.0f);
        nfb_.setFeedbackFactor(0.090f);
        nfb_.setPresence(0.5f);
        nfb_.setResonance(0.5f);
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

    inline void setResonance(float resonance) noexcept {
        resonance_ = std::clamp(resonance, 0.0f, 1.0f);
        nfb_.setResonance(resonance_);
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
    [[nodiscard]] inline float getResonance() const noexcept { return resonance_; }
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

        // 4. Instantaneous B+ voltage from stiff power supply model
        const float vSupply = sag_.getSupplyVoltage();

        // 5. EL34 Push-Pull Anode Currents (aggressive pentode transfer curve)
        const float ip1 = computeEL34Current(drive.drivePos, vSupply);
        const float ip2 = computeEL34Current(drive.driveNeg, vSupply);

        // Current demand for stiff power supply
        constexpr float kQuiescentTotal = 0.070f;
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.180f);
        sag_.update(currentDemand);

        // 6. Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High impedance at resonance reduces coil current, lifting terminal voltage
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.40f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterLTP& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetwork& getNFB() const noexcept { return nfb_; }

private:
    /**
     * @brief EL34 Power Pentode Anode Current transfer function with sharp pentode knee.
     * High transconductance & sharp knee produces strong 3rd-harmonic (k3) odd-harmonic punch.
     */
    [[nodiscard]] static inline float computeEL34Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -36.0f;
        constexpr float V_cutoff = 40.0f;
        constexpr float I_max = 0.380f; // 380 mA peak per EL34 pair

        // Grid-to-cathode voltage
        float vgk = vDrive + V_bias;

        // Sharp grid conduction onset
        if (vgk > 0.0f) {
            vgk = vgk / (1.0f + vgk * 0.15f);
        }

        const float vNorm = (vgk + V_cutoff) / V_cutoff;
        const float u = (vNorm > 0.0f) ? (vNorm + 0.05f * std::log1p(std::exp(-vNorm / 0.05f))) : (0.05f * std::exp(vNorm / 0.05f));
        // Sharper pentode saturation knee
        const float uPow = std::pow(u, 1.85f);
        const float satScale = vSupply / 460.0f;

        return 0.002f + I_max * satScale * (uPow / (1.0f + 0.28f * uPow));
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float resonance_ = 0.5f;
    float prevSecOut_ = 0.0f;

    PhaseInverterLTP phaseInverter_{28.0f, 0.08f, 38.0f};
    PowerSupplySag sag_{460.0f, 0.04f, 0.005f, 0.050f};
    OutputTransformer transformer_{3400.0f, 8.0f, 360.0f};
    NFBNetwork nfb_{0.090f, 0.25f};
};

} // namespace dsp::circuits::poweramps
