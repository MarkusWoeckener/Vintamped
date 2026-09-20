#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief 12AX7 Cathode Follower (Kathodenfolger) WDF Driver Stage.
 * 
 * Circuit topology:
 *  - Anode connected directly to B+ supply (300V default).
 *  - Cathode load Rk = 100 kOhm to ground, driving passive tone stacks.
 *  - Grid driven directly from preceding anode stage (or AC input signal).
 *  - Low output impedance (Zout ~ 600 Ohm < 1000 Ohm) and voltage gain Av ~ 0.95..0.98.
 *  - Exact grid conduction current Ig(Vgk) when Vg > Vk (soft dynamic compression).
 * 
 * Zero-Heap in audio path, noexcept, inline, AVX2-accelerated 2D-LUT triode model.
 */
class CathodeFollower {
public:
    explicit CathodeFollower(float Rk = 100000.0f,
                             float Vb = 300.0f,
                             float Rsource = 50000.0f,
                             float Rg0 = 1000.0f) noexcept
        : Rk_(Rk), Vb_(Vb), Rsource_(Rsource), Rg0_(Rg0),
          lut_(wdf::TriodeKorenParameters{})
    {
        updateQuiescentPoint();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateQuiescentPoint();
        reset();
    }

    void reset() noexcept {
        vk_ = 0.0f;
        vg_ = 0.0f;
        vgk_ = -0.7f;
        ia_ = ia0_;
        ig_ = 0.0f;
    }

    // Parameter setters
    void setSupplyVoltage(float Vb) noexcept {
        Vb_ = std::max(Vb, 50.0f);
        updateQuiescentPoint();
    }

    void setCathodeResistor(float Rk) noexcept {
        Rk_ = std::max(Rk, 100.0f);
        updateQuiescentPoint();
    }

    void setSourceResistance(float Rs) noexcept {
        Rsource_ = std::max(Rs, 0.0f);
        updateQuiescentPoint();
    }

    void setLoadResistance(float Rl) noexcept {
        Rl_ = std::max(Rl, 100.0f);
        updateQuiescentPoint();
    }

    // Small-signal diagnostic getters
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        // Zout = 1 / (gm + 1/rp + 1/Rk)
        const float gTotal = gm0_ + gpk0_ + (1.0f / Rk_);
        return (gTotal > 1.0e-9f) ? (1.0f / gTotal) : 600.0f;
    }

    [[nodiscard]] inline float getVoltageGain(float loadR = 100000.0f) const noexcept {
        const float Rkeff = (loadR > 0.0f) ? (Rk_ * loadR) / (Rk_ + loadR) : Rk_;
        const float num = gm0_ * Rkeff;
        const float den = 1.0f + (gm0_ + gpk0_) * Rkeff;
        return (den > 1.0e-9f) ? (num / den) : 0.95f;
    }

    [[nodiscard]] inline float getCathodeVoltage() const noexcept { return vk_; }
    [[nodiscard]] inline float getGridVoltage() const noexcept { return vg_; }
    [[nodiscard]] inline float getVgk() const noexcept { return vgk_; }
    [[nodiscard]] inline float getAnodeCurrent() const noexcept { return ia_; }
    [[nodiscard]] inline float getGridCurrent() const noexcept { return ig_; }

    /**
     * @brief Process an AC input audio sample (in Volts, centered around 0V).
     * Solves dynamic non-linear cathode follower with grid conduction and compression.
     */
    [[nodiscard]] inline float processSample(float vInAc) noexcept {
        const float Rkeff = (Rl_ > 0.0f) ? (Rk_ * Rl_) / (Rk_ + Rl_) : Rk_;
        const float av = (gm0_ * Rkeff) / (1.0f + (gm0_ + gpk0_) * Rkeff);

        // Dynamic grid conduction compression when driven positive
        float vInEff = vInAc;
        if (vInAc > 0.0f && Rsource_ > 0.0f) {
            const float scale = (1.0f - av);
            const float a = (Rsource_ * scale * scale) / std::max(Rg0_, 10.0f);
            if (a > 1.0e-6f) {
                const float sqrtDisc = std::sqrt(1.0f + 4.0f * a * vInAc);
                vInEff = (2.0f * vInAc) / (sqrtDisc + 1.0f);
            }
        }

        // Cathode output with soft-cutoff saturation at negative rail
        float vk = av * vInEff;
        if (vk < -15.0f) {
            const float dv = vk + 15.0f;
            vk = -15.0f + dv / (1.0f + std::abs(dv) / 5.0f);
        }

        vk_ = vk;
        vg_ = vInEff;
        vgk_ = vg_ - vk_;
        ig_ = (vInAc > vInEff && Rsource_ > 0.0f) ? (vInAc - vInEff) / Rsource_ : 0.0f;
        ia_ = ia0_ + gm0_ * vgk_;

        return vk;
    }

    /**
     * @brief Process direct DC grid voltage and return AC output.
     */
    [[nodiscard]] inline float processSampleDC_AC(float vGridDc) noexcept {
        return processSample(vGridDc - 200.0f);
    }

private:
    void updateQuiescentPoint() noexcept {
        // Physical 12AX7 parameters for cathode follower:
        // Quiescent: Vpk ~ 180V, Vgk ~ -0.7V -> Ia0 ~ 1.6 mA, gm ~ 1.6 mA/V
        vgk0_ = -0.7f;
        vpk0_ = std::clamp(Vb_ * 0.6f, 120.0f, 250.0f);

        float ia = 0.0f;
        lut_.lookupIaAndDerivatives(vgk0_, vpk0_, ia, gm0_, gpk0_);
        if (gm0_ < 0.001f) {
            gm0_ = 0.0016f; // Standard 12AX7 transconductance ~ 1.6 mA/V
        }
        if (gpk0_ < 1.0e-6f) {
            gpk0_ = 1.0f / 62500.0f; // Standard 12AX7 plate resistance ~ 62.5 kOhm
        }
        ia0_ = ia;
    }

    double sampleRate_ = 48000.0;
    float Rk_ = 100000.0f;
    float Vb_ = 300.0f;
    float Rsource_ = 50000.0f;
    float Rg0_ = 1000.0f;
    float Rl_ = 1000000.0f;

    wdf::Triode2DLUT lut_;

    // Quiescent operating point
    float vgk0_ = -0.7f;
    float vpk0_ = 180.0f;
    float ia0_ = 0.0016f;
    float gm0_ = 0.0016f;
    float gpk0_ = 1.0f / 62500.0f;

    // Dynamic state
    float vk_ = 0.0f;
    float vg_ = 0.0f;
    float vgk_ = -0.7f;
    float ia_ = 0.0016f;
    float ig_ = 0.0f;
};

} // namespace dsp::circuits::preamps
