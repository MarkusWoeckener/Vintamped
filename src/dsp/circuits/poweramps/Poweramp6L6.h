#pragma once

#include "PowerampBase.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Fender 5F6-A Bassman Push-Pull Power Amp (2x 6L6GC / 5881).
 * 
 * Physical circuit topology:
 *  - Long-Tailed Pair (LTP) 12AX7 Phase Inverter:
 *      Ra1 = 82k, Ra2 = 100k plate load asymmetry, Rk = 470 Ohm, Rtail = 10k.
 *  - 2x 6L6GC Beam Power Tetrodes in Class AB Push-Pull:
 *      Child-Langmuir 3/2-law space charge (E*sqrt(E)) with knee voltage Vknee ~ 50V
 *      and screen grid saturation (no empirical polynomial powers).
 *  - GZ34 Tube Rectifier Dynamic Sag (~8% sag, 8ms attack, 80ms release).
 *  - Output Transformer: 4.0k primary to 2 Ohm secondary with magnetic core saturation.
 *  - Negative Feedback: 27k resistor fed from 2 Ohm secondary tap into Presence-Tail network (5k || 0.1uF).
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 *  - Presence [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept, C++20.
 */
class Poweramp6L6 {
public:
    Poweramp6L6() noexcept {
        sag_.setNominalVoltage(460.0f);
        sag_.setMaxSagRatio(0.08f); // 8% GZ34 tube rectifier sag
        sag_.setTimeConstants(0.008f, 0.080f); // 8ms attack, 80ms release

        transformer_.setPrimaryImpedance(4000.0f);
        transformer_.setSecondaryImpedance(2.0f);
        transformer_.setSaturationVoltage(450.0f);
        transformer_.setNominalSupplyVoltage(460.0f);

        updatePresenceFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        sag_.prepare(sampleRate_);
        transformer_.prepare(sampleRate_);
        updatePresenceFilter();
        reset();
    }

    void reset() noexcept {
        phaseInverter_.reset();
        sag_.reset();
        transformer_.reset();
        pres_s1_ = 0.0f;
        prevSecOut_ = 0.0f;
        dampedNfb_ = 0.0f;
        prevDampedNfb_ = 0.0f;
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    inline void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        updatePresenceFilter();
    }

    inline void setSagAmount(float amount) noexcept {
        sag_.setSagAmount(amount);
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

        // 2. Compute 27k NFB into Presence-Tail network (5k || 0.1uF)
        const float vNfb = computeNFB(prevSecOut_, backEMF);

        // 3. LTP Phase Inverter (Ra1=82k, Ra2=100k asymmetry)
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb);

        // 4. Instantaneous B+ voltage from GZ34 Sag model
        const float vSupply = sag_.getSupplyVoltage();

        // 5. 2x 6L6GC Push-Pull Anode Currents (Beam Tetrode Knee & Space-Charge)
        const float ip1 = compute6L6Current(drive.drivePos, vSupply);
        const float ip2 = compute6L6Current(drive.driveNeg, vSupply);

        // Current demand for GZ34 sag detector (quiescent ~48 mA at -48V bias)
        constexpr float kQuiescentTotal = 0.048f;
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.150f);
        sag_.update(currentDemand);

        // 6. Output Transformer (4.0k:2 Ohm with core saturation)
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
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

private:
    /**
     * @brief Physical 6L6GC Beam Power Tetrode Anode Current equation.
     * Replaces empirical power-law with Child-Langmuir 3/2-law space charge (E*sqrt(E))
     * and knee voltage (Vknee ~ 50V) screen grid saturation.
     */
    [[nodiscard]] static inline float compute6L6Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -48.0f; // 5F6-A fixed bias voltage
        constexpr float mu_g2 = 8.0f;    // 6L6GC screen grid amplification factor
        constexpr float V_knee = 50.0f;  // 50V knee voltage
        constexpr float R_L_prime = 1000.0f; // 4k primary / 4 for push-pull class AB

        // Control grid voltage
        float vgk = vDrive + V_bias;
        // Grid conduction limiting at positive Vgk
        if (vgk > 0.0f) {
            vgk = vgk / (1.0f + vgk * 0.125f);
        }

        // Effective space charge acceleration potential (Vg1 + Vg2/mu_g2)
        const float vEff = vgk + (vSupply / mu_g2);

        // Boltzmann thermal emission tail near cutoff for smooth C1 transition
        constexpr float Vt = 1.5f;
        float E = 0.0f;
        if (vEff > 3.0f * Vt) {
            E = vEff;
        } else if (vEff < -3.0f * Vt) {
            E = Vt * std::exp(vEff / Vt);
        } else {
            E = Vt * std::log1p(std::exp(vEff / Vt));
        }

        // Child-Langmuir 3/2-power space charge current: I = G * E * sqrt(E)
        constexpr float G = 0.00075f; // Perveance scale yielding ~33mA quiescent at Vbias=-48V, Vb=460V
        const float iSpace = G * E * std::sqrt(E);

        // Dynamic plate voltage drop and Beam Tetrode Knee Saturation
        // Under high current, Va drops towards Vknee (~50V), where electrons divert to screen grid
        const float vPlate = std::max(vSupply - iSpace * R_L_prime, 1.0f);
        const float kneeFactor = vPlate / std::sqrt(vPlate * vPlate + V_knee * V_knee);

        // Total physical anode current with soft high-drive saturation
        return 0.0015f + iSpace * kneeFactor / (1.0f + 0.12f * (iSpace / 0.220f));
    }

    /**
     * @brief Physical 27k NFB into Presence-Tail network (4.7k presence || 0.1uF shunt to ground).
     */
    [[nodiscard]] inline float computeNFB(float vSec, [[maybe_unused]] float backEMF) noexcept {
        // 1. Presence-Tail filter:
        // Feedback voltage across 4.7k Presence pot network fed through 27k resistor
        const float vPres = pres_b0_ * vSec + pres_s1_;
        pres_s1_ = pres_b1_ * vSec - pres_a1_ * vPres;

        // Loop stability damping for supersonic frequencies at Nyquist:
        dampedNfb_ += dampCoeff_ * (vPres - dampedNfb_);
        const float vNfbFinal = 0.5f * (dampedNfb_ + prevDampedNfb_);
        prevDampedNfb_ = dampedNfb_;

        return vNfbFinal;
    }

    void updatePresenceFilter() noexcept {
        // 27k feedback resistor feeding into 5k Presence pot network to ground
        // Authentic 5F6-A NFB factor: beta0 = 5k / (27k + 5k) = 5.0 / 32.0 = 0.15625
        constexpr double beta0 = 5000.0 / (27000.0 + 5000.0);
        constexpr double Rtail = 5000.0;
        constexpr double Cpres = 0.1e-6; // 0.1 uF

        // Pole time constant: tau_p = presence * Rtail * Cpres
        // When Presence = 0: tau_p = 0 -> flat feedback
        // When Presence = 1: tau_p = 5000 * 0.1e-6 = 0.5 ms (fp ~ 318 Hz)
        const double p = static_cast<double>(presence_);
        const double tau_p = p * Rtail * Cpres;
        // Zero time constant sets maximum HF attenuation in feedback path (Presence shelving depth)
        const double tau_z = tau_p * 0.05;

        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau_p;
        const double invA0 = 1.0 / a0;

        pres_b0_ = static_cast<float>((beta0 * (1.0 + K * tau_z)) * invA0);
        pres_b1_ = static_cast<float>((beta0 * (1.0 - K * tau_z)) * invA0);
        pres_a1_ = static_cast<float>((1.0 - K * tau_p) * invA0);

        // Supersonic damping (~16 kHz)
        constexpr double fDamp = 16000.0;
        const double wDamp = 2.0 * std::numbers::pi * fDamp / sampleRate_;
        dampCoeff_ = static_cast<float>(wDamp / (1.0 + wDamp));
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float prevSecOut_ = 0.0f;

    // Presence filter state
    float pres_b0_ = 0.35714f;
    float pres_b1_ = 0.0f;
    float pres_a1_ = 0.0f;
    float pres_s1_ = 0.0f;
    float dampCoeff_ = 0.75f;
    float dampedNfb_ = 0.0f;
    float prevDampedNfb_ = 0.0f;

    PhaseInverterLTP phaseInverter_{25.0f, 0.07f, 38.0f}; // LTP: 82k vs 100k (~7% asym)
    PowerSupplySag sag_{460.0f, 0.08f, 0.008f, 0.080f};
    OutputTransformer transformer_{4000.0f, 2.0f, 450.0f}; // 4.0k:2 Ohm OT
};

} // namespace dsp::circuits::poweramps

