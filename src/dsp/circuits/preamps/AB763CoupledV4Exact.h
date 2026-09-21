#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Fender Deluxe Reverb AB763 Physically-Exact Fully-Coupled V4 System:
 * 
 * Circuit Elements & Topologies (Schematic Reference: Fender Deluxe Reverb AB763):
 *  - Shared Coupled Cathode (Node E): 820 Ohm || 25 uF shared by V4a & V4b.
 *      Solved via exact implicit trapezoidal companion model:
 *      (1/820 + 2*Ck/dt)*Vk[n] = Ik[n] + I_hist_k[n].
 *  - Supply: Node D (254.3V).
 *  - V4a (Reverb Recovery Triode):
 *      Ra = 100k, Cout = 3 nF into 100k-L Reverb Potentiometer to ground.
 *  - 100k Reverb Potentiometer + 470k mixing branch:
 *      Exact 2-port admittance matrix coupling Node T (Pot top) and Node G (V4b grid).
 *  - Summing Grid Node (V4b Grid):
 *      Dry path from V2b plate (post 20 nF) through 3.3 MOhm || 10 pF.
 *      Wet path from 100k-L Reverb pot wiper through 470 kOhm to Node G.
 *      Grid leak: 220 kOhm to ground.
 *      Nonlinear grid current Ig_b.
 *  - V4b (Mixer Triode):
 *      Ra = 100k. Plate KCL coupled to loaded output network.
 *  - Loaded Output Network (Nodes X, Y, N, Z):
 *      Cout = 100 nF to Node X.
 *      Tremolo load: 50 kOhm Intensity pot to ground.
 *      Mixer resistor: 220 kOhm to Node Y (Channel Mixing Bus).
 *      Normal channel branch: 258 kOhm in series with 47 nF to ground.
 *      Phase Inverter coupling: 1 nF into 1 MOhm PI grid leak to ground (Node Z).
 * 
 * All 5 state potentials (Vp_a, Vt, Vg, Vk, Vp_b) are solved simultaneously
 * in the same sample step via Newton-Raphson without 1-sample delays or split filters.
 */
class AB763CoupledV4Exact {
public:
    AB763CoupledV4Exact() noexcept = default;

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max<double>(sampleRate, 1000.0);
        dt_ = 1.0 / sampleRate_;

        // --- Output Network (Nodes X, Y, N, Z) Setup ---
        constexpr double C100n = 100.0e-9;
        constexpr double R_trem = 50.0e3;
        constexpr double R_mix = 220.0e3;
        constexpr double R_norm = 258.0e3;
        constexpr double C_norm = 47.0e-9;
        constexpr double C_pi = 1.0e-9;
        constexpr double R_pi = 1.0e6;

        g_C100n_ = 2.0 * C100n / dt_;
        g_trem_ = 1.0 / R_trem;
        g_mix_ = 1.0 / R_mix;
        g_norm_ = 1.0 / R_norm;
        g_Cnorm_ = 2.0 * C_norm / dt_;
        g_Cpi_ = 2.0 * C_pi / dt_;
        g_pi_ = 1.0 / R_pi;

