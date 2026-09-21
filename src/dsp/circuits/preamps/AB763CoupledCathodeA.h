#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Fender Deluxe Reverb AB763 Coupled V1b/V2b Cathode Stage (Node A):
 * 
 * Circuit Elements & Topology (Schematic Reference: Fender Deluxe Reverb AB763):
 *  - Shared Coupled Cathode (Node A): Rk = 820 Ohm || Ck = 25 uF shared by V1b & V2b.
 *      Solved via implicit trapezoidal companion model:
 *      (1/820 + 2*Ck/dt) * Vk[n] = Ik_tot[n] + I_hist_k[n].
 *  - Plate Supply: Node D (Vb = 270.0 V).
 *  - Plate Load Resistors: Ra1 = 100 kOhm (V1b), Ra2 = 100 kOhm (V2b).
 *  - V1b (Normal Channel Recovery Triode):
 *      In single-channel Vibrato operation, Normal channel grid is grounded (Vg1 = 0.0 V).
 *      V1b draws quiescent DC idle current through Node A, shifting the shared cathode potential
 *      from ~0.91 V (single tube) to ~1.36 V (coupled pair), establishing authentic clean headroom.
 *      Output is AC-coupled via Cout1 = 47 nF into Normal mix resistor RL1 = 220 kOhm.
 *  - V2b (Vibrato Channel Recovery Triode):
 *      Grid driven by Volume Potentiometer output (Vg2 = vVol).
 *      Output is AC-coupled via Cout2 = 20 nF into Vibrato mix/reverb load RL2 = 1 MOhm.
 * 
 * Solver:
 *  Simultaneous 3x3 Newton-Raphson system for potentials (Vp1, Vk, Vp2).
 *  Exploits tridiagonal/arrow sparsity (J02 = 0, J20 = 0) for zero-allocation,
 *  deterministic real-time convergence within 2-4 iterations.
 * 
 * Zero-Heap in audio path, noexcept, inline.
 */
class AB763CoupledCathodeA {
public:
    AB763CoupledCathodeA() noexcept {
        findDCEquilibrium();
        reset();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        dt_ = 1.0 / sampleRate_;

        constexpr double Rk = 820.0;
        constexpr double Ck = 25.0e-6;
        g_Rk_ = 1.0 / Rk;
        g_Ck_ = 2.0 * Ck / dt_;
        G_k_  = g_Rk_ + g_Ck_;

        // V1b output coupling: 47 nF into 220 kOhm (Normal mixer branch)
        constexpr double C1 = 47.0e-9;
        constexpr double RL1 = 220.0e3;
        g_C1_ = 2.0 * C1 / dt_;
        g_RL1_ = 1.0 / RL1;
        g_eq1_ = (g_C1_ * g_RL1_) / (g_C1_ + g_RL1_);
        scale_hist1_ = g_RL1_ / (g_C1_ + g_RL1_);

        // V2b output coupling: 20 nF into 1 MOhm (Reverb send + Dry mixing branch)
        constexpr double C2 = 20.0e-9;
        constexpr double RL2 = 1000.0e3;
        g_C2_ = 2.0 * C2 / dt_;
        g_RL2_ = 1.0 / RL2;
        g_eq2_ = (g_C2_ * g_RL2_) / (g_C2_ + g_RL2_);
        scale_hist2_ = g_RL2_ / (g_C2_ + g_RL2_);

        findDCEquilibrium();
        reset();
    }

    void reset() noexcept {
        Vp1_ = vp0_;
        Vk_  = vk0_;
        Vp2_ = vp0_;
        Vout1_ = 0.0;
        Vout2_ = 0.0;

        ik_prev_ = 2.0 * ia0_;
        vk_prev_ = vk0_;

        Ihist_C1_ = g_C1_ * vp0_;
        Ihist_C2_ = g_C2_ * vp0_;
    }

    /**
     * @brief Process single sample for standard Vibrato channel (Normal grid = 0V).
     * @param vVibIn Input voltage at V2b grid (from Volume pot).
     * @return Output AC voltage post-20nF coupling cap in Volts.
     */
    [[nodiscard]] inline float processSample(float vVibIn) noexcept {
        return processSample(0.0f, vVibIn);
    }

