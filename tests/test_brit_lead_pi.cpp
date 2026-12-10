#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <numbers>
#include <algorithm>
#include <cassert>
#include <complex>

#include "dsp/circuits/poweramps/PhaseInverterBritLead.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"
#include "dsp/circuits/poweramps/PowerampBase.h"
#include "dsp/circuits/poweramps/NFBNetworkBritLead.h"

// =============================================================================
// Independent Physical / Analytical Reference for JCM800 NFB & Presence Network
// Solves exact complex node admittance and frequency response per Drawing 2
// =============================================================================
struct BritLeadNFBReference {
    static constexpr double R22 = 100000.0;
    static constexpr double Rsource = 0.2; // OT secondary winding DCR
    static constexpr double R22_eff = R22 + Rsource;
    static constexpr double R23 = 4700.0;
    static constexpr double C17_nom = 100.0e-9;
    static constexpr double Rpot = 22000.0;
    static constexpr double ktap = 0.7071067811865475244; // 1 / sqrt(2)
    static constexpr double kY_PI_nominal = 4.87867e-5; // Derived LTP loading admittance

    struct Response {
        double mag_db;
        double phase_deg;
    };

    static Response evaluateAnalog(double freq, double presence, double c17 = C17_nom, bool invertPot = false) {
        const double Rp = invertPot ? (presence * Rpot) : ((1.0 - presence) * Rpot);
        const double G22 = 1.0 / R22_eff;
        const double G23 = 1.0 / R23;
        const double G0 = G22 + G23;

        const double w = 2.0 * std::numbers::pi * freq;
        const std::complex<double> s(0.0, w);

        const std::complex<double> num = G22 * (1.0 + s * Rp * c17);
        const std::complex<double> den = G0 + s * c17 * (1.0 + G0 * Rp);
        const std::complex<double> H_sec = ktap * (num / den);

        const double mag_db = 20.0 * std::log10(std::abs(H_sec));
        const double phase_deg = std::arg(H_sec) * 180.0 / std::numbers::pi;
        return { mag_db, phase_deg };
    }

    static Response evaluateDiscrete(double freq, double presence, double sampleRate, double c17 = C17_nom, bool invertPot = false) {
        const double Rp = invertPot ? (presence * Rpot) : ((1.0 - presence) * Rpot);
        const double G22 = 1.0 / R22_eff;
        const double G23 = 1.0 / R23;
        const double G0 = G22 + G23;

        const double b0 = G22;
        const double b1 = G22 * Rp * c17;
        const double a0 = G0;
        const double a1 = c17 * (1.0 + G0 * Rp);

        const double K = 2.0 * sampleRate;
        const double B0 = b0 + b1 * K;
        const double B1 = b0 - b1 * K;
        const double A0 = a0 + a1 * K;
        const double A1 = a0 - a1 * K;

        const double beta0 = ktap * (B0 / A0);
        const double beta1 = ktap * (B1 / A0);
        const double alpha1 = A1 / A0;

        const double w = 2.0 * std::numbers::pi * freq;
        const std::complex<double> z = std::polar(1.0, w / sampleRate);
        const std::complex<double> H_discrete = (beta0 + beta1 / z) / (1.0 + alpha1 / z);

        const double mag_db = 20.0 * std::log10(std::abs(H_discrete));
        const double phase_deg = std::arg(H_discrete) * 180.0 / std::numbers::pi;
        return { mag_db, phase_deg };
    }
};

// =============================================================================
// Independent Physical / Analytical Reference Calculator for JCM800 2203 LTP
// Solves exact KCL, 12AX7 Koren derivatives, and small-signal transfer matrix
// =============================================================================
struct BritLeadPIReference {
    static constexpr double Vb_nom = 400.0;
    static constexpr double Ra1 = 82000.0;
    static constexpr double Ra2 = 100000.0;
    static constexpr double Rk = 470.0;
    static constexpr double Rtail = 10000.0;
    static constexpr double Rf_dc = (4700.0 * 100000.0) / (4700.0 + 100000.0); // 4489.016 Ohm
    static constexpr double Rtail_total_dc = Rk + Rtail + Rf_dc;               // 14959.016 Ohm
    static constexpr double Rtail_total_ac = Rk + Rtail;                       // 10470.0 Ohm
    static constexpr double Rg = 220000.0;
    static constexpr double Cc = 22.0e-9;
    static constexpr double C18 = 47.0e-12;
    static constexpr double Rstop = 2800.0;
    static constexpr double C15 = 100.0e-9;
    static constexpr double R19 = 1000000.0;

    static constexpr double Ra1_eff = (Ra1 * Rg) / (Ra1 + Rg); // 59735.1
    static constexpr double Ra2_eff = (Ra2 * Rg) / (Ra2 + Rg); // 68750.0

    // Isolated AC coupling cutoff frequency: fc = 1 / (2 * pi * Rg * Cc)
    static constexpr double fc_coupling = 1.0 / (2.0 * std::numbers::pi * Rg * Cc); // 32.8833 Hz

    // Dynamic state of independent solver
    double expected_Vk_DC = 0.0;
    double expected_Vt_DC = 0.0;
    double expected_Vf_DC = 0.0;
    double expected_Vp1_DC = 0.0;
    double expected_Vp2_DC = 0.0;
    double expected_Ia_total = 0.0;
    double expected_gm = 0.0;
    double expected_rp = 0.0;
    double expected_gain_pos = 0.0;
    double expected_gain_neg = 0.0;
    double expected_gain_diff = 0.0;
    double expected_asymmetry = 0.0;
    double expected_nfb_diff = 0.0;
    double expected_Y_PI = 0.0;
    double expected_g_pi_in = 0.0;

    // Koren 12AX7 evaluation
    static void evaluateKoren(double vgk, double vpk, double& ia, double& gm, double& gp) {
        if (vpk <= 0.0) { ia = gm = gp = 0.0; return; }
        constexpr double mu = 100.0;
        constexpr double Kp = 600.0;
        constexpr double Kvb = 300.0;
        constexpr double Kg = 1060.0;
        constexpr double Ex = 1.4;

        const auto computeIa = [&](double v_gk, double v_pk) -> double {
            if (v_pk <= 0.0) return 0.0;
            const double denomVpk = std::sqrt(Kvb + v_pk * v_pk);
            const double argExp = Kp * ((1.0 / mu) + (v_gk / denomVpk));
            double logTerm = 0.0;
            if (argExp > 30.0) logTerm = argExp;
            else if (argExp < -30.0) logTerm = std::exp(argExp);
            else logTerm = std::log(1.0 + std::exp(argExp));
            const double E0 = (v_pk / Kp) * logTerm;
            if (E0 <= 0.0) return 0.0;
            return 2.0 * std::pow(E0, Ex) / Kg;
        };

        ia = computeIa(vgk, vpk);
        constexpr double eps = 1.0e-5;
        gm = (computeIa(vgk + eps, vpk) - ia) / eps;
        gp = (computeIa(vgk, vpk + eps) - ia) / eps;
    }