        double A[4][4] = {
            { g_C100n_ + g_trem_ + g_mix_, -g_mix_, 0.0, 0.0 },
            { -g_mix_, g_mix_ + g_norm_ + g_Cpi_, -g_norm_, -g_Cpi_ },
            { 0.0, -g_norm_, g_norm_ + g_Cnorm_, 0.0 },
            { 0.0, -g_Cpi_, 0.0, g_Cpi_ + g_pi_ }
        };

        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) H_[i][j] = (i == j) ? 1.0 : 0.0;
        }
        for (int i = 0; i < 4; ++i) {
            double pivot = A[i][i];
            for (int j = 0; j < 4; ++j) {
                A[i][j] /= pivot;
                H_[i][j] /= pivot;
            }
            for (int k = 0; k < 4; ++k) {
                if (k != i) {
                    double factor = A[k][i];
                    for (int j = 0; j < 4; ++j) {
                        A[k][j] -= factor * A[i][j];
                        H_[k][j] -= factor * H_[i][j];
                    }
                }
            }
        }
        for (int i = 0; i < 4; ++i) {
            w_p_[i] = H_[i][0] * g_C100n_;
        }
        g_eq_out_ = g_C100n_ * (1.0 - w_p_[0]);

        // --- Reverb Coupling Capacitor (3 nF) ---
        constexpr double C_rev = 3.0e-9;
        g_Crev_ = 2.0 * C_rev / dt_;

        // --- Dry Peaking Branch (3.3M || 10pF) ---
        constexpr double Rdry = 3.3e6;
        constexpr double Cdry = 10.0e-12;
        g_Rdry_ = 1.0 / Rdry;
        g_Cdry_ = 2.0 * Cdry / dt_;
        g_dry_tot_ = g_Rdry_ + g_Cdry_;

        // --- Cathode Setup: 820 Ohm || 25 uF ---
        constexpr double Rk = 820.0;
        constexpr double Ck = 25.0e-6;
        g_Rk_ = 1.0 / Rk;
        g_Ck_ = 2.0 * Ck / dt_;
        G_k_ = g_Rk_ + g_Ck_;

        g_Rleak_ = 1.0 / 220.0e3;

        setupDryFilter();
        setReverbPot(0.0f);
        findDCEquilibrium();
        reset();
    }

    void reset() noexcept {
        vk_ = vk0_;
        vp_a_ = vpa0_;
        vp_b_ = vpb0_;
        vt_ = 0.0f;
        vg_ = 0.0f;

        Ihist_C100n_ = 0.0;
        Ihist_Cpi_ = 0.0;
        Ihist_Cnorm_ = 0.0;
        Ihist_Crev_ = g_Crev_ * vpa0_;
        Ihist_Cdry_ = 0.0;

        ik_prev_ = vk0_ * g_Rk_;
        vk_prev_ = vk0_;

        vC1_100n_ = 0.0;
        vC2_norm_ = 0.0;
        vC3_pi_ = 0.0;

        dry_s1_ = 0.0;
    }

    void setReverbPot(float pos) noexcept {
        reverbPot_ = std::clamp(pos, 0.0f, 1.0f);
        constexpr double R_pot = 100.0e3;
        constexpr double R_wet = 470.0e3;

        if (reverbPot_ <= 1.0e-5f) {
            Y_TT_ = 1.0 / R_pot;
            Y_TG_ = 0.0;
            Y_GT_ = 0.0;
            Y_GG_ = 1.0 / R_wet;
        } else if (reverbPot_ >= 0.99999f) {
            Y_TT_ = (1.0 / R_pot) + (1.0 / R_wet);
            Y_TG_ = -1.0 / R_wet;
            Y_GT_ = -1.0 / R_wet;
            Y_GG_ = 1.0 / R_wet;
        } else {
            const double w = reverbPot_;
            const double R_top = (1.0 - w) * R_pot;
            const double R_bot = w * R_pot;
            const double G_w = (1.0 / R_top) + (1.0 / R_bot) + (1.0 / R_wet);
            Y_TT_ = (1.0 / R_top) - (1.0 / (R_top * R_top * G_w));
            Y_TG_ = -1.0 / (R_top * R_wet * G_w);
            Y_GT_ = Y_TG_;
            Y_GG_ = (1.0 / R_wet) - (1.0 / (R_wet * R_wet * G_w));
        }
    }

    [[nodiscard]] float processSample(float vDryIn, float vTankIn) noexcept {
        // Output Network History Currents
        const double b_hist[4] = { -Ihist_C100n_, Ihist_Cpi_, Ihist_Cnorm_, -Ihist_Cpi_ };
        double v_hist[4] = { 0, 0, 0, 0 };
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                v_hist[i] += H_[i][j] * b_hist[j];
            }
        }
        const double I_eq_out = g_C100n_ * v_hist[0] + Ihist_C100n_;
        const double I_hist_k = (g_Ck_ - g_Rk_) * vk_prev_ + ik_prev_;

        constexpr float Vd = 254.3f;
        constexpr float Ra = 100.0e3f;
        constexpr float Ga = 1.0f / Ra;

        // Variables: v = (Vp_a, Vt, Vg, Vk, Vp_b)
        double Vp_a = vp_a_;
        double Vt = vt_;
        double Vg = vg_;
        double Vk = vk_;
        double Vp_b = vp_b_;

        const double u_dry = static_cast<double>(vDryIn);
        const float vGrid_a = vTankIn;

        for (int iter = 0; iter < 10; ++iter) {
            const float Vgk_a = vGrid_a - Vk;
            const float Vpk_a = std::max<double>(Vp_a - Vk, 0.0f);
            float Ia_a = 0.0f, dIa_dVgk_a = 0.0f, dIa_dVpk_a = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk_a, Vpk_a, Ia_a, dIa_dVgk_a, dIa_dVpk_a);
            const float Ig_a = wdf::Triode2DLUT::computeGridCurrent(Vgk_a, 1000.0f);
            const float dIg_dVgk_a = wdf::Triode2DLUT::computeGridConductance(Vgk_a, 1000.0f);

            const float Vgk_b = Vg - Vk;
            const float Vpk_b = std::max<double>(Vp_b - Vk, 0.0f);
            float Ia_b = 0.0f, dIa_dVgk_b = 0.0f, dIa_dVpk_b = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk_b, Vpk_b, Ia_b, dIa_dVgk_b, dIa_dVpk_b);
            const float Ig_b = wdf::Triode2DLUT::computeGridCurrent(Vgk_b, 1000.0f);
            const float dIg_dVgk_b = wdf::Triode2DLUT::computeGridConductance(Vgk_b, 1000.0f);

            const float Ik_tot = Ia_a + Ig_a + Ia_b + Ig_b;

            // F0 (PA): Ga*(Vp_a - Vd) + Ia_a + g_Crev*(Vp_a - Vt) - Ihist_Crev = 0
            const double iCrev = (g_Crev_ * (Vp_a - Vt) - Ihist_Crev_);
            const double F0 = Ga * (Vp_a - Vd) + Ia_a + iCrev;

            // F1 (T): g_Crev*(Vt - Vp_a) + Ihist_Crev + Y_TT*Vt + Y_TG*Vg = 0
            const double F1 = (g_Crev_ * (Vt - Vp_a) + Ihist_Crev_ + Y_TT_ * Vt + Y_TG_ * Vg);

            // F2 (G): g_dry_tot*(Vg - u_dry) + Ihist_Cdry + g_Rleak*Vg + Y_GT*Vt + Y_GG*Vg + Ig_b = 0
            const double iDry = (g_dry_tot_ * (Vg - u_dry) + Ihist_Cdry_);
            const double F2 = iDry + (g_Rleak_ * Vg + Y_GT_ * Vt + Y_GG_ * Vg) + Ig_b;

            // F3 (K): G_k*Vk - Ik_tot - I_hist_k = 0
            const double F3 = G_k_ * Vk - Ik_tot - I_hist_k;

            // F4 (PB): Ga*(Vp_b - Vd) + Ia_b + g_eq_out*(Vp_b - vpb0_) - I_eq_out = 0
            const double iLoad_b = (g_eq_out_ * (Vp_b - vpb0_) - I_eq_out);
            const double F4 = Ga * (Vp_b - Vd) + Ia_b + iLoad_b;

            // 5x5 Jacobian Matrix
            double J[5][5]{};

            // Row 0 (F0):
            J[0][0] = Ga + dIa_dVpk_a + g_Crev_;
            J[0][1] = -g_Crev_;
            J[0][2] = 0.0;
            J[0][3] = -(dIa_dVgk_a + dIa_dVpk_a);
            J[0][4] = 0.0;

            // Row 1 (F1):
            J[1][0] = -g_Crev_;
            J[1][1] = g_Crev_ + Y_TT_;
            J[1][2] = Y_TG_;
            J[1][3] = 0.0;
            J[1][4] = 0.0;

            // Row 2 (F2):
            J[2][0] = 0.0;
            J[2][1] = Y_GT_;
            J[2][2] = g_dry_tot_ + g_Rleak_ + Y_GG_ + dIg_dVgk_b;
            J[2][3] = -dIg_dVgk_b;
            J[2][4] = 0.0;

            // Row 3 (F3):
            const float dIk_dVk_a = -(dIa_dVgk_a + dIg_dVgk_a + dIa_dVpk_a);
            const float dIk_dVk_b = -(dIa_dVgk_b + dIg_dVgk_b + dIa_dVpk_b);
            J[3][0] = -dIa_dVpk_a;
            J[3][1] = 0.0;
            J[3][2] = -(dIa_dVgk_b + dIg_dVgk_b);
            J[3][3] = G_k_ - (dIk_dVk_a + dIk_dVk_b);
            J[3][4] = -dIa_dVpk_b;

            // Row 4 (F4):
            J[4][0] = 0.0;
            J[4][1] = 0.0;
            J[4][2] = dIa_dVgk_b;
            J[4][3] = -(dIa_dVgk_b + dIa_dVpk_b);
            J[4][4] = Ga + dIa_dVpk_b + g_eq_out_;

            // Solve 5x5: J * delta = -F via Gauss elimination with partial pivoting
            double B[5] = { -F0, -F1, -F2, -F3, -F4 };
            for (int i = 0; i < 5; ++i) {
                int p = i;
                for (int j = i + 1; j < 5; ++j) {
                    if (std::abs(J[j][i]) > std::abs(J[p][i])) p = j;
                }
                for (int j = i; j < 5; ++j) std::swap(J[i][j], J[p][j]);
                std::swap(B[i], B[p]);

                const double piv = J[i][i];
                for (int j = i; j < 5; ++j) J[i][j] /= piv;
                B[i] /= piv;

                for (int k = 0; k < 5; ++k) {
                    if (k != i) {
                        const double fac = J[k][i];
                        for (int j = i; j < 5; ++j) J[k][j] -= fac * J[i][j];
                        B[k] -= fac * B[i];
                    }
                }
            }

            Vp_a += B[0];
            Vt   += B[1];
            Vg   += B[2];
            Vk   += B[3];
            Vp_b += B[4];

            if (std::abs(B[0]) < 1.0e-5 && std::abs(B[2]) < 1.0e-5 &&
                std::abs(B[3]) < 1.0e-6 && std::abs(B[4]) < 1.0e-5) {
                break;
            }
        }

        vp_a_ = Vp_a;
        vt_   = Vt;
        vg_   = Vg;
        vk_   = Vk;
        vp_b_ = Vp_b;

        // Cathode state update
        float Ia_a = 0.0f, d1 = 0.0f, d2 = 0.0f;
        lut_.lookupIaAndDerivatives(vGrid_a - vk_, std::max<double>(vp_a_ - vk_, 0.0f), Ia_a, d1, d2);
        float Ia_b = 0.0f;
        lut_.lookupIaAndDerivatives(vg_ - vk_, std::max<double>(vp_b_ - vk_, 0.0f), Ia_b, d1, d2);
        ik_prev_ = Ia_a + Ia_b + wdf::Triode2DLUT::computeGridCurrent(vGrid_a - vk_, 1000.0f) + wdf::Triode2DLUT::computeGridCurrent(vg_ - vk_, 1000.0f);
        vk_prev_ = vk_;

        // Reverb and Dry capacitor history updates
        Ihist_Crev_ = 2.0 * g_Crev_ * (vp_a_ - vt_) - Ihist_Crev_;
        Ihist_Cdry_ = 2.0 * g_Cdry_ * (u_dry - vg_) - Ihist_Cdry_;

        // Output network state update
        const double v_ac_b = vp_b_ - vpb0_;
        double v_int[4];
        for (int i = 0; i < 4; ++i) {
            v_int[i] = w_p_[i] * v_ac_b + v_hist[i];
        }
        const double vX = v_int[0];
        const double vY = v_int[1];
        const double vN = v_int[2];
        const double vZ = v_int[3];

        Ihist_C100n_ = 2.0 * g_C100n_ * (v_ac_b - vX) - Ihist_C100n_;
        Ihist_Cpi_ = 2.0 * g_Cpi_ * (vY - vZ) - Ihist_Cpi_;
        Ihist_Cnorm_ = 2.0 * g_Cnorm_ * vN - Ihist_Cnorm_;

        // Exposed states for inspection & verification
        vC1_100n_ = v_ac_b - vX;
        vC2_norm_ = vN;
        vC3_pi_ = vY - vZ;

        // Keep dry filter state synchronized for linear dry verification
        dry_s1_ = dry_b1_ * u_dry - dry_a1_ * vg_;

        return static_cast<float>(vZ);
    }

    [[nodiscard]] float getVk() const noexcept { return static_cast<float>(vk_); }
    [[nodiscard]] float getVpA() const noexcept { return static_cast<float>(vp_a_); }
    [[nodiscard]] float getVpB() const noexcept { return static_cast<float>(vp_b_); }
    [[nodiscard]] float getVg() const noexcept { return static_cast<float>(vg_); }
    [[nodiscard]] float getVt() const noexcept { return static_cast<float>(vt_); }

