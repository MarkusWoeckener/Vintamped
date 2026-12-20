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
 *    Isolated AC coupling cutoff: fc = 1 / (2 * pi * Rg * Cc) = 32.8833 Hz (tau = 4.84 ms).
 *  - High-Frequency Damping Snubber: C18 = 47 pF connected strictly across post-coupling-cap
 *    bias/grid-leak nodes u2 and u1 (behind C14/C16 and before the 5.6k stoppers, per schematic Drawing 2).
 *    Displacement current acts back onto PI plates consistently through C14 and C16.
 *  - Separated Stopper Resistors and Tube Grid Nodes:
 *    Nodes u1, u2 connect to actual EL34 tube grid pins vg1, vg2 via effective stopper resistance
 *    Rstop = 5.6 kOhm || 5.6 kOhm = 2.8 kOhm (two tubes in parallel per branch).
 *    Series branch Ohm's law and tube grid conduction KCL:
 *    u - vg = Rstop * Ig_total(vg), with Ig_total(vg) = 2 * Ig_single(vg) = max(vg, 0)^2 / 500 Ohm.
 *    Exact closed form: vg = (-1 + sqrt(1 + 22.4 * u)) / 11.2 for u > 0, and vg = u for u <= 0.
 *    Ohm's law and KCL are satisfied identically with zero negative grid artifacts during positive conduction.
 */
class PhaseInverterBritLead {
public:
    PhaseInverterBritLead() noexcept {
        computeOperatingPoint(400.0f);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);

        // Input AC coupling C9 (22 nF) with R17 (1 MOhm)
        constexpr double tauIn = 1.0e6 * 22.0e-9;
        alphaIn_ = static_cast<float>(tauIn / (tauIn + 1.0 / sampleRate_));

        // C15 (0.1 uF) AC coupling from NFB node F to V3B grid (pin 7), referenced via R19 (1 MOhm) to tail node T
        alphaC15_ = std::exp(-10.0f / static_cast<float>(sampleRate_));

        // Companion conductances (Backward Euler)
        Gc_ = static_cast<float>(cc_ * sampleRate_);
        Gg_ = 1.0f / Rg_;
        Gsnub_ = static_cast<float>(C18_ * sampleRate_);

