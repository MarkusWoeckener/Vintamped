#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Fender Deluxe Reverb AB763 Fully-Coupled Preamp & Mixer Core (Node A to Phase Inverter):
 * 
 * Authentic Circuit Topology (Fender Deluxe Reverb AB763 Schematic):
 *  - Common B+ Supply: Node D (Vd = 270.0 V) for V1b, V2b, V4a, V4b.
 *  - Cathode Node A: Rk = 820 Ohm || Ck = 25 uF shared by V1b & V2b.
 *  - Cathode Node E: Rk = 820 Ohm || Ck = 25 uF shared by V4a & V4b.
 *  - V1b (Normal Recovery Triode): Ra1 = 100k, Cout1 = 47 nF into Normal mix resistor Rmix1 = 220k.
 *  - V2b (Vibrato Recovery Triode): Ra2 = 100k, Cout2 = 20 nF into Node D2.
 *  - Node D2 (Post-20nF coupling):
 *      - Reverb Send: Csend = 500 pF into V3 grid (1 MOhm leak to ground).
 *      - Dry Branch: Rdry = 3.3 MOhm || Cdry = 10 pF into V4b grid (Node G).
 *  - V4a (Reverb Recovery Triode): Ra_a = 100k, Crev = 3 nF into 100k Reverb pot (Node T).
 *  - 100k Reverb Pot + 470k Wet mixing branch to V4b grid (Node G).
 *  - V4b (Mixer Triode):
 *      - Grid Node G: Dry (3.3M || 10pF), Wet (470k from pot wiper), 220k grid leak to ground.
 *      - Anode Vpb: Ra_b = 100k, Cout_b = 100 nF into Node X.
 *  - Channel Mixing Bus & Output Network (Nodes X, Y, N1, Z):
 *      - Node X: Tremolo Intensity 50k to ground, Vibrato mix resistor Rmix2 = 220k to Node Y.
 *      - Node N1: Normal Cout1 (47 nF from Vp1) into Normal mix resistor Rmix1 = 220k to Node Y.
 *      - Node Y: Channel Mixing Bus.
 *      - Node Z: Phase Inverter grid post-1nF Cpi, 1 MOhm grid leak to ground.
 * 
 * Simultaneous Port-Coupling & Modified Nodal Analysis (MNA):
 *  - Exact simultaneous solution of the active core sub-network; zero dummy loads to ground.
 *  - Normal channel and Vibrato channel bus currents fully bi-directionally coupled to V1b and V4b.
 *  - V3 Reverb Driver grid (Send port) fully coupled with non-linear grid conduction and 1M grid leak.
 *  - Known outer model boundaries: external termination at PI grid (Cpi/Rpi) and spring tank transducer recovery coil.
 *  - AC-formulation around exact DC equilibrium prevents numerical cancellation.
 *  - Newton-Raphson solver capped at 8 iterations; typically converges in 2-4 iterations for small signals and up to 6-8 iterations under heavy grid conduction. Zero-heap in audio path, noexcept.
 */