public:
    void setupDryFilter() noexcept {
        constexpr double Rdry = 3.3e6;
        constexpr double Cd = 10.0e-12;
        constexpr double Rload = 149855.07; // 220k || 470k

        constexpr double g0 = Rload / (Rdry + Rload);
        constexpr double tau_z = Rdry * Cd;
        constexpr double tau_p = ((Rdry * Rload) / (Rdry + Rload)) * Cd;

        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau_p;
        const double invA0 = 1.0 / a0;

        dry_b0_ = (g0 * (1.0 + K * tau_z)) * invA0;
        dry_b1_ = (g0 * (1.0 - K * tau_z)) * invA0;
        dry_a1_ = (1.0 - K * tau_p) * invA0;
    }

    double dry_b0_ = 0.043438;
    double dry_b1_ = 0.0;
    double dry_a1_ = 0.0;
    double dry_s1_ = 0.0;

    double vC1_100n_ = 0.0;
    double vC2_norm_ = 0.0;
    double vC3_pi_ = 0.0;

    float vk0_ = 1.2789f;
    float vpa0_ = 176.318f;
    float vpb0_ = 176.318f;

    double vk_ = 1.2789;
    double vp_a_ = 176.318;
    double vp_b_ = 176.318;
    double vt_ = 0.0;
    double vg_ = 0.0;