        reset();
    }

    void reset() noexcept {
        vk_ = vk0_;
        vp1_ = vp10_;
        vp2_ = vp20_;
        u2_ = vbias_;
        u1_ = vbias_;
        vG2_ = vbias_;
        vG1_ = vbias_;
        vC15_ = vt0_ - vf0_;
        vInPrev_ = 0.0f;
        vInHp_ = 0.0f;
        vC18_ = 0.0f; // u20 - u10
        vCc1_ = vp10_ - vbias_;
        vCc2_ = vp20_ - vbias_;
        currentSupplyVoltage_ = vb_;
    }

    struct DrivePair {
        float drivePos; // Non-inverting drive signal (V3B plate) to EL34 grid 1 (Volts AC: vG1 - Vbias)
        float driveNeg; // Inverting drive signal (V3A plate) to EL34 grid 2 (Volts AC: vG2 - Vbias)
        float vG1;      // Instantaneous EL34 grid 1 voltage at tube pin (Volts, includes bias and blocking shift)
        float vG2;      // Instantaneous EL34 grid 2 voltage at tube pin (Volts, includes bias and blocking shift)
        float u1;       // Instantaneous voltage at node u1 (post-C16, bias/snubber/stopper node)
        float u2;       // Instantaneous voltage at node u2 (post-C14, bias/snubber/stopper node)
    };

    /**
     * @brief Compute quiescent operating point for JCM800 2203 LTP Phase Inverter.
     */
    void computeOperatingPoint(float Vb) noexcept {
        vb_ = Vb;
        float vk = 41.5f;
        float vp1 = Vb - 120.0f;
        float vp2 = Vb - 130.0f;

        const float Rf_dc = rfDc_;                                // 2203: 4.7k || 100k = 4489.016 Ohm
        const float Rtail_total_dc = 470.0f + 10000.0f + Rf_dc;   // 2203: 14959.016 Ohm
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

            const float d_vgk_dvk = -Rk / Rtail_total_dc;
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
        u2_ = vbias_;
        u1_ = vbias_;
        vG2_ = vbias_;
        vG1_ = vbias_;
        vC15_ = vt0_ - vf0_;
        vC18_ = 0.0f;

        vCc1_ = vp10_ - vbias_;
        vCc2_ = vp20_ - vbias_;
    }

    /**
     * @brief Exact physical solution of separated stopper resistor and tube grid node:
     *        u - vg = Rstop * Ig_total(vg), with Ig_total(vg) = max(vg, 0)^2 / Rdiode.
     */
    static inline void solveVg(float u, float& vg, float& ig, float& gstop) noexcept {
        if (u <= 0.0f) {
            vg = u;
            ig = 0.0f;
            gstop = 0.0f;
            return;
        }
        solveVg(u, vg, ig, gstop, 1.0f / Rdiode_, 1.0f / Rstop_);
    }

    /**
     * @brief Same closed form for a configurable number of EL34 per push-pull side.
     *        Rstop = 5.6k / n and Rdiode = 1000 / n, so Rstop / Rdiode = 5.6 for every n.
     */
    static inline void solveVg(float u, float& vg, float& ig, float& gstop,
                               float invRdiode, float invRstop) noexcept {
        if (u <= 0.0f) {
            vg = u;
            ig = 0.0f;
            gstop = 0.0f;
            return;
        }
        if (invRstop <= 0.0f) { // no grid stopper drawn: the grid is the coupling node itself
            vg = u;
            ig = (u * u) * invRdiode;
            gstop = 2.0f * u * invRdiode;
            return;
        }
        constexpr float a = Rstop_ / Rdiode_; // 2800 / 500 = 5600 / 1000 = 5.6
        const float disc = 1.0f + 4.0f * a * u;
        const float sqrtDisc = std::sqrt(disc);
        vg = (-1.0f + sqrtDisc) * (1.0f / (2.0f * a));
        ig = (vg * vg) * invRdiode;
        gstop = (1.0f - 1.0f / sqrtDisc) * invRstop;
    }

    /**
     * @brief Configure the EL34 grid side for the 2203 (2 tubes per side, default)
     *        or the 2204 (1 tube per side). Both share the 1981 Lead Series output
     *        drawing ("2x or 4x EL34"): C14/C16 = 22n, R24/R25 = 220k grid leaks and
     *        one 5.6k stopper per tube. Only the stopper/grid-diode parallel count
     *        and the bias voltage differ. Call before prepare().
     */
    void configureOutputTubes(int tubesPerSide, float biasVoltage) noexcept {
        const float n = static_cast<float>(std::clamp(tubesPerSide, 1, 2));
        invRstop_ = 1.0f / (5600.0f / n);
        invRdiode_ = 1.0f / (1000.0f / n);
        vbias_ = biasVoltage;
        reset();
    }
    [[nodiscard]] inline float getBiasVoltage() const noexcept { return vbias_; }

    /**
     * @brief Brit EL34 variants (Unicord 70-6-11 / 70-19-11): same long-tailed pair, but
     *        the 47 pF sits across the two plates (before the .022 coupling capacitors),
     *        node F returns to ground through the 5k presence pot || 47k feedback resistor,
     *        and the 50 W drawing has no grid stoppers. Call before prepare().
     * @param stopperOhm grid stopper per output tube (0 = none drawn)
     * @param couplingFarad coupling capacitors to the output grids (.022 uF on the Brit EL34,
     *        .1 uF on the Brit KT66 '65 head, drtube jtm45tr.gif)
     */
    void configureBritEL34(int tubesPerSide, float biasVoltage, float nodeFDcOhm, float stopperOhm,
                           float couplingFarad = 22.0e-9f) noexcept {
        const float n = static_cast<float>(std::clamp(tubesPerSide, 1, 2));
        cc_ = couplingFarad;
        Gc_ = static_cast<float>(cc_ * sampleRate_);
        invRstop_ = stopperOhm > 0.0f ? 1.0f / (stopperOhm / n) : 0.0f;
        invRdiode_ = 1.0f / (1000.0f / n);
        vbias_ = biasVoltage;
        rfDc_ = nodeFDcOhm;
        mutateC18ConnectionForTest_ = true; // 47 pF across the plates, as drawn
        reset();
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

        float currVk = vk_;
        float currVp1 = vp1_;
        float currVp2 = vp2_;
        float currU2 = u2_;
        float currU1 = u1_;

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

        // Node F and Grid potentials
        const float vf = vf0_ + vNfb;
        const float vg1_pi = vt0_ + vInSig;
        const float vg2_pi = disconnectCg2ForTest_ ? vt0_ : (vf + vC15_);

        const float effGsnub = mutateC18ConnectionForTest_ ? 0.0f : Gsnub_;

        const float G0_u = Gc_ + Gg_ + effGsnub;

        const float rhs2 = Gc_ * (-vCc1_) + Gg_ * vbias_ + (mutateC18ConnectionForTest_ ? 0.0f : (Gsnub_ * vC18_));
        const float rhs1 = Gc_ * (-vCc2_) + Gg_ * vbias_ - (mutateC18ConnectionForTest_ ? 0.0f : (Gsnub_ * vC18_));

        // Coupled Newton iterations with residual check (bounded to 4 iterations for real-time safety)
        for (int iter = 0; iter < 4; ++iter) {
            // 1. Solve tube grid conduction at current u2, u1
            float vg2_t, ig2, gstop2;
            float vg1_t, ig1, gstop1;
            solveVg(currU2, vg2_t, ig2, gstop2, invRdiode_, invRstop_);
            solveVg(currU1, vg1_t, ig1, gstop1, invRdiode_, invRstop_);

            // 2. KCL residuals at u2, u1 (grid leak nodes)
            const float Ku2 = Gc_ * currVp1 - (G0_u * currU2 - effGsnub * currU1 + ig2 - rhs2);
            const float Ku1 = Gc_ * currVp2 - (G0_u * currU1 - effGsnub * currU2 + ig1 - rhs1);

            // Sub-Jacobian M for (u2, u1)
            const float M11 = G0_u + gstop2;
            const float M22 = G0_u + gstop1;
            const float detM = M11 * M22 - effGsnub * effGsnub;
            const float invDetM = 1.0f / detM;

            // Step in (u2, u1) holding Vp constant:
            const float du2_0 = (Ku2 * M22 + Ku1 * effGsnub) * invDetM;
            const float du1_0 = (Ku1 * M11 + Ku2 * effGsnub) * invDetM;

            float Gload11 = Gc_ * (1.0f - Gc_ * M22 * invDetM);
            float Gload22 = Gc_ * (1.0f - Gc_ * M11 * invDetM);
            float Gcross = -Gc_ * Gc_ * effGsnub * invDetM;

            // Plate currents
            float ic1 = Gc_ * (currVp1 - currU2 - vCc1_);
            float ic2 = Gc_ * (currVp2 - currU1 - vCc2_);

            if (disableLoadBackReactionForTest_) {
                const float G0 = cc_ * 48000.0f + 1.0f / Rg_;
                ic1 = Gc_ * Gg_ * (currVp1 - vCc1_ - vbias_) / G0;
                Gload11 = Gc_ * Gg_ / G0;
                ic2 = Gc_ * Gg_ * (currVp2 - vCc2_ - vbias_) / G0;
                Gload22 = Gc_ * Gg_ / G0;
                Gcross = 0.0f;
            }

            // Snubber C18 across plates (only in mutated counter-test mode)
            const float isnubPlate = mutateC18ConnectionForTest_ ? (Gsnub_ * ((currVp1 - currVp2) - vC18_)) : 0.0f;
            const float GsnubPlate = mutateC18ConnectionForTest_ ? Gsnub_ : 0.0f;

            // 12AX7 Koren evaluations
            const float vgk1 = vg1_pi - currVk;
            const float vgk2 = vg2_pi - currVk;
            const float vpk1 = currVp1 - currVk;
            const float vpk2 = currVp2 - currVk;

            float ia1 = 0.0f, gm1 = 0.0f, gp1 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk1, vpk1, ia1, gm1, gp1);
            const float ig1_pi = wdf::Triode2DLUT::computeGridCurrent(vgk1, Rg0_tube);
            const float gg1_pi = wdf::Triode2DLUT::computeGridConductance(vgk1, Rg0_tube);

            float ia2 = 0.0f, gm2 = 0.0f, gp2 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2, vpk2, ia2, gm2, gp2);
            const float ig2_pi = wdf::Triode2DLUT::computeGridCurrent(vgk2, Rg0_tube);
            const float gg2_pi = wdf::Triode2DLUT::computeGridConductance(vgk2, Rg0_tube);

            const float ik1 = ia1 + ig1_pi;
            const float ik2 = ia2 + ig2_pi;

            const float F1 = (currVk - vf) - Rtail_ac * (ik1 + ik2);
            const float F2 = currVp1 - (Vb_actual - Ra1 * (ia1 + ic1 + isnubPlate));
            const float F3 = currVp2 - (Vb_actual - Ra2 * (ia2 + ic2 - isnubPlate));

            // Check if current state already satisfies residuals
            const float resP1 = std::abs(F2) / Ra1;
            const float resP2 = std::abs(F3) / Ra2;
            const float resU2 = std::abs(Ku2);
            const float resU1 = std::abs(Ku1);

            if (iter >= 2 && resP1 < 0.2e-6f && resP2 < 0.2e-6f && resU2 < 0.2e-6f && resU1 < 0.2e-6f) {
                break;
            }

            const float rhs_F2 = -(F2 - (disableLoadBackReactionForTest_ ? 0.0f : (Ra1 * Gc_ * du2_0)));
            const float rhs_F3 = -(F3 - (disableLoadBackReactionForTest_ ? 0.0f : (Ra2 * Gc_ * du1_0)));

            const float J11 = 1.0f + Rtail_ac * (gm1 + gp1 + gg1_pi + gm2 + gp2 + gg2_pi);
            const float J12 = -Rtail_ac * gp1;
            const float J13 = -Rtail_ac * gp2;

            const float J21 = -Ra1 * (gm1 + gp1);
            const float J22 = 1.0f + Ra1 * (gp1 + Gload11 + GsnubPlate);
            const float J23 = Ra1 * (Gcross - GsnubPlate);

            const float J31 = -Ra2 * (gm2 + gp2);
            const float J32 = Ra2 * (Gcross - GsnubPlate);
            const float J33 = 1.0f + Ra2 * (gp2 + Gload22 + GsnubPlate);

            // Invert 3x3 Jacobian via analytic cofactor expansion
            const float c11 = J22 * J33 - J23 * J32;
            const float c12 = -(J21 * J33 - J23 * J31);
            const float c13 = J21 * J32 - J22 * J31;

            const float detJ = J11 * c11 + J12 * c12 + J13 * c13;
            const float invDetJ = (std::abs(detJ) > 1.0e-9f) ? (1.0f / detJ) : 1.0f;

            const float r1 = -F1;
            const float r2 = rhs_F2;
            const float r3 = rhs_F3;

            const float c21 = -(J12 * J33 - J13 * J32);
            const float c31 = J12 * J23 - J13 * J22;
            const float dvk = (r1 * c11 + r2 * c21 + r3 * c31) * invDetJ;

            const float c22 = J11 * J33 - J13 * J31;
            const float c32 = -(J11 * J23 - J13 * J21);
            const float dvp1 = (r1 * c12 + r2 * c22 + r3 * c32) * invDetJ;

            const float c23 = -(J11 * J32 - J12 * J31);
            const float c33 = J11 * J22 - J12 * J21;
            const float dvp2 = (r1 * c13 + r2 * c23 + r3 * c33) * invDetJ;

            const float clampedDvk = std::clamp(dvk, -15.0f, 15.0f);
            const float clampedDvp1 = std::clamp(dvp1, -30.0f, 30.0f);
            const float clampedDvp2 = std::clamp(dvp2, -30.0f, 30.0f);

            currVk += clampedDvk;
            currVp1 += clampedDvp1;
            currVp2 += clampedDvp2;

            // Coupled update of u2, u1: dU = dU0 + dU_dV * dV
            const float du2 = du2_0 + (Gc_ * M22 * clampedDvp1 + Gc_ * effGsnub * clampedDvp2) * invDetM;
            const float du1 = du1_0 + (Gc_ * effGsnub * clampedDvp1 + Gc_ * M11 * clampedDvp2) * invDetM;

            currU2 += du2;
            currU1 += du1;

            if (std::abs(dvk) < 1.0e-5f && std::abs(dvp1) < 1.0e-5f && std::abs(dvp2) < 1.0e-5f &&
                std::abs(du2) < 1.0e-5f && std::abs(du1) < 1.0e-5f) {
                break;
            }
        }

        vk_ = currVk;
        vp1_ = currVp1;
        vp2_ = currVp2;
        u2_ = currU2;
        u1_ = currU1;

        // Solve final tube grid voltages vg1, vg2 at the tube pins
        float dummy_ig, dummy_gstop;
        solveVg(u2_, vG2_, dummy_ig, dummy_gstop, invRdiode_, invRstop_);
        solveVg(u1_, vG1_, dummy_ig, dummy_gstop, invRdiode_, invRstop_);

        if (bypassHighpassForTest_) {
            vG2_ = (vp1_ - vp1_target) + vbias_;
            vG1_ = (vp2_ - vp2_target) + vbias_;
            u2_ = vG2_;
            u1_ = vG1_;
        }

        // Capacitor companion state updates
        if (!freezeCapacitorChargeForTest_) {
            vCc1_ = vp1_ - u2_;
            vCc2_ = vp2_ - u1_;
        }

        if (mutateC18ConnectionForTest_) {
            vC18_ = vp1_ - vp2_;
        } else {
            vC18_ = u2_ - u1_;
        }

        // Dynamic C15 state update (pin 7 AC-coupling capacitor tracking DC vt - vf)
        const float itot = (vk_ - vf) / Rtail_ac;
        const float vt = vk_ - Rk * itot;
        vC15_ = alphaC15_ * vC15_ + (1.0f - alphaC15_) * (vt - vf);

        const float drivePos = vG1_ - vbias_;
        const float driveNeg = vG2_ - vbias_;

        return { drivePos, driveNeg, vG1_, vG2_, u1_, u2_ };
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
    [[nodiscard]] inline float getNodeU1() const noexcept { return u1_; }
    [[nodiscard]] inline float getNodeU2() const noexcept { return u2_; }
    [[nodiscard]] inline float getGridPosVoltage() const noexcept { return vG1_; }
    [[nodiscard]] inline float getGridNegVoltage() const noexcept { return vG2_; }
    [[nodiscard]] inline float getCapacitorPosVoltage() const noexcept { return vCc2_; }
    [[nodiscard]] inline float getCapacitorNegVoltage() const noexcept { return vCc1_; }
    [[nodiscard]] inline float getCapacitorSnubberVoltage() const noexcept { return vC18_; }
    [[nodiscard]] inline float getEffectiveBiasPos() const noexcept { return vp20_ - vCc2_; }
    [[nodiscard]] inline float getEffectiveBiasNeg() const noexcept { return vp10_ - vCc1_; }

    [[nodiscard]] inline float getHpCutoff() const noexcept {
        if (sampleRate_ <= 0.0 || bypassHighpassForTest_) return 0.0f;
        return static_cast<float>(1.0 / (2.0 * std::numbers::pi * Rg_ * cc_));
    }

    [[nodiscard]] inline float getCurrentSupplyVoltage() const noexcept { return currentSupplyVoltage_; }
    [[nodiscard]] inline float getVC15() const noexcept { return vC15_; }

    /**
     * @brief Compute instantaneous return current from Phase Inverter into Node F (Amperes).
     * @param vNfb Instantaneous AC voltage at Node F (Volts).
     * @return Instantaneous AC current injected from PI into Node F (Amperes).
     */
    [[nodiscard]] inline float getReturnCurrentToNodeF(float vNfb) const noexcept {
        constexpr float Rtail_ac = 10470.0f; // 470R + 10k
        constexpr float Rk = 470.0f;
        constexpr float R19 = 1000000.0f;    // 1 MOhm C15 reference to node T

        const float vf = vf0_ + vNfb;
        // Tail current:
        const float itail = ((vk_ - vk0_) - vNfb) / Rtail_ac;

        // C15 / R19 current from node T:
        const float itot = (vk_ - vf) / Rtail_ac;
        const float vt = vk_ - Rk * itot;
        const float ic15 = (vt - (vf + vC15_)) / R19;

        return itail + ic15;
    }

    void setBypassHighpassForTest(bool bypass) noexcept { bypassHighpassForTest_ = bypass; }
    void setFreezeCapacitorChargeForTest(bool freeze) noexcept { freezeCapacitorChargeForTest_ = freeze; }
    void setDisableLoadBackReactionForTest(bool disable) noexcept { disableLoadBackReactionForTest_ = disable; }
    void setDisconnectCg2ForTest(bool disconnect) noexcept { disconnectCg2ForTest_ = disconnect; }
    void setMutateC18ConnectionForTest(bool mutate) noexcept { mutateC18ConnectionForTest_ = mutate; }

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
    float u2_ = -38.0f;
    float u1_ = -38.0f;
    float vG1_ = -38.0f;
    float vG2_ = -38.0f;

    float vC15_ = 29.86f;
    float alphaC15_ = 0.99979f;
    float vInPrev_ = 0.0f;
    float vInHp_ = 0.0f;
    float alphaIn_ = 0.99905f;

    // C18 (47 pF) snubber across post-coupling bias nodes u2 and u1
    static constexpr float C18_ = 47.0e-12f;
    float Gsnub_ = 2.256e-6f;
    float vC18_ = 0.0f; // u2 - u1

    // 4x EL34 Grid Coupling Constants & States
    // Authentic Marshall 2203: C14 = C16 = 22 nF, Rg = 220 kOhm
    float cc_ = 22.0e-9f;                     // 22 nF (0.022 uF); 0.1 uF on the Brit KT66 '65 head
    static constexpr float Rg_ = 220000.0f;   // 220 kOhm
    static constexpr float Rstop_ = 2800.0f;  // 2.8 kOhm effective stopper (5.6k || 5.6k)
    static constexpr float Rdiode_ = 500.0f;  // 500 Ohm total grid diode parameter (1000 || 1000)
    static constexpr float Vbias_ = -38.0f;   // 2203 fixed bias voltage (-38V)
    float vbias_ = Vbias_;                    // Active bias (2203 default, 2204 via configureOutputTubes)
    float rfDc_ = (4700.0f * 100000.0f) / (4700.0f + 100000.0f); // node F DC return (2203: R23 || R22)
    float invRstop_ = 1.0f / Rstop_;
    float invRdiode_ = 1.0f / Rdiode_;

    float Gc_ = 1.056e-3f;
    float Gg_ = 4.54545e-6f;

    float vCc1_ = 307.35f; // vp10 - Vbias (Plate 1 to Node u2)
    float vCc2_ = 298.77f; // vp20 - Vbias (Plate 2 to Node u1)

    bool bypassHighpassForTest_ = false;
    bool freezeCapacitorChargeForTest_ = false;
    bool disableLoadBackReactionForTest_ = false;
    bool disconnectCg2ForTest_ = false;
    bool mutateC18ConnectionForTest_ = false;
    float currentSupplyVoltage_ = 400.0f;
};

} // namespace dsp::circuits::poweramps
