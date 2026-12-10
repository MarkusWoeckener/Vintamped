#pragma once

#include "PowerampBase.h"
#include "wdf/Triode12AX7.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Authentic Marshall JTM45 / Model 1962 Long-Tailed Pair (LTP) Phase Inverter.
 * 
 * Verified Primary Schematic Reference:
 *  - Marshall Amplification Ltd., JTM45 / Model 1962 "Tremolo 50W"
 *    Document Title: "BASIC SCHEMATIC FOR MARSHALL TREM AMPS TYPES 1961, 1962, 1987/T"
 *    PI Tube: V4 (12AX7 / ECC83; V2 is tremolo circuit).
 *    Scan Source: https://www.drtube.com/schematics/marshall/jtm45tr.gif
 *    SHA-256: c27eff2376373c6d3dfb98de0ce6b3212f4b5c5f67928b73e19c8a5bdf9d322f
 *  - Fender Musical Instruments, Tweed Bassman 5F6-A (1958/1960, Sheet 1).
 *    Scan Source: https://www.drtube.com/schematics/fender/bassman-5f6-a-schematic.gif
 *    SHA-256: 5ad1f6e4df855d96db011d65efaf2669b4ca5a80379ada4ba5f53476fd92b34c
 *  - Architecture & Real-Time Boundaries: docs/adr/0007-brit-kt66-phase-inverter-and-output-coupling.md.
 * 
 * Physical Circuit Topology & Component Mapping:
 *  - Tube: 12AX7 / ECC83 dual triode (V4A inverting/input, V4B non-inverting/feedback).
 *  - Anode Resistors: Ra1 = 82 kOhm (Pin 1), Ra2 = 100 kOhm (Pin 6).
 *    (82k vs 100k plate asymmetry compensates for cathode-drive loss in V4B, ensuring balanced push-pull drive).
 *  - Common Cathode Resistor: Rk = 470 Ohm (Pins 3 & 8 to tail tap node T).
 *  - Long Tail Resistor: Rtail = 10 kOhm (Tail tap node T to NFB injection node F).
 *  - Full DC Return Path to GND:
 *    Node F connects to Presence pot (5 kOhm) in parallel with NFB resistor (27 kOhm into 16 Ohm tap, ~0 Ohm DCR).
 *    RF_DC = 5k || 27k = 4218.75 Ohm.
 *    Rtail_total_DC = Rk + Rtail + RF_DC = 470 + 10000 + 4218.75 = 14688.75 Ohm.
 *    Quiescent DC voltages at Vb = 390V:
 *    Vk0 ~ 42.76V (Marshall chart: 40V), Vp10 ~ 262.6V, Vp20 ~ 254.2V (Marshall chart: 250V / 250V),
 *    VF0 ~ 12.28V, VT0 ~ 41.39V.
 *  - Inverting Grid AC Coupling: Cg2 = 0.1 uF connects V4B grid (pin 7) directly to NFB node F.
 *    With Rg2 = 1 MOhm returned to node T, tau = 100 ms (fc = 1.5915 Hz). Dynamic anti-phase NFB.
 *  - Dynamic KT66 Grid Coupling with Stored Charge & Plate Back-Reaction:
 *    Cc1 = Cc2 = 0.1 uF into Rg1 = Rg2 = 220 kOhm KT66 grid leak resistors returned to Vbias = -38V.
 *    Forward grid current conduction (Rg0 = 1000 Ohm) solved via closed-form analytical quadratic equation.
 *    Stores dynamic capacitor charges vCc1, vCc2 producing authentic negative bias shift (blocking distortion)
 *    and physical exponential recovery (tau = Rg * Cc = 22 ms).
 *    Grid current loading dynamically feeds back into PI plate KCL, compressing plate voltage swing.
 */
class PhaseInverterBritKT66 {
public:
    PhaseInverterBritKT66() noexcept {
        computeOperatingPoint(390.0f);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);

        // Cg2 (0.1 uF) AC coupling from NFB node F to V4B grid (pin 7), referenced via Rg2 (1 MOhm) to tail node T
        // tau = 1 MOhm * 0.1 uF = 0.1 s -> fc = 1.5915 Hz
        alphaCg2_ = std::exp(-10.0f / static_cast<float>(sampleRate_));