public:
    void findDCEquilibrium() noexcept {
        constexpr float Vd = 254.3f;
        constexpr float Ra = 100.0e3f;
        constexpr float Ga = 1.0f / Ra;
        constexpr float Rk = 820.0f;

        double Vk = 1.28;
        float Vp = 176.3f;

        for (int iter = 0; iter < 20; ++iter) {
            float Ia = 0.0f, dIa_dVgk = 0.0f, dIa_dVpk = 0.0f;
            lut_.lookupIaAndDerivatives(static_cast<float>(-Vk), Vp - static_cast<float>(Vk), Ia, dIa_dVgk, dIa_dVpk);

            const double F1 = Vk / Rk - 2.0 * Ia;
            const double F2 = Ga * (Vp - Vd) + Ia;

            const float J11 = static_cast<float>(1.0 / Rk - 2.0 * (-dIa_dVgk - dIa_dVpk));
            const float J12 = -2.0f * dIa_dVpk;
            const float J21 = -dIa_dVgk - dIa_dVpk;
            const float J22 = Ga + dIa_dVpk;

            const float det = J11 * J22 - J12 * J21;
            const float invDet = (std::abs(det) > 1e-12f) ? (1.0f / det) : 1.0f;

            Vk -= (J22 * F1 - J12 * F2) * invDet;
            Vp -= (-J21 * F1 + J11 * F2) * invDet;
        }

        vk0_ = static_cast<float>(Vk);
        vpa0_ = Vp;
        vpb0_ = Vp;
    }