    void solveOperatingPoint() {
        double vk = 44.0;
        double vp1 = Vb_nom - 130.0;
        double vp2 = Vb_nom - 140.0;

        for (int it = 0; it < 60; ++it) {
            const double itot = vk / Rtail_total_dc;
            const double vgk = -Rk * itot;

            double ia1 = 0.0, gm1 = 0.0, gp1 = 0.0;
            evaluateKoren(vgk, vp1 - vk, ia1, gm1, gp1);
            double ia2 = 0.0, gm2 = 0.0, gp2 = 0.0;
            evaluateKoren(vgk, vp2 - vk, ia2, gm2, gp2);

            const double F1 = vk - Rtail_total_dc * (ia1 + ia2);
            const double F2 = vp1 - (Vb_nom - Ra1 * ia1);
            const double F3 = vp2 - (Vb_nom - Ra2 * ia2);

            const double d_vgk_dvk = -Rk / Rtail_total_dc;
            const double dia1_dvk = gm1 * d_vgk_dvk - gp1;
            const double dia2_dvk = gm2 * d_vgk_dvk - gp2;

            const double J11 = 1.0 - Rtail_total_dc * (dia1_dvk + dia2_dvk);
            const double J12 = -Rtail_total_dc * gp1;
            const double J13 = -Rtail_total_dc * gp2;

            const double J21 = Ra1 * dia1_dvk;
            const double J22 = 1.0 + Ra1 * gp1;

            const double J31 = Ra2 * dia2_dvk;
            const double J33 = 1.0 + Ra2 * gp2;

            const double denom = J11 - (J12 * J21) / J22 - (J13 * J31) / J33;
            const double rhs = -F1 + (J12 / J22) * F2 + (J13 / J33) * F3;
            const double dvk = rhs / denom;
            const double dvp1 = (-F2 - J21 * dvk) / J22;
            const double dvp2 = (-F3 - J31 * dvk) / J33;

            vk += dvk;
            vp1 += dvp1;
            vp2 += dvp2;

            if (std::abs(dvk) < 1.0e-7 && std::abs(dvp1) < 1.0e-7 && std::abs(dvp2) < 1.0e-7) {
                break;
            }
        }

        expected_Vk_DC = vk;
        expected_Vp1_DC = vp1;
        expected_Vp2_DC = vp2;
        expected_Ia_total = vk / Rtail_total_dc;
        expected_Vf_DC = Rf_dc * expected_Ia_total;
        expected_Vt_DC = expected_Vf_DC + Rtail * expected_Ia_total;

        const double vgk0 = -Rk * expected_Ia_total;
        double dummy_ia = 0.0, gm1 = 0.0, gp1 = 0.0;
        evaluateKoren(vgk0, vp1 - vk, dummy_ia, gm1, gp1);
        double gm2 = 0.0, gp2 = 0.0;
        evaluateKoren(vgk0, vp2 - vk, dummy_ia, gm2, gp2);

        expected_gm = 0.5 * (gm1 + gm2);
        expected_rp = 0.5 * ((1.0 / gp1) + (1.0 / gp2));

        // Small-signal matrix solution with AC tail and effective AC plate loads
        const double mu1 = gm1 * expected_rp;
        const double mu2 = mu1;
        const double rp1 = expected_rp;
        const double rp2 = expected_rp;
        const double RL1 = Ra1_eff;
        const double RL2 = Ra2_eff;
        const double RT = Rtail_total_ac;

        const double den = (rp1 + RL1) * (rp2 + RL2) + RT * (1.0 + mu1) * (rp2 + RL2) + RT * (1.0 + mu2) * (rp1 + RL1);
        expected_gain_neg = -mu1 * RL1 * (rp2 + RL2 + RT * (1.0 + mu2)) / den;
        expected_gain_pos = mu2 * RL2 * RT * (1.0 + mu1) / den;
        expected_gain_diff = expected_gain_pos - expected_gain_neg;
        expected_asymmetry = std::abs(expected_gain_neg / expected_gain_pos);

        // NFB gain (input at node F): anti-phase differential gain
        expected_nfb_diff = -expected_gain_diff;

        // Dynamic LTP Norton parameters derived analytically from component values and tube derivatives:
        const double Gk1 = (gm1 + gp1) / (1.0 + gp1 * RL1);
        const double Gk2 = (gm2 + gp2) / (1.0 + gp2 * RL2);
        const double Gk_tail = 1.0 / Rtail_total_ac;
        const double Gk_tot = Gk1 + Gk2 + Gk_tail;

        const double Ak_F = ((gm2 / (1.0 + gp2 * RL2)) + Gk_tail) / Gk_tot;
        const double Y_tail = (1.0 - Ak_F) / Rtail_total_ac;
        const double Y_c15 = (1.0 - (Rtail / Rtail_total_ac) * Ak_F) / R19;
        expected_Y_PI = Y_tail + Y_c15;

        const double Ak_in = (gm1 / (1.0 + gp1 * RL1)) / Gk_tot;
        expected_g_pi_in = (Ak_in / Rtail_total_ac) + (Rtail / Rtail_total_ac) * (Ak_in / R19);
    }
};