        // KT66 Grid Coupling Companion Parameters (Backward Euler)
        Gc_ = static_cast<float>(Cc_ * sampleRate_);
        Gg_ = 1.0f / Rg_;
        G0_ = Gc_ + Gg_;
        invTwoOverRg0_ = 0.5f * Rg0_;

        reset();
    }

    void reset() noexcept {
        vk_ = vk0_;
        vp1_ = vp10_;
        vp2_ = vp20_;
        vCg2_ = vt0_ - vf0_;
        vCc1_ = vp10_ - Vbias_;
        vCc2_ = vp20_ - Vbias_;
        vG1_ = Vbias_;
        vG2_ = Vbias_;
        currentSupplyVoltage_ = vb_;
    }

    struct DrivePair {
        float drivePos; // Non-inverting drive signal (V4B plate) to KT66 grid 1 (Volts AC: vG1 - Vbias)
        float driveNeg; // Inverting drive signal (V4A plate) to KT66 grid 2 (Volts AC: vG2 - Vbias)
        float vG1;      // Instantaneous KT66 grid 1 voltage (Volts, includes bias and blocking shift)
        float vG2;      // Instantaneous KT66 grid 2 voltage (Volts, includes bias and blocking shift)
    };

    /**
     * @brief Compute quiescent operating point for JTM45 LTP Phase Inverter.
     */
    void computeOperatingPoint(float Vb) noexcept {
        vb_ = Vb;
        float vk = 40.0f;
        float vp1 = Vb - 130.0f;
        float vp2 = Vb - 135.0f;

        constexpr float Rf_dc = (5000.0f * 27000.0f) / (5000.0f + 27000.0f); // 4218.75 Ohm
        constexpr float Rtail_total_dc = 470.0f + 10000.0f + Rf_dc;          // 14688.75 Ohm
        constexpr float Rk = 470.0f;
        constexpr float Ra1 = 82000.0f;
        constexpr float Ra2 = 100000.0f;

        for (int iter = 0; iter < 30; ++iter) {
            const float itot = vk / Rtail_total_dc;
            const float vgk = -Rk * itot;

            float ia1 = 0.0f, gm1 = 0.0f, gp1 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk, vp1 - vk, ia1, gm1, gp1);

            float ia2 = 0.0f, gm2 = 0.0f, gp2 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk, vp2 - vk, ia2, gm2, gp2);

            const float F1 = vk - Rtail_total_dc * (ia1 + ia2);
            const float F2 = vp1 - (Vb - Ra1 * ia1);
            const float F3 = vp2 - (Vb - Ra2 * ia2);

            constexpr float d_vgk_dvk = -Rk / Rtail_total_dc;
            const float dia1_dvk = gm1 * d_vgk_dvk - gp1;
            const float dia2_dvk = gm2 * d_vgk_dvk - gp2;

            const float J11 = 1.0f - Rtail_total_dc * (dia1_dvk + dia2_dvk);
            const float J12 = -Rtail_total_dc * gp1;
            const float J13 = -Rtail_total_dc * gp2;

            const float J21 = Ra1 * dia1_dvk;
            const float J22 = 1.0f + Ra1 * gp1;

            const float J31 = Ra2 * dia2_dvk;
            const float J33 = 1.0f + Ra2 * gp2;

            const float invJ22 = 1.0f / J22;
            const float invJ33 = 1.0f / J33;

            const float denom = J11 - (J12 * J21) * invJ22 - (J13 * J31) * invJ33;
            const float invDenom = (std::abs(denom) > 1.0e-9f) ? (1.0f / denom) : 1.0f;

            const float rhs = -F1 + (J12 * invJ22) * F2 + (J13 * invJ33) * F3;
            const float dvk = rhs * invDenom;
            const float dvp1 = (-F2 - J21 * dvk) * invJ22;
            const float dvp2 = (-F3 - J31 * dvk) * invJ33;

            vk += std::clamp(dvk, -10.0f, 10.0f);
            vp1 += std::clamp(dvp1, -25.0f, 25.0f);
            vp2 += std::clamp(dvp2, -25.0f, 25.0f);

            if (std::abs(dvk) < 1.0e-5f && std::abs(dvp1) < 1.0e-5f && std::abs(dvp2) < 1.0e-5f) {
                break;
            }
        }

        vk0_ = vk;
        vp10_ = vp1;
        vp20_ = vp2;
        const float itot = vk / Rtail_total_dc;
        vf0_ = Rf_dc * itot;
        vt0_ = vf0_ + 10000.0f * itot;
        vgk0_ = -Rk * itot;

        float dummy_gm = 0.0f, dummy_gp = 0.0f;
        lut_.lookupIaAndDerivatives(vgk0_, vp10_ - vk0_, ia10_, dummy_gm, dummy_gp);
        lut_.lookupIaAndDerivatives(vgk0_, vp20_ - vk0_, ia20_, dummy_gm, dummy_gp);

        vk_ = vk0_;
        vp1_ = vp10_;
        vp2_ = vp20_;
        vCg2_ = vt0_ - vf0_;

        vCc1_ = vp10_ - Vbias_;
        vCc2_ = vp20_ - Vbias_;
        vG1_ = Vbias_;
        vG2_ = Vbias_;
    }

    /**
     * @brief Process single audio sample through JTM45 LTP Phase Inverter.
     * @param vIn Input AC signal from preamp / master volume (Volts).
     * @param vNfb Instantaneous Negative Feedback voltage at tail bottom node (Volts).
     * @param vSupply Instantaneous B+ rail voltage (Volts).
     * @return Balanced anti-phase drive pair for KT66 push-pull grids.
     */
    [[nodiscard]] inline DrivePair processSample(float vIn, float vNfb, float vSupply = 390.0f) noexcept {
        constexpr float Rtail_ac = 10470.0f; // 470R + 10k
        constexpr float Rk = 470.0f;
        constexpr float Ra1 = 82000.0f;
        constexpr float Ra2 = 100000.0f;
        constexpr float Rg0 = 1000.0f;

        float vk = vk_;
        float vp1 = vp1_;
        float vp2 = vp2_;

        // Dynamic B+ sag tracking
        currentSupplyVoltage_ = vSupply;
        const float deltaVb = vSupply - vb_;
        const float Vb_actual = vSupply;
        const float vp1_target = vp10_ + deltaVb;
        const float vp2_target = vp20_ + deltaVb;

        // Node F and Grid potentials:
        const float vf = vf0_ + vNfb;
        const float vg1 = vt0_ + vIn;
        const float vg2 = disconnectCg2ForTest_ ? vt0_ : (vf + vCg2_);

        for (int iter = 0; iter < 4; ++iter) {
            const float vgk1 = vg1 - vk;
            const float vgk2 = vg2 - vk;
            const float vpk1 = vp1 - vk;
            const float vpk2 = vp2 - vk;

            float ia1 = 0.0f, gm1 = 0.0f, gp1 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk1, vpk1, ia1, gm1, gp1);
            const float ig1 = wdf::Triode2DLUT::computeGridCurrent(vgk1, Rg0);
            const float gg1_pi = wdf::Triode2DLUT::computeGridConductance(vgk1, Rg0);

            float ia2 = 0.0f, gm2 = 0.0f, gp2 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2, vpk2, ia2, gm2, gp2);
            const float ig2 = wdf::Triode2DLUT::computeGridCurrent(vgk2, Rg0);
            const float gg2_pi = wdf::Triode2DLUT::computeGridConductance(vgk2, Rg0);

            const float ik1 = ia1 + ig1;
            const float ik2 = ia2 + ig2;

            // KT66 Grid 2 Coupling from Plate 1 (V4A, inverting):
            const float Vtarget1 = (Gc_ * (vp1 - vCc1_) + Gg_ * Vbias_) / G0_;
            float vg_kt66_2 = Vtarget1;
            float gg_kt66_2 = 0.0f;
            if (Vtarget1 > 0.0f) {
                const float a = 1.0f / Rg0_;
                const float b = G0_;
                const float c = -G0_ * Vtarget1;
                vg_kt66_2 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
                gg_kt66_2 = 2.0f * vg_kt66_2 / Rg0_;
            }
            float ic1 = Gc_ * (vp1 - vg_kt66_2 - vCc1_);
            float Gload1 = Gc_ * (Gg_ + gg_kt66_2) / (Gc_ + Gg_ + gg_kt66_2);

            // KT66 Grid 1 Coupling from Plate 2 (V4B, non-inverting):
            const float Vtarget2 = (Gc_ * (vp2 - vCc2_) + Gg_ * Vbias_) / G0_;
            float vg_kt66_1 = Vtarget2;
            float gg_kt66_1 = 0.0f;
            if (Vtarget2 > 0.0f) {
                const float a = 1.0f / Rg0_;
                const float b = G0_;
                const float c = -G0_ * Vtarget2;
                vg_kt66_1 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
                gg_kt66_1 = 2.0f * vg_kt66_1 / Rg0_;
            }
            float ic2 = Gc_ * (vp2 - vg_kt66_1 - vCc2_);
            float Gload2 = Gc_ * (Gg_ + gg_kt66_1) / (Gc_ + Gg_ + gg_kt66_1);

            if (disableLoadBackReactionForTest_) {
                ic1 = Gc_ * Gg_ * (vp1 - vCc1_ - Vbias_) / G0_;
                Gload1 = Gc_ * Gg_ / G0_;
                ic2 = Gc_ * Gg_ * (vp2 - vCc2_ - Vbias_) / G0_;
                Gload2 = Gc_ * Gg_ / G0_;
            }

            const float F1 = (vk - vf) - Rtail_ac * (ik1 + ik2);
            const float F2 = vp1 - (Vb_actual - Ra1 * (ia1 + ic1));
            const float F3 = vp2 - (Vb_actual - Ra2 * (ia2 + ic2));

            const float J11 = 1.0f + Rtail_ac * (gm1 + gp1 + gg1_pi + gm2 + gp2 + gg2_pi);
            const float J12 = -Rtail_ac * gp1;
            const float J13 = -Rtail_ac * gp2;

            const float J21 = -Ra1 * (gm1 + gp1);
            const float J22 = 1.0f + Ra1 * (gp1 + Gload1);

            const float J31 = -Ra2 * (gm2 + gp2);
            const float J33 = 1.0f + Ra2 * (gp2 + Gload2);

            const float invJ22 = 1.0f / J22;
            const float invJ33 = 1.0f / J33;

            const float denom = J11 - (J12 * J21) * invJ22 - (J13 * J31) * invJ33;
            const float invDenom = (std::abs(denom) > 1.0e-9f) ? (1.0f / denom) : 1.0f;

            const float rhs = -F1 + (J12 * invJ22) * F2 + (J13 * invJ33) * F3;
            const float dvk = rhs * invDenom;
            const float dvp1 = (-F2 - J21 * dvk) * invJ22;
            const float dvp2 = (-F3 - J31 * dvk) * invJ33;

            vk += std::clamp(dvk, -15.0f, 15.0f);
            vp1 += std::clamp(dvp1, -30.0f, 30.0f);
            vp2 += std::clamp(dvp2, -30.0f, 30.0f);

            if (std::abs(dvk) < 1.0e-4f && std::abs(dvp1) < 1.0e-4f && std::abs(dvp2) < 1.0e-4f) {
                break;
            }
        }

        vk_ = vk;
        vp1_ = vp1;
        vp2_ = vp2;

        // Final KT66 grid voltages
        const float Vtarget1 = (Gc_ * (vp1 - vCc1_) + Gg_ * Vbias_) / G0_;
        float vg_kt66_2 = Vtarget1;
        if (Vtarget1 > 0.0f) {
            const float a = 1.0f / Rg0;
            const float b = G0_;
            const float c = -G0_ * Vtarget1;
            vg_kt66_2 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
        }

        const float Vtarget2 = (Gc_ * (vp2 - vCc2_) + Gg_ * Vbias_) / G0_;
        float vg_kt66_1 = Vtarget2;
        if (Vtarget2 > 0.0f) {
            const float a = 1.0f / Rg0;
            const float b = G0_;
            const float c = -G0_ * Vtarget2;
            vg_kt66_1 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
        }

        if (bypassHighpassForTest_) {
            vg_kt66_2 = (vp1 - vp1_target) + Vbias_;
            vg_kt66_1 = (vp2 - vp2_target) + Vbias_;
        }

        vG1_ = vg_kt66_1;
        vG2_ = vg_kt66_2;

        if (!freezeCapacitorChargeForTest_) {
            vCc1_ = vp1 - vg_kt66_2;
            vCc2_ = vp2 - vg_kt66_1;
        }

        // Dynamic Cg2 state update (tau = 1M * 0.1uF = 0.1s)
        const float itot = (vk - vf) / Rtail_ac;
        const float vt = vk - Rk * itot;
        vCg2_ = alphaCg2_ * vCg2_ + (1.0f - alphaCg2_) * (vt - vf);

        const float drivePos = vg_kt66_1 - Vbias_;
        const float driveNeg = vg_kt66_2 - Vbias_;

        return { drivePos, driveNeg, vg_kt66_1, vg_kt66_2 };
    }

    // Diagnostics / Accessors
    [[nodiscard]] inline float getVkDC() const noexcept { return vk0_; }
    [[nodiscard]] inline float getVtDC() const noexcept { return vt0_; }
    [[nodiscard]] inline float getVfDC() const noexcept { return vf0_; }
    [[nodiscard]] inline float getVp1DC() const noexcept { return vp10_; }
    [[nodiscard]] inline float getVp2DC() const noexcept { return vp20_; }
    [[nodiscard]] inline float getIa1DC() const noexcept { return ia10_; }
    [[nodiscard]] inline float getIa2DC() const noexcept { return ia20_; }
    [[nodiscard]] inline float getVk() const noexcept { return vk_; }
    [[nodiscard]] inline float getVp1() const noexcept { return vp1_; }
    [[nodiscard]] inline float getVp2() const noexcept { return vp2_; }
    [[nodiscard]] inline float getGridPosVoltage() const noexcept { return vG1_; }
    [[nodiscard]] inline float getGridNegVoltage() const noexcept { return vG2_; }
    [[nodiscard]] inline float getCapacitorPosVoltage() const noexcept { return vCc2_; }
    [[nodiscard]] inline float getCapacitorNegVoltage() const noexcept { return vCc1_; }
    [[nodiscard]] inline float getEffectiveBiasPos() const noexcept { return vp20_ - vCc2_; }
    [[nodiscard]] inline float getEffectiveBiasNeg() const noexcept { return vp10_ - vCc1_; }

    [[nodiscard]] inline float getHpCutoff() const noexcept {
        if (sampleRate_ <= 0.0 || bypassHighpassForTest_) return 0.0f;
        return static_cast<float>(1.0 / (2.0 * std::numbers::pi * Rg_ * Cc_));
    }

    [[nodiscard]] inline float getCurrentSupplyVoltage() const noexcept { return currentSupplyVoltage_; }

    void setBypassHighpassForTest(bool bypass) noexcept { bypassHighpassForTest_ = bypass; }
    void setFreezeCapacitorChargeForTest(bool freeze) noexcept { freezeCapacitorChargeForTest_ = freeze; }
    void setDisableLoadBackReactionForTest(bool disable) noexcept { disableLoadBackReactionForTest_ = disable; }
    void setDisconnectCg2ForTest(bool disconnect) noexcept { disconnectCg2ForTest_ = disconnect; }