    /**
     * @brief Process single sample with both Normal and Vibrato inputs active.
     * @param vNormIn Input voltage at V1b grid.
     * @param vVibIn  Input voltage at V2b grid.
     * @return Output AC voltage of V2b (post-20nF coupling cap) in Volts.
     */
    [[nodiscard]] inline float processSample(float vNormIn, float vVibIn) noexcept {
        constexpr double Vb = 270.0;
        constexpr double Ga = 1.0 / 100.0e3;

        const double I_eq1 = scale_hist1_ * Ihist_C1_;
        const double I_eq2 = scale_hist2_ * Ihist_C2_;
        const double I_hist_k = (g_Ck_ - g_Rk_) * vk_prev_ + ik_prev_;

        double Vp1 = Vp1_;
        double Vk  = Vk_;
        double Vp2 = Vp2_;

        const float Vg1 = vNormIn;
        const float Vg2 = vVibIn;

        double lastIk = 0.0;

        for (int iter = 0; iter < 8; ++iter) {
            const float Vgk1 = static_cast<float>(Vg1 - Vk);
            const float Vpk1 = static_cast<float>(std::max(Vp1 - Vk, 0.0));
            float Ia1 = 0.0f, dIa_dVgk1 = 0.0f, dIa_dVpk1 = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk1, Vpk1, Ia1, dIa_dVgk1, dIa_dVpk1);
            const float Ig1 = wdf::Triode2DLUT::computeGridCurrent(Vgk1, 1000.0f);
            const float dIg_dVgk1 = wdf::Triode2DLUT::computeGridConductance(Vgk1, 1000.0f);

            const float Vgk2 = static_cast<float>(Vg2 - Vk);
            const float Vpk2 = static_cast<float>(std::max(Vp2 - Vk, 0.0));
            float Ia2 = 0.0f, dIa_dVgk2 = 0.0f, dIa_dVpk2 = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk2, Vpk2, Ia2, dIa_dVgk2, dIa_dVpk2);
            const float Ig2 = wdf::Triode2DLUT::computeGridCurrent(Vgk2, 1000.0f);
            const float dIg_dVgk2 = wdf::Triode2DLUT::computeGridConductance(Vgk2, 1000.0f);

            const double Ik_tot = Ia1 + Ig1 + Ia2 + Ig2;
            lastIk = Ik_tot;

            // Residuals
            const double F0 = Ga * (Vp1 - Vb) + Ia1 + (g_eq1_ * Vp1 - I_eq1);
            const double F1 = G_k_ * Vk - Ik_tot - I_hist_k;
            const double F2 = Ga * (Vp2 - Vb) + Ia2 + (g_eq2_ * Vp2 - I_eq2);

            // Jacobian Matrix:
            const double J00 = Ga + g_eq1_ + dIa_dVpk1;
            const double J01 = -(dIa_dVgk1 + dIa_dVpk1);
            const double J10 = -dIa_dVpk1;
            const double J11 = G_k_ + (dIa_dVgk1 + dIa_dVpk1 + dIg_dVgk1) + (dIa_dVgk2 + dIa_dVpk2 + dIg_dVgk2);
            const double J12 = -dIa_dVpk2;
            const double J21 = -(dIa_dVgk2 + dIa_dVpk2);
            const double J22 = Ga + g_eq2_ + dIa_dVpk2;

            // Fast tridiagonal solver
            const double c0 = J10 / J00;
            const double c2 = J12 / J22;
            const double denom = J11 - c0 * J01 - c2 * J21;
            const double rhs = -F1 + c0 * F0 + c2 * F2;

            const double dVk = rhs / denom;
            const double dVp1 = (-F0 - J01 * dVk) / J00;
            const double dVp2 = (-F2 - J21 * dVk) / J22;

            Vp1 += std::clamp(dVp1, -30.0, 30.0);
            Vk  += std::clamp(dVk,  -5.0,  5.0);
            Vp2 += std::clamp(dVp2, -30.0, 30.0);