class AB763CoupledSystem {
public:
    AB763CoupledSystem() noexcept {
        findDCEquilibrium();
        reset();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        dt_ = 1.0 / sampleRate_;

        constexpr double Vd = 270.0;
        Vd_ = Vd;

        // Cathodes: 820 Ohm || 25 uF
        constexpr double Rk = 820.0;
        constexpr double Ck = 25.0e-6;
        g_Rk_ = 1.0 / Rk;
        g_Ck_ = 2.0 * Ck / dt_;
        G_k_  = g_Rk_ + g_Ck_;

        // Node D2 and Send port:
        constexpr double C20n  = 20.0e-9;
        constexpr double Csend = 500.0e-12;
        constexpr double Rsend = 1.0e6;
        constexpr double Rdry  = 3.3e6;
        constexpr double Cdry  = 10.0e-12;

        g_C20n_  = 2.0 * C20n / dt_;
        g_Csend_ = 2.0 * Csend / dt_;
        g_Rsend_ = 1.0 / Rsend;
        g_Rdry_  = 1.0 / Rdry;
        g_Cdry_  = 2.0 * Cdry / dt_;
        g_dry_tot_ = g_Rdry_ + g_Cdry_;

        G_D2_ = g_C20n_ + g_Csend_ + g_dry_tot_;
        a_D2_p2_ = g_C20n_ / G_D2_;
        a_D2_s_  = g_Csend_ / G_D2_;
        a_D2_g_  = g_dry_tot_ / G_D2_;

        // Reverb coupling (3 nF from Vpa to Vt)
        constexpr double Crev = 3.0e-9;
        g_Crev_ = 2.0 * Crev / dt_;

        // Grid leak at V4b (220 kOhm to ground)
        constexpr double Rleak = 220.0e3;
        g_Rleak_ = 1.0 / Rleak;

        // Output network (Nodes X, Y, N1, Z)
        constexpr double C100n = 100.0e-9;
        constexpr double Rtrem = 50.0e3;
        constexpr double Rmix  = 220.0e3;
        constexpr double C47n  = 47.0e-9;
        constexpr double Cpi   = 1.0e-9;
        constexpr double Rpi   = 1.0e6;

        g_C100n_ = 2.0 * C100n / dt_;
        g_trem_  = 1.0 / Rtrem;
        g_mix_   = 1.0 / Rmix;
        g_C47n_  = 2.0 * C47n / dt_;
        g_Cpi_   = 2.0 * Cpi / dt_;
        g_pi_    = 1.0 / Rpi;

        // System matrix A for [X, Y, N1, Z]:
        double A[4][4] = {
            { g_C100n_ + g_trem_ + g_mix_, -g_mix_, 0.0, 0.0 },
            { -g_mix_, 2.0 * g_mix_ + g_Cpi_, -g_mix_, -g_Cpi_ },
            { 0.0, -g_mix_, g_mix_ + g_C47n_, 0.0 },
            { 0.0, -g_Cpi_, 0.0, g_Cpi_ + g_pi_ }
        };

        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) H_out_[i][j] = (i == j) ? 1.0 : 0.0;
        }
        for (int i = 0; i < 4; ++i) {
            double pivot = A[i][i];
            for (int j = 0; j < 4; ++j) {
                A[i][j] /= pivot;
                H_out_[i][j] /= pivot;
            }
            for (int k = 0; k < 4; ++k) {
                if (k != i) {
                    double f = A[k][i];
                    for (int j = 0; j < 4; ++j) {
                        A[k][j] -= f * A[i][j];
                        H_out_[k][j] -= f * H_out_[i][j];
                    }
                }
            }
        }

        setReverbPot(reverbPot_);
        findDCEquilibrium();

        const double dt = 1.0 / sampleRate_;
        constexpr double Lm = 25.0;
        default_R_dc_ = 1500.0;
        default_R_ref_ = 53.385 * 53.385 * 8.0;
        default_gm_ = dt / (2.0 * Lm);
        default_G_ac_ = (1.0 / default_R_ref_) + default_gm_;
        default_R_ac_ = 1.0 / default_G_ac_;
        default_R_th_ = default_R_dc_ + default_R_ac_;
        default_Vb_ = 410.0;

        defaultDriverStage_.prepare(sampleRate_);
        reset();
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

    void reset() noexcept {
        Vp1_ = vp0_;
        VkA_ = vk0_;
        Vp2_ = vp0_;
        Vpa_ = vp0_;
        Vt_  = 0.0;
        Vg_  = 0.0;
        VkE_ = vk0_;
        Vpb_ = vp0_;
        Vs_  = 0.0;

        ikA_prev_ = 2.0 * ia0_;
        vkA_prev_ = vk0_;
        ikE_prev_ = 2.0 * ia0_;
        vkE_prev_ = vk0_;

        Ihist_C20n_  = 0.0;
        Ihist_Csend_ = 0.0;
        Ihist_Cdry_  = 0.0;
        Ihist_Crev_  = 0.0;
        Ihist_C100n_ = 0.0;
        Ihist_C47n_  = 0.0;
        Ihist_Cpi_   = 0.0;

        vOutPI_ = 0.0f;
        vOutSend_ = 0.0f;
        defaultDriverStage_.reset();

        const float ia0 = defaultDriverStage_.getDCAnodeCurrent();
        default_im_ = ia0;
        default_Ihist_m_ = ia0;
        updateDefaultDriverTheveninSource();
    }

    struct OutputSample {
        float vPI;      // Signal feeding Phase Inverter (Volts)
        float vSend;    // Signal feeding Reverb Driver V3 grid (Volts)
    };

    /**
     * @brief Process single sample through fully coupled AB763 network (9x9 MNA).
     * @param vNormIn Input voltage at Normal channel V1b grid (0.0 V when unused).
     * @param vVibIn  Input voltage at Vibrato channel V2b grid (from Volume pot).
     * @param vTankIn Reverb tank transducer voltage at V4a grid.
     */
    [[nodiscard]] inline OutputSample processSample(float vNormIn, float vVibIn, float vTankIn, wdf::TriodeStage& driverStage) noexcept {
        constexpr double Ga = 1.0 / 100.0e3;

        // Cathode history currents
        const double Ihist_kA = (g_Ck_ - g_Rk_) * vkA_prev_ + ikA_prev_;
        const double Ihist_kE = (g_Ck_ - g_Rk_) * vkE_prev_ + ikE_prev_;

        // Output network AC excitations:
        // b_hist = [ -Ihist_C100n, +Ihist_Cpi, -Ihist_C47n, -Ihist_Cpi ]
        const double b_hist[4] = { -Ihist_C100n_, Ihist_Cpi_, -Ihist_C47n_, -Ihist_Cpi_ };
        double v_hist[4] = { 0, 0, 0, 0 };
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) v_hist[i] += H_out_[i][j] * b_hist[j];
        }

        const double w_pb_X  = H_out_[0][0] * g_C100n_;
        const double w_p1_X  = H_out_[0][2] * g_C47n_;

        const double w_pb_N1 = H_out_[2][0] * g_C100n_;
        const double w_p1_N1 = H_out_[2][2] * g_C47n_;

        // AC loading on Vpb and Vp1:
        const double g_pb_pb = g_C100n_ * (1.0 - w_pb_X);
        const double g_pb_p1 = -g_C100n_ * w_p1_X;
        const double I_eq_pb = g_C100n_ * v_hist[0] + Ihist_C100n_;

        const double g_p1_p1 = g_C47n_ * (1.0 - w_p1_N1);
        const double g_p1_pb = -g_C47n_ * w_pb_N1;
        const double I_eq_p1 = g_C47n_ * v_hist[2] + Ihist_C47n_;

        // Node D2 AC KCL (eliminated algebraically):
        const double I_D2_hist = -Ihist_C20n_ + Ihist_Csend_ + Ihist_Cdry_;
        const double v_D2_hist = I_D2_hist / G_D2_;

        double Vp1 = Vp1_;
        double VkA = VkA_;
        double Vp2 = Vp2_;
        double Vpa = Vpa_;
        double Vt  = Vt_;
        double Vg  = Vg_;
        double VkE = VkE_;
        double Vpb = Vpb_;
        double Vs  = Vs_;

        const float Vg1 = vNormIn;
        const float Vg2 = vVibIn;
        const float Vga = vTankIn;

        for (int iter = 0; iter < 8; ++iter) {
            const double dVp1 = Vp1 - vp0_;
            const double dVp2 = Vp2 - vp0_;
            const double dVpa = Vpa - vp0_;
            const double dVpb = Vpb - vp0_;

            const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * Vs + a_D2_g_ * Vg + v_D2_hist;

            // V1b:
            const float Vgk1 = static_cast<float>(Vg1 - VkA);
            const float Vpk1 = static_cast<float>(std::max(Vp1 - VkA, 0.0));
            float Ia1 = 0.0f, dIa_dVgk1 = 0.0f, dIa_dVpk1 = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk1, Vpk1, Ia1, dIa_dVgk1, dIa_dVpk1);
            const float Ig1 = wdf::Triode2DLUT::computeGridCurrent(Vgk1, 1000.0f);
            const float dIg1 = wdf::Triode2DLUT::computeGridConductance(Vgk1, 1000.0f);

            // V2b:
            const float Vgk2 = static_cast<float>(Vg2 - VkA);
            const float Vpk2 = static_cast<float>(std::max(Vp2 - VkA, 0.0));
            float Ia2 = 0.0f, dIa_dVgk2 = 0.0f, dIa_dVpk2 = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk2, Vpk2, Ia2, dIa_dVgk2, dIa_dVpk2);
            const float Ig2 = wdf::Triode2DLUT::computeGridCurrent(Vgk2, 1000.0f);
            const float dIg2 = wdf::Triode2DLUT::computeGridConductance(Vgk2, 1000.0f);

            // V4a:
            const float Vgka = static_cast<float>(Vga - VkE);
            const float Vpka = static_cast<float>(std::max(Vpa - VkE, 0.0));
            float Iaa = 0.0f, dIa_dVgka = 0.0f, dIa_dVpka = 0.0f;
            lut_.lookupIaAndDerivatives(Vgka, Vpka, Iaa, dIa_dVgka, dIa_dVpka);
            const float Iga = wdf::Triode2DLUT::computeGridCurrent(Vgka, 1000.0f);
            const float dIga = wdf::Triode2DLUT::computeGridConductance(Vgka, 1000.0f);

            // V4b:
            const float Vgkb = static_cast<float>(Vg - VkE);
            const float Vpkb = static_cast<float>(std::max(Vpb - VkE, 0.0));
            float Iab = 0.0f, dIa_dVgkb = 0.0f, dIa_dVpkb = 0.0f;
            lut_.lookupIaAndDerivatives(Vgkb, Vpkb, Iab, dIa_dVgkb, dIa_dVpkb);
            const float Igb = wdf::Triode2DLUT::computeGridCurrent(Vgkb, 1000.0f);
            const float dIgb = wdf::Triode2DLUT::computeGridConductance(Vgkb, 1000.0f);

            // V3 (12AT7 Reverb Driver, 2 triode sections in parallel):
            // Solves simultaneous internal cathode & plate operating point for current candidate Vs
            const auto op3 = driverStage.solveOperatingPointForGridVoltage(static_cast<float>(Vs), 0.0f);
            const double Ig3 = op3.Ig;
            const double dIg3 = op3.dIg_dVs;

            const double IkA_tot = Ia1 + Ig1 + Ia2 + Ig2;
            const double IkE_tot = Iaa + Iga + Iab + Igb;

            // Residuals F0..F8:
            const double F0 = Ga * (Vp1 - Vd_) + Ia1 + (g_p1_p1 * dVp1 + g_p1_pb * dVpb - I_eq_p1);
            const double F1 = G_k_ * VkA - IkA_tot - Ihist_kA;
            const double iC20n = g_C20n_ * (dVp2 - VD2) - Ihist_C20n_;
            const double F2 = Ga * (Vp2 - Vd_) + Ia2 + iC20n;
            const double iCrev = g_Crev_ * (dVpa - Vt) - Ihist_Crev_;
            const double F3 = Ga * (Vpa - Vd_) + Iaa + iCrev;
            const double F4 = g_Crev_ * (Vt - dVpa) + Ihist_Crev_ + Y_TT_ * Vt + Y_TG_ * Vg;
            const double iDry = g_dry_tot_ * (Vg - VD2) + Ihist_Cdry_;
            const double F5 = iDry + g_Rleak_ * Vg + Y_GT_ * Vt + Y_GG_ * Vg + Igb;
            const double F6 = G_k_ * VkE - IkE_tot - Ihist_kE;
            const double F7 = Ga * (Vpb - Vd_) + Iab + (g_pb_pb * dVpb + g_pb_p1 * dVp1 - I_eq_pb);
            const double F8 = g_Csend_ * (Vs - VD2) + Ihist_Csend_ + g_Rsend_ * Vs + Ig3;

            const double F[9] = { F0, F1, F2, F3, F4, F5, F6, F7, F8 };

            // Jacobian J[9][9]:
            double J[9][9]{};

            J[0][0] = Ga + dIa_dVpk1 + g_p1_p1;
            J[0][1] = -(dIa_dVgk1 + dIa_dVpk1);
            J[0][7] = g_p1_pb;

            J[1][0] = -dIa_dVpk1;
            J[1][1] = G_k_ + (dIa_dVgk1 + dIa_dVpk1 + dIg1) + (dIa_dVgk2 + dIa_dVpk2 + dIg2);
            J[1][2] = -dIa_dVpk2;

            J[2][1] = -(dIa_dVgk2 + dIa_dVpk2);
            J[2][2] = Ga + dIa_dVpk2 + g_C20n_ * (1.0 - a_D2_p2_);
            J[2][5] = -g_C20n_ * a_D2_g_;
            J[2][8] = -g_C20n_ * a_D2_s_;

            J[3][3] = Ga + dIa_dVpka + g_Crev_;
            J[3][4] = -g_Crev_;
            J[3][6] = -(dIa_dVgka + dIa_dVpka);

            J[4][3] = -g_Crev_;
            J[4][4] = g_Crev_ + Y_TT_;
            J[4][5] = Y_TG_;

            J[5][2] = -g_dry_tot_ * a_D2_p2_;
            J[5][4] = Y_GT_;
            J[5][5] = g_dry_tot_ * (1.0 - a_D2_g_) + g_Rleak_ + Y_GG_ + dIgb;
            J[5][6] = -dIgb;
            J[5][8] = -g_dry_tot_ * a_D2_s_;

            J[6][3] = -dIa_dVpka;
            J[6][5] = -(dIa_dVgkb + dIgb);
            J[6][6] = G_k_ + (dIa_dVgka + dIa_dVpka + dIga) + (dIa_dVgkb + dIa_dVpkb + dIgb);
            J[6][7] = -dIa_dVpkb;

            J[7][0] = g_pb_p1;
            J[7][5] = dIa_dVgkb;
            J[7][6] = -(dIa_dVgkb + dIa_dVpkb);
            J[7][7] = Ga + dIa_dVpkb + g_pb_pb;

            J[8][2] = -g_Csend_ * a_D2_p2_;
            J[8][5] = -g_Csend_ * a_D2_g_;
            J[8][8] = g_Csend_ * (1.0 - a_D2_s_) + g_Rsend_ + dIg3;

            // Gaussian elimination with partial pivoting:
            double dX[9];
            for (int i = 0; i < 9; ++i) dX[i] = -F[i];
            double M[9][9];
            for (int i = 0; i < 9; ++i) for (int j = 0; j < 9; ++j) M[i][j] = J[i][j];

            for (int i = 0; i < 9; ++i) {
                int pivot = i;
                for (int r = i + 1; r < 9; ++r) {
                    if (std::abs(M[r][i]) > std::abs(M[pivot][i])) pivot = r;
                }
                if (pivot != i) {
                    for (int c = i; c < 9; ++c) std::swap(M[i][c], M[pivot][c]);
                    std::swap(dX[i], dX[pivot]);
                }
                const double piv = M[i][i];
                for (int c = i; c < 9; ++c) M[i][c] /= piv;
                dX[i] /= piv;
                for (int r = 0; r < 9; ++r) {
                    if (r != i) {
                        const double factor = M[r][i];
                        for (int c = i; c < 9; ++c) M[r][c] -= factor * M[i][c];
                        dX[r] -= factor * dX[i];
                    }
                }
            }

            Vp1 += std::clamp(dX[0], -25.0, 25.0);
            VkA += std::clamp(dX[1], -5.0,  5.0);
            Vp2 += std::clamp(dX[2], -25.0, 25.0);
            Vpa += std::clamp(dX[3], -25.0, 25.0);
            Vt  += std::clamp(dX[4], -25.0, 25.0);
            Vg  += std::clamp(dX[5], -5.0,  5.0);
            VkE += std::clamp(dX[6], -5.0,  5.0);
            Vpb += std::clamp(dX[7], -25.0, 25.0);
            Vs  += std::clamp(dX[8], -25.0, 25.0);

            if (std::abs(dX[0]) < 1e-6 && std::abs(dX[1]) < 1e-6 && std::abs(dX[2]) < 1e-6 &&
                std::abs(dX[3]) < 1e-6 && std::abs(dX[4]) < 1e-6 && std::abs(dX[5]) < 1e-6 &&
                std::abs(dX[6]) < 1e-6 && std::abs(dX[7]) < 1e-6 && std::abs(dX[8]) < 1e-6) {
                break;
            }
        }

        // Re-evaluate driver operating point at final converged Vs to eliminate residual Newton delta
        const auto op3_final = driverStage.solveOperatingPointForGridVoltage(static_cast<float>(Vs), 0.0f);
        driverStage.commitOperatingPoint(op3_final, static_cast<float>(Vs), 0.0f);

        // Final AC states:
        const double dVp1 = Vp1 - vp0_;
        const double dVp2 = Vp2 - vp0_;
        const double dVpa = Vpa - vp0_;
        const double dVpb = Vpb - vp0_;

        const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * Vs + a_D2_g_ * Vg + v_D2_hist;

        const double Vx  = w_pb_X  * dVpb + w_p1_X  * dVp1 + v_hist[0];
        const double VN1 = w_pb_N1 * dVpb + w_p1_N1 * dVp1 + v_hist[2];
        const double Vy  = H_out_[1][0] * g_C100n_ * dVpb + H_out_[1][2] * g_C47n_ * dVp1 + v_hist[1];
        const double Vz  = H_out_[3][0] * g_C100n_ * dVpb + H_out_[3][2] * g_C47n_ * dVp1 + v_hist[3];

        // History updates:
        const double iC20n = g_C20n_ * (dVp2 - VD2) - Ihist_C20n_;
        Ihist_C20n_ = g_C20n_ * (dVp2 - VD2) + iC20n;

        const double iCdry = g_Cdry_ * (VD2 - Vg) - Ihist_Cdry_;
        Ihist_Cdry_ = g_Cdry_ * (VD2 - Vg) + iCdry;

        const double iCsend = g_Csend_ * (VD2 - Vs) - Ihist_Csend_;
        Ihist_Csend_ = g_Csend_ * (VD2 - Vs) + iCsend;

        const double iCrev = g_Crev_ * (dVpa - Vt) - Ihist_Crev_;
        Ihist_Crev_ = g_Crev_ * (dVpa - Vt) + iCrev;

        const double iC100n = g_C100n_ * (dVpb - Vx) - Ihist_C100n_;
        Ihist_C100n_ = g_C100n_ * (dVpb - Vx) + iC100n;

        const double iC47n = g_C47n_ * (dVp1 - VN1) - Ihist_C47n_;
        Ihist_C47n_ = g_C47n_ * (dVp1 - VN1) + iC47n;

        const double iCpi = g_Cpi_ * (Vy - Vz) - Ihist_Cpi_;
        Ihist_Cpi_ = g_Cpi_ * (Vy - Vz) + iCpi;

        // Tube currents at end of step:
        const float Vgk1 = static_cast<float>(Vg1 - VkA);
        const float Vpk1 = static_cast<float>(std::max(Vp1 - VkA, 0.0));
        const float Ia1 = lut_.lookupIa(Vgk1, Vpk1);
        const float Ig1 = wdf::Triode2DLUT::computeGridCurrent(Vgk1, 1000.0f);

        const float Vgk2 = static_cast<float>(Vg2 - VkA);
        const float Vpk2 = static_cast<float>(std::max(Vp2 - VkA, 0.0));
        const float Ia2 = lut_.lookupIa(Vgk2, Vpk2);
        const float Ig2 = wdf::Triode2DLUT::computeGridCurrent(Vgk2, 1000.0f);

        const float Vgka = static_cast<float>(Vga - VkE);
        const float Vpka = static_cast<float>(std::max(Vpa - VkE, 0.0));
        const float Iaa = lut_.lookupIa(Vgka, Vpka);
        const float Iga = wdf::Triode2DLUT::computeGridCurrent(Vgka, 1000.0f);

        const float Vgkb = static_cast<float>(Vg - VkE);
        const float Vpkb = static_cast<float>(std::max(Vpb - VkE, 0.0));
        const float Iab = lut_.lookupIa(Vgkb, Vpkb);
        const float Igb = wdf::Triode2DLUT::computeGridCurrent(Vgkb, 1000.0f);

        ikA_prev_ = Ia1 + Ig1 + Ia2 + Ig2;
        vkA_prev_ = VkA;
        ikE_prev_ = Iaa + Iga + Iab + Igb;
        vkE_prev_ = VkE;

        Vp1_ = Vp1;
        VkA_ = VkA;
        Vp2_ = Vp2;
        Vpa_ = Vpa;
        Vt_  = Vt;
        Vg_  = Vg;
        VkE_ = VkE;
        Vpb_ = Vpb;
        Vs_  = Vs;

        vOutPI_   = static_cast<float>(Vz);
        vOutSend_ = static_cast<float>(Vs);

        return OutputSample{ vOutPI_, vOutSend_ };
    }

    inline void updateDefaultDriverTheveninSource() noexcept {
        defaultDriverStage_.setDynamicPlateLoad(static_cast<float>(default_Vb_ + default_R_ac_ * default_Ihist_m_), static_cast<float>(default_R_th_));
    }

    inline void commitDefaultDriverTransformerStep() noexcept {
        const float vp = defaultDriverStage_.getPlateVoltage();
        const float ia = defaultDriverStage_.getAnodeCurrent();
        const double vL = (default_Vb_ - default_R_dc_ * ia) - vp;
        default_im_ = default_gm_ * vL + default_Ihist_m_;
        default_Ihist_m_ = default_im_ + default_gm_ * vL;
        updateDefaultDriverTheveninSource();
    }

    [[nodiscard]] inline OutputSample processSample(float vNormIn, float vVibIn, float vTankIn) noexcept {
        const auto out = processSample(vNormIn, vVibIn, vTankIn, defaultDriverStage_);
        commitDefaultDriverTransformerStep();
        return out;
    }

    [[nodiscard]] double getDCPlateVoltage() const noexcept { return vp0_; }
    [[nodiscard]] double getDCCathodeVoltage() const noexcept { return vk0_; }
    [[nodiscard]] double getDCAnodeCurrent() const noexcept { return ia0_; }
    [[nodiscard]] double getVkA() const noexcept { return VkA_; }
    [[nodiscard]] double getVkE() const noexcept { return VkE_; }
    [[nodiscard]] double getVp1() const noexcept { return Vp1_; }
    [[nodiscard]] double getVp2() const noexcept { return Vp2_; }
    [[nodiscard]] double getVpa() const noexcept { return Vpa_; }
    [[nodiscard]] double getVpb() const noexcept { return Vpb_; }
    [[nodiscard]] double getVg() const noexcept { return Vg_; }
    [[nodiscard]] double getVs() const noexcept { return Vs_; }

    // Test & audit inspection accessors
    [[nodiscard]] double getIhistCsend() const noexcept { return Ihist_Csend_; }
    [[nodiscard]] double getIhistC20n() const noexcept { return Ihist_C20n_; }
    [[nodiscard]] double getIhistCdry() const noexcept { return Ihist_Cdry_; }
    [[nodiscard]] double getAD2P2() const noexcept { return a_D2_p2_; }
    [[nodiscard]] double getAD2S() const noexcept { return a_D2_s_; }
    [[nodiscard]] double getAD2G() const noexcept { return a_D2_g_; }
    [[nodiscard]] double getGD2() const noexcept { return G_D2_; }
    [[nodiscard]] double getGCsend() const noexcept { return g_Csend_; }
    [[nodiscard]] const wdf::TriodeStage& getDefaultDriverStage() const noexcept { return defaultDriverStage_; }
    [[nodiscard]] wdf::TriodeStage& getDefaultDriverStageMutable() noexcept { return defaultDriverStage_; }

    void findDCEquilibrium() noexcept {
        constexpr double Ra = 100.0e3;
        constexpr double Rk = 820.0;

        double vk = 1.36;
        double vp = 187.0;

        for (int iter = 0; iter < 50; ++iter) {
            const float Vgk = static_cast<float>(-vk);
            const float Vpk = static_cast<float>(vp - vk);
            float Ia = 0.0f, dIa_dVgk = 0.0f, dIa_dVpk = 0.0f;
            lut_.lookupIaAndDerivatives(Vgk, Vpk, Ia, dIa_dVgk, dIa_dVpk);

            const double F_p = (vp - Vd_) / Ra + Ia;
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
        ia0_ = lut_.lookupIa(static_cast<float>(-vk0_), static_cast<float>(vp0_ - vk0_));
    }

private:

    double sampleRate_ = 48000.0;
    double dt_ = 1.0 / 48000.0;
    double Vd_ = 270.0;

    double g_Rk_ = 0.0;
    double g_Ck_ = 0.0;
    double G_k_  = 0.0;

    double g_C20n_ = 0.0;
    double g_Csend_ = 0.0;
    double g_Rsend_ = 0.0;
    double g_Rdry_ = 0.0;
    double g_Cdry_ = 0.0;
    double g_dry_tot_ = 0.0;
    double G_D2_ = 0.0;
    double a_D2_p2_ = 0.0;
    double a_D2_s_  = 0.0;
    double a_D2_g_  = 0.0;

    double g_Crev_ = 0.0;
    double g_Rleak_ = 0.0;

    double g_C100n_ = 0.0;
    double g_trem_  = 0.0;
    double g_mix_   = 0.0;
    double g_C47n_  = 0.0;
    double g_Cpi_   = 0.0;
    double g_pi_    = 0.0;

    double H_out_[4][4]{};

    float reverbPot_ = 0.0f;
    double Y_TT_ = 0.0;
    double Y_TG_ = 0.0;
    double Y_GT_ = 0.0;
    double Y_GG_ = 0.0;

    double vp0_ = 186.928;
    double vk0_ = 1.36239;
    double ia0_ = 0.00083072;

    double Vp1_ = 186.928;
    double VkA_ = 1.36239;
    double Vp2_ = 186.928;
    double Vpa_ = 186.928;
    double Vt_  = 0.0;
    double Vg_  = 0.0;
    double VkE_ = 1.36239;
    double Vpb_ = 186.928;
    double Vs_  = 0.0;

    double ikA_prev_ = 0.0;
    double vkA_prev_ = 1.36239;
    double ikE_prev_ = 0.0;
    double vkE_prev_ = 1.36239;

    double Ihist_C20n_  = 0.0;
    double Ihist_Csend_ = 0.0;
    double Ihist_Cdry_  = 0.0;
    double Ihist_Crev_  = 0.0;
    double Ihist_C100n_ = 0.0;
    double Ihist_C47n_  = 0.0;
    double Ihist_Cpi_   = 0.0;

    float vOutPI_ = 0.0f;
    float vOutSend_ = 0.0f;

    wdf::Triode2DLUT lut_{wdf::make12AX7Params()};
    wdf::TriodeStage defaultDriverStage_{22800.0f, 2200.0f, 25.0e-6f, 1000000.0f, 410.0f, 100.0e-9f, 22800.0f,
                                         wdf::make12AT7ParallelParams(), 1500.0f};

    // TR4 Transformer parameters & state for defaultDriverStage_
    double default_Vb_ = 410.0;
    double default_R_dc_ = 1500.0;
    double default_R_ref_ = 53.385 * 53.385 * 8.0;
    double default_R_th_ = 24200.0;
    double default_R_ac_ = 22700.0;
    double default_G_ac_ = 0.0;
    double default_gm_ = 0.0;
    double default_im_ = 0.003002448;
    double default_Ihist_m_ = 0.003002448;
};

} // namespace dsp::circuits::preamps
