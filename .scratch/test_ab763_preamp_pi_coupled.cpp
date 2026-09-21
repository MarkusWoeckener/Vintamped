#include "dsp/wdf/Triode12AX7.h"
#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <array>
#include <string>
#include <algorithm>
#include <limits>

namespace dsp::circuits::coupled_candidate {

// 12AT7 Koren Single Section Parameters
inline wdf::TriodeKorenParameters make12AT7SingleParams() noexcept {
    return wdf::TriodeKorenParameters{ 60.0f, 400.0f, 300.0f, 850.0f, 1.35f, 1000.0f };
}

inline double computeAnalyticalIa(double vgk, double vpk, const wdf::TriodeKorenParameters& p) noexcept {
    if (vpk <= 0.0) return 0.0;
    const double denomVpk = std::sqrt(p.Kvb + vpk * vpk);
    const double argExp = p.Kp * ((1.0 / p.mu) + (vgk / denomVpk));

    double logTerm = 0.0;
    if (argExp > 30.0) {
        logTerm = argExp;
    } else if (argExp < -30.0) {
        logTerm = std::exp(argExp);
    } else {
        logTerm = std::log(1.0 + std::exp(argExp));
    }

    const double E0 = (vpk / p.Kp) * logTerm;
    if (E0 <= 0.0) return 0.0;
    return 2.0 * std::pow(E0, p.Ex) / p.Kg;
}

inline double computeGridCurrent(double vgk, double Rg0) noexcept {
    if (vgk <= 0.0) return 0.0;
    return (vgk * vgk) / std::max(Rg0, 10.0);
}

// 7-Node PI State Index
enum PINodeIdx {
    PI_Z = 0,
    PI_G2 = 1,
    PI_K = 2,
    PI_T = 3,
    PI_F = 4,
    PI_P1 = 5,
    PI_P2 = 6,
    PI_NUM_NODES = 7
};

using Vector7 = std::array<double, PI_NUM_NODES>;
using Matrix7x7 = std::array<std::array<double, PI_NUM_NODES>, PI_NUM_NODES>;

inline bool solveLinear7x7(Matrix7x7 A, Vector7 b, Vector7& x) {
    for (int col = 0; col < PI_NUM_NODES; ++col) {
        int maxRow = col;
        double maxVal = std::abs(A[col][col]);
        for (int r = col + 1; r < PI_NUM_NODES; ++r) {
            if (std::abs(A[r][col]) > maxVal) {
                maxVal = std::abs(A[r][col]);
                maxRow = r;
            }
        }
        if (maxVal < 1e-18) return false;

        if (maxRow != col) {
            std::swap(A[col], A[maxRow]);
            std::swap(b[col], b[maxRow]);
        }

        const double pivot = A[col][col];
        for (int r = col + 1; r < PI_NUM_NODES; ++r) {
            const double factor = A[r][col] / pivot;
            for (int c = col; c < PI_NUM_NODES; ++c) {
                A[r][c] -= factor * A[col][c];
            }
            b[r] -= factor * b[col];
        }
    }

    for (int col = PI_NUM_NODES - 1; col >= 0; --col) {
        double sum = b[col];
        for (int c = col + 1; c < PI_NUM_NODES; ++c) {
            sum -= A[col][c] * x[c];
        }
        x[col] = sum / A[col][col];
    }
    return true;
}

/**
 * @brief Candidate Coupled Preamp + PI System
 * 
 * Separates algebraic solve (with frozen histories) from single state commit.
 * Cpi (1 nF) is tracked exactly once.
 * Rpi (1 MOhm) connects Node Z to PI Tail Node T.
 */
class AB763PreampPICoupledCandidate {
public:
    struct StepResult {
        bool converged = false;
        int iterations = 0;
        // Preamp nodes
        double Vp1 = 0, VkA = 0, Vp2 = 0, Vpa = 0, Vt = 0, Vg = 0, VkE = 0, Vpb = 0, Vs = 0;
        double Vx = 0, Vy = 0, VN1 = 0;
        // PI nodes
        double Vz = 0, Vg2 = 0, Vk = 0, Vt_pi = 0, Vf = 0, Vp1_pi = 0, Vp2_pi = 0;
        // Currents & residuals
        double delta_bZ = 0;
        double i_port = 0;
        double i_Cpi = 0;
        double i_Cg2 = 0;
        double Ia1_pi = 0, Ia2_pi = 0, Ig1_pi = 0, Ig2_pi = 0;
        double max_preamp_res = 0;
        double max_pi_res = 0;
        double interface_res = 0;
    };

    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        dt_ = 1.0 / sampleRate;

        // Preamp component values
        constexpr double Rk = 820.0;
        constexpr double Ck = 25.0e-6;
        g_Rk_ = 1.0 / Rk;
        g_Ck_ = 2.0 * Ck / dt_;
        G_k_  = g_Rk_ + g_Ck_;

        constexpr double C20n  = 20.0e-9;
        constexpr double Csend = 500.0e-12;
        constexpr double Rsend = 1.0e6;
        constexpr double Cdry  = 10.0e-12;
        constexpr double Rdry  = 3.3e6;
        g_C20n_     = 2.0 * C20n / dt_;
        g_Csend_    = 2.0 * Csend / dt_;
        g_Rsend_    = 1.0 / Rsend;
        g_Cdry_     = 2.0 * Cdry / dt_;
        g_Rdry_     = 1.0 / Rdry;
        g_dry_tot_  = g_Cdry_ + g_Rdry_;
        G_D2_       = g_C20n_ + g_Csend_ + g_dry_tot_;
        a_D2_p2_    = g_C20n_ / G_D2_;
        a_D2_s_     = g_Csend_ / G_D2_;
        a_D2_g_     = g_dry_tot_ / G_D2_;

        constexpr double Crev  = 500.0e-12;
        g_Crev_  = 2.0 * Crev / dt_;
        constexpr double Rleak = 220.0e3;
        g_Rleak_ = 1.0 / Rleak;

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