private:
    wdf::Triode2DLUT lut_{wdf::TriodeKorenParameters{}};

    double sampleRate_ = 48000.0;
    float vb_ = 390.0f;
    float vk0_ = 42.76f;
    float vt0_ = 41.39f;
    float vf0_ = 12.28f;
    float vgk0_ = -1.37f;
    float vp10_ = 262.62f;
    float vp20_ = 254.23f;
    float ia10_ = 0.00155f;
    float ia20_ = 0.00136f;

    float vk_ = 42.76f;
    float vp1_ = 262.62f;
    float vp2_ = 254.23f;
    float vCg2_ = 29.11f;
    float alphaCg2_ = 0.99979f;

    // KT66 Grid Coupling Constants & States
    static constexpr float Cc_ = 100.0e-9f;  // 0.1 uF
    static constexpr float Rg_ = 220000.0f;  // 220 kOhm
    static constexpr float Rg0_ = 1000.0f;   // 1 kOhm forward grid resistance
    static constexpr float Vbias_ = -38.0f;  // Fixed bias voltage

    float Gc_ = 4.8f;
    float Gg_ = 4.54545e-6f;
    float G0_ = 4.8000045e-6f;
    float invTwoOverRg0_ = 500.0f;

    float vCc1_ = 300.62f; // vp10 - Vbias (Plate 1 to KT66 Grid 2)
    float vCc2_ = 292.23f; // vp20 - Vbias (Plate 2 to KT66 Grid 1)
    float vG1_ = -38.0f;
    float vG2_ = -38.0f;

    bool bypassHighpassForTest_ = false;
    bool freezeCapacitorChargeForTest_ = false;
    bool disableLoadBackReactionForTest_ = false;
    bool disconnectCg2ForTest_ = false;
    float currentSupplyVoltage_ = 390.0f;
};

} // namespace dsp::circuits::poweramps