            if (std::abs(dVp1) < 1e-5 && std::abs(dVk) < 1e-5 && std::abs(dVp2) < 1e-5) {
                break;
            }
        }

        // Output voltages
        const double Vout1 = (g_C1_ * Vp1 - Ihist_C1_) / (g_C1_ + g_RL1_);
        const double Vout2 = (g_C2_ * Vp2 - Ihist_C2_) / (g_C2_ + g_RL2_);

        // History currents update
        const double iC1 = g_C1_ * (Vp1 - Vout1) - Ihist_C1_;
        Ihist_C1_ = g_C1_ * (Vp1 - Vout1) + iC1;

        const double iC2 = g_C2_ * (Vp2 - Vout2) - Ihist_C2_;
        Ihist_C2_ = g_C2_ * (Vp2 - Vout2) + iC2;

        ik_prev_ = lastIk;
        vk_prev_ = Vk;

        Vp1_ = Vp1;
        Vk_  = Vk;
        Vp2_ = Vp2;
        Vout1_ = Vout1;
        Vout2_ = Vout2;

        return static_cast<float>(Vout2);
    }

    [[nodiscard]] inline float getV1bOutputAC() const noexcept {
        return static_cast<float>(Vout1_);
    }

    [[nodiscard]] double getDCPlateVoltage() const noexcept { return vp0_; }
    [[nodiscard]] double getDCCathodeVoltage() const noexcept { return vk0_; }
    [[nodiscard]] double getCathodeVoltage() const noexcept { return Vk_; }
    [[nodiscard]] double getDCAnodeCurrent() const noexcept { return ia0_; }
    [[nodiscard]] double getPlateVoltage() const noexcept { return Vp2_; }

private:
    void findDCEquilibrium() noexcept {
        double vk = 1.36;
        double vp = 187.0;
        constexpr double Vb = 270.0;
        constexpr double Ra = 100.0e3;
        constexpr double Rk = 820.0;

        for (int iter = 0; iter < 50; ++iter) {
            const float Vgk = static_cast<float>(-vk);
            const float Vpk = static_cast<float>(vp - vk);
            float Ia = 0.0f, dIa_dVgk = 0.0f, dIa_dVpk = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk, Vpk, Ia, dIa_dVgk, dIa_dVpk);

            const double F_p = (vp - Vb) / Ra + Ia;
            const double F_k = vk / Rk - 2.0 * Ia;

            const double J00 = 1.0 / Ra + dIa_dVpk;
            const double J01 = -(dIa_dVgk + dIa_dVpk);
            const double J10 = -2.0 * dIa_dVpk;
            const double J11 = 1.0 / Rk + 2.0 * (dIa_dVgk + dIa_dVpk);

            const double det = J00 * J11 - J01 * J10;
            const double invDet = 1.0 / det;

            const double dvp = -(J11 * F_p - J01 * F_k) * invDet;
            const double dvk = -(-J10 * F_p + J00 * F_k) * invDet;

            vp += dvp;
            vk += dvk;

            if (std::abs(dvp) < 1e-12 && std::abs(dvk) < 1e-12) break;
        }

        vp0_ = vp;
        vk0_ = vk;

        const float Vgk0 = static_cast<float>(-vk0_);
        const float Vpk0 = static_cast<float>(vp0_ - vk0_);
        ia0_ = lut_.lookupIa(Vgk0, Vpk0);
    }

    double sampleRate_ = 48000.0;
    double dt_ = 1.0 / 48000.0;

    double g_Rk_ = 0.0;
    double g_Ck_ = 0.0;
    double G_k_  = 0.0;

    double g_C1_ = 0.0;
    double g_RL1_ = 0.0;
    double g_eq1_ = 0.0;
    double scale_hist1_ = 0.0;

    double g_C2_ = 0.0;
    double g_RL2_ = 0.0;
    double g_eq2_ = 0.0;
    double scale_hist2_ = 0.0;

    double vp0_ = 186.927698;
    double vk0_ = 1.362386;
    double ia0_ = 0.00083072;

    double Vp1_ = 186.927698;
    double Vk_  = 1.362386;
    double Vp2_ = 186.927698;
    double Vout1_ = 0.0;
    double Vout2_ = 0.0;

    double Ihist_C1_ = 0.0;
    double Ihist_C2_ = 0.0;

    double vk_prev_ = 1.362386;
    double ik_prev_ = 0.0;

    wdf::Triode2DLUT lut_{wdf::make12AX7Params()};
};

} // namespace dsp::circuits::preamps