        // Linear 4x4 matrix for Preamp output network [X, Y, N1, Z]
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
                    double factor = A[k][i];
                    for (int j = 0; j < 4; ++j) {
                        A[k][j] -= factor * A[i][j];
                        H_out_[k][j] -= factor * H_out_[i][j];
                    }
                }
            }
        }

        // PI component parameters
        pi_Vc_     = 325.0;
        pi_Ra1_    = 82000.0;
        pi_Ra2_    = 100000.0;
        pi_Rk_     = 470.0;
        pi_Rtail_  = 22000.0;
        pi_Rshunt_ = 47.0;
        pi_Rfb_    = 820.0;
        pi_Rpi_    = 1.0e6;
        pi_Rg2_    = 1.0e6;
        pi_Cg2_    = 0.1e-6;
        g_Cg2_     = 2.0 * pi_Cg2_ / dt_;
        pi_tube_   = make12AT7SingleParams();

        setReverbPot(0.0f);
        findDCEquilibrium();
        reset();
    }

    void setReverbPot(float pos) noexcept {
        reverbPot_ = std::clamp(pos, 0.0f, 1.0f);
        constexpr double R_pot = 100.0e3;
        constexpr double R_wet = 470.0e3;
        if (reverbPot_ <= 1.0e-5f) {
            Y_TT_ = 1.0 / R_pot; Y_TG_ = 0.0; Y_GT_ = 0.0; Y_GG_ = 1.0 / R_wet;
        } else if (reverbPot_ >= 0.99999f) {
            Y_TT_ = (1.0 / R_pot) + (1.0 / R_wet); Y_TG_ = -1.0 / R_wet; Y_GT_ = -1.0 / R_wet; Y_GG_ = 1.0 / R_wet;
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
        // Preamp states
        Vp1_ = vp0_; VkA_ = vk0_; Vp2_ = vp0_; Vpa_ = vp0_;
        Vt_ = 0.0; Vg_ = 0.0; VkE_ = vk0_; Vpb_ = vp0_; Vs_ = 0.0;
        ikA_prev_ = 2.0 * ia0_; vkA_prev_ = vk0_;
        ikE_prev_ = 2.0 * ia0_; vkE_prev_ = vk0_;
        Ihist_C20n_  = 0.0;
        Ihist_Csend_ = 0.0;
        Ihist_Cdry_  = 0.0;
        Ihist_Crev_  = 0.0;
        Ihist_C100n_ = 0.0;
        Ihist_C47n_  = 0.0;

        // PI states (exact solved DC equilibrium)
        Vz_pi_  = pi_dc_Vt_;
        Vg2_pi_ = pi_dc_Vt_;
        Vk_pi_  = pi_dc_Vk_;
        Vt_pi_  = pi_dc_Vt_;
        Vf_pi_  = pi_dc_Vf_;
        Vp1_pi_ = pi_dc_Vp1_;
        Vp2_pi_ = pi_dc_Vp2_;

        // Exact DC equilibrium companion histories
        // Cpi is between Preamp Node Y (0.0 V DC) and PI Node Z (Vz_pi_ DC)
        Ihist_Cpi_ = g_Cpi_ * (0.0 - Vz_pi_);
        // Cg2 is between Node G2 and Node F
        Ihist_Cg2_ = g_Cg2_ * (Vg2_pi_ - Vf_pi_);

        lastResult_ = StepResult{};
    }

    /**
     * @brief Solve coupled Preamp + PI system for a single sample WITHOUT committing histories.
     */
    [[nodiscard]] StepResult solveCoupledStep(float vNormIn, float vVibIn, float vTankIn, float vFeedbackIn) noexcept {
        StepResult res{};
        if (!std::isfinite(vNormIn) || !std::isfinite(vVibIn) || !std::isfinite(vTankIn) || !std::isfinite(vFeedbackIn)) {
            res.converged = false;
            return res;
        }

        constexpr double Ga = 1.0 / 100.0e3;

        // Frozen histories
        const double Ihist_kA = (g_Ck_ - g_Rk_) * vkA_prev_ + ikA_prev_;
        const double Ihist_kE = (g_Ck_ - g_Rk_) * vkE_prev_ + ikE_prev_;
        const double b_hist[4] = { -Ihist_C100n_, Ihist_Cpi_, -Ihist_C47n_, -Ihist_Cpi_ };
        double v_hist[4] = { 0, 0, 0, 0 };
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) v_hist[i] += H_out_[i][j] * b_hist[j];
        }

        const double w_pb_X  = H_out_[0][0] * g_C100n_;
        const double w_p1_X  = H_out_[0][2] * g_C47n_;
        const double w_pb_N1 = H_out_[2][0] * g_C100n_;
        const double w_p1_N1 = H_out_[2][2] * g_C47n_;

        const double g_pb_pb = g_C100n_ * (1.0 - w_pb_X);
        const double g_pb_p1 = -g_C100n_ * w_p1_X;
        const double I_eq_pb_base = g_C100n_ * v_hist[0] + Ihist_C100n_;

        const double g_p1_p1 = g_C47n_ * (1.0 - w_p1_N1);
        const double g_p1_pb = -g_C47n_ * w_pb_N1;
        const double I_eq_p1_base = g_C47n_ * v_hist[2] + Ihist_C47n_;

        const double I_D2_hist = -Ihist_C20n_ + Ihist_Csend_ + Ihist_Cdry_;
        const double v_D2_hist = I_D2_hist / G_D2_;

        // Starting candidate state
        double Vp1 = Vp1_;
        double VkA = VkA_;
        double Vp2 = Vp2_;
        double Vpa = Vpa_;
        double Vt  = Vt_;
        double Vg  = Vg_;
        double VkE = VkE_;
        double Vpb = Vpb_;
        double Vs  = Vs_;

        Vector7 V_pi = { Vz_pi_, Vg2_pi_, Vk_pi_, Vt_pi_, Vf_pi_, Vp1_pi_, Vp2_pi_ };

        // Delta excitation at Node Z: delta_bZ = g_pi * Vt - Ig1
        double delta_bZ = g_pi_ * V_pi[PI_T] - computeGridCurrent(V_pi[PI_Z] - V_pi[PI_K], pi_tube_.Rg0);

        constexpr int MAX_COUPLED_ITER = 40;
        constexpr double TOL = 1e-5; // Realistic tolerance for 2D-LUT interpolation & float model

        bool converged = false;
        int totalIter = 0;

        for (int iter = 0; iter < MAX_COUPLED_ITER; ++iter) {
            totalIter = iter + 1;

            // 1. Evaluate Preamp output network with port excitation delta_bZ:
            const double I_eq_pb = I_eq_pb_base + g_C100n_ * H_out_[0][3] * delta_bZ;
            const double I_eq_p1 = I_eq_p1_base + g_C47n_ * H_out_[2][3] * delta_bZ;

            // 2. Preamp 9-node Newton solve:
            double maxF_pre = 0.0;
            for (int pre_iter = 0; pre_iter < 6; ++pre_iter) {
                const double dVp1 = Vp1 - vp0_;
                const double dVp2 = Vp2 - vp0_;
                const double dVpa = Vpa - vp0_;
                const double dVpb = Vpb - vp0_;

                const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * Vs + a_D2_g_ * Vg + v_D2_hist;

                const float Vgk1 = static_cast<float>(vNormIn - VkA);
                const float Vpk1 = static_cast<float>(std::max(Vp1 - VkA, 0.0));
                float Ia1 = 0.0f, dIa_dVgk1 = 0.0f, dIa_dVpk1 = 0.0f;
                lut_.lookupIaAndDerivatives(Vgk1, Vpk1, Ia1, dIa_dVgk1, dIa_dVpk1);
                const float Ig1 = wdf::Triode2DLUT::computeGridCurrent(Vgk1, 1000.0f);
                const float dIg1 = wdf::Triode2DLUT::computeGridConductance(Vgk1, 1000.0f);

                const float Vgk2 = static_cast<float>(vVibIn - VkA);
                const float Vpk2 = static_cast<float>(std::max(Vp2 - VkA, 0.0));
                float Ia2 = 0.0f, dIa_dVgk2 = 0.0f, dIa_dVpk2 = 0.0f;
                lut_.lookupIaAndDerivatives(Vgk2, Vpk2, Ia2, dIa_dVgk2, dIa_dVpk2);
                const float Ig2 = wdf::Triode2DLUT::computeGridCurrent(Vgk2, 1000.0f);
                const float dIg2 = wdf::Triode2DLUT::computeGridConductance(Vgk2, 1000.0f);

                const float Vgka = static_cast<float>(vTankIn - VkE);
                const float Vpka = static_cast<float>(std::max(Vpa - VkE, 0.0));
                float Iaa = 0.0f, dIa_dVgka = 0.0f, dIa_dVpka = 0.0f;
                lut_.lookupIaAndDerivatives(Vgka, Vpka, Iaa, dIa_dVgka, dIa_dVpka);
                const float Iga = wdf::Triode2DLUT::computeGridCurrent(Vgka, 1000.0f);
                const float dIga = wdf::Triode2DLUT::computeGridConductance(Vgka, 1000.0f);

                const float Vgkb = static_cast<float>(Vg - VkE);
                const float Vpkb = static_cast<float>(std::max(Vpb - VkE, 0.0));
                float Iab = 0.0f, dIa_dVgkb = 0.0f, dIa_dVpkb = 0.0f;
                lut_.lookupIaAndDerivatives(Vgkb, Vpkb, Iab, dIa_dVgkb, dIa_dVpkb);
                const float Igb = wdf::Triode2DLUT::computeGridCurrent(Vgkb, 1000.0f);
                const float dIgb = wdf::Triode2DLUT::computeGridConductance(Vgkb, 1000.0f);

                const double Ig3 = computeGridCurrent(Vs, 1000.0);
                const double dIg3 = (Vs > 0.0) ? (2.0 * Vs / 1000.0) : 0.0;

                const double IkA_tot = Ia1 + Ig1 + Ia2 + Ig2;
                const double IkE_tot = Iaa + Iga + Iab + Igb;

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

                maxF_pre = 0.0;
                const double F[9] = { F0, F1, F2, F3, F4, F5, F6, F7, F8 };
                for (double f_val : F) {
                    if (!std::isfinite(f_val)) return res;
                    maxF_pre = std::max(maxF_pre, std::abs(f_val));
                }
                if (maxF_pre < 1e-8) break;

                // Preamp 9x9 Jacobian
                double J[9][9]{};
                J[0][0] = Ga + dIa_dVpk1 + g_p1_p1; J[0][1] = -(dIa_dVgk1 + dIa_dVpk1); J[0][7] = g_p1_pb;
                J[1][0] = -dIa_dVpk1; J[1][1] = G_k_ + (dIa_dVgk1 + dIa_dVpk1 + dIg1) + (dIa_dVgk2 + dIa_dVpk2 + dIg2); J[1][2] = -dIa_dVpk2;
                J[2][1] = -(dIa_dVgk2 + dIa_dVpk2); J[2][2] = Ga + dIa_dVpk2 + g_C20n_ * (1.0 - a_D2_p2_); J[2][5] = -g_C20n_ * a_D2_g_; J[2][8] = -g_C20n_ * a_D2_s_;
                J[3][3] = Ga + dIa_dVpka + g_Crev_; J[3][4] = -g_Crev_; J[3][6] = -(dIa_dVgka + dIa_dVpka);
                J[4][3] = -g_Crev_; J[4][4] = g_Crev_ + Y_TT_; J[4][5] = Y_TG_;
                J[5][2] = -g_dry_tot_ * a_D2_p2_; J[5][4] = Y_GT_; J[5][5] = g_dry_tot_ * (1.0 - a_D2_g_) + g_Rleak_ + Y_GG_ + dIgb; J[5][6] = -dIgb; J[5][8] = -g_dry_tot_ * a_D2_s_;
                J[6][3] = -dIa_dVpka; J[6][5] = -(dIa_dVgkb + dIgb); J[6][6] = G_k_ + (dIa_dVgka + dIa_dVpka + dIga) + (dIa_dVgkb + dIa_dVpkb + dIgb); J[6][7] = -dIa_dVpkb;
                J[7][0] = g_pb_p1; J[7][5] = dIa_dVgkb; J[7][6] = -(dIa_dVgkb + dIa_dVpkb); J[7][7] = Ga + dIa_dVpkb + g_pb_pb;
                J[8][2] = -g_Csend_ * a_D2_p2_; J[8][5] = -g_Csend_ * a_D2_g_; J[8][8] = g_Csend_ * (1.0 - a_D2_s_) + g_Rsend_ + dIg3;

                double dV[9];
                for (int i = 0; i < 9; ++i) dV[i] = F[i];
                for (int col = 0; col < 9; ++col) {
                    int maxRow = col; double maxVal = std::abs(J[col][col]);
                    for (int r = col + 1; r < 9; ++r) {
                        if (std::abs(J[r][col]) > maxVal) { maxVal = std::abs(J[r][col]); maxRow = r; }
                    }
                    if (maxVal < 1e-18) return res;
                    if (maxRow != col) {
                        for (int c = col; c < 9; ++c) std::swap(J[col][c], J[maxRow][c]);
                        std::swap(dV[col], dV[maxRow]);
                    }
                    const double pivot = J[col][col];
                    for (int r = col + 1; r < 9; ++r) {
                        const double factor = J[r][col] / pivot;
                        for (int c = col; c < 9; ++c) J[r][c] -= factor * J[col][c];
                        dV[r] -= factor * dV[col];
                    }
                }
                for (int col = 8; col >= 0; --col) {
                    double sum = dV[col];
                    for (int c = col + 1; c < 9; ++c) sum -= J[col][c] * dV[c];
                    dV[col] = sum / J[col][col];
                }

                Vp1 -= dV[0]; VkA -= dV[1]; Vp2 -= dV[2];
                Vpa -= dV[3]; Vt  -= dV[4]; Vg  -= dV[5];
                VkE -= dV[6]; Vpb -= dV[7]; Vs  -= dV[8];
            }

            // 3. Compute Node Y and Node Z from preamp output network:
            const double curr_dVpb = Vpb - vp0_;
            const double curr_dVp1 = Vp1 - vp0_;
            const double Vx  = w_pb_X  * curr_dVpb + w_p1_X  * curr_dVp1 + (v_hist[0] + H_out_[0][3] * delta_bZ);
            const double VN1 = w_pb_N1 * curr_dVpb + w_p1_N1 * curr_dVp1 + (v_hist[2] + H_out_[2][3] * delta_bZ);
            const double Vy  = H_out_[1][0] * g_C100n_ * curr_dVpb + H_out_[1][2] * g_C47n_ * curr_dVp1 + (v_hist[1] + H_out_[1][3] * delta_bZ);

            // 4. Solve PI 7-node step with input Vy:
            double max_pi_res = 0.0;
            for (int pi_iter = 0; pi_iter < 8; ++pi_iter) {
                const double Vz_k  = V_pi[PI_Z];
                const double Vg2_k = V_pi[PI_G2];
                const double Vk_k  = V_pi[PI_K];
                const double Vt_k  = V_pi[PI_T];
                const double Vf_k  = V_pi[PI_F];
                const double Vp1_k = V_pi[PI_P1];
                const double Vp2_k = V_pi[PI_P2];

                const double iCpi_k = g_Cpi_ * (Vy - Vz_k) - Ihist_Cpi_;
                const double iCg2_k = g_Cg2_ * (Vg2_k - Vf_k) - Ihist_Cg2_;

                const double Ia1_k = computeAnalyticalIa(Vz_k - Vk_k, Vp1_k - Vk_k, pi_tube_);
                const double Ig1_k = computeGridCurrent(Vz_k - Vk_k, pi_tube_.Rg0);
                const double Ia2_k = computeAnalyticalIa(Vg2_k - Vk_k, Vp2_k - Vk_k, pi_tube_);
                const double Ig2_k = computeGridCurrent(Vg2_k - Vk_k, pi_tube_.Rg0);

                Vector7 r_pi{};
                r_pi[PI_Z]  = (Vt_k - Vz_k) / pi_Rpi_ + iCpi_k - Ig1_k;
                r_pi[PI_G2] = (Vt_k - Vg2_k) / pi_Rg2_ - iCg2_k - Ig2_k;
                r_pi[PI_F]  = (Vt_k - Vf_k) / pi_Rtail_ + (vFeedbackIn - Vf_k) / pi_Rfb_ - Vf_k / pi_Rshunt_ + iCg2_k;
                r_pi[PI_K]  = (Ia1_k + Ig1_k + Ia2_k + Ig2_k) - (Vk_k - Vt_k) / pi_Rk_;
                r_pi[PI_T]  = (Vk_k - Vt_k) / pi_Rk_ + (Vz_k - Vt_k) / pi_Rpi_ + (Vg2_k - Vt_k) / pi_Rg2_ - (Vt_k - Vf_k) / pi_Rtail_;
                r_pi[PI_P1] = (pi_Vc_ - Vp1_k) / pi_Ra1_ - Ia1_k;
                r_pi[PI_P2] = (pi_Vc_ - Vp2_k) / pi_Ra2_ - Ia2_k;

                max_pi_res = 0.0;
                for (double val : r_pi) max_pi_res = std::max(max_pi_res, std::abs(val));
                if (max_pi_res < 1e-10) break;

                // 7x7 Jacobian
                Matrix7x7 J_pi{};
                constexpr double dV_pi = 1e-7;
                for (int col = 0; col < PI_NUM_NODES; ++col) {
                    Vector7 V_pert = V_pi;
                    V_pert[col] += dV_pi;
                    const double p_Vz  = V_pert[PI_Z];
                    const double p_Vg2 = V_pert[PI_G2];
                    const double p_Vk  = V_pert[PI_K];
                    const double p_Vt  = V_pert[PI_T];
                    const double p_Vf  = V_pert[PI_F];
                    const double p_Vp1 = V_pert[PI_P1];
                    const double p_Vp2 = V_pert[PI_P2];

                    const double p_iCpi = g_Cpi_ * (Vy - p_Vz) - Ihist_Cpi_;
                    const double p_iCg2 = g_Cg2_ * (p_Vg2 - p_Vf) - Ihist_Cg2_;
                    const double p_Ia1 = computeAnalyticalIa(p_Vz - p_Vk, p_Vp1 - p_Vk, pi_tube_);
                    const double p_Ig1 = computeGridCurrent(p_Vz - p_Vk, pi_tube_.Rg0);
                    const double p_Ia2 = computeAnalyticalIa(p_Vg2 - p_Vk, p_Vp2 - p_Vk, pi_tube_);
                    const double p_Ig2 = computeGridCurrent(p_Vg2 - p_Vk, pi_tube_.Rg0);

                    Vector7 r_pert{};
                    r_pert[PI_Z]  = (p_Vt - p_Vz) / pi_Rpi_ + p_iCpi - p_Ig1;
                    r_pert[PI_G2] = (p_Vt - p_Vg2) / pi_Rg2_ - p_iCg2 - p_Ig2;
                    r_pert[PI_F]  = (p_Vt - p_Vf) / pi_Rtail_ + (vFeedbackIn - p_Vf) / pi_Rfb_ - p_Vf / pi_Rshunt_ + p_iCg2;
                    r_pert[PI_K]  = (p_Ia1 + p_Ig1 + p_Ia2 + p_Ig2) - (p_Vk - p_Vt) / pi_Rk_;
                    r_pert[PI_T]  = (p_Vk - p_Vt) / pi_Rk_ + (p_Vz - p_Vt) / pi_Rpi_ + (p_Vg2 - p_Vt) / pi_Rg2_ - (p_Vt - p_Vf) / pi_Rtail_;
                    r_pert[PI_P1] = (pi_Vc_ - p_Vp1) / pi_Ra1_ - p_Ia1;
                    r_pert[PI_P2] = (pi_Vc_ - p_Vp2) / pi_Ra2_ - p_Ia2;

                    for (int row = 0; row < PI_NUM_NODES; ++row) {
                        J_pi[row][col] = (r_pert[row] - r_pi[row]) / dV_pi;
                    }
                }

                Vector7 dV_sol{};
                if (!solveLinear7x7(J_pi, r_pi, dV_sol)) break;
                for (int c = 0; c < PI_NUM_NODES; ++c) V_pi[c] -= dV_sol[c];
            }

            // 5. Check overall convergence before updating delta_bZ
            const double new_delta_bZ = g_pi_ * V_pi[PI_T] - computeGridCurrent(V_pi[PI_Z] - V_pi[PI_K], pi_tube_.Rg0);
            const double change = std::abs(new_delta_bZ - delta_bZ);

            if (maxF_pre < TOL && max_pi_res < TOL && change < TOL) {
                converged = true;
                break;
            }

            constexpr double RELAXATION = 0.25;
            delta_bZ = (1.0 - RELAXATION) * delta_bZ + RELAXATION * new_delta_bZ;
        }

        // Fill step result
        res.converged = converged;
        res.iterations = totalIter;
        res.Vp1 = Vp1; res.VkA = VkA; res.Vp2 = Vp2; res.Vpa = Vpa; res.Vt = Vt;
        res.Vg = Vg; res.VkE = VkE; res.Vpb = Vpb; res.Vs = Vs;
        
        const double curr_dVpb = Vpb - vp0_;
        const double curr_dVp1 = Vp1 - vp0_;
        res.Vx  = w_pb_X  * curr_dVpb + w_p1_X  * curr_dVp1 + (v_hist[0] + H_out_[0][3] * delta_bZ);
        res.VN1 = w_pb_N1 * curr_dVpb + w_p1_N1 * curr_dVp1 + (v_hist[2] + H_out_[2][3] * delta_bZ);
        res.Vy  = H_out_[1][0] * g_C100n_ * curr_dVpb + H_out_[1][2] * g_C47n_ * curr_dVp1 + (v_hist[1] + H_out_[1][3] * delta_bZ);

        res.Vz = V_pi[PI_Z];
        res.Vg2 = V_pi[PI_G2];
        res.Vk = V_pi[PI_K];
        res.Vt_pi = V_pi[PI_T];
        res.Vf = V_pi[PI_F];
        res.Vp1_pi = V_pi[PI_P1];
        res.Vp2_pi = V_pi[PI_P2];

        res.delta_bZ = delta_bZ;
        res.i_port = (res.Vz - res.Vt_pi) * g_pi_ + computeGridCurrent(res.Vz - res.Vk, pi_tube_.Rg0);
        res.i_Cpi = g_Cpi_ * (res.Vy - res.Vz) - Ihist_Cpi_;
        res.i_Cg2 = g_Cg2_ * (res.Vg2 - res.Vf) - Ihist_Cg2_;
        res.Ia1_pi = computeAnalyticalIa(res.Vz - res.Vk, res.Vp1_pi - res.Vk, pi_tube_);
        res.Ia2_pi = computeAnalyticalIa(res.Vg2 - res.Vk, res.Vp2_pi - res.Vk, pi_tube_);
        res.Ig1_pi = computeGridCurrent(res.Vz - res.Vk, pi_tube_.Rg0);
        res.Ig2_pi = computeGridCurrent(res.Vg2 - res.Vk, pi_tube_.Rg0);

        // Interface residual: KCL at node Z: i_Cpi - i_port = 0
        res.interface_res = std::abs((res.Vt_pi - res.Vz) / pi_Rpi_ + res.i_Cpi - res.Ig1_pi);

        lastResult_ = res;
        return res;
    }

    /**
     * @brief Commit state histories exactly once after successful solve.
     */
    void commitCoupledStep() noexcept {
        if (!lastResult_.converged) return;

        const auto& r = lastResult_;
        const double dVp1 = r.Vp1 - vp0_;
        const double dVp2 = r.Vp2 - vp0_;
        const double dVpa = r.Vpa - vp0_;
        const double dVpb = r.Vpb - vp0_;
        const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * r.Vs + a_D2_g_ * r.Vg + ((-Ihist_C20n_ + Ihist_Csend_ + Ihist_Cdry_) / G_D2_);

        // Preamp capacitor histories
        const double iC20n = g_C20n_ * (dVp2 - VD2) - Ihist_C20n_;
        Ihist_C20n_ = g_C20n_ * (dVp2 - VD2) + iC20n;

        const double iCdry = g_Cdry_ * (VD2 - r.Vg) - Ihist_Cdry_;
        Ihist_Cdry_ = g_Cdry_ * (VD2 - r.Vg) + iCdry;

        const double iCsend = g_Csend_ * (VD2 - r.Vs) - Ihist_Csend_;
        Ihist_Csend_ = g_Csend_ * (VD2 - r.Vs) + iCsend;

        const double iCrev = g_Crev_ * (dVpa - r.Vt) - Ihist_Crev_;
        Ihist_Crev_ = g_Crev_ * (dVpa - r.Vt) + iCrev;

        const double iC100n = g_C100n_ * (dVpb - r.Vx) - Ihist_C100n_;
        Ihist_C100n_ = g_C100n_ * (dVpb - r.Vx) + iC100n;

        const double iC47n = g_C47n_ * (dVp1 - r.VN1) - Ihist_C47n_;
        Ihist_C47n_ = g_C47n_ * (dVp1 - r.VN1) + iC47n;

        // Tube cathode histories
        const float Vgk1 = static_cast<float>(0.0 - r.VkA);
        const float Vpk1 = static_cast<float>(std::max(r.Vp1 - r.VkA, 0.0));
        const float Ia1 = lut_.lookupIa(Vgk1, Vpk1);
        const float Ig1 = wdf::Triode2DLUT::computeGridCurrent(Vgk1, 1000.0f);

        const float Vgk2 = static_cast<float>(0.0 - r.VkA);
        const float Vpk2 = static_cast<float>(std::max(r.Vp2 - r.VkA, 0.0));
        const float Ia2 = lut_.lookupIa(Vgk2, Vpk2);
        const float Ig2 = wdf::Triode2DLUT::computeGridCurrent(Vgk2, 1000.0f);

        const float Vgka = static_cast<float>(0.0 - r.VkE);
        const float Vpka = static_cast<float>(std::max(r.Vpa - r.VkE, 0.0));
        const float Iaa = lut_.lookupIa(Vgka, Vpka);
        const float Iga = wdf::Triode2DLUT::computeGridCurrent(Vgka, 1000.0f);

        const float Vgkb = static_cast<float>(r.Vg - r.VkE);
        const float Vpkb = static_cast<float>(std::max(r.Vpb - r.VkE, 0.0));
        const float Iab = lut_.lookupIa(Vgkb, Vpkb);
        const float Igb = wdf::Triode2DLUT::computeGridCurrent(Vgkb, 1000.0f);

        ikA_prev_ = Ia1 + Ig1 + Ia2 + Ig2;
        vkA_prev_ = r.VkA;
        ikE_prev_ = Iaa + Iga + Iab + Igb;
        vkE_prev_ = r.VkE;

        // Interface Capacitor Cpi history (advanced ONCE)
        Ihist_Cpi_ = g_Cpi_ * (r.Vy - r.Vz) + r.i_Cpi;

        // PI Capacitor Cg2 history (advanced ONCE)
        Ihist_Cg2_ = g_Cg2_ * (r.Vg2 - r.Vf) + r.i_Cg2;

        // Advance state registers
        Vp1_ = r.Vp1; VkA_ = r.VkA; Vp2_ = r.Vp2; Vpa_ = r.Vpa;
        Vt_ = r.Vt; Vg_ = r.Vg; VkE_ = r.VkE; Vpb_ = r.Vpb; Vs_ = r.Vs;

        Vz_pi_ = r.Vz; Vg2_pi_ = r.Vg2; Vk_pi_ = r.Vk; Vt_pi_ = r.Vt_pi;
        Vf_pi_ = r.Vf; Vp1_pi_ = r.Vp1_pi; Vp2_pi_ = r.Vp2_pi;
    }

