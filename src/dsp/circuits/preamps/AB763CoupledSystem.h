#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/wdf/TriodeKorenSmooth.h"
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
 *  - Newton-Raphson solver that runs until it has converged (plateStep() keeps it from cycling at the plate cut-off kink): 2-4 iterations for small signals, up to about 15 with V2b driven into saturation. Samples that still miss the tolerance are counted (getFailures()). Zero-heap in audio path, noexcept.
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

        Vd_ = nominalVd_;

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

        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) H0_[i][j] = H_out_[i][j];
        nodeXG_ = g_trem_;

        setReverbPot(reverbPot_);
        findDCEquilibrium();

        // TR4 (125A20B, N = 53.385) feeding the 4AB3C1B input coil (issue #32): the primary sees
        // its 1.5k copper resistance, the 25 H magnetizing inductance and, in parallel, the
        // reflected input coil (0.81 Ohm, 1.27 mH; 8 Ohm at 1 kHz) as a series R-L branch.
        const double dt = 1.0 / sampleRate_;
        constexpr double Lm = 25.0;
        constexpr double N2 = kTR4Turns * kTR4Turns;
        default_R_dc_ = 1500.0;
        default_gm_ = dt / (1.5 * Lm);
        coilR_ = N2 * kCoilR;
        coilZL_ = 1.5 * N2 * kCoilL / dt;
        coilG_ = 1.0 / (coilR_ + coilZL_);
        default_G_ac_ = default_gm_ + coilG_;
        default_R_ac_ = 1.0 / default_G_ac_;
        default_R_th_ = default_R_dc_ + default_R_ac_;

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
        vz_ = 0.0;
        havePrevious_ = false;
        outX_ = outY_ = outN1_ = outZ_ = outDVpb_ = outDVp1_ = 0.0;
        vOutSend_ = 0.0f;
        // Driver quiescent point at the present node B (otherwise the first samples settle
        // from the stage's construction value and kick the tank).
        defaultDriverStage_.setSupplyVoltage(static_cast<float>(default_Vb_));
        defaultDriverStage_.reset();

        const float ia0 = defaultDriverStage_.getDCAnodeCurrent();
        default_im_ = default_im1_ = ia0;
        default_Ihist_m_ = ia0;
        coilI_ = coilI1_ = coilJ_ = 0.0;
        updateDefaultDriverTheveninSource();
    }

    /**
     * Newton step of a plate-cathode voltage. Below 0 V a triode carries no current and has no
     * slope, right above it the current rises steeply: a plain step from either side jumps across
     * the solution, and with a fixed step limit the iteration cycles between cut-off and a far-off
     * plate voltage. So a plate leaves cut-off at @p entry (a quarter of it at each further
     * visit) and comes down to the kink by a factor of four per step at most.
     */
    [[nodiscard]] static double plateStep(double from, double to, double& entry) noexcept {
        if (from <= 0.0) {
            if (to <= entry) return to;
            const double start = entry;
            entry *= 0.25;
            return start;
        }
        if (from > 1.0e-3 && to < 0.25 * from) return 0.25 * from;
        return std::min(to, from + 25.0);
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
        // (A PI-side current into node Z is added afterwards, see commitOutputNetwork.)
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

        // Newton start: linear prediction from the last two accepted samples
        // (only the starting point; convergence criteria are unchanged).
        const double pw = havePrevious_ ? 1.0 : 0.0;
        double Vp1 = Vp1_ + pw * (Vp1_ - prev_[0]);
        double VkA = VkA_ + pw * (VkA_ - prev_[1]);
        double Vp2 = Vp2_ + pw * (Vp2_ - prev_[2]);
        double Vpa = Vpa_ + pw * (Vpa_ - prev_[3]);
        double Vt  = Vt_  + pw * (Vt_  - prev_[4]);
        double Vg  = Vg_  + pw * (Vg_  - prev_[5]);
        double VkE = VkE_ + pw * (VkE_ - prev_[6]);
        double Vpb = Vpb_ + pw * (Vpb_ - prev_[7]);
        double Vs  = Vs_  + pw * (Vs_  - prev_[8]);

        const double Vg1 = vNormIn;
        const double Vg2 = vVibIn;
        const double Vga = vTankIn;

        lastIterations_ = 0;
        // Cathode currents at the last evaluated point; reused below when the
        // loop stops on the residual test (the state did not move after it).
        double evalIkA = 0.0, evalIkE = 0.0;
        bool evaluatedAtFinal = false, converged = false;
        double entry[4] = {1.0, 1.0, 1.0, 1.0};   // see plateStep()
        for (int iter = 0; iter < kMaxIterations; ++iter) {
            ++lastIterations_;
            const double dVp1 = Vp1 - vp0_;
            const double dVp2 = Vp2 - vp0_;
            const double dVpa = Vpa - vp0_;
            const double dVpb = Vpb - vp0_;

            const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * Vs + a_D2_g_ * Vg + v_D2_hist;

            // V1b:
            const double Vgk1 = Vg1 - VkA;
            const double Vpk1 = std::max(Vp1 - VkA, 0.0);
            double Ia1 = 0.0, dIa_dVgk1 = 0.0, dIa_dVpk1 = 0.0;
            tube_.eval(Vgk1, Vpk1, Ia1, dIa_dVgk1, dIa_dVpk1);
            const double Ig1 = gridCurrent(Vgk1);
            const double dIg1 = gridConductance(Vgk1);

            // V2b:
            const double Vgk2 = Vg2 - VkA;
            const double Vpk2 = std::max(Vp2 - VkA, 0.0);
            double Ia2 = 0.0, dIa_dVgk2 = 0.0, dIa_dVpk2 = 0.0;
            tube_.eval(Vgk2, Vpk2, Ia2, dIa_dVgk2, dIa_dVpk2);
            const double Ig2 = gridCurrent(Vgk2);
            const double dIg2 = gridConductance(Vgk2);

            // V4a:
            const double Vgka = Vga - VkE;
            const double Vpka = std::max(Vpa - VkE, 0.0);
            double Iaa = 0.0, dIa_dVgka = 0.0, dIa_dVpka = 0.0;
            tube_.eval(Vgka, Vpka, Iaa, dIa_dVgka, dIa_dVpka);
            const double Iga = gridCurrent(Vgka);
            const double dIga = gridConductance(Vgka);

            // V4b:
            const double Vgkb = Vg - VkE;
            const double Vpkb = std::max(Vpb - VkE, 0.0);
            double Iab = 0.0, dIa_dVgkb = 0.0, dIa_dVpkb = 0.0;
            tube_.eval(Vgkb, Vpkb, Iab, dIa_dVgkb, dIa_dVpkb);
            const double Igb = gridCurrent(Vgkb);
            const double dIgb = gridConductance(Vgkb);

            // V3 (12AT7 Reverb Driver, 2 triode sections in parallel):
            // Solves simultaneous internal cathode & plate operating point for current candidate Vs
            // Grid conduction needs Vs above the driver cathode (~6.6 V at idle,
            // 25u-bypassed, so it moves little within a sample). More than 1 V
            // below the last committed cathode voltage the grid current and its
            // slope are exactly zero, and the operating-point solve is skipped.
            double Ig3 = 0.0, dIg3 = 0.0;
            if (Vs > static_cast<double>(driverStage.getCathodeVoltage()) - 1.0) {
                driverStage.gridCurrentDouble(Vs, Ig3, dIg3);
            }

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

            // Residual floor: every KCL residual below 1 nA (0.1 mV across a
            // 100k plate resistor).
            if (iter > 0) {
                double maxF = 0.0;
                for (double r : F) maxF = std::max(maxF, std::abs(r));
                if (maxF < 1.0e-9) { evalIkA = IkA_tot; evalIkE = IkE_tot; evaluatedAtFinal = converged = true; break; }
            }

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

            // Gaussian elimination with partial pivoting and back substitution
            // (the Jacobian is sparse: rows skip zero multipliers).
            double dX[9];
            for (int i = 0; i < 9; ++i) dX[i] = -F[i];
            if (!sparseSolve(J, dX)) {
            for (int i = 0; i < 9; ++i) {
                int pivot = i;
                for (int r = i + 1; r < 9; ++r) {
                    if (std::abs(J[r][i]) > std::abs(J[pivot][i])) pivot = r;
                }
                if (pivot != i) {
                    for (int c = i; c < 9; ++c) std::swap(J[i][c], J[pivot][c]);
                    std::swap(dX[i], dX[pivot]);
                }
                const double invPiv = 1.0 / J[i][i];
                for (int r = i + 1; r < 9; ++r) {
                    if (J[r][i] == 0.0) continue;
                    const double factor = J[r][i] * invPiv;
                    for (int c = i + 1; c < 9; ++c) J[r][c] -= factor * J[i][c];
                    dX[r] -= factor * dX[i];
                }
            }
            for (int i = 8; i >= 0; --i) {
                double t = dX[i];
                for (int c = i + 1; c < 9; ++c) t -= J[i][c] * dX[c];
                dX[i] = t / J[i][i];
            }
            }

            const double pk1 = Vp1 - VkA, pk2 = Vp2 - VkA, pka = Vpa - VkE, pkb = Vpb - VkE;
            VkA += std::clamp(dX[1], -5.0, 5.0);
            VkE += std::clamp(dX[6], -5.0, 5.0);
            Vt  += dX[4];
            Vg  += std::clamp(dX[5], -50.0, 50.0);
            Vs  += dX[8];
            Vp1 = VkA + plateStep(pk1, Vp1 + dX[0] - VkA, entry[0]);
            Vp2 = VkA + plateStep(pk2, Vp2 + dX[2] - VkA, entry[1]);
            Vpa = VkE + plateStep(pka, Vpa + dX[3] - VkE, entry[2]);
            Vpb = VkE + plateStep(pkb, Vpb + dX[7] - VkE, entry[3]);

            // An unclamped Newton step below 0.3 mV leaves a residual of order
            // f''*dX^2 (< 2e-10 A even with grid conduction, f'' = 2e-3 A/V^2),
            // below the 1 nA floor above: accept without another evaluation.
            double stepMax = 0.0;
            for (double v : dX) stepMax = std::max(stepMax, std::abs(v));
            if (stepMax < 3.0e-4) { converged = true; break; }
        }
        if (!converged) ++failures_;

        // Driver operating point at the final Vs, always solved to the end: an unfinished one puts
        // the cathode far below ground, and the driver then draws amperes from node B.
        driverStage.commitGridVoltageDouble(Vs);

        // Final AC states:
        const double dVp1 = Vp1 - vp0_;
        const double dVp2 = Vp2 - vp0_;
        const double dVpa = Vpa - vp0_;
        const double dVpb = Vpb - vp0_;

        const double VD2 = a_D2_p2_ * dVp2 + a_D2_s_ * Vs + a_D2_g_ * Vg + v_D2_hist;

        outX_  = w_pb_X  * dVpb + w_p1_X  * dVp1 + v_hist[0];
        outN1_ = w_pb_N1 * dVpb + w_p1_N1 * dVp1 + v_hist[2];
        outY_  = H_out_[1][0] * g_C100n_ * dVpb + H_out_[1][2] * g_C47n_ * dVp1 + v_hist[1];
        outZ_  = H_out_[3][0] * g_C100n_ * dVpb + H_out_[3][2] * g_C47n_ * dVp1 + v_hist[3];
        outDVpb_ = dVpb;
        outDVp1_ = dVp1;

        // History updates:
        const double iC20n = g_C20n_ * (dVp2 - VD2) - Ihist_C20n_;
        Ihist_C20n_ = g_C20n_ * (dVp2 - VD2) + iC20n;

        const double iCdry = g_Cdry_ * (VD2 - Vg) - Ihist_Cdry_;
        Ihist_Cdry_ = g_Cdry_ * (VD2 - Vg) + iCdry;

        const double iCsend = g_Csend_ * (VD2 - Vs) - Ihist_Csend_;
        Ihist_Csend_ = g_Csend_ * (VD2 - Vs) + iCsend;

        const double iCrev = g_Crev_ * (dVpa - Vt) - Ihist_Crev_;
        Ihist_Crev_ = g_Crev_ * (dVpa - Vt) + iCrev;

        if (evaluatedAtFinal) {
            ikA_prev_ = evalIkA;
            ikE_prev_ = evalIkE;
        } else {
            // Tube currents at end of step:
            const double Vgk1 = Vg1 - VkA;
            const double Vpk1 = std::max(Vp1 - VkA, 0.0);
            double Ia1 = 0.0, gmEnd1 = 0.0, gpEnd1 = 0.0;
            tube_.eval(Vgk1, Vpk1, Ia1, gmEnd1, gpEnd1);
            const double Ig1 = gridCurrent(Vgk1);

            const double Vgk2 = Vg2 - VkA;
            const double Vpk2 = std::max(Vp2 - VkA, 0.0);
            double Ia2 = 0.0, gmEnd2 = 0.0, gpEnd2 = 0.0;
            tube_.eval(Vgk2, Vpk2, Ia2, gmEnd2, gpEnd2);
            const double Ig2 = gridCurrent(Vgk2);

            const double Vgka = Vga - VkE;
            const double Vpka = std::max(Vpa - VkE, 0.0);
            double Iaa = 0.0, gmEnda = 0.0, gpEnda = 0.0;
            tube_.eval(Vgka, Vpka, Iaa, gmEnda, gpEnda);
            const double Iga = gridCurrent(Vgka);

            const double Vgkb = Vg - VkE;
            const double Vpkb = std::max(Vpb - VkE, 0.0);
            double Iab = 0.0, gmEndb = 0.0, gpEndb = 0.0;
            tube_.eval(Vgkb, Vpkb, Iab, gmEndb, gpEndb);
            const double Igb = gridCurrent(Vgkb);
            ikA_prev_ = Ia1 + Ig1 + Ia2 + Ig2;
            ikE_prev_ = Iaa + Iga + Iab + Igb;
        }
        vkA_prev_ = VkA;
        vkE_prev_ = VkE;

        prev_[0] = Vp1_; prev_[1] = VkA_; prev_[2] = Vp2_; prev_[3] = Vpa_; prev_[4] = Vt_;
        prev_[5] = Vg_;  prev_[6] = VkE_; prev_[7] = Vpb_; prev_[8] = Vs_;
        havePrevious_ = true;
        Vp1_ = Vp1;
        VkA_ = VkA;
        Vp2_ = Vp2;
        Vpa_ = Vpa;
        Vt_  = Vt;
        Vg_  = Vg;
        VkE_ = VkE;
        Vpb_ = Vpb;
        Vs_  = Vs;

        vOutSend_ = static_cast<float>(Vs);
        if (!deferOutputCommit_) {
            commitOutputNetwork(0.0);
        } else {
            vz_ = outZ_;
            vOutPI_ = static_cast<float>(outZ_);
        }

        return OutputSample{ vOutPI_, vOutSend_ };
    }

    inline void updateDefaultDriverTheveninSource() noexcept {
        // Primary winding: i = G vW + J (magnetizing + reflected coil companions);
        // with vW = Vb - Rdc i - vp the plate sees Vth = Vb + J/G behind Rdc + 1/G.
        const double J = default_Ihist_m_ + coilJ_;
        defaultDriverStage_.setDynamicPlateLoad(static_cast<float>(default_Vb_ + default_R_ac_ * J), static_cast<float>(default_R_th_));
    }

    inline void commitDefaultDriverTransformerStep() noexcept {
        const float vp = defaultDriverStage_.getPlateVoltage();
        const float ia = defaultDriverStage_.getAnodeCurrent();
        const double vL = (default_Vb_ - default_R_dc_ * ia) - vp;
        // BDF2 as in ReverbDriverTank: no ringing at the sample rate when the driver cuts off,
        // unlike the trapezoidal rule.
        const double im = default_gm_ * vL + default_Ihist_m_, coil = coilG_ * vL + coilJ_;
        default_im1_ = default_im_; default_im_ = im;
        coilI1_ = coilI_; coilI_ = coil;
        default_Ihist_m_ = (4.0 * default_im_ - default_im1_) / 3.0;
        coilJ_ = coilG_ * coilZL_ * (4.0 * coilI_ - coilI1_) / 3.0;
        updateDefaultDriverTheveninSource();
    }

    /** Current in the tank input coil (TR4 secondary), A. */
    [[nodiscard]] double getTankDriveCurrent() const noexcept { return coilI_ * kTR4Turns; }
    /** Node B for the reverb driver plate (through TR4) for the next sample. */
    void setDriverSupplyVoltage(double vb) noexcept { default_Vb_ = vb; }

    /**
     * Tremolo (issue #31): conductance from node X to ground. The network matrix holds the
     * plain 50k INTENSITY pot; any other value is a rank-1 update of the inverse
     * (Sherman-Morrison, A is symmetric).
     */
    void setNodeXConductance(double g) noexcept {
        if (g == nodeXG_) return;
        nodeXG_ = g;
        const double dg = g - g_trem_;
        const double den = 1.0 + dg * H0_[0][0];
        if (!(std::abs(den) > 1.0e-15)) return;
        const double k = dg / den;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) H_out_[i][j] = H0_[i][j] - k * H0_[i][0] * H0_[0][j];
    }

    [[nodiscard]] inline OutputSample processSample(float vNormIn, float vVibIn, float vTankIn) noexcept {
        const auto out = processSample(vNormIn, vVibIn, vTankIn, defaultDriverStage_);
        commitDefaultDriverTransformerStep();
        return out;
    }

    /**
     * @brief Set the quiescent supply node D (re-solves the DC equilibrium and resets all state).
     */
    void setNominalSupplyVoltage(double vd) noexcept {
        nominalVd_ = std::max(vd, 50.0);
        Vd_ = nominalVd_;
        findDCEquilibrium();
        reset();
    }
    /**
     * @brief Instantaneous supply node D for the next sample (sag/ripple from the power supply).
     */
    inline void setSupplyVoltage(double vd) noexcept { Vd_ = vd; }
    [[nodiscard]] double getSupplyVoltage() const noexcept { return Vd_; }
    [[nodiscard]] double getNominalSupplyVoltage() const noexcept { return nominalVd_; }
    /**
     * @brief Defer the output-network (X, Y, N1, Z) capacitor commit so a
     * phase-inverter model can add its current into node Z first.
     *
     * The original 1M PI grid leak returns to the PI tail junction, not to
     * ground, and the PI grid can conduct. With deferral, processSample()
     * returns Vz for zero extra current; the caller solves the PI with
     * Vz = getVzOpen() + getZDrivingPointResistance() * I and then calls
     * commitOutputNetwork(I). The model keeps 1M-to-ground in its matrix, so
     * I = (tail AC voltage) / 1M - (PI grid current). The plate solve of this
     * sample does not see I (Gauss-Seidel split; the plates drive node Z
     * through 220k/100n/1n, I is microamps). No unit delay is involved.
     */
    void setDeferredOutputCommit(bool defer) noexcept { deferOutputCommit_ = defer; }
    [[nodiscard]] double getVzOpen() const noexcept { return outZ_; }
    [[nodiscard]] double getZDrivingPointResistance() const noexcept { return H_out_[3][3]; }
    void commitOutputNetwork(double injection) noexcept {
        const double Vx  = outX_  + H_out_[0][3] * injection;
        const double Vy  = outY_  + H_out_[1][3] * injection;
        const double VN1 = outN1_ + H_out_[2][3] * injection;
        const double Vz  = outZ_  + H_out_[3][3] * injection;

        const double iC100n = g_C100n_ * (outDVpb_ - Vx) - Ihist_C100n_;
        Ihist_C100n_ = g_C100n_ * (outDVpb_ - Vx) + iC100n;

        const double iC47n = g_C47n_ * (outDVp1_ - VN1) - Ihist_C47n_;
        Ihist_C47n_ = g_C47n_ * (outDVp1_ - VN1) + iC47n;

        const double iCpi = g_Cpi_ * (Vy - Vz) - Ihist_Cpi_;
        Ihist_Cpi_ = g_Cpi_ * (Vy - Vz) + iCpi;

        vz_ = Vz;
        vOutPI_ = static_cast<float>(Vz);
    }
    /**
     * @brief Current drawn from node D by the four modelled triodes (V1b, V2b, V4a, V4b plate resistors).
     */
    [[nodiscard]] double getSupplyCurrent() const noexcept {
        return ((Vd_ - Vp1_) + (Vd_ - Vp2_) + (Vd_ - Vpa_) + (Vd_ - Vpb_)) / 100.0e3;
    }
    [[nodiscard]] double getVz() const noexcept { return vz_; }
    [[nodiscard]] int getLastIterations() const noexcept { return lastIterations_; }
    /** Samples whose Newton solve missed its tolerance since construction. */
    [[nodiscard]] unsigned getFailures() const noexcept { return failures_; }
    [[nodiscard]] double getDefaultDriverSupplyCurrent() const noexcept { return defaultDriverStage_.getAnodeCurrent(); }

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
            double Ia = 0.0, dIa_dVgk = 0.0, dIa_dVpk = 0.0;
            tube_.eval(-vk, std::max(vp - vk, 0.0), Ia, dIa_dVgk, dIa_dVpk);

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
        ia0_ = tube_.current(-vk0_, vp0_ - vk0_);
    }

