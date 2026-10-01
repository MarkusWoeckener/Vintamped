#pragma once

#include "PowerampBase.h"
#include "wdf/Triode12AX7.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Authentic Marshall JCM800 Model 2203 Long-Tailed Pair (LTP) Phase Inverter.
 * 
 * Verified Primary Schematic References:
 *  - Marshall Amplification Ltd., JCM800 Lead Series 50W & 100W Preamp Circuit Diagram,
 *    Drawing 1 (24-4-81 SG). Source: jcm800-1981.png / jcm800-1.png. Master Volume wiper (Node Y).
 *  - Marshall Amplification Ltd., 2203 STD Output Stage & PSU,
 *    Drawing 2 (19-5-88 / 24-4-81 CPV/SG). Source: jcm800-2.png. Input node Y into PI C9.
 * 
 * Physical Circuit Topology & Component Mapping:
 *  - V3 ECC83 / 12AX7 dual triode (V3A inverting Pin 1/2/3, V3B non-inverting Pin 6/7/8).
 *  - Plate Resistors: Ra1 = 82 kOhm (Pin 1), Ra2 = 100 kOhm (Pin 6).
 *    (82k vs 100k asymmetry compensates for cathode-drive loss in V3B, ensuring balanced push-pull drive).
 *  - Common Cathode Resistor: R16 = 470 Ohm (Pins 3 & 8 to tail tap node T).
 *  - Long Tail Resistor: R20 = 10 kOhm (Tail tap node T to NFB injection node F).
 *  - Full DC Return Path to GND:
 *    Node F connects to ground via R23 = 4.7 kOhm in parallel with NFB resistor R22 = 100 kOhm
 *    (from 4-Ohm OT secondary tap, ~0 Ohm DCR).
 *    RF_DC = 4.7k || 100k = 4489.016 Ohm.
 *    Rtail_total_DC = R16 + R20 + RF_DC = 470 + 10000 + 4489.016 = 14959.016 Ohm (~15 kOhm).
 *    Quiescent DC voltages at Vb = 400V:
 *    Vk0 ~ 44.66V, Vp10 ~ 269.35V, Vp20 ~ 260.77V, VF0 ~ 13.40V, VT0 ~ 43.26V.
 *  - Preamp Input AC Coupling: C9 = 22 nF (.022 uF) DC blocking cap from Master Volume wiper (node Y)
 *    to V3A grid (pin 2), referenced to tail tap node T via R17 = 1 MOhm (tau = 22 ms, fc = 7.234 Hz).
 *  - Inverting Grid AC Coupling: C15 = 0.1 uF connects V3B grid (pin 7) directly to NFB node F,
 *    referenced to tail tap node T via R19 = 1 MOhm (tau = 100 ms, fc = 1.5915 Hz).
 *  - Push-Pull EL34 Grid Coupling with Stored Charge & Plate Back-Reaction:
 *    C14 = C16 = 22 nF (.022 uF) into R24 = R25 = 220 kOhm EL34 grid leak resistors returned to Vbias = -38V.
 *    Recovery time constant: tau = Rg * Cc = 220 kOhm * 22 nF = 4.84 ms (tight high-gain punch vs JTM45's 22 ms).
 *  - High-Frequency Damping: C18 = 47 pF snubber across push-pull drive lines.
 *  - Dynamic 4x EL34 Grid Loading: 2 tubes in parallel per branch, each with individual 5.6k stopper
 *    (effective Rg,eff = 2.8 kOhm). Dynamic grid conduction solves physical bias shift and compresses PI plate swing.
 */
class PhaseInverterJCM800 {
public:
    PhaseInverterJCM800() noexcept {
        computeOperatingPoint(400.0f);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);

        // Input AC coupling C9 (22 nF) with R17 (1 MOhm)
        // tau = 1 MOhm * 22 nF = 0.022 s -> fc = 7.234 Hz
        constexpr double tauIn = 1.0e6 * 22.0e-9;
        alphaIn_ = static_cast<float>(tauIn / (tauIn + 1.0 / sampleRate_));

        // C15 (0.1 uF) AC coupling from NFB node F to V3B grid (pin 7), referenced via R19 (1 MOhm) to tail node T
        // tau = 1 MOhm * 0.1 uF = 0.1 s -> fc = 1.5915 Hz
        alphaC15_ = std::exp(-10.0f / static_cast<float>(sampleRate_));

        // Snubber C18 (47 pF) across plates
        Gsnub_ = static_cast<float>(C18_ * sampleRate_);

        // 4x EL34 Grid Coupling Companion Parameters (Backward Euler)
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
        vC15_ = vt0_ - vf0_;
        vInPrev_ = 0.0f;
        vInHp_ = 0.0f;
        vC18_ = vp10_ - vp20_;
        vCc1_ = vp10_ - Vbias_;
        vCc2_ = vp20_ - Vbias_;
        vG1_ = Vbias_;
        vG2_ = Vbias_;
        currentSupplyVoltage_ = vb_;
    }

    struct DrivePair {
        float drivePos; // Non-inverting drive signal (V3B plate) to EL34 grid 1 (Volts AC: vG1 - Vbias)
        float driveNeg; // Inverting drive signal (V3A plate) to EL34 grid 2 (Volts AC: vG2 - Vbias)
        float vG1;      // Instantaneous EL34 grid 1 voltage (Volts, includes bias and blocking shift)
        float vG2;      // Instantaneous EL34 grid 2 voltage (Volts, includes bias and blocking shift)
    };

    /**
     * @brief Compute quiescent operating point for JCM800 2203 LTP Phase Inverter.
     */
    void computeOperatingPoint(float Vb) noexcept {
        vb_ = Vb;
        float vk = 41.5f;
        float vp1 = Vb - 120.0f;
        float vp2 = Vb - 130.0f;

        constexpr float Rf_dc = (4700.0f * 100000.0f) / (4700.0f + 100000.0f); // 4489.016 Ohm
        constexpr float Rtail_total_dc = 470.0f + 10000.0f + Rf_dc;            // 14959.016 Ohm
        constexpr float Rk = 470.0f;
        constexpr float Ra1 = 82000.0f;
        constexpr float Ra2 = 100000.0f;

        for (int iter = 0; iter < 35; ++iter) {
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
        vC15_ = vt0_ - vf0_;
        vC18_ = vp10_ - vp20_;

        vCc1_ = vp10_ - Vbias_;
        vCc2_ = vp20_ - Vbias_;
        vG1_ = Vbias_;
        vG2_ = Vbias_;
    }

    /**
     * @brief Process single audio sample through JCM800 2203 LTP Phase Inverter.
     * @param vIn Input AC signal from master volume wiper (Volts).
     * @param vNfb Instantaneous Negative Feedback voltage at tail bottom node F (Volts).
     * @param vSupply Instantaneous PI B+ rail voltage (Volts).
     * @return Balanced anti-phase drive pair for 4x EL34 push-pull grids.
     */
    [[nodiscard]] inline DrivePair processSample(float vIn, float vNfb, float vSupply = 400.0f) noexcept {
        constexpr float Rtail_ac = 10470.0f; // 470R + 10k
        constexpr float Rk = 470.0f;
        constexpr float Ra1 = 82000.0f;
        constexpr float Ra2 = 100000.0f;
        constexpr float Rg0_tube = 1000.0f; // PI internal triode grid conduction parameter

        float vk = vk_;
        float vp1 = vp1_;
        float vp2 = vp2_;

        // Dynamic B+ sag tracking
        currentSupplyVoltage_ = vSupply;
        const float deltaVb = vSupply - vb_;
        const float Vb_actual = vSupply;
        const float vp1_target = vp10_ + deltaVb;
        const float vp2_target = vp20_ + deltaVb;

        // Input C9 DC blocking highpass: tau = 22ms (fc = 7.23 Hz)
        vInHp_ = alphaIn_ * (vInHp_ + vIn - vInPrev_);
        vInPrev_ = vIn;
        const float vInSig = bypassHighpassForTest_ ? vIn : vInHp_;

        // Node F and Grid potentials:
        // In JCM800 2203, NFB is injected at node F (bottom of 10k tail resistor).
        const float vf = vf0_ + vNfb;
        const float vg1 = vt0_ + vInSig;
        // Inverting grid (pin 7) is AC-coupled to Node F via C15 (0.1 uF).
        // Referenced to tail tap node T via R19 (1 MOhm).
        const float vg2 = disconnectCg2ForTest_ ? vt0_ : (vf + vC15_);

        for (int iter = 0; iter < 4; ++iter) {
            const float vgk1 = vg1 - vk;
            const float vgk2 = vg2 - vk;
            const float vpk1 = vp1 - vk;
            const float vpk2 = vp2 - vk;

            float ia1 = 0.0f, gm1 = 0.0f, gp1 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk1, vpk1, ia1, gm1, gp1);
            const float ig1 = wdf::Triode2DLUT::computeGridCurrent(vgk1, Rg0_tube);
            const float gg1_pi = wdf::Triode2DLUT::computeGridConductance(vgk1, Rg0_tube);

            float ia2 = 0.0f, gm2 = 0.0f, gp2 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2, vpk2, ia2, gm2, gp2);
            const float ig2 = wdf::Triode2DLUT::computeGridCurrent(vgk2, Rg0_tube);
            const float gg2_pi = wdf::Triode2DLUT::computeGridConductance(vgk2, Rg0_tube);

            const float ik1 = ia1 + ig1;
            const float ik2 = ia2 + ig2;

            // EL34 Grid 2 Coupling from Plate 1 (V3A, inverting):
            const float Vtarget1 = (Gc_ * (vp1 - vCc1_) + Gg_ * Vbias_) / G0_;
            float vg_el34_2 = Vtarget1;
            float gg_el34_2 = 0.0f;
            if (Vtarget1 > 0.0f) {
                const float a = 1.0f / Rg0_;
                const float b = G0_;
                const float c = -G0_ * Vtarget1;
                vg_el34_2 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
                gg_el34_2 = 2.0f * vg_el34_2 / Rg0_;
            }
            float ic1 = Gc_ * (vp1 - vg_el34_2 - vCc1_);
            float Gload1 = Gc_ * (Gg_ + gg_el34_2) / (Gc_ + Gg_ + gg_el34_2);

            // EL34 Grid 1 Coupling from Plate 2 (V3B, non-inverting):
            const float Vtarget2 = (Gc_ * (vp2 - vCc2_) + Gg_ * Vbias_) / G0_;
            float vg_el34_1 = Vtarget2;
            float gg_el34_1 = 0.0f;
            if (Vtarget2 > 0.0f) {
                const float a = 1.0f / Rg0_;
                const float b = G0_;
                const float c = -G0_ * Vtarget2;
                vg_el34_1 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
                gg_el34_1 = 2.0f * vg_el34_1 / Rg0_;
            }
            float ic2 = Gc_ * (vp2 - vg_el34_1 - vCc2_);
            float Gload2 = Gc_ * (Gg_ + gg_el34_1) / (Gc_ + Gg_ + gg_el34_1);

            if (disableLoadBackReactionForTest_) {
                ic1 = Gc_ * Gg_ * (vp1 - vCc1_ - Vbias_) / G0_;
                Gload1 = Gc_ * Gg_ / G0_;
                ic2 = Gc_ * Gg_ * (vp2 - vCc2_ - Vbias_) / G0_;
                Gload2 = Gc_ * Gg_ / G0_;
            }

            // Snubber C18 (47 pF) companion current across plates (Pin 1 to Pin 6)
            const float isnub = Gsnub_ * ((vp1 - vp2) - vC18_);

            const float F1 = (vk - vf) - Rtail_ac * (ik1 + ik2);
            const float F2 = vp1 - (Vb_actual - Ra1 * (ia1 + ic1 + isnub));
            const float F3 = vp2 - (Vb_actual - Ra2 * (ia2 + ic2 - isnub));

            const float J11 = 1.0f + Rtail_ac * (gm1 + gp1 + gg1_pi + gm2 + gp2 + gg2_pi);
            const float J12 = -Rtail_ac * gp1;
            const float J13 = -Rtail_ac * gp2;

            const float J21 = -Ra1 * (gm1 + gp1);
            const float J22 = 1.0f + Ra1 * (gp1 + Gload1 + Gsnub_);

            const float J31 = -Ra2 * (gm2 + gp2);
            const float J33 = 1.0f + Ra2 * (gp2 + Gload2 + Gsnub_);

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

        // Snubber state update
        vC18_ = vp1 - vp2;

        // Final EL34 grid voltages
        const float Vtarget1 = (Gc_ * (vp1 - vCc1_) + Gg_ * Vbias_) / G0_;
        float vg_el34_2 = Vtarget1;
        if (Vtarget1 > 0.0f) {
            const float a = 1.0f / Rg0_;
            const float b = G0_;
            const float c = -G0_ * Vtarget1;
            vg_el34_2 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
        }

        const float Vtarget2 = (Gc_ * (vp2 - vCc2_) + Gg_ * Vbias_) / G0_;
        float vg_el34_1 = Vtarget2;
        if (Vtarget2 > 0.0f) {
            const float a = 1.0f / Rg0_;
            const float b = G0_;
            const float c = -G0_ * Vtarget2;
            vg_el34_1 = (-b + std::sqrt(b * b - 4.0f * a * c)) * invTwoOverRg0_;
        }

        if (bypassHighpassForTest_) {
            vg_el34_2 = (vp1 - vp1_target) + Vbias_;
            vg_el34_1 = (vp2 - vp2_target) + Vbias_;
        }

        vG1_ = vg_el34_1;
        vG2_ = vg_el34_2;

        if (!freezeCapacitorChargeForTest_) {
            vCc1_ = vp1 - vg_el34_2;
            vCc2_ = vp2 - vg_el34_1;
        }

        // Dynamic C15 state update (pin 7 AC-coupling capacitor tracking DC vt - vf)
        const float itot = (vk - vf) / Rtail_ac;
        const float vt = vk - Rk * itot;
        vC15_ = alphaC15_ * vC15_ + (1.0f - alphaC15_) * (vt - vf);

        const float drivePos = vg_el34_1 - Vbias_;
        const float driveNeg = vg_el34_2 - Vbias_;

        return { drivePos, driveNeg, vg_el34_1, vg_el34_2 };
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
    float vb_ = 400.0f;
    float vk0_ = 44.66f;
    float vt0_ = 43.26f;
    float vf0_ = 13.40f;
    float vgk0_ = -1.40f;
    float vp10_ = 269.35f;
    float vp20_ = 260.77f;
    float ia10_ = 0.00159f;
    float ia20_ = 0.00139f;

    float vk_ = 44.66f;
    float vp1_ = 269.35f;
    float vp2_ = 260.77f;
    float vC15_ = 29.86f;
    float alphaC15_ = 0.99979f;
    float vInPrev_ = 0.0f;
    float vInHp_ = 0.0f;
    float alphaIn_ = 0.99905f;

    // C18 (47 pF) snubber across push-pull plates
    static constexpr float C18_ = 47.0e-12f;
    float Gsnub_ = 2.256e-6f;
    float vC18_ = 8.58f; // vp10 - vp20

    // 4x EL34 Grid Coupling Constants & States
    // Authentic Marshall 2203: C14 = C16 = 22 nF, Rg = 220 kOhm
    static constexpr float Cc_ = 22.0e-9f;    // 22 nF (0.022 uF)
    static constexpr float Rg_ = 220000.0f;  // 220 kOhm
    // 2x EL34 in parallel per branch: 2.8k effective stopper + 500R grid diode
    static constexpr float Rg0_ = 3300.0f;   // 3.3 kOhm forward grid conduction impedance
    static constexpr float Vbias_ = -38.0f;  // Fixed bias voltage (-38V)

    float Gc_ = 1.056e-3f;
    float Gg_ = 4.54545e-6f;
    float G0_ = 1.06055e-3f;
    float invTwoOverRg0_ = 1650.0f;

    float vCc1_ = 307.35f; // vp10 - Vbias (Plate 1 to EL34 Grid 2)
    float vCc2_ = 298.77f; // vp20 - Vbias (Plate 2 to EL34 Grid 1)
    float vG1_ = -38.0f;
    float vG2_ = -38.0f;

    bool bypassHighpassForTest_ = false;
    bool freezeCapacitorChargeForTest_ = false;
    bool disableLoadBackReactionForTest_ = false;
    bool disconnectCg2ForTest_ = false;
    float currentSupplyVoltage_ = 400.0f;
};

} // namespace dsp::circuits::poweramps