private:
    double sampleRate_ = 48000.0;
    double dt_ = 1.0 / 48000.0;

    wdf::Triode2DLUT lut_{wdf::make12AX7Params()};

    double vk_prev_ = 1.2789;
    double ik_prev_ = 1.2789 / 820.0;

    double g_Rk_ = 0.0;
    double g_Ck_ = 0.0;
    double G_k_ = 0.0;

    double g_Crev_ = 0.0;
    double g_Rdry_ = 0.0;
    double g_Cdry_ = 0.0;
    double g_dry_tot_ = 0.0;
    double g_Rleak_ = 0.0;

    double Y_TT_ = 0.0;
    double Y_TG_ = 0.0;
    double Y_GT_ = 0.0;
    double Y_GG_ = 0.0;

    double Ihist_Crev_ = 0.0;
    double Ihist_Cdry_ = 0.0;

    // Output Network
    double g_C100n_ = 0.0;
    double g_trem_ = 0.0;
    double g_mix_ = 0.0;
    double g_norm_ = 0.0;
    double g_Cnorm_ = 0.0;
    double g_Cpi_ = 0.0;
    double g_pi_ = 0.0;

    double H_[4][4]{};
    double w_p_[4]{};
    double g_eq_out_ = 0.0;

    double Ihist_C100n_ = 0.0;
    double Ihist_Cpi_ = 0.0;
    double Ihist_Cnorm_ = 0.0;

    float reverbPot_ = 0.0f;
};

} // namespace dsp::circuits::preamps