private:
    // Same quadratic 1k grid-conduction law as Triode2DLUT::computeGridCurrent, in double precision
    // so the coupled Newton solve can meet its 1 uV step tolerance.
    // Generated sparse LU (no pivoting) for the fixed Jacobian pattern; elimination order [0, 1, 2, 3, 4, 5, 6, 7, 8].
    // Returns false (inputs untouched) if a pivot is zero/non-finite; caller falls back to the pivoted solve.
    static bool sparseSolve(const double (&J)[9][9], double* b) noexcept {
        double m0_0 = J[0][0];
        double m0_1 = J[0][1];
        double m0_7 = J[0][7];
        double m1_0 = J[1][0];
        double m1_1 = J[1][1];
        double m1_2 = J[1][2];
        double m1_7 = 0.0;
        double m2_1 = J[2][1];
        double m2_2 = J[2][2];
        double m2_5 = J[2][5];
        double m2_7 = 0.0;
        double m2_8 = J[2][8];
        double m3_3 = J[3][3];
        double m3_4 = J[3][4];
        double m3_6 = J[3][6];
        double m4_3 = J[4][3];
        double m4_4 = J[4][4];
        double m4_5 = J[4][5];
        double m4_6 = 0.0;
        double m5_2 = J[5][2];
        double m5_4 = J[5][4];
        double m5_5 = J[5][5];
        double m5_6 = J[5][6];
        double m5_7 = 0.0;
        double m5_8 = J[5][8];
        double m6_3 = J[6][3];
        double m6_4 = 0.0;
        double m6_5 = J[6][5];
        double m6_6 = J[6][6];
        double m6_7 = J[6][7];
        double m6_8 = 0.0;
        double m7_0 = J[7][0];
        double m7_1 = 0.0;
        double m7_2 = 0.0;
        double m7_5 = J[7][5];
        double m7_6 = J[7][6];
        double m7_7 = J[7][7];
        double m7_8 = 0.0;
        double m8_2 = J[8][2];
        double m8_5 = J[8][5];
        double m8_6 = 0.0;
        double m8_7 = 0.0;
        double m8_8 = J[8][8];
        double r0 = b[0];
        double r1 = b[1];
        double r2 = b[2];
        double r3 = b[3];
        double r4 = b[4];
        double r5 = b[5];
        double r6 = b[6];
        double r7 = b[7];
        double r8 = b[8];
        if (!(std::abs(m0_0) > 1.0e-300) || !std::isfinite(m0_0)) return false;
        const double p0 = 1.0 / m0_0;
        { const double q = m1_0 * p0;
          m1_1 -= q * m0_1;
          m1_7 -= q * m0_7;
          r1 -= q * r0; }
        { const double q = m7_0 * p0;
          m7_1 -= q * m0_1;
          m7_7 -= q * m0_7;
          r7 -= q * r0; }
        if (!(std::abs(m1_1) > 1.0e-300) || !std::isfinite(m1_1)) return false;
        const double p1 = 1.0 / m1_1;
        { const double q = m2_1 * p1;
          m2_2 -= q * m1_2;
          m2_7 -= q * m1_7;
          r2 -= q * r1; }
        { const double q = m7_1 * p1;
          m7_2 -= q * m1_2;
          m7_7 -= q * m1_7;
          r7 -= q * r1; }
        if (!(std::abs(m2_2) > 1.0e-300) || !std::isfinite(m2_2)) return false;
        const double p2 = 1.0 / m2_2;
        { const double q = m5_2 * p2;
          m5_5 -= q * m2_5;
          m5_7 -= q * m2_7;
          m5_8 -= q * m2_8;
          r5 -= q * r2; }
        { const double q = m7_2 * p2;
          m7_5 -= q * m2_5;
          m7_7 -= q * m2_7;
          m7_8 -= q * m2_8;
          r7 -= q * r2; }
        { const double q = m8_2 * p2;
          m8_5 -= q * m2_5;
          m8_7 -= q * m2_7;
          m8_8 -= q * m2_8;
          r8 -= q * r2; }
        if (!(std::abs(m3_3) > 1.0e-300) || !std::isfinite(m3_3)) return false;
        const double p3 = 1.0 / m3_3;
        { const double q = m4_3 * p3;
          m4_4 -= q * m3_4;
          m4_6 -= q * m3_6;
          r4 -= q * r3; }
        { const double q = m6_3 * p3;
          m6_4 -= q * m3_4;
          m6_6 -= q * m3_6;
          r6 -= q * r3; }
        if (!(std::abs(m4_4) > 1.0e-300) || !std::isfinite(m4_4)) return false;
        const double p4 = 1.0 / m4_4;
        { const double q = m5_4 * p4;
          m5_5 -= q * m4_5;
          m5_6 -= q * m4_6;
          r5 -= q * r4; }
        { const double q = m6_4 * p4;
          m6_5 -= q * m4_5;
          m6_6 -= q * m4_6;
          r6 -= q * r4; }
        if (!(std::abs(m5_5) > 1.0e-300) || !std::isfinite(m5_5)) return false;
        const double p5 = 1.0 / m5_5;
        { const double q = m6_5 * p5;
          m6_6 -= q * m5_6;
          m6_7 -= q * m5_7;
          m6_8 -= q * m5_8;
          r6 -= q * r5; }
        { const double q = m7_5 * p5;
          m7_6 -= q * m5_6;
          m7_7 -= q * m5_7;
          m7_8 -= q * m5_8;
          r7 -= q * r5; }
        { const double q = m8_5 * p5;
          m8_6 -= q * m5_6;
          m8_7 -= q * m5_7;
          m8_8 -= q * m5_8;
          r8 -= q * r5; }
        if (!(std::abs(m6_6) > 1.0e-300) || !std::isfinite(m6_6)) return false;
        const double p6 = 1.0 / m6_6;
        { const double q = m7_6 * p6;
          m7_7 -= q * m6_7;
          m7_8 -= q * m6_8;
          r7 -= q * r6; }
        { const double q = m8_6 * p6;
          m8_7 -= q * m6_7;
          m8_8 -= q * m6_8;
          r8 -= q * r6; }
        if (!(std::abs(m7_7) > 1.0e-300) || !std::isfinite(m7_7)) return false;
        const double p7 = 1.0 / m7_7;
        { const double q = m8_7 * p7;
          m8_8 -= q * m7_8;
          r8 -= q * r7; }
        if (!(std::abs(m8_8) > 1.0e-300) || !std::isfinite(m8_8)) return false;
        const double p8 = 1.0 / m8_8;
        const double x8 = (r8) * p8;
        const double x7 = (r7 - m7_8 * x8) * p7;
        const double x6 = (r6 - m6_7 * x7 - m6_8 * x8) * p6;
        const double x5 = (r5 - m5_6 * x6 - m5_7 * x7 - m5_8 * x8) * p5;
        const double x4 = (r4 - m4_5 * x5 - m4_6 * x6) * p4;
        const double x3 = (r3 - m3_4 * x4 - m3_6 * x6) * p3;
        const double x2 = (r2 - m2_5 * x5 - m2_7 * x7 - m2_8 * x8) * p2;
        const double x1 = (r1 - m1_2 * x2 - m1_7 * x7) * p1;
        const double x0 = (r0 - m0_1 * x1 - m0_7 * x7) * p0;
        if (!(std::isfinite(x0) && std::isfinite(x1) && std::isfinite(x2) && std::isfinite(x3) && std::isfinite(x4) && std::isfinite(x5) && std::isfinite(x6) && std::isfinite(x7) && std::isfinite(x8))) return false;
        b[0] = x0;
        b[1] = x1;
        b[2] = x2;
        b[3] = x3;
        b[4] = x4;
        b[5] = x5;
        b[6] = x6;
        b[7] = x7;
        b[8] = x8;
        return true;
    }


    static double gridCurrent(double vgk) noexcept { return vgk > 0.0 ? vgk * vgk / 1000.0 : 0.0; }
    static double gridConductance(double vgk) noexcept { return vgk > 0.0 ? 2.0 * vgk / 1000.0 : 0.0; }

    static constexpr int kMaxIterations = 60;
    unsigned failures_ = 0;
    double sampleRate_ = 48000.0;
    double dt_ = 1.0 / 48000.0;
    double Vd_ = 270.0;
    double nominalVd_ = 270.0;
    bool deferOutputCommit_ = false;
    double outX_ = 0.0, outY_ = 0.0, outN1_ = 0.0, outZ_ = 0.0, outDVpb_ = 0.0, outDVp1_ = 0.0;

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
    double vz_ = 0.0;
    int lastIterations_ = 0;
    double prev_[9]{};
    bool havePrevious_ = false;
    float vOutSend_ = 0.0f;

    wdf::TriodeKorenSmooth tube_{wdf::make12AX7Params()};
    wdf::TriodeStage defaultDriverStage_{22800.0f, 2200.0f, 25.0e-6f, 1000000.0f, 410.0f, 100.0e-9f, 22800.0f,
                                         wdf::make12AT7ParallelParams(), 1500.0f};

    // TR4 Transformer parameters & state for defaultDriverStage_
    static constexpr double kTR4Turns = 53.385;
    static constexpr double kCoilR = 0.81;      // Accutronics type 4 input A, DC resistance
    static constexpr double kCoilL = 1.27e-3;   // Accutronics type 4 input A, inductance
    double coilR_ = 0.0, coilZL_ = 0.0, coilG_ = 0.0, coilI_ = 0.0, coilI1_ = 0.0, coilJ_ = 0.0;
    double H0_[4][4]{};
    double nodeXG_ = 0.0;
    double default_Vb_ = 415.0;
    double default_R_dc_ = 1500.0;
    double default_R_th_ = 24200.0;
    double default_R_ac_ = 22700.0;
    double default_G_ac_ = 0.0;
    double default_gm_ = 0.0;
    double default_im_ = 0.003002448, default_im1_ = 0.003002448;
    double default_Ihist_m_ = 0.003002448;
};

} // namespace dsp::circuits::preamps