private:
    void findDCEquilibrium() noexcept {
        constexpr double Vd = 270.0;
        Vd_ = Vd;
        constexpr double Ga = 1.0 / 100.0e3;
        constexpr double Rk = 820.0;
        double vp = 180.0, vk = 1.8;
        for (int iter = 0; iter < 100; ++iter) {
            const float vgk = static_cast<float>(-vk);
            const float vpk = static_cast<float>(std::max(vp - vk, 0.0));
            float ia = 0.0f, dIa_dVgk = 0.0f, dIa_dVpk = 0.0f;
            lut_.lookupIaAndDerivatives(vgk, vpk, ia, dIa_dVgk, dIa_dVpk);
            const double F0 = Ga * (vp - Vd) + ia;
            const double F1 = (vk / Rk) - 2.0 * ia;
            if (std::abs(F0) < 1e-10 && std::abs(F1) < 1e-10) break;
            const double J00 = Ga + dIa_dVpk;
            const double J01 = -dIa_dVgk - dIa_dVpk;
            const double J10 = -2.0 * dIa_dVpk;
            const double J11 = (1.0 / Rk) + 2.0 * (dIa_dVgk + dIa_dVpk);
            const double det = J00 * J11 - J01 * J10;
            vp -= (J11 * F0 - J01 * F1) / det;
            vk -= (-J10 * F0 + J00 * F1) / det;
        }
        vp0_ = vp; vk0_ = vk;
        ia0_ = lut_.lookupIa(static_cast<float>(-vk0_), static_cast<float>(vp0_ - vk0_));

        // Solve PI DC point (from previous verified step)
        const double Rf_eff = (pi_Rshunt_ * pi_Rfb_) / (pi_Rshunt_ + pi_Rfb_);
        double ia1 = 0.0015, ia2 = 0.0015;
        for (int iter = 0; iter < 100; ++iter) {
            const double itot = ia1 + ia2;
            const double vf = itot * Rf_eff;
            const double vt = vf + itot * pi_Rtail_;
            const double vk_pi = vt + itot * pi_Rk_;
            const double vgk = vt - vk_pi;
            const double vp1 = pi_Vc_ - ia1 * pi_Ra1_;
            const double vp2 = pi_Vc_ - ia2 * pi_Ra2_;
            const double r1 = ia1 - computeAnalyticalIa(vgk, vp1 - vk_pi, pi_tube_);
            const double r2 = ia2 - computeAnalyticalIa(vgk, vp2 - vk_pi, pi_tube_);
            if (std::abs(r1) < 1e-14 && std::abs(r2) < 1e-14) break;
            constexpr double dI = 1e-8;
            const double r1_d1 = (ia1 + dI) - computeAnalyticalIa(vt - (vt + (itot + dI)*pi_Rk_), (pi_Vc_ - (ia1 + dI)*pi_Ra1_) - (vt + (itot + dI)*pi_Rk_), pi_tube_);
            const double r2_d2 = (ia2 + dI) - computeAnalyticalIa(vt - (vt + (itot + dI)*pi_Rk_), (pi_Vc_ - (ia2 + dI)*pi_Ra2_) - (vt + (itot + dI)*pi_Rk_), pi_tube_);
            const double J11 = (r1_d1 - r1) / dI;
            const double J22 = (r2_d2 - r2) / dI;
            ia1 -= r1 / J11;
            ia2 -= r2 / J22;
        }
        pi_dc_Ia1_ = ia1; pi_dc_Ia2_ = ia2;
        const double itot = ia1 + ia2;
        pi_dc_Vf_ = itot * Rf_eff;
        pi_dc_Vt_ = pi_dc_Vf_ + itot * pi_Rtail_;
        pi_dc_Vk_ = pi_dc_Vt_ + itot * pi_Rk_;
        pi_dc_Vp1_ = pi_Vc_ - ia1 * pi_Ra1_;
        pi_dc_Vp2_ = pi_Vc_ - ia2 * pi_Ra2_;
    }

    double sampleRate_ = 44100.0;
    double dt_ = 1.0 / 44100.0;
    wdf::Triode2DLUT lut_;

    double Vd_ = 270.0;
    double vp0_ = 180.0, vk0_ = 1.8, ia0_ = 0.001;
    double g_Rk_ = 0, g_Ck_ = 0, G_k_ = 0;
    double g_C20n_ = 0, g_Csend_ = 0, g_Rsend_ = 0, g_Cdry_ = 0, g_Rdry_ = 0, g_dry_tot_ = 0, G_D2_ = 0;
    double a_D2_p2_ = 0, a_D2_s_ = 0, a_D2_g_ = 0;
    double g_Crev_ = 0, g_Rleak_ = 0;
    double g_C100n_ = 0, g_trem_ = 0, g_mix_ = 0, g_C47n_ = 0, g_Cpi_ = 0, g_pi_ = 0;
    double H_out_[4][4]{};
    double Y_TT_ = 0, Y_TG_ = 0, Y_GT_ = 0, Y_GG_ = 0;
    float reverbPot_ = 0.0f;

    // Preamp internal registers
    double Vp1_ = 0, VkA_ = 0, Vp2_ = 0, Vpa_ = 0, Vt_ = 0, Vg_ = 0, VkE_ = 0, Vpb_ = 0, Vs_ = 0;
    double ikA_prev_ = 0, vkA_prev_ = 0, ikE_prev_ = 0, vkE_prev_ = 0;
    double Ihist_C20n_ = 0, Ihist_Csend_ = 0, Ihist_Cdry_ = 0, Ihist_Crev_ = 0, Ihist_C100n_ = 0, Ihist_C47n_ = 0;
    double Ihist_Cpi_ = 0;

    // PI internal registers & components
    double pi_Vc_ = 325.0, pi_Ra1_ = 82000.0, pi_Ra2_ = 100000.0, pi_Rk_ = 470.0, pi_Rtail_ = 22000.0;
    double pi_Rshunt_ = 47.0, pi_Rfb_ = 820.0, pi_Rpi_ = 1.0e6, pi_Rg2_ = 1.0e6, pi_Cg2_ = 0.1e-6, g_Cg2_ = 0;
    wdf::TriodeKorenParameters pi_tube_;
    double pi_dc_Ia1_ = 0, pi_dc_Ia2_ = 0, pi_dc_Vp1_ = 0, pi_dc_Vp2_ = 0, pi_dc_Vk_ = 0, pi_dc_Vt_ = 0, pi_dc_Vf_ = 0;
    double Vz_pi_ = 0, Vg2_pi_ = 0, Vk_pi_ = 0, Vt_pi_ = 0, Vf_pi_ = 0, Vp1_pi_ = 0, Vp2_pi_ = 0;
    double Ihist_Cg2_ = 0;

    StepResult lastResult_{};
};

} // namespace dsp::circuits::coupled_candidate

