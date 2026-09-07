#pragma once

#include "PowerampBase.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Vox AC30 30W Class-A Power Amp (4x EL84).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AX7 Phase Inverter with Zero-NFB (open-loop).
 *  - 4x EL84 Power Pentodes in Cathode-Biased Class A/AB configuration.
 *  - Cathode Bias Network: Rk = 50 Ohm || Ck = 50 uF (dynamic cathode bias shift & compression).
 *  - GZ34 Tube Rectifier Sag (nominal 320V B+).
 *  - Zero-NFB: Complete absence of negative feedback yields unmatched open acoustic dynamics,
 *              maximum harmonic richness and un-damped speaker interaction.
 *  - Passive Cut Control: Variable low-pass filter across anti-phase drive lines.
 *  - Haddon / Albion style Output Transformer (4k to 8 Ohm) with chimey compression.
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 *  - Cut [0.0 .. 1.0] (0.0 = Wide open bright chime, 1.0 = Max high-frequency cut)
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class PowerampEL84 {
public:
    PowerampEL84() noexcept {
        sag_.setNominalVoltage(320.0f);
        sag_.setMaxSagRatio(0.15f); // 15% GZ34 rectifier sag
        sag_.setTimeConstants(0.015f, 0.100f); // 15ms attack, 100ms release
        transformer_.setPrimaryImpedance(4000.0f);
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(280.0f);
        nfb_.setFeedbackFactor(0.0f); // Zero-NFB
        updateCutFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        sag_.prepare(sampleRate_);
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);

        // Cathode RC filter: tau_k = Rk * Ck = 50 Ohm * 50 uF = 2.5 ms
        constexpr double tauK = 50.0 * 50.0e-6; // 0.0025 s
        const double dt = 1.0 / sampleRate_;
        alphaCathode_ = static_cast<float>(std::exp(-dt / tauK));

        updateCutFilter();
        reset();
    }

    void reset() noexcept {
        phaseInverter_.reset();
        sag_.reset();
        transformer_.reset();
        nfb_.reset();
        vkCathode_ = 10.0f; // Quiescent 10.0V cathode bias (200mA across 50 Ohm)
        cutState1_ = 0.0f;
        cutState2_ = 0.0f;
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    /**
     * @brief Set Cut control [0.0 .. 1.0].
     * 0.0 = Open / Bright, 1.0 = Max high-frequency damping.
     */
    inline void setCut(float cut) noexcept {
        cut_ = std::clamp(cut, 0.0f, 1.0f);
        updateCutFilter();
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getCut() const noexcept { return cut_; }
    [[nodiscard]] inline float getCathodeVoltage() const noexcept { return vkCathode_; }
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return sag_.getSupplyVoltage(); }
    [[nodiscard]] inline float getSagVoltage() const noexcept { return sag_.getSagVoltage(); }

    /**
     * @brief Process a single audio sample (Vin from preamp/master).
     * @param vIn Input signal voltage from preamp.
     * @param backEMF Instantaneous Back-EMF (ignored in Zero-NFB topology, but available for telemetry).
     * @return Output secondary voltage across speaker (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn, [[maybe_unused]] float backEMF = 0.0f) noexcept {
        // 1. Master volume scaling
        const float vInputMaster = vIn * master_;

        // 2. Zero-NFB: No negative feedback fed back to LTP
        constexpr float vNfb = 0.0f;

        // 3. LTP Phase Inverter
        const auto driveRaw = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Passive Cut Control Filter (smoothes high frequencies between drive lines)
        cutState1_ += cutCoeff_ * (driveRaw.drivePos - cutState1_);
        cutState2_ += cutCoeff_ * (driveRaw.driveNeg - cutState2_);

        const float drivePos = cutState1_;
        const float driveNeg = cutState2_;

        // 5. Instantaneous B+ voltage from Sag model
        const float vSupply = sag_.getSupplyVoltage();

        // 6. 4x EL84 Class-A Push-Pull Anode Currents with dynamic cathode bias
        const float ip1 = computeEL84Current(drivePos, vkCathode_, vSupply);
        const float ip2 = computeEL84Current(driveNeg, vkCathode_, vSupply);

        // 7. Dynamic Cathode Bias Shift:
        // Total cathode current across 50 Ohm resistor || 50 uF capacitor
        const float ikTotal = ip1 + ip2;
        const float vkTarget = std::max(6.0f, ikTotal * 50.0f);
        vkCathode_ = alphaCathode_ * vkCathode_ + (1.0f - alphaCathode_) * vkTarget;

        // Total normalized current demand for power supply sag detector
        constexpr float kQuiescentTotal = 0.190f; // 190 mA quiescent (hot Class A)
        const float currentDemand = std::max(0.0f, (ikTotal - kQuiescentTotal) / 0.120f);
        sag_.update(currentDemand);

        // 8. Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 9. Zero-NFB dynamic primary/secondary voice-coil impedance loading (Thévenin terminal voltage)
        // High output impedance (Rout ~ 10 Ohm, DF ~ 0.8) yields authentic +5.0 to +7.0 dB bass resonance rise
        return vThev + kLoadImpedance * backEMF;
    }

    static constexpr float kLoadImpedance = 0.95f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterLTP& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }

private:
    void updateCutFilter() noexcept {
        // Cut pot 250k with 4.7nF cap
        // Cut = 0: fc ~ 20 kHz (fully open)
        // Cut = 1: fc ~ 2.5 kHz (full cut)
        const double fc = 20000.0 - static_cast<double>(cut_) * 17500.0;
        const double omega = 2.0 * std::numbers::pi * fc / sampleRate_;
        cutCoeff_ = static_cast<float>(omega / (1.0 + omega));
    }

    /**
     * @brief 4x EL84 Power Pentode Class-A Anode Current transfer function.
     */
    [[nodiscard]] static inline float computeEL84Current(float vDrive, float vCathode, float vSupply) noexcept {
        constexpr float V_cutoff = 18.0f;
        constexpr float I_max = 0.350f; // 350 mA peak for 2x EL84 per side (4x total)

        // Grid-to-cathode voltage
        float vgk = vDrive - vCathode;

        // Grid conduction on positive grid drive
        if (vgk > 0.0f) {
            vgk = vgk / (1.0f + vgk * 0.18f);
        }

        const float vNorm = (vgk + V_cutoff) / V_cutoff;
        const float u = (vNorm > 0.0f) ? (vNorm + 0.05f * std::log1p(std::exp(-vNorm / 0.05f))) : (0.05f * std::exp(vNorm / 0.05f));
        // Smooth Class-A curve with earlier compression
        const float uPow = std::pow(u, 1.40f);
        const float satScale = vSupply / 320.0f;

        return 0.005f + I_max * satScale * (uPow / (1.0f + 0.45f * uPow));
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float cut_ = 0.0f;
    float cutCoeff_ = 0.8f;
    float cutState1_ = 0.0f;
    float cutState2_ = 0.0f;

    float alphaCathode_ = 0.95f;
    float vkCathode_ = 10.0f;
    // Authentic Vox AC30 LTP with 47k/47k plate loads (Av ≈ 12.5, Zero-NFB)
    PhaseInverterLTP phaseInverter_{12.5f, 0.04f, 38.0f};
    PowerSupplySag sag_{320.0f, 0.15f, 0.015f, 0.100f};
    OutputTransformer transformer_{4000.0f, 8.0f, 280.0f};
    NFBNetwork nfb_{0.0f, 0.0f}; // Zero-NFB
};

} // namespace dsp::circuits::poweramps