int main(int argc, char* argv[]) {
    std::cout << "=================================================================\n";
    std::cout << "  Marshall JCM800 Model 2203 LTP Phase Inverter Tests            \n";
    std::cout << "  (Physical Circuit Verification & Strict Mutation Counter-Tests)\n";
    std::cout << "=================================================================\n";

    // 1. Solve independent reference
    BritLeadPIReference ref;
    ref.solveOperatingPoint();

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Independent Reference Computed:\n";
    std::cout << "  Vk_DC = " << ref.expected_Vk_DC << " V, Vp1_DC = " << ref.expected_Vp1_DC
              << " V, Vp2_DC = " << ref.expected_Vp2_DC << " V\n";
    std::cout << "  gm = " << ref.expected_gm * 1000.0 << " mA/V, rp = " << ref.expected_rp / 1000.0 << " kOhm\n";
    std::cout << "  A_in_diff = " << ref.expected_gain_diff << ", A_nfb_diff = " << ref.expected_nfb_diff << "\n";
    std::cout << "  Y_PI = " << ref.expected_Y_PI * 1.0e6 << " uS, g_pi_in = " << ref.expected_g_pi_in * 1.0e6 << " uS\n\n";

    bool mutateHp = false;
    bool mutateFreeze = false;
    bool mutateNfb = false;
    bool mutateC18 = false;
    bool mutateC17 = false;
    bool mutatePotWiring = false;
    bool mutateNoPiReturn = false;
    bool mutateNoScreenFeedback = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--mutate-highpass") {
            mutateHp = true;
            std::cout << ">>> MUTATION ACTIVE: Bypassing AC Output Coupling Highpass <---\n";
        } else if (arg == "--mutate-freeze") {
            mutateFreeze = true;
            std::cout << ">>> MUTATION ACTIVE: Freezing Coupling Capacitor Charge <---\n";
        } else if (arg == "--mutate-nfb") {
            mutateNfb = true;
            std::cout << ">>> MUTATION ACTIVE: Disconnecting C15 NFB Coupling <---\n";
        } else if (arg == "--mutate-c18") {
            mutateC18 = true;
            std::cout << ">>> MUTATION ACTIVE: Placing C18 Across Plates Instead of u2-u1 <---\n";
        } else if (arg == "--mutate-c17") {
            mutateC17 = true;
            std::cout << ">>> MUTATION ACTIVE: Mutating C17 from 100 nF to 10 nF <---\n";
        } else if (arg == "--mutate-pot-wiring") {
            mutatePotWiring = true;
            std::cout << ">>> MUTATION ACTIVE: Inverting Presence Potentiometer Wiring <---\n";
        } else if (arg == "--mutate-no-pi-return") {
            mutateNoPiReturn = true;
            std::cout << ">>> MUTATION ACTIVE: Disconnecting PI Return Current to Node F <---\n";
        } else if (arg == "--mutate-no-screen-feedback") {
            mutateNoScreenFeedback = true;
            std::cout << ">>> MUTATION ACTIVE: Disconnecting R35-R38 Screen Resistor Feedback <---\n";
        }
    }

    constexpr double sampleRate = 48000.0;
    dsp::circuits::poweramps::PhaseInverterBritLead piStage;
    piStage.prepare(sampleRate);
    if (mutateC18) {
        piStage.setMutateC18ConnectionForTest(true);
    }

    bool allTestsPassed = true;

    // -------------------------------------------------------------------------
    // TEST 1: Quiescent DC Operating Point Verification
    // -------------------------------------------------------------------------
    std::cout << "--- TEST 1: Quiescent DC Operating Point Verification ---\n";
    {
        const float vk_actual = piStage.getVkDC();
        const float vt_actual = piStage.getVtDC();
        const float vf_actual = piStage.getVfDC();
        const float vp1_actual = piStage.getVp1DC();
        const float vp2_actual = piStage.getVp2DC();
        const float ia1_actual = piStage.getIa1DC();
        const float ia2_actual = piStage.getIa2DC();
        const float itot_actual = ia1_actual + ia2_actual;

        std::cout << "  Vk:   " << vk_actual << " V (expected = " << ref.expected_Vk_DC << " V, tol = +/-0.5V)\n";
        std::cout << "  Vt:   " << vt_actual << " V (expected = " << ref.expected_Vt_DC << " V, tol = +/-0.5V)\n";
        std::cout << "  Vf:   " << vf_actual << " V (expected = " << ref.expected_Vf_DC << " V, tol = +/-0.3V)\n";
        std::cout << "  Vp1:  " << vp1_actual << " V (expected = " << ref.expected_Vp1_DC << " V, tol = +/-1.0V)\n";
        std::cout << "  Vp2:  " << vp2_actual << " V (expected = " << ref.expected_Vp2_DC << " V, tol = +/-1.0V)\n";
        std::cout << "  Itot: " << itot_actual * 1000.0f << " mA (expected = " << ref.expected_Ia_total * 1000.0 << " mA)\n";

        bool pass = true;
        if (std::abs(vk_actual - ref.expected_Vk_DC) > 0.5f) pass = false;
        if (std::abs(vt_actual - ref.expected_Vt_DC) > 0.5f) pass = false;
        if (std::abs(vf_actual - ref.expected_Vf_DC) > 0.3f) pass = false;
        if (std::abs(vp1_actual - ref.expected_Vp1_DC) > 1.0f) pass = false;
        if (std::abs(vp2_actual - ref.expected_Vp2_DC) > 1.0f) pass = false;
        if (std::abs(itot_actual - ref.expected_Ia_total) > 0.0001f) pass = false;

        // Check quiescent grid nodes u1, u2, vg1, vg2 at -38V bias
        const auto qPair = piStage.processSample(0.0f, 0.0f);
        if (std::abs(qPair.u1 - (-38.0f)) > 0.01f || std::abs(qPair.u2 - (-38.0f)) > 0.01f ||
            std::abs(qPair.vG1 - (-38.0f)) > 0.01f || std::abs(qPair.vG2 - (-38.0f)) > 0.01f) {
            std::cerr << "  [FAIL] Quiescent grid voltages do not match -38V bias!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Quiescent DC Operating Points match analytical reference.\n";
        } else {
            std::cerr << "  [FAIL] DC Operating Points deviate from analytical reference!\n";
            allTestsPassed = false;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 2: Small-Signal AC Gain & 82k/100k Plate Asymmetry Verification
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 2: Small-Signal AC Gain & Plate Asymmetry Verification ---\n";
    {
        piStage.reset();
        constexpr int numSamples = 9600;
        constexpr float inAmp = 0.02f; // 20 mV peak
        constexpr double freq = 1000.0;
        constexpr double pi = std::numbers::pi;

        double sumPosCos = 0.0, sumPosSin = 0.0;
        double sumNegCos = 0.0, sumNegSin = 0.0;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = inAmp * static_cast<float>(std::sin(2.0 * pi * freq * t));
            const auto pair = piStage.processSample(in, 0.0f);

            if (i >= 4800) {
                const double wt = 2.0 * pi * freq * t;
                const double cosWt = std::cos(wt);
                const double sinWt = std::sin(wt);
                sumPosCos += pair.drivePos * cosWt;
                sumPosSin += pair.drivePos * sinWt;
                sumNegCos += pair.driveNeg * cosWt;
                sumNegSin += pair.driveNeg * sinWt;
            }
        }

        const double numMeas = numSamples - 4800;
        const double vPosPk = 2.0 * std::hypot(sumPosCos, sumPosSin) / numMeas;
        const double vNegPk = 2.0 * std::hypot(sumNegCos, sumNegSin) / numMeas;

        const double gainPos = vPosPk / inAmp;
        const double gainNeg = vNegPk / inAmp;
        const double gainDiff = gainPos + gainNeg;
        const double asymmetry = gainNeg / gainPos;

        std::cout << "  DrivePos (V3B non-inv) Gain: " << gainPos << " (expected = " << ref.expected_gain_pos << ", tol = +/-3.0)\n";
        std::cout << "  DriveNeg (V3A inv) Gain:     " << gainNeg << " (expected = " << std::abs(ref.expected_gain_neg) << ", tol = +/-3.0)\n";
        std::cout << "  Differential AC Gain:        " << gainDiff << " (expected = " << ref.expected_gain_diff << ", tol = +/-4.0)\n";
        std::cout << "  Asymmetry Ratio |A1/A2|:     " << std::setprecision(4) << asymmetry << " (expected = " << ref.expected_asymmetry << ", tol = +/-0.06)\n";

        bool pass = true;
        if (std::abs(gainPos - ref.expected_gain_pos) > 3.0) pass = false;
        if (std::abs(gainNeg - std::abs(ref.expected_gain_neg)) > 3.0) pass = false;
        if (std::abs(gainDiff - ref.expected_gain_diff) > 4.0) pass = false;
        if (std::abs(asymmetry - ref.expected_asymmetry) > 0.06) pass = false;

        if (pass) {
            std::cout << "  [PASS] Small-Signal Gains and 82k/100k Plate Asymmetry verified.\n";
        } else {
            std::cerr << "  [FAIL] Small-signal gain or asymmetry outside tolerance!\n";
            allTestsPassed = false;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 3: AC Output Coupling High-Pass Filter (Two-Sided Bounds)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 3: AC Output Coupling High-Pass Filter (Two-Sided Bounds) ---\n";
    {
        if (mutateHp) {
            piStage.setBypassHighpassForTest(true);
        }
        const float hpCutoff = piStage.getHpCutoff();
        std::cout << "  Theoretical Isolated Cutoff fc: " << BritLeadPIReference::fc_coupling << " Hz (tau = 4.84 ms)\n";
        std::cout << "  Actual Filter Cutoff:           " << hpCutoff << " Hz\n";

        bool pass = true;
        if (std::abs(hpCutoff - BritLeadPIReference::fc_coupling) > 0.1f) {
            std::cerr << "  [FAIL] Cutoff frequency does not match theoretical calculation!\n";
            pass = false;
        } else {
            std::cout << "  [PASS] AC Coupling Cutoff matches authentic 22nF/220k network (32.88 Hz).\n";
        }

        auto measureFreqRms = [&](double freq) -> double {
            piStage.reset();
            constexpr int warmup = 9600;
            constexpr int measure = 9600;
            constexpr float inAmp = 0.02f;
            for (int i = 0; i < warmup; ++i) {
                const double t = static_cast<double>(i) / sampleRate;
                (void)piStage.processSample(inAmp * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t)), 0.0f);
            }
            double sumSq = 0.0;
            for (int i = 0; i < measure; ++i) {
                const double t = static_cast<double>(warmup + i) / sampleRate;
                const auto p = piStage.processSample(inAmp * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t)), 0.0f);
                const double diff = p.drivePos - p.driveNeg;
                sumSq += diff * diff;
            }
            return std::sqrt(sumSq / measure);
        };

        const double rms1k = measureFreqRms(1000.0);
        const double rms100 = measureFreqRms(100.0);
        const double rmsFc = measureFreqRms(BritLeadPIReference::fc_coupling);
        const double rms10 = measureFreqRms(10.0);

        const double atten100 = 20.0 * std::log10(rms100 / rms1k);
        const double attenFc  = 20.0 * std::log10(rmsFc / rms1k);
        const double atten10  = 20.0 * std::log10(rms10 / rms1k);

        std::cout << "  Attenuation at 100 Hz vs 1 kHz: " << atten100 << " dB (bound: [-0.65, -0.30] dB)\n";
        std::cout << "  Attenuation at fc (32.88 Hz):   " << attenFc << " dB (bound: [-3.80, -2.40] dB)\n";
        std::cout << "  Attenuation at 10 Hz vs 1 kHz:  " << atten10 << " dB (bound: [-12.50, -9.00] dB)\n";

        if (atten100 < -0.65 || atten100 > -0.30) {
            std::cerr << "  [FAIL] 100 Hz attenuation outside bounds!\n";
            pass = false;
        }
        if (attenFc < -3.80 || attenFc > -2.40) {
            std::cerr << "  [FAIL] Cutoff (32.88 Hz) attenuation outside bounds!\n";
            pass = false;
        }
        if (atten10 < -12.50 || atten10 > -9.00) {
            std::cerr << "  [FAIL] 10 Hz attenuation outside bounds!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Two-sided frequency response bounds verified (authentic 22nF / 220k pole).\n";
        } else {
            allTestsPassed = false;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 4: NFB Port Transfer & Anti-Phase Loop Verification
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 4: NFB Port Transfer & Anti-Phase Loop Verification ---\n";
    {
        piStage.reset();
        if (mutateNfb) {
            piStage.setDisconnectCg2ForTest(true);
        }
        constexpr int numSamples = 9600;
        constexpr float nfbAmp = 0.05f; // 50 mV peak
        constexpr double freq = 1000.0;
        constexpr double pi = std::numbers::pi;

        double sumPosSin = 0.0, sumPosCos = 0.0;
        double sumNegSin = 0.0, sumNegCos = 0.0;
        double sumDiffSin = 0.0;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float nfbIn = nfbAmp * static_cast<float>(std::sin(2.0 * pi * freq * t));
            const auto pair = piStage.processSample(0.0f, nfbIn);

            if (i >= 4800) {
                const double wt = 2.0 * pi * freq * t;
                const double sinWt = std::sin(wt);
                const double cosWt = std::cos(wt);
                sumPosSin += pair.drivePos * sinWt;
                sumPosCos += pair.drivePos * cosWt;
                sumNegSin += pair.driveNeg * sinWt;
                sumNegCos += pair.driveNeg * cosWt;
                sumDiffSin += (pair.drivePos - pair.driveNeg) * sinWt;
            }
        }

        const double numMeas = numSamples - 4800;
        // In-phase Fourier projection directly computes signed small-signal transfer
        const double gainPosNfb = (2.0 * sumPosSin / numMeas) / nfbAmp;
        const double gainNegNfb = (2.0 * sumNegSin / numMeas) / nfbAmp;
        const double gainDiffNfb = (2.0 * sumDiffSin / numMeas) / nfbAmp;

        std::cout << "  NFB -> DrivePos (V3B) Signed Gain: " << gainPosNfb << "\n";
        std::cout << "  NFB -> DriveNeg (V3A) Signed Gain: " << gainNegNfb << "\n";
        std::cout << "  NFB Signed Differential Gain:      " << gainDiffNfb << " (expected = " << ref.expected_nfb_diff << ", tol = +/-4.0)\n";

        bool pass = true;
        if (std::abs(gainDiffNfb - ref.expected_nfb_diff) > 4.0 || gainDiffNfb >= 0.0) {
            std::cerr << "  [FAIL] NFB differential gain outside tolerance or not anti-phase!\n";
            pass = false;
        }

        // Verify closed-loop attenuation in PowerampEL34 (comparing no-NFB vs full-NFB)
        dsp::circuits::poweramps::PowerampEL34 ampNoNfb;
        dsp::circuits::poweramps::PowerampEL34 ampFullNfb;
        ampNoNfb.prepare(sampleRate);
        ampFullNfb.prepare(sampleRate);

        ampNoNfb.setPresence(0.0f);
        ampFullNfb.setPresence(0.0f);
        ampNoNfb.setFeedbackFactor(0.0f);     // Feedback disconnected
        ampFullNfb.setFeedbackFactor(-1.0f);  // Authentic default feedback factor (~0.02622 at DC)
        if (mutateNoPiReturn) {
            ampFullNfb.setMutateNoPIReturnForTest(true);
        }

        auto measureAmpOut = [](dsp::circuits::poweramps::PowerampEL34& amp) -> double {
            amp.reset();
            constexpr int warmup = 9600;
            constexpr int measure = 9600;
            for (int i = 0; i < warmup; ++i) {
                const double t = static_cast<double>(i) / sampleRate;
                (void)amp.processSample(0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
            }
            double sumSq = 0.0;
            for (int i = 0; i < measure; ++i) {
                const double t = static_cast<double>(warmup + i) / sampleRate;
                const float s = amp.processSample(0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
                sumSq += s * s;
            }
            return std::sqrt(sumSq / measure);
        };

        const double outRmsNoNfb = measureAmpOut(ampNoNfb);
        const double outRmsFullNfb = measureAmpOut(ampFullNfb);
        const double attenDb = 20.0 * std::log10(outRmsFullNfb / outRmsNoNfb);

        std::cout << "  PowerampEL34 Output RMS (No NFB):   " << outRmsNoNfb << " V\n";
        std::cout << "  PowerampEL34 Output RMS (Full NFB): " << outRmsFullNfb << " V (Attenuation: "
                  << attenDb << " dB)\n";

        if (outRmsFullNfb >= outRmsNoNfb || attenDb > -2.0) {
            std::cerr << "  [FAIL] NFB did not provide active negative feedback attenuation!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Anti-phase NFB transfer and authentic closed-loop attenuation verified.\n";
        } else {
            allTestsPassed = false;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 5: Dynamic EL34 Grid Coupling, Separated Stopper Drop & Recovery
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 5: Dynamic 4x EL34 Grid Coupling, Separated Stopper Drop & Recovery ---\n";
    {
        piStage.reset();
        if (mutateFreeze) {
            piStage.setFreezeCapacitorChargeForTest(true);
        }
        constexpr int numSamples = 24000; // 500 ms at 48kHz
        float maxPos_pos = 0.0f, maxPos_neg = 0.0f;
        float maxNeg_pos = 0.0f, maxNeg_neg = 0.0f;
        float maxG1_pos = -100.0f, minG1_neg = 0.0f;
        float maxG2_pos = -100.0f, minG2_neg = 0.0f;
        float maxU1_pos = -100.0f, maxU2_pos = -100.0f;
        float maxStopperDrop1 = 0.0f, maxStopperDrop2 = 0.0f;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 10.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t));
            const auto pair = piStage.processSample(in, 0.0f);

            if (i > 12000) {
                maxPos_pos = std::max(maxPos_pos, pair.drivePos);
                maxPos_neg = std::min(maxPos_neg, pair.drivePos);
                maxNeg_pos = std::max(maxNeg_pos, pair.driveNeg);
                maxNeg_neg = std::min(maxNeg_neg, pair.driveNeg);

                maxG1_pos = std::max(maxG1_pos, pair.vG1);
                minG1_neg = std::min(minG1_neg, pair.vG1);
                maxG2_pos = std::max(maxG2_pos, pair.vG2);
                minG2_neg = std::min(minG2_neg, pair.vG2);

                maxU1_pos = std::max(maxU1_pos, pair.u1);
                maxU2_pos = std::max(maxU2_pos, pair.u2);

                maxStopperDrop1 = std::max(maxStopperDrop1, pair.u1 - pair.vG1);
                maxStopperDrop2 = std::max(maxStopperDrop2, pair.u2 - pair.vG2);
            }
        }

        const float peakPos = std::max(maxPos_pos, std::abs(maxPos_neg));
        const float peakNeg = std::max(maxNeg_pos, std::abs(maxNeg_neg));
        const float vCc1_charged = piStage.getCapacitorNegVoltage();
        const float vCc2_charged = piStage.getCapacitorPosVoltage();
        (void)vCc1_charged;
        (void)vCc2_charged;
        const float effBias1_charged = piStage.getEffectiveBiasPos();
        const float effBias2_charged = piStage.getEffectiveBiasNeg();

        std::cout << "  Drive Pos (EL34 Branch 1): Peak+ = " << std::setprecision(2) << maxPos_pos
                  << " V, Peak- = " << maxPos_neg << " V (Total = " << peakPos << " V)\n";
        std::cout << "  Drive Neg (EL34 Branch 2): Peak+ = " << maxNeg_pos
                  << " V, Peak- = " << maxNeg_neg << " V (Total = " << peakNeg << " V)\n";
        std::cout << "  Node u1 Peak = " << maxU1_pos << " V, Tube Grid vG1 Clamped = " << maxG1_pos
                  << " V (Stopper Drop = " << maxStopperDrop1 << " V)\n";
        std::cout << "  Node u2 Peak = " << maxU2_pos << " V, Tube Grid vG2 Clamped = " << maxG2_pos
                  << " V (Stopper Drop = " << maxStopperDrop2 << " V)\n";
        std::cout << "  Effective DC Bias after burst: Grid 1 = " << effBias1_charged << " V, Grid 2 = " << effBias2_charged
                  << " V (nominal = -38.0 V)\n";

        bool pass = true;
        if (peakPos < 80.0f || peakNeg < 80.0f) {
            std::cerr << "  [FAIL] Overdrive output swing too low!\n";
            pass = false;
        }
        // Grid conduction must clamp positive grid swing
        if (maxG1_pos > 2.5f || maxG2_pos > 2.5f) {
            std::cerr << "  [FAIL] Grid conduction failed to clamp positive grid potential!\n";
            pass = false;
        }
        // Stopper drop must be positive when conducting
        if (maxStopperDrop1 < 1.0f || maxStopperDrop2 < 1.0f) {
            std::cerr << "  [FAIL] Insufficient stopper resistor voltage drop!\n";
            pass = false;
        }
        // Grid potential must never be negative when conducting grid current
        if (maxG1_pos < 0.0f || maxG2_pos < 0.0f) {
            std::cerr << "  [FAIL] Inconsistent negative grid potential during conduction!\n";
            pass = false;
        }
        // Capacitor charge must accumulate, shifting effective bias negatively
        if (effBias2_charged > -50.0f) {
            std::cerr << "  [FAIL] Insufficient dynamic bias shift / blocking distortion charge accumulation!\n";
            pass = false;
        }

        // Recovery check: 0V input for 1000 ms
        float biasAt100ms = 0.0f;
        float biasAt250ms = 0.0f;
        float biasAt1000ms = 0.0f;
        const int samples100ms = static_cast<int>(0.100 * sampleRate);
        const int samples250ms = static_cast<int>(0.250 * sampleRate);
        const int samples1000ms = static_cast<int>(1.000 * sampleRate);

        for (int i = 0; i <= samples1000ms; ++i) {
            (void)piStage.processSample(0.0f, 0.0f);
            if (i == samples100ms) biasAt100ms = piStage.getEffectiveBiasNeg();
            if (i == samples250ms) biasAt250ms = piStage.getEffectiveBiasNeg();
            if (i == samples1000ms) biasAt1000ms = piStage.getEffectiveBiasNeg();
        }

        std::cout << "  Coupled Network Recovery Trajectory (distinct from isolated linear tau = 4.84 ms):\n";
        std::cout << "    t = 100 ms:  Effective Bias = " << biasAt100ms << " V (significant recovery towards -38V)\n";
        std::cout << "    t = 250 ms:  Effective Bias = " << biasAt250ms << " V (near quiescent)\n";
        std::cout << "    t = 1000 ms: Effective Bias = " << biasAt1000ms << " V (fully settled)\n";

        if (biasAt250ms < effBias2_charged + 30.0f) {
            std::cerr << "  [FAIL] Bias did not recover significantly towards quiescent state!\n";
            pass = false;
        }
        if (biasAt1000ms < biasAt250ms) {
            std::cerr << "  [FAIL] Bias recovery trajectory is non-monotonic!\n";
            pass = false;
        }
        if (std::abs(biasAt1000ms - (-38.0f)) > 1.0f) {
            std::cerr << "  [FAIL] Stage did not settle back to -38V nominal bias after recovery!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Dynamic grid coupling, stopper drops, and coupled recovery verified.\n";
        } else {
            allTestsPassed = false;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 6: Strict Mutation Counter-Tests (Gegenproben)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 6: Strict Mutation Counter-Tests (Gegenproben) ---\n";
    {
        // Gegenprobe A: Bypassed high-pass mutation
        dsp::circuits::poweramps::PhaseInverterBritLead mutatedHpPi;
        mutatedHpPi.prepare(sampleRate);
        mutatedHpPi.setBypassHighpassForTest(true);
        const float mutatedFc = mutatedHpPi.getHpCutoff();
        std::cout << "  Counter-Test A (Bypassed Highpass): Cutoff = " << mutatedFc << " Hz\n";
        if (mutatedFc == 0.0f) {
            std::cout << "  [PASS] Gegenprobe A: High-pass bypass mutation strictly rejected (cutoff = 0 Hz).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe A: High-pass mutation was not detected!\n";
            allTestsPassed = false;
        }

        // Gegenprobe B: Common-mode NFB injection mutation
        dsp::circuits::poweramps::PhaseInverterBritLead mutatedNfbPi;
        mutatedNfbPi.prepare(sampleRate);
        mutatedNfbPi.setDisconnectCg2ForTest(true);
        mutatedNfbPi.reset();
        double mutatedNfbSumDiff = 0.0;
        for (int i = 0; i < 4800; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float nfbIn = 0.05f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t));
            const auto pNfb = mutatedNfbPi.processSample(0.0f, nfbIn);
            mutatedNfbSumDiff += (pNfb.drivePos - pNfb.driveNeg) * std::sin(2.0 * std::numbers::pi * 1000.0 * t);
        }
        const double mutatedNfbDiffGain = 2.0 * mutatedNfbSumDiff / (4800.0 * 0.05f);
        std::cout << "  Counter-Test B (Common-Mode NFB Mutation): Measured differential gain = " << mutatedNfbDiffGain << "\n";
        if (mutatedNfbDiffGain > -45.0 || mutatedNfbDiffGain < -65.0) {
            std::cout << "  [PASS] Gegenprobe B: Common-mode NFB injection strictly rejected (gain "
                      << mutatedNfbDiffGain << " outside required range).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe B: Common-mode NFB mutation failed to be rejected!\n";
            allTestsPassed = false;
        }

        // Gegenprobe C: Authentic C18 Node Placement Verification
        // Schematic Drawing 2: C18 (47 pF) connects across post-coupling bias nodes u2 and u1.
        // Mutated model connects C18 incorrectly across plates (vp1 - vp2).
        dsp::circuits::poweramps::PhaseInverterBritLead nominalPi;
        dsp::circuits::poweramps::PhaseInverterBritLead mutatedC18Pi;
        nominalPi.prepare(sampleRate);
        mutatedC18Pi.prepare(sampleRate);
        mutatedC18Pi.setMutateC18ConnectionForTest(true);
        nominalPi.reset();
        mutatedC18Pi.reset();

        double maxC18Discrepancy = 0.0;
        for (int i = 0; i < 4800; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 2.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 10000.0 * t));
            const auto pNom = nominalPi.processSample(in, 0.0f);
            const auto pMut = mutatedC18Pi.processSample(in, 0.0f);
            maxC18Discrepancy = std::max(maxC18Discrepancy, (double)std::abs(pNom.drivePos - pMut.drivePos));
        }
        std::cout << "  Counter-Test C (Authentic C18 Node Placement): HF DrivePos Discrepancy = "
                  << maxC18Discrepancy << " V\n";
        if (maxC18Discrepancy > 0.05) {
            std::cout << "  [PASS] Gegenprobe C: Incorrect plate-connected C18 model strictly distinguished & rejected (discrepancy = "
                      << maxC18Discrepancy << " V > 0.05 V).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe C: Failed to distinguish C18 connection!\n";
            allTestsPassed = false;
        }

        // Gegenprobe D: Old heuristic LTP model rejection (>85V physical swing required)
        dsp::circuits::poweramps::PhaseInverterLTP oldHeuristicPi{28.0f, 0.08f, 38.0f};
        oldHeuristicPi.prepare(sampleRate);
        float oldPeak = 0.0f;
        for (int i = 0; i < 4800; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 10.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t));
            const auto p = oldHeuristicPi.processSample(in, 0.0f);
            oldPeak = std::max(oldPeak, std::max(std::abs(p.drivePos), std::abs(p.driveNeg)));
        }
        std::cout << "  Counter-Test D (Old Heuristic LTP Model): Overdrive Peak = " << oldPeak << " V\n";
        if (oldPeak <= 45.0f) {
            std::cout << "  [PASS] Gegenprobe D: Old heuristic 38V model correctly rejected by physical >85V criterion.\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe D: Old heuristic model unexpectedly passed physical criterion!\n";
            allTestsPassed = false;
        }

        // Gegenprobe E: Frozen capacitor mutation
        dsp::circuits::poweramps::PhaseInverterBritLead mutatedFreezePi;
        mutatedFreezePi.prepare(sampleRate);
        mutatedFreezePi.setFreezeCapacitorChargeForTest(true);
        mutatedFreezePi.reset();
        for (int i = 0; i < 24000; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 10.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t));
            (void)mutatedFreezePi.processSample(in, 0.0f);
        }
        const float frozenEffBias = mutatedFreezePi.getEffectiveBiasNeg();
        std::cout << "  Counter-Test E (Frozen Capacitor Mutation): Effective Bias = " << frozenEffBias
                  << " V (expected = -38.0 V)\n";
        if (std::abs(frozenEffBias - (-38.0f)) < 0.1f) {
            std::cout << "  [PASS] Gegenprobe E: Frozen capacitor charge mutation strictly rejected (failed dynamic bias shift requirement).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe E: Frozen capacitor mutation not detected!\n";
            allTestsPassed = false;
        }

        // Gegenprobe F: Missing load back-reaction mutation
        dsp::circuits::poweramps::PhaseInverterBritLead normalReactionPi;
        dsp::circuits::poweramps::PhaseInverterBritLead noReactionPi;
        normalReactionPi.prepare(sampleRate);
        noReactionPi.prepare(sampleRate);
        noReactionPi.setDisableLoadBackReactionForTest(true);

        normalReactionPi.reset();
        noReactionPi.reset();
        float maxVp1Normal = 0.0f;
        float maxVp1NoLoad = 0.0f;

        for (int i = 0; i < 4800; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 10.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * t));
            (void)normalReactionPi.processSample(in, 0.0f);
            (void)noReactionPi.processSample(in, 0.0f);
            maxVp1Normal = std::max(maxVp1Normal, normalReactionPi.getVp1());
            maxVp1NoLoad = std::max(maxVp1NoLoad, noReactionPi.getVp1());
        }

        const float plateDelta = maxVp1NoLoad - maxVp1Normal;
        std::cout << "  Counter-Test F (Missing Load Back-Reaction): Vp1 Normal = " << maxVp1Normal
                  << " V, Vp1 NoLoad = " << maxVp1NoLoad << " V (delta = " << plateDelta << " V)\n";
        if (plateDelta > 5.0f) {
            std::cout << "  [PASS] Gegenprobe F: Missing plate load back-reaction strictly rejected (plate swing uncompressed by "
                      << plateDelta << " V).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe F: Missing plate load back-reaction was not detected!\n";
            allTestsPassed = false;
        }

        // Gegenprobe G: Mutated C17 Value (10 nF instead of 100 nF)
        {
            dsp::circuits::poweramps::NFBNetworkBritLead mutC17Net;
            mutC17Net.prepare(192000.0);
            mutC17Net.setPresence(1.0f);
            mutC17Net.setMutateC17ForTest(10.0e-9);

            const auto nominalRef = BritLeadNFBReference::evaluateAnalog(1000.0, 1.0);
            const double b0 = mutC17Net.getB0();
            const double b1 = mutC17Net.getB1();
            const double a1 = mutC17Net.getA1();
            const double w = 2.0 * std::numbers::pi * 1000.0;
            const std::complex<double> z = std::polar(1.0, w / 192000.0);
            const std::complex<double> H_mut = (b0 + b1 / z) / (1.0 + a1 / z);
            const double magMut = 20.0 * std::log10(std::abs(H_mut));
            const double discrepancy = std::abs(magMut - nominalRef.mag_db);

            std::cout << "  Counter-Test G (Mutated C17 = 10 nF): Discrepancy at 1 kHz / Pres 1.0 = "
                      << discrepancy << " dB\n";
            if (discrepancy > 5.0) {
                std::cout << "  [PASS] Gegenprobe G: Mutated C17 capacitor value strictly distinguished & rejected (error = "
                          << discrepancy << " dB > 0.1 dB bound).\n";
            } else {
                std::cerr << "  [FAIL] Gegenprobe G: Mutated C17 was not detected!\n";
                allTestsPassed = false;
            }
        }

        // Gegenprobe H: Mutated Potentiometer Wiring (Inverted LIN taper)
        {
            dsp::circuits::poweramps::NFBNetworkBritLead mutPotNet;
            mutPotNet.prepare(192000.0);
            mutPotNet.setPresence(1.0f);
            mutPotNet.setMutatePotWiringForTest(true);

            const auto nominalRef = BritLeadNFBReference::evaluateAnalog(10000.0, 1.0);
            const double b0 = mutPotNet.getB0();
            const double b1 = mutPotNet.getB1();
            const double a1 = mutPotNet.getA1();
            const double w = 2.0 * std::numbers::pi * 10000.0;
            const std::complex<double> z = std::polar(1.0, w / 192000.0);
            const std::complex<double> H_mut = (b0 + b1 / z) / (1.0 + a1 / z);
            const double magMut = 20.0 * std::log10(std::abs(H_mut));
            const double discrepancy = std::abs(magMut - nominalRef.mag_db);

            std::cout << "  Counter-Test H (Inverted Presence Potentiometer Wiring): Discrepancy at 10 kHz / Pres 1.0 = "
                      << discrepancy << " dB\n";
            if (discrepancy > 15.0) {
                std::cout << "  [PASS] Gegenprobe H: Inverted pot wiring strictly distinguished & rejected (error = "
                          << discrepancy << " dB > 0.1 dB bound).\n";
            } else {
                std::cerr << "  [FAIL] Gegenprobe H: Inverted pot wiring was not detected!\n";
                allTestsPassed = false;
            }
        }

        // Gegenprobe I: Mutated / Missing PI Return Current in PowerampEL34
        {
            dsp::circuits::poweramps::PowerampEL34 ampNom;
            dsp::circuits::poweramps::PowerampEL34 ampMut;
            ampNom.prepare(sampleRate);
            ampMut.prepare(sampleRate);
            ampNom.setPresence(0.0f);
            ampMut.setPresence(0.0f);
            ampNom.setFeedbackFactor(-1.0f);
            ampMut.setFeedbackFactor(-1.0f);
            ampMut.setMutateNoPIReturnForTest(true);

            auto measureAmp = [](dsp::circuits::poweramps::PowerampEL34& a) -> double {
                a.reset();
                constexpr int warmup = 9600;
                constexpr int measure = 9600;
                for (int i = 0; i < warmup; ++i) {
                    const double t = static_cast<double>(i) / sampleRate;
                    (void)a.processSample(0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
                }
                double sumSq = 0.0;
                for (int i = 0; i < measure; ++i) {
                    const double t = static_cast<double>(warmup + i) / sampleRate;
                    const float s = a.processSample(0.10f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * t)));
                    sumSq += s * s;
                }
                return std::sqrt(sumSq / measure);
            };

            const double outNom = measureAmp(ampNom);
            const double outMut = measureAmp(ampMut);
            const double deltaRms = std::abs(outMut - outNom);

            std::cout << "  Counter-Test I (Missing PI Return Current): Nominal = " << outNom
                      << " V, Mutated = " << outMut << " V (delta = " << deltaRms * 1000.0 << " mV)\n";
            if (deltaRms > 0.050) {
                std::cout << "  [PASS] Gegenprobe I: Missing PI return current strictly distinguished & rejected (delta = "
                          << deltaRms * 1000.0 << " mV > 50 mV bound).\n";
            } else {
                std::cerr << "  [FAIL] Gegenprobe I: Missing PI return current was not detected!\n";
                allTestsPassed = false;
            }
        }
    }

    // -------------------------------------------------------------------------
    // TEST 7: Authentic JCM800 NFB & Presence Network Verification (Drawing 2)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 7: Authentic JCM800 NFB & Presence Network Verification (Drawing 2) ---\n";
    {
        bool test7Passed = true;
        const std::vector<double> rates = { 192000.0, 384000.0 };
        const std::vector<double> presences = { 0.0, 0.5, 1.0 };
        const std::vector<double> freqs = { 20.0, 100.0, 1000.0, 5000.0, 10000.0 };

        double globalMaxMagErrDiscrete = 0.0;
        double globalMaxPhaseErrDiscrete = 0.0;
        double globalMaxMagErrAnalog = 0.0;
        double globalMaxPhaseErrAnalog = 0.0;

        for (double fs : rates) {
            std::cout << "\n  [Rate fs = " << static_cast<int>(fs / 1000.0) << " kHz]\n";

            for (double p : presences) {
                dsp::circuits::poweramps::NFBNetworkBritLead net;
                net.prepare(fs);
                net.setPresence(static_cast<float>(p));

                if (mutateC17) {
                    net.setMutateC17ForTest(10.0e-9);
                }
                if (mutatePotWiring) {
                    net.setMutatePotWiringForTest(true);
                }

                std::cout << "    Presence = " << p << ":\n";

                for (double f : freqs) {
                    // 1. Independent complex analytical references (passive network)
                    const auto refAnalog = BritLeadNFBReference::evaluateAnalog(f, p);
                    const auto refDiscrete = BritLeadNFBReference::evaluateDiscrete(f, p, fs);

                    // 2. Product filter evaluation (Direct Form II z-domain response)
                    const double b0 = net.getB0();
                    const double b1 = net.getB1();
                    const double a1 = net.getA1();

                    const double w = 2.0 * std::numbers::pi * f;
                    const std::complex<double> z = std::polar(1.0, w / fs);
                    const std::complex<double> H_prod = (b0 + b1 / z) / (1.0 + a1 / z);

                    const double magProd = 20.0 * std::log10(std::abs(H_prod));
                    const double phaseProd = std::arg(H_prod) * 180.0 / std::numbers::pi;

                    // Also verify sample processing consistency with coherent integer-period measurement
                    net.reset();
                    const int measureSamples = static_cast<int>(fs);
                    const int burstSamples = 2 * measureSamples;
                    double sumCos = 0.0, sumSin = 0.0;
                    for (int i = 0; i < burstSamples; ++i) {
                        const double t = static_cast<double>(i) / fs;
                        const float in = static_cast<float>(std::sin(w * t));
                        const float out = net.processSample(in, 0.0f);
                        if (i >= measureSamples) {
                            sumCos += out * std::cos(w * t);
                            sumSin += out * std::sin(w * t);
                        }
                    }
                    const double measMag = 2.0 * std::hypot(sumCos, sumSin) / measureSamples;
                    const double sampleProcDiffDb = std::abs(20.0 * std::log10(measMag) - magProd);
                    if (sampleProcDiffDb >= 0.05) {
                        std::cerr << "      [FAIL] Sample processing measurement discrepancy at "
                                  << f << " Hz, Presence " << p << " (diff = " << sampleProcDiffDb << " dB >= 0.05 dB)!\n";
                        test7Passed = false;
                    }

                    // Deviations
                    const double errMagDisc = std::abs(magProd - refDiscrete.mag_db);
                    const double errPhaseDisc = std::abs(phaseProd - refDiscrete.phase_deg);
                    const double errMagAnalog = std::abs(magProd - refAnalog.mag_db);
                    const double errPhaseAnalog = std::abs(phaseProd - refAnalog.phase_deg);

                    globalMaxMagErrDiscrete = std::max(globalMaxMagErrDiscrete, errMagDisc);
                    globalMaxPhaseErrDiscrete = std::max(globalMaxPhaseErrDiscrete, errPhaseDisc);
                    globalMaxMagErrAnalog = std::max(globalMaxMagErrAnalog, errMagAnalog);
                    globalMaxPhaseErrAnalog = std::max(globalMaxPhaseErrAnalog, errPhaseAnalog);

                    std::cout << "      f = " << std::setw(5) << static_cast<int>(f) << " Hz: "
                              << "Prod = " << std::setw(6) << magProd << " dB, " << std::setw(6) << phaseProd << " deg | "
                              << "DiscRef = " << std::setw(6) << refDiscrete.mag_db << " dB | "
                              << "AnaRef = " << std::setw(6) << refAnalog.mag_db << " dB | "
                              << "dMagAna = " << std::setw(6) << errMagAnalog << " dB, "
                              << "dPhAna = " << std::setw(6) << errPhaseAnalog << " deg\n";

                    // Strict criteria per Codex:
                    // Discrete deviation: |dMag| <= 0.01 dB, |dPhase| <= 0.05 deg
                    // Analog deviation:   |dMag| <= 0.10 dB, |dPhase| <= 1.00 deg
                    if (errMagDisc > 0.01 || errPhaseDisc > 0.05) {
                        std::cerr << "      [FAIL] Discrete model discrepancy at " << f << " Hz, Presence " << p << "!\n";
                        test7Passed = false;
                    }
                    if (errMagAnalog > 0.10 || errPhaseAnalog > 1.00) {
                        std::cerr << "      [FAIL] Analog tolerance exceeded (>0.1 dB or >1.0 deg) at " << f << " Hz, Presence " << p << "!\n";
                        test7Passed = false;
                    }
                }
            }
        }

        // ---------------------------------------------------------------------
        // Part B: Connected Node F KCL Port Balance (Bilateral PI Dynamic Coupling)
        // Solves independent passive balance:
        // (G22 + G23 + Y_C17/VR6) * F = k_tap * G22 * Vsec + I_PI,z^-1
        // ---------------------------------------------------------------------
        std::cout << "\n  --- Part B: Connected Node F KCL Balance with Dynamic PI Return Current ---\n";
        double maxKclErrorDb = 0.0;
        double maxKclPhaseDeg = 0.0;
        for (double fs : rates) {
            for (double p : presences) {
                dsp::circuits::poweramps::PhaseInverterBritLead stage;
                stage.prepare(fs);
                dsp::circuits::poweramps::NFBNetworkBritLead net;
                net.prepare(fs);
                net.setPresence(static_cast<float>(p));
                if (mutateC17) {
                    net.setMutateC17ForTest(10.0e-9);
                }
                if (mutatePotWiring) {
                    net.setMutatePotWiringForTest(true);
                }

                constexpr double f = 1000.0;
                const double pi = std::numbers::pi;
                double previousReturn = 0.0;
                std::complex<double> sf{}, sr{}, ss{};
                const int n = static_cast<int>(fs);

                for (int i = 0; i < 2 * n; ++i) {
                    const double w = 2.0 * pi * f * static_cast<double>(i) / fs;
                    const float sec = static_cast<float>(std::sin(w));
                    const float retIn = mutateNoPiReturn ? 0.0f : static_cast<float>(previousReturn);
                    const float vf = net.processSample(sec, retIn);
                    (void)stage.processSample(0.0f, vf);

                    // Reconstruct physical return current from stage
                    const double ret = stage.getReturnCurrentToNodeF(vf);
                    if (i >= n) {
                        const std::complex<double> basis(std::sin(w), std::cos(w));
                        sf += static_cast<double>(vf) * basis;
                        sr += previousReturn * basis;
                        ss += static_cast<double>(sec) * basis;
                    }
                    previousReturn = ret;
                }
                sf *= 2.0 / n;
                sr *= 2.0 / n;
                ss *= 2.0 / n;

                // Independent passive Node F KCL target balance:
                // (G22 + G23 + Y_C17/VR6) * F = k_tap * G22 * Vsec + I_PI,z^-1
                const std::complex<double> s(0.0, 2.0 * fs * std::tan(pi * f / fs));
                const std::complex<double> yp = 1.0 / (22000.0 * (1.0 - p) + 1.0 / (s * 100.0e-9));
                const std::complex<double> passive = 1.0 / 100000.2 + 1.0 / 4700.0 + yp;
                const std::complex<double> expected = (ss * (std::sqrt(0.5) / 100000.2) + sr) / passive;
                const double kclErrDb = std::abs(20.0 * std::log10(std::abs(sf / expected)));
                const double kclPhaseErrDeg = std::abs(std::arg(sf / expected) * 180.0 / pi);

                maxKclErrorDb = std::max(maxKclErrorDb, kclErrDb);
                maxKclPhaseDeg = std::max(maxKclPhaseDeg, kclPhaseErrDeg);

                std::cout << "    [fs = " << static_cast<int>(fs / 1000.0) << " kHz, Pres = " << p << "]: "
                          << "Measured F = " << std::abs(sf) << " V, Expected F = " << std::abs(expected) << " V | "
                          << "KCL Error = " << kclErrDb << " dB, Phase Error = " << kclPhaseErrDeg << " deg\n";

                if (kclErrDb > 0.10 || kclPhaseErrDeg > 1.00) {
                    std::cerr << "      [FAIL] Connected Node F KCL balance discrepancy: error = "
                              << kclErrDb << " dB (bound: <= 0.10 dB), phase = "
                              << kclPhaseErrDeg << " deg (bound: <= 1.00 deg) at fs = " << fs << ", Pres = " << p << "!\n";
                    test7Passed = false;
                }
            }
        }
        std::cout << "  Max Connected Node F KCL Error: Mag = " << maxKclErrorDb
                  << " dB (bound: <= 0.10 dB), Phase = " << maxKclPhaseDeg << " deg (bound: <= 1.00 deg)\n";

        std::cout << "\n  --- JCM800 NFB & Presence Global Error Summary ---\n";
        std::cout << "  Max Deviation from Discrete Reference: Mag = " << globalMaxMagErrDiscrete
                  << " dB (bound: <= 0.01 dB), Phase = " << globalMaxPhaseErrDiscrete << " deg (bound: <= 0.05 deg)\n";
        std::cout << "  Max Deviation from Analog Reference:   Mag = " << globalMaxMagErrAnalog
                  << " dB (bound: <= 0.10 dB), Phase = " << globalMaxPhaseErrAnalog << " deg (bound: <= 1.00 deg)\n";

        if (test7Passed) {
            std::cout << "  [PASS] JCM800 NFB and Presence network matches analytical reference across all frequencies and rates.\n";
        } else {
            std::cerr << "  [FAIL] JCM800 NFB and Presence network failed verification criteria!\n";
            allTestsPassed = false;
        }
    }

    // =========================================================================
    // TEST 8: JCM800 2203 EL34 Anode and Screen Grid Model with R35-R38 Resistors
    // =========================================================================
    {
        std::cout << "\n--- TEST 8: JCM800 2203 EL34 Anode and Screen Grid Model (R35-R38) ---\n";
        bool test8Passed = true;

        // Independent Physical Reference Points derived from Mullard EL34 Datasheet:
        // Single tube: R_L_tube = 875 Ohm, R_screen = 1000 Ohm
        // Branch: 2x parallel tubes -> Ia_branch = 2 * Ia_single, Ig2_branch = 2 * Ig2_single
        // Screen pin voltage: Vsk = Vs_rail - 1000 * Ig2_single = Vs_rail - 500 * Ig2_branch
        // Anode voltage: Vak = Vb - 875 * Ia_single = Vb - 437.5 * Ia_branch

        struct EL34TestPoint {
            const char* name;
            float vDrive;      // Drive relative to Vbias=-38V (Vgk = vDrive + Vbias)
            float vSupply;     // Main B+ supply rail
            float vScreenRail; // Filtered screen supply rail (T1 choke output)
            float expIaSingle; // Single tube anode current (A)
            float expIg2Single;// Single tube screen current (A)
            float expVak;      // Tube Vak (V)
            float expVsk;      // Tube Vsk at pin (V)
            float expDrop;     // Screen resistor drop (V) = 1000 * Ig2_single
            float tolIa;       // Permitted tolerance for Ia (A)
            float tolDrop;     // Permitted tolerance for drop (V)
        };

        const EL34TestPoint testPoints[] = {
            // Point 0: Independent Primary Source Operating Point (Mullard EL34 Issue 2, Sheet 256-1 p. 1: Va=250V, Vs=250V, Vgk=-13.5V -> Ia=100mA, Ig2=14.9mA)
            // Constructed validation fixture rails: B+ = 250 + 875*.1 = 337.5V, Screen Rail = 250 + 1000*.0149 = 264.9V, vDrive = -13.5 - (-38) = 24.5V
            { "Point 0: Independent Mullard Datasheet Operating Point",
              24.5f, 337.5f, 264.9f,
              0.10000f, 0.01490f, 250.00f, 250.00f, 14.90f,
              0.0050f, 0.50f },

            // Point 1: JCM800 2203 Quiescent Operating Point (Regression baseline: Vgk = -38V, Vb = 460V, Vs_rail = 455V)
            { "Point 1: Quiescent Operating Point (Regression Baseline)",
              0.0f, 460.0f, 455.0f,
              0.04477f, 0.00667f, 420.83f, 448.33f, 6.67f,
              0.0020f, 0.50f },

            // Point 2: JCM800 2203 Moderate Dynamic Drive (Regression baseline: Vgk = -28V, Vb = 455V, Vs_rail = 445V)
            { "Point 2: Moderate Dynamic Drive (Regression Baseline)",
              10.0f, 455.0f, 445.0f,
              0.11470f, 0.01709f, 354.64f, 427.91f, 17.09f,
              0.0050f, 1.00f },

            // Point 3: Model Anode Knee & Screen Diversion Coupling (Regression Baseline: Vak=35V < V_knee=38V, Vsk=250V, Vgk=-13.5V)
            // Evaluates numerical 2D solver coupling in the modeled knee region where space-charge screen diversion is active.
            // Note: Stated currents (72.71mA / 40.93mA) and constructed rails are internal model regression baselines,
            // not an independently validated primary source knee operating point (Mullard Sheet 357-7 lacks Ig2 curves).
            // Constructed rails: vSupply = 35 + 875 * 0.07271 = 98.62V, vScreenRail = 250 + 1000 * 0.04093 = 290.93V, vDrive = 24.5V
            { "Point 3: Model Knee & Screen Diversion Coupling (Regression Baseline)",
              24.5f, 98.62f, 290.93f,
              0.07271f, 0.04093f, 35.00f, 250.00f, 40.93f,
              0.0050f, 1.00f },

            // Point 4: Lowered Screen Supply Rail (Regression baseline: Vgk = -28V, Vb = 455V, Vs_rail = 350V)
            { "Point 4: Lowered Screen Supply Rail (Regression Baseline)",
              10.0f, 455.0f, 350.0f,
              0.04795f, 0.00714f, 413.05f, 342.86f, 7.14f,
              0.0030f, 0.50f }
        };

        for (const auto& tp : testPoints) {
            const auto res = dsp::circuits::poweramps::PowerampEL34::solveBranch(
                tp.vDrive, tp.vSupply, tp.vScreenRail,
                tp.expVak, tp.expVsk,
                mutateNoScreenFeedback);

            const float errIa = std::abs(res.iAnodeSingle - tp.expIaSingle);
            const float errDrop = std::abs(res.screenDrop - tp.expDrop);
            const float branchIaTarget = 2.0f * tp.expIaSingle;
            const float branchIg2Target = 2.0f * tp.expIg2Single;
            const float errBranchIa = std::abs(res.iAnodeBranch - branchIaTarget);
            const float errBranchIg2 = std::abs(res.iScreenBranch - branchIg2Target);

            std::cout << "  " << tp.name << " (Vgk = " << (-38.0f + tp.vDrive) << " V, Vb = " << tp.vSupply << " V, Vs_rail = " << tp.vScreenRail << " V):\n"
                      << "    Single Tube: Measured Ia = " << res.iAnodeSingle * 1000.0f << " mA (Target: " << tp.expIaSingle * 1000.0f << " mA), "
                      << "Ig2 = " << res.iScreenSingle * 1000.0f << " mA (Target: " << tp.expIg2Single * 1000.0f << " mA)\n"
                      << "    Voltages:    Vak = " << res.vAk << " V (Target: " << tp.expVak << " V), "
                      << "Vsk = " << res.vSk << " V (Target: " << tp.expVsk << " V), "
                      << "Rscreen Drop = " << res.screenDrop << " V (Target: " << tp.expDrop << " V)\n"
                      << "    Branch (2x): Measured Ia = " << res.iAnodeBranch * 1000.0f << " mA (Target: " << branchIaTarget * 1000.0f << " mA), "
                      << "Ig2 = " << res.iScreenBranch * 1000.0f << " mA (Target: " << branchIg2Target * 1000.0f << " mA)\n"
                      << "    Errors:      delta_Ia = " << errIa * 1000.0f << " mA (bound: " << tp.tolIa * 1000.0f << " mA), "
                      << "delta_Drop = " << errDrop << " V (bound: " << tp.tolDrop << " V), "
                      << "Newton Iters = " << res.iterations << "\n";

            if (errIa > tp.tolIa || errDrop > tp.tolDrop || errBranchIa > 2.0f * tp.tolIa || errBranchIg2 > 2.0f * tp.tolDrop / 1000.0f) {
                std::cerr << "    [FAIL] Operating point " << tp.name << " exceeded tolerance bounds!\n";
                test8Passed = false;
            }
        }

        // Point 5: Counter-Test (Gegenprobe J): Missing Screen Resistor Feedback
        // If mutateNoScreenFeedback is active, screen drop is 0V and Ia is heavily uncompressed.
        // In nominal mode, we test both nominal and mutated solver side-by-side to verify strict rejection.
        {
            std::cout << "\n  --- Counter-Test (Gegenprobe J): Missing Screen Resistor Feedback (Rscreen = 0) ---\n";
            // Tested at Physical Knee point: Vak = 35V, Vsk = 250V, Vgk = -13.5V (vDrive = 24.5V, Vb = 98.62V, Vs_rail = 290.93V)
            const auto nomRes = dsp::circuits::poweramps::PowerampEL34::solveBranch(
                24.5f, 98.62f, 290.93f, 35.00f, 250.00f, false);
            const auto mutRes = dsp::circuits::poweramps::PowerampEL34::solveBranch(
                24.5f, 98.62f, 290.93f, 35.00f, 250.00f, true);

            const float expectedScreenDrop = 40.93f;
            const float mutDropDiscrepancy = std::abs(mutRes.screenDrop - expectedScreenDrop);
            const float uncompressedCurrentError = (mutRes.iAnodeSingle - nomRes.iAnodeSingle) * 1000.0f;

            const float activeDrop = mutateNoScreenFeedback ? mutRes.screenDrop : nomRes.screenDrop;
            const float activeDiscrepancy = std::abs(activeDrop - expectedScreenDrop);

            std::cout << "    Nominal Screen Drop = " << nomRes.screenDrop << " V, Single Ia = " << nomRes.iAnodeSingle * 1000.0f << " mA\n"
                      << "    Mutated Screen Drop = " << mutRes.screenDrop << " V, Single Ia = " << mutRes.iAnodeSingle * 1000.0f << " mA\n"
                      << "    Physical Discrepancy (Mutant vs Expected): Drop Error = " << mutDropDiscrepancy
                      << " V, Excess Uncompressed Ia = " << uncompressedCurrentError << " mA\n";

            if (mutateNoScreenFeedback) {
                // When CLI flag --mutate-no-screen-feedback is passed:
                // Measured screen drop is 0.00 V, which must fail the required bound <= 2.0 V against expected 40.93 V.
                if (activeDiscrepancy > 2.0f) {
                    std::cerr << "    [FAIL] Mutation strictly rejected: Screen drop discrepancy = "
                              << activeDiscrepancy << " V (expected <= 2.0 V) due to missing R35-R38 feedback!\n";
                    test8Passed = false;
                }
            } else {
                // In nominal test run: verify that mutated model exhibits massive discrepancy (> 30 V and > 5 mA)
                if (mutDropDiscrepancy > 30.0f && uncompressedCurrentError > 5.0f) {
                    std::cout << "    [PASS] Gegenprobe J: Missing screen resistor feedback strictly distinguished & rejected\n"
                              << "           (Drop discrepancy = " << mutDropDiscrepancy << " V > 30 V, Uncompressed Ia excess = "
                              << uncompressedCurrentError << " mA > 5 mA).\n";
                } else {
                    std::cerr << "    [FAIL] Gegenprobe J: Missing screen resistor feedback was not properly distinguished!\n";
                    test8Passed = false;
                }
            }
        }

        if (test8Passed) {
            std::cout << "  [PASS] Marshall JCM800 2203 EL34 Anode and Screen Grid Model with R35-R38 verified.\n";
        } else {
            std::cerr << "  [FAIL] Marshall JCM800 2203 EL34 Anode and Screen Grid Model failed verification!\n";
            allTestsPassed = false;
        }
    }


    std::cout << "\n=================================================================\n";
    if (allTestsPassed) {
        std::cout << ">>> ALL JCM800 PHASE INVERTER TESTS PASSED: EXIT 0 <<<\n";
        std::cout << "=================================================================\n";
        return 0;
    } else {
        std::cerr << ">>> SOME JCM800 PHASE INVERTER TESTS FAILED: EXIT 1 <<<\n";
        std::cout << "=================================================================\n";
        return 1;
    }
}