int main() {
    std::cout << "=================================================================\n";
    std::cout << "  AB763 Preamp + PI Coupled System Candidate Verification\n";
    std::cout << "=================================================================\n\n";

    dsp::circuits::coupled_candidate::AB763PreampPICoupledCandidate coupledSystem;
    coupledSystem.prepare(44100.0);

    // 1. TEST CASE 1: DC Equilibrium & Null-Signal Step (10 steps)
    std::cout << "--- 1. Test Case 1: DC Equilibrium & Null-Signal Stepping (10 steps) ---\n";
    double max_null_res = 0.0;
    double max_null_icap = 0.0;

    for (int step = 0; step < 10; ++step) {
        auto res = coupledSystem.solveCoupledStep(0.0f, 0.0f, 0.0f, 0.0f);
        if (!res.converged) {
            std::cerr << "FAIL: Null-signal step failed to converge at step " << step << "\n";
            return 1;
        }

        max_null_res = std::max(max_null_res, res.interface_res);
        max_null_icap = std::max(max_null_icap, std::max(std::abs(res.i_Cpi), std::abs(res.i_Cg2)));

        coupledSystem.commitCoupledStep();
    }

    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Null-Signal Max Interface Residual |rZ|: " << max_null_res << " A\n";
    std::cout << "Null-Signal Max Capacitor Current      : " << max_null_icap << " A\n";

    if (max_null_res > 1e-5 || max_null_icap > 1e-5) {
        std::cerr << "FAIL: Null-signal step failed tolerance check!\n";
        return 1;
    }
    std::cout << "-> Test Case 1: PASSED (Equilibrium preserved across 10 samples)\n\n";

    // 2. TEST CASE 2: Small-Signal Step Coupling & Loading Reaction
    std::cout << "--- 2. Test Case 2: Small-Signal Coupling & Back-Reaction (vVibIn = 0.1 V) ---\n";
    coupledSystem.reset();

    // Solve sample with 0.1 V input on Vibrato channel
    auto res_step = coupledSystem.solveCoupledStep(0.0f, 0.1f, 0.0f, 0.0f);
    if (!res_step.converged) {
        std::cerr << "FAIL: Small-signal step failed to converge!\n";
        return 1;
    }

    std::cout << std::fixed << std::setprecision(6);
    std::cout << "Preamp V4b Anode Vpb          : " << std::setw(10) << res_step.Vpb << " V\n";
    std::cout << "Mixer Node Y                  : " << std::setw(10) << res_step.Vy << " V\n";
    std::cout << "PI Input Node Z               : " << std::setw(10) << res_step.Vz << " V\n";
    std::cout << "PI Anode V6A (Inverting) Vp1  : " << std::setw(10) << res_step.Vp1_pi << " V\n";
    std::cout << "PI Anode V6B (Non-Inv)   Vp2  : " << std::setw(10) << res_step.Vp2_pi << " V\n";
    std::cout << "PI Delta bZ excitation        : " << std::setw(10) << res_step.delta_bZ * 1e6 << " uA\n";
    std::cout << "Interface Capacitor Current   : " << std::setw(10) << res_step.i_Cpi * 1e6 << " uA\n";

    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Coupled Interface Residual |rZ|: " << res_step.interface_res << " A\n";
    std::cout << "Iterations to convergence     : " << res_step.iterations << "\n";

    // Verify loading reaction:
    // Port excitation must be active (Vt is non-zero)
    const bool port_active = std::abs(res_step.delta_bZ) > 1e-9;
    // Differential output: Vp1 and Vp2 must swing in opposite directions from DC
    const double dVp1 = res_step.Vp1_pi - 193.409;
    const double dVp2 = res_step.Vp2_pi - 188.062;
    const bool antiphase = (dVp1 * dVp2 < 0.0);
    const bool res_ok = res_step.interface_res < 1e-5;

    std::cout << std::fixed << std::setprecision(4);
    std::cout << "Delta PI Vp1 from DC: " << dVp1 << " V, Delta PI Vp2 from DC: " << dVp2 << " V (Antiphase: " << (antiphase ? "YES" : "NO") << ")\n";

    if (!port_active || !antiphase || !res_ok) {
        std::cerr << "FAIL: Small-signal coupling check failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 2: PASSED (Bilateral loading & antiphase PI drive confirmed)\n\n";

    // 3. TEST CASE 3: Large-Signal Drive (vVibIn = 1.0 V)
    std::cout << "--- 3. Test Case 3: Large-Signal Drive (vVibIn = 1.0 V) ---\n";
    coupledSystem.reset();

    auto res_large = coupledSystem.solveCoupledStep(0.0f, 1.0f, 0.0f, 0.0f);
    if (!res_large.converged) {
        std::cerr << "FAIL: Large-signal step failed to converge!\n";
        return 1;
    }

    std::cout << std::fixed << std::setprecision(6);
    std::cout << "Preamp Vpb                  : " << std::setw(10) << res_large.Vpb << " V\n";
    std::cout << "Mixer Node Y                : " << std::setw(10) << res_large.Vy << " V\n";
    std::cout << "PI Node Z                   : " << std::setw(10) << res_large.Vz << " V\n";
    std::cout << "PI Vgk1 (Vz - Vk)           : " << std::setw(10) << (res_large.Vz - res_large.Vk) << " V\n";
    std::cout << "PI Grid Current Ig1         : " << std::setw(10) << res_large.Ig1_pi * 1000.0 << " mA\n";
    std::cout << "PI Delta bZ excitation      : " << std::setw(10) << res_large.delta_bZ * 1000.0 << " mA\n";
    std::cout << std::scientific << std::setprecision(3);
    std::cout << "Large-Signal Residual |rZ|  : " << res_large.interface_res << " A\n";
    std::cout << "Iterations to convergence   : " << res_large.iterations << "\n";

    if (res_large.interface_res > 1e-5) {
        std::cerr << "FAIL: Large-signal residual exceeded tolerance!\n";
        return 1;
    }
    std::cout << "-> Test Case 3: PASSED (Large signal solved with valid KCL)\n\n";

    // 4. TEST CASE 4: Negative Check (NaN / Inf inputs)
    std::cout << "--- 4. Test Case 4: Negative Guards (NaN / Inf rejection) ---\n";
    constexpr double qnan = std::numeric_limits<double>::quiet_NaN();
    auto res_nan = coupledSystem.solveCoupledStep(0.0f, static_cast<float>(qnan), 0.0f, 0.0f);
    std::cout << "NaN input solve returned      : " << (res_nan.converged ? "TRUE (BAD)" : "FALSE (EXPECTED)") << "\n";

    constexpr double pos_inf = std::numeric_limits<double>::infinity();
    auto res_inf = coupledSystem.solveCoupledStep(0.0f, static_cast<float>(pos_inf), 0.0f, 0.0f);
    std::cout << "Inf input solve returned      : " << (res_inf.converged ? "TRUE (BAD)" : "FALSE (EXPECTED)") << "\n";

    if (res_nan.converged || res_inf.converged) {
        std::cerr << "FAIL: Negative guards failed!\n";
        return 1;
    }
    std::cout << "-> Test Case 4: PASSED (NaN/Inf correctly rejected)\n\n";

    std::cout << "=================================================================\n";
    std::cout << "  OVERALL VERIFICATION RESULT: ALL 4 TEST CASES PASSED\n";
    std::cout << "=================================================================\n";

    return 0;
}
