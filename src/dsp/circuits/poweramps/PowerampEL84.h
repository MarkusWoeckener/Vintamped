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
 *  - Differential Plate-to-Plate Cut Filter: 250k reverse-audio pot in series
 *    with 4.7nF capacitor across the anti-phase outputs before EL84 grids.
 *  - 4x EL84 Power Pentodes in Cathode-Biased Class A/AB Push-Pull configuration.
 *  - Common Cathode Bias Network: Rk = 50 Ohm || Ck = 250 uF (dynamic cathode bias shift & compression).
 *  - GZ34 Tube Rectifier Sag (nominal 320V B+).
 *  - Zero-NFB: Complete absence of negative feedback yields unmatched open acoustic dynamics,
 *              maximum harmonic richness and un-damped speaker interaction.
 *  - Woden / Albion style Output Transformer (4.0k:8/16 Ohm) with core flux saturation.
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
        transformer_.setNominalSupplyVoltage(320.0f);
        nfb_.setFeedbackFactor(0.0f); // Zero-NFB
        updateCutFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        sag_.prepare(sampleRate_);
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);

        // Cathode RC filter: tau_k = Rk * Ck = 50 Ohm * 250 uF = 12.5 ms (fc ~ 12.7 Hz)
        constexpr double tauK = 50.0 * 250.0e-6; // 0.0125 s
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
        vkCathode_ = 10.0f; // Quiescent ~10.0V cathode bias (hot Class A)
        cutState_ = 0.0f;
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    /**
     * @brief Set Cut control [0.0 .. 1.0].
     * 0.0 = Open / Bright Chime, 1.0 = Max high-frequency damping.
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
     * @param backEMF Instantaneous Back-EMF from speaker voice coil.
     * @return Output secondary voltage across speaker (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn, [[maybe_unused]] float backEMF = 0.0f) noexcept {
        // 1. Master volume scaling
        const float vInputMaster = vIn * master_;

        // 2. Zero-NFB: Open loop (no global negative feedback fed back to LTP)
        constexpr float vNfb = 0.0f;

        // 3. LTP Phase Inverter (computes balanced anti-phase drive)
        const auto driveRaw = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Physical Differential Plate-to-Plate Cut Filter
        // In the AC30, the cut pot (250k reverse-audio) is in series with a 4.7nF capacitor
        // connected directly between the anti-phase output lines of the LTP.
        // It forms a differential shunt that damps high frequencies between the lines,
        // leaving the common-mode component unaffected.
        const float vCm = 0.5f * (driveRaw.drivePos + driveRaw.driveNeg);
        const float vDiff = driveRaw.drivePos - driveRaw.driveNeg;

        // Bilinear discrete filter on differential voltage
        const float vDiffFiltered = cutB0_ * vDiff + cutState_;
        cutState_ = cutB1_ * vDiff - cutA1_ * vDiffFiltered;

        // Reconstruct anti-phase drive signals for EL84 grids
        const float drivePos = vCm + 0.5f * vDiffFiltered;
        const float driveNeg = vCm - 0.5f * vDiffFiltered;

        // 5. Instantaneous B+ voltage from Sag model
        const float vSupply = sag_.getSupplyVoltage();

        // 6. 4x EL84 Class-A Push-Pull Anode Currents with dynamic cathode bias
        const float ip1 = computeEL84Current(drivePos, vkCathode_, vSupply);
        const float ip2 = computeEL84Current(driveNeg, vkCathode_, vSupply);

        // 7. Dynamic Cathode Bias Shift:
        // Total cathode current across 50 Ohm resistor || 50 uF capacitor
        // Includes screen grid current contribution (~15% of plate current)
        const float ikTotal = 1.15f * (ip1 + ip2);
        const float vkTarget = std::max(6.0f, ikTotal * 50.0f);
        vkCathode_ = alphaCathode_ * vkCathode_ + (1.0f - alphaCathode_) * vkTarget;

        // Total normalized current demand for power supply sag detector
        constexpr float kQuiescentTotal = 0.190f; // 190 mA quiescent (hot Class A)
        const float currentDemand = std::max(0.0f, (ikTotal - kQuiescentTotal) / 0.120f);
        sag_.update(currentDemand);

        // 8. Woden / Albion Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 9. Zero-NFB dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High output impedance (Rout ~ 10 Ohm, DF ~ 0.8) yields authentic +5.0 to +7.0 dB bass resonance bloom
        return vThev + kLoadImpedance * backEMF;
    }

    static constexpr float kLoadImpedance = 0.70f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterLTP& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }

private:
    void updateCutFilter() noexcept {
        // Physical differential shunt filter:
        // Rcut = 250k reverse-audio pot.
        // Ccut = 4.7nF.
        // Rloop = effective differential source resistance of LTP plates (2 * (Ra || rp) ~ 78.8k for 100k plate loads).
        const double taper = static_cast<double>(1.0f - cut_);
        const double Rcut = 250000.0 * (taper * taper) + 500.0;
        constexpr double Rloop = 78800.0;
        constexpr double Ccut = 4.7e-9;

        const double tauZ = Rcut * Ccut;
        const double tauP = (Rloop + Rcut) * Ccut;

        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tauP;
        const double invA0 = 1.0 / a0;

        cutB0_ = static_cast<float>((1.0 + K * tauZ) * invA0);
        cutB1_ = static_cast<float>((1.0 - K * tauZ) * invA0);
        cutA1_ = static_cast<float>((1.0 - K * tauP) * invA0);
    }

    /**
     * @brief 4x EL84 Power Pentode Class-A Anode Current transfer function.
     * High transconductance (gm ~ 11.3 mA/V per tube -> 22.6 mA/V per pair)
     * with physical Child-Langmuir 3/2-power law and smooth cutoff/conduction transitions.
     */
    [[nodiscard]] static inline float computeEL84Current(float vDrive, float vCathode, float vSupply) noexcept {
        constexpr float V_cutoff = 16.5f; // Grid cutoff voltage at nominal screen/plate
        constexpr float I_max = 0.360f;    // 360 mA peak per push-pull branch (2x EL84)

        // Grid-to-cathode voltage
        float vgk = vDrive - vCathode;

        // Positive grid conduction loading
        if (vgk > 0.0f) {
            vgk = vgk / (1.0f + vgk * 0.15f);
        }

        const float vAbove = vgk + V_cutoff;
        if (vAbove <= 0.0f) {
            return 0.002f; // Residual cutoff leakage current
        }

        // Child-Langmuir 3/2 power law with smooth cutoff transition
        const float vEff = 0.5f * (vAbove + std::sqrt(vAbove * vAbove + 0.16f));
        const float u = vEff / V_cutoff;
        const float u32 = u * std::sqrt(u);
        const float satScale = vSupply / 320.0f;

        // Anode current with screen/knee saturation
        const float current = I_max * satScale * (u32 / (1.0f + 0.40f * u32));
        return 0.004f + current;
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float cut_ = 0.0f;

    // Differential Cut filter coefficients & Direct Form state
    float cutB0_ = 1.0f;
    float cutB1_ = 0.0f;
    float cutA1_ = 0.0f;
    float cutState_ = 0.0f;

    float alphaCathode_ = 0.95f;
    float vkCathode_ = 10.0f;

    // Authentic Vox AC30 LTP OS/065 with symmetric 100k/100k plate loads (gain ~ 25.0)
    PhaseInverterLTP phaseInverter_{25.0f, 0.0f, 38.0f};
    PowerSupplySag sag_{320.0f, 0.15f, 0.015f, 0.100f};
    OutputTransformer transformer_{4000.0f, 8.0f, 280.0f};
    NFBNetwork nfb_{0.0f, 0.0f}; // Zero-NFB
};

} // namespace dsp::circuits::poweramps
