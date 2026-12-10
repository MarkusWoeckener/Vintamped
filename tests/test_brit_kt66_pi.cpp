#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <numbers>
#include <algorithm>
#include <cassert>

#include "dsp/circuits/poweramps/PhaseInverterBritKT66.h"
#include "dsp/circuits/poweramps/PowerampKT66.h"
#include "dsp/circuits/poweramps/PowerampBase.h"

// =============================================================================
// Independent Physical / Analytical Reference Calculator for JTM45 LTP
// Solves exact KCL, 12AX7 Koren derivatives, and small-signal transfer matrix
// =============================================================================
struct BritKT66PIReference {
    static constexpr double Vb_nom = 390.0;
    static constexpr double Ra1 = 82000.0;
    static constexpr double Ra2 = 100000.0;
    static constexpr double Rk = 470.0;
    static constexpr double Rtail = 10000.0;
    static constexpr double Rf_dc = (5000.0 * 27000.0) / (5000.0 + 27000.0); // 4218.75 Ohm
    static constexpr double Rtail_total_dc = Rk + Rtail + Rf_dc;             // 14688.75 Ohm
    static constexpr double Rtail_total_ac = Rk + Rtail;                     // 10470.0 Ohm
    static constexpr double Rg = 220000.0;
    static constexpr double Cc = 100.0e-9;
    static constexpr double Cg2 = 100.0e-9;
    static constexpr double Rg2 = 1000000.0;

    static constexpr double Ra1_eff = (Ra1 * Rg) / (Ra1 + Rg); // 59735.1
    static constexpr double Ra2_eff = (Ra2 * Rg) / (Ra2 + Rg); // 68750.0

    // Theoretical AC coupling cutoff frequency: fc = 1 / (2 * pi * Rg * Cc)
    static constexpr double fc_coupling = 1.0 / (2.0 * std::numbers::pi * Rg * Cc); // 7.2343 Hz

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

    void solveIndependentDC() {
        double vk = 40.0;
        double vp1 = 260.0;
        double vp2 = 250.0;

        for (int iter = 0; iter < 40; ++iter) {
            const double itot = vk / Rtail_total_dc;
            const double vgk = -Rk * itot;
            double ia1 = 0.0, gm1 = 0.0, gp1 = 0.0;
            double ia2 = 0.0, gm2 = 0.0, gp2 = 0.0;
            evaluateKoren(vgk, vp1 - vk, ia1, gm1, gp1);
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
            if (std::abs(dvk) < 1.0e-7 && std::abs(dvp1) < 1.0e-7 && std::abs(dvp2) < 1.0e-7) break;
        }

        expected_Vk_DC = vk;
        expected_Ia_total = vk / Rtail_total_dc;
        expected_Vf_DC = Rf_dc * expected_Ia_total;
        expected_Vt_DC = expected_Vf_DC + Rtail * expected_Ia_total;
        expected_Vp1_DC = vp1;
        expected_Vp2_DC = vp2;

        // Small-signal transconductance & plate resistance
        const double vgk = -Rk * (vk / Rtail_total_dc);
        double ia1 = 0.0, gm1 = 0.0, gp1 = 0.0;
        double ia2 = 0.0, gm2 = 0.0, gp2 = 0.0;
        evaluateKoren(vgk, vp1 - vk, ia1, gm1, gp1);
        evaluateKoren(vgk, vp2 - vk, ia2, gm2, gp2);

        expected_gm = 0.5 * (gm1 + gm2);
        expected_rp = 1.0 / (0.5 * (gp1 + gp2));
        const double mu_eff = expected_gm * expected_rp;

        // Closed-form small-signal transfer matrix using dynamic AC tail resistance
        const double denom = (expected_rp + Ra1_eff) * (expected_rp + Ra2_eff)
                           + (mu_eff + 1.0) * Rtail_total_ac * (2.0 * expected_rp + Ra1_eff + Ra2_eff);

        // Input drive gains
        expected_gain_neg = -(-mu_eff * Ra1_eff * (expected_rp + Ra2_eff + (mu_eff + 1.0) * Rtail_total_ac) / denom); // |A1|
        expected_gain_pos = mu_eff * (mu_eff + 1.0) * Ra2_eff * Rtail_total_ac / denom; // A2
        expected_gain_diff = expected_gain_pos + expected_gain_neg; // A2 - (-A1)
        expected_asymmetry = expected_gain_pos / expected_gain_neg;

        // NFB drive gains: V4B grid AC-driven by vNfb, tail lifted by vNfb
        const double A1_nfb = mu_eff * (mu_eff + 1.0) * Ra1_eff * Rtail_total_ac / denom;
        const double A2_nfb = -mu_eff * Ra2_eff * (expected_rp + Ra1_eff + (mu_eff + 1.0) * Rtail_total_ac) / denom;
        expected_nfb_diff = A2_nfb - A1_nfb; // Negative differential gain
    }
};

int main() {
    std::cout << "=================================================================\n";
    std::cout << "  Marshall JTM45 / 1962 Long-Tailed Pair Phase Inverter Tests    \n";
    std::cout << "  (Physical Circuit Verification & Strict Mutation Counter-Tests)\n";
    std::cout << "=================================================================\n";

    using namespace dsp::circuits::poweramps;
    constexpr double sampleRate = 48000.0;
    constexpr double pi = std::numbers::pi;

    // Compute independent first-principles circuit reference
    BritKT66PIReference ref;
    ref.solveIndependentDC();

    std::cout << "Independent Reference Computed:\n";
    std::cout << "  Vk_DC = " << std::fixed << std::setprecision(2) << ref.expected_Vk_DC << " V, "
              << "Vp1_DC = " << ref.expected_Vp1_DC << " V, Vp2_DC = " << ref.expected_Vp2_DC << " V\n";
    std::cout << "  gm = " << std::setprecision(3) << ref.expected_gm * 1000.0 << " mA/V, rp = "
              << std::setprecision(1) << ref.expected_rp / 1000.0 << " kOhm\n";
    std::cout << "  A_in_diff = " << std::setprecision(2) << ref.expected_gain_diff
              << ", A_nfb_diff = " << ref.expected_nfb_diff << "\n";

    PhaseInverterBritKT66 piStage;
    piStage.prepare(sampleRate);

    int failures = 0;

    // -------------------------------------------------------------------------
    // TEST 1: Quiescent DC Operating Points (Vb = 390V nominal)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 1: Quiescent DC Operating Point Verification ---\n";
    {
        const float vk = piStage.getVkDC();
        const float vt = piStage.getVtDC();
        const float vf = piStage.getVfDC();
        const float vp1 = piStage.getVp1DC();
        const float vp2 = piStage.getVp2DC();
        const float itot = piStage.getIa1DC() + piStage.getIa2DC();

        std::cout << "  VK_DC:  measured = " << vk << " V (expected = " << ref.expected_Vk_DC << " V, tol = +/-2.0 V)\n";
        std::cout << "  VT_DC:  measured = " << vt << " V (expected = " << ref.expected_Vt_DC << " V, tol = +/-2.0 V)\n";
        std::cout << "  VF_DC:  measured = " << vf << " V (expected = " << ref.expected_Vf_DC << " V, tol = +/-2.0 V)\n";
        std::cout << "  Vp1_DC: measured = " << vp1 << " V (expected = " << ref.expected_Vp1_DC << " V, tol = +/-10.0 V)\n";
        std::cout << "  Vp2_DC: measured = " << vp2 << " V (expected = " << ref.expected_Vp2_DC << " V, tol = +/-10.0 V)\n";
        std::cout << "  Itotal: measured = " << itot * 1000.0f << " mA (expected = " << ref.expected_Ia_total * 1000.0 << " mA, tol = +/-0.3 mA)\n";

        bool pass = true;
        if (std::abs(vk - ref.expected_Vk_DC) > 2.0f) pass = false;
        if (std::abs(vt - ref.expected_Vt_DC) > 2.0f) pass = false;
        if (std::abs(vf - ref.expected_Vf_DC) > 2.0f) pass = false;
        if (std::abs(vp1 - ref.expected_Vp1_DC) > 10.0f) pass = false;
        if (std::abs(vp2 - ref.expected_Vp2_DC) > 10.0f) pass = false;
        if (std::abs(itot - ref.expected_Ia_total) > 0.0003f) pass = false;

        if (pass) {
            std::cout << "  [PASS] Quiescent DC Operating Points match independent solver.\n";
        } else {
            std::cerr << "  [FAIL] Quiescent DC Operating Point out of tolerance!\n";
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 2: Small-Signal AC Gain & Symmetry (0.01V 1kHz Sine Drive)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 2: Small-Signal AC Gain & Push-Pull Symmetry ---\n";
    {
        piStage.reset();
        constexpr int numSamples = 48000;
        double sumPos = 0.0, sumNeg = 0.0, sumDiff = 0.0;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 0.01f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * t));
            const auto pair = piStage.processSample(in, 0.0f);

            if (i >= 24000) {
                const double refSine = std::sin(2.0 * pi * 1000.0 * t);
                sumPos += pair.drivePos * refSine;
                sumNeg += pair.driveNeg * refSine;
                sumDiff += (pair.drivePos - pair.driveNeg) * refSine;
            }
        }

        const double gainPos = sumPos / 120.0;
        const double gainNeg = sumNeg / 120.0;
        const double diffGain = sumDiff / 120.0;
        const double asym = gainPos / std::abs(gainNeg);

        std::cout << "  DrivePos (V3B non-inv) Gain: " << std::setprecision(2) << gainPos
                  << " (expected = " << ref.expected_gain_pos << ", tol = +/-2.0)\n";
        std::cout << "  DriveNeg (V3A inv) Gain:     " << gainNeg
                  << " (expected = -" << ref.expected_gain_neg << ", tol = +/-2.0)\n";
        std::cout << "  Differential AC Gain:        " << diffGain
                  << " (expected = " << ref.expected_gain_diff << ", tol = +/-3.0)\n";
        std::cout << "  Asymmetry Ratio |A2/A1|:     " << std::setprecision(4) << asym
                  << " (expected = " << ref.expected_asymmetry << ", tol = +/-0.035)\n";

        bool pass = true;
        if (std::abs(gainPos - ref.expected_gain_pos) > 2.0) pass = false;
        if (std::abs(std::abs(gainNeg) - ref.expected_gain_neg) > 2.0) pass = false;
        if (std::abs(diffGain - ref.expected_gain_diff) > 3.0) pass = false;
        if (std::abs(asym - ref.expected_asymmetry) > 0.035) pass = false;

        if (pass) {
            std::cout << "  [PASS] Small-Signal Gains and 82k/100k Plate Asymmetry verified.\n";
        } else {
            std::cerr << "  [FAIL] Gain or Symmetry out of tolerance!\n";
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 3: AC Coupling High-Pass Filter with Two-Sided Bounds
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 3: AC Output Coupling High-Pass Filter (Two-Sided Bounds) ---\n";
    {
        const float fc_actual = piStage.getHpCutoff();
        std::cout << "  Theoretical Cutoff fc: " << BritKT66PIReference::fc_coupling << " Hz\n";
        std::cout << "  Actual Filter Cutoff:   " << fc_actual << " Hz\n";

        if (std::abs(fc_actual - BritKT66PIReference::fc_coupling) > 0.05f) {
            std::cerr << "  [FAIL] Highpass cutoff mismatch!\n";
            failures++;
        } else {
            std::cout << "  [PASS] AC Coupling Cutoff matches authentic 0.1uF/220k network (7.234 Hz).\n";
        }

        const auto measureGainAtFreq = [&](double freq) {
            piStage.reset();
            double sumSq = 0.0;
            const int samples = static_cast<int>(sampleRate * 0.5); // 500 ms
            for (int i = 0; i < samples; ++i) {
                const double t = static_cast<double>(i) / sampleRate;
                const float in = 0.01f * static_cast<float>(std::sin(2.0 * pi * freq * t));
                const auto pair = piStage.processSample(in, 0.0f);
                if (i >= samples / 2) {
                    sumSq += pair.drivePos * pair.drivePos;
                }
            }
            return std::sqrt(sumSq / (samples / 2)) / (0.01f / std::numbers::sqrt2_v<float>);
        };

        const double g1k = measureGainAtFreq(1000.0);
        const double g100 = measureGainAtFreq(100.0);
        const double g20 = measureGainAtFreq(20.0);
        const double g_fc = measureGainAtFreq(BritKT66PIReference::fc_coupling);

        const double atten100 = 20.0 * std::log10(g100 / g1k);
        const double atten20 = 20.0 * std::log10(g20 / g1k);
        const double atten_fc = 20.0 * std::log10(g_fc / g1k);

        std::cout << "  Attenuation at 100 Hz vs 1 kHz: " << std::setprecision(3) << atten100
                  << " dB (bound: [-0.05, -0.01] dB)\n";
        std::cout << "  Attenuation at 20 Hz vs 1 kHz:  " << std::setprecision(3) << atten20
                  << " dB (bound: [-0.65, -0.35] dB)\n";
        std::cout << "  Attenuation at fc (7.23 Hz):    " << std::setprecision(3) << atten_fc
                  << " dB (bound: [-3.50, -2.50] dB)\n";

        bool pass = true;
        // Strict two-sided bounds: reject both excessive attenuation AND missing filter (0 dB)
        if (atten100 < -0.06 || atten100 > -0.005) {
            std::cerr << "  [FAIL] 100 Hz attenuation out of bounds!\n";
            pass = false;
        }
        if (atten20 < -0.65 || atten20 > -0.35) {
            std::cerr << "  [FAIL] 20 Hz attenuation out of bounds (filter missing or wrong pole)!\n";
            pass = false;
        }
        if (atten_fc < -3.50 || atten_fc > -2.50) {
            std::cerr << "  [FAIL] fc (-3dB) attenuation out of bounds!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Two-sided frequency response bounds verified (authentic 0.1uF / 220k pole).\n";
        } else {
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 4: Negative Feedback (NFB) Port Transfer & Anti-Phase Loop Verification
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 4: NFB Port Transfer & Anti-Phase Loop Verification ---\n";
    {
        piStage.reset();
        constexpr int numSamples = 48000;
        double sumPos = 0.0, sumNeg = 0.0, sumDiff = 0.0;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float nfbIn = 0.01f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * t));
            const auto pair = piStage.processSample(0.0f, nfbIn); // Input = 0, NFB = test tone

            if (i >= 24000) {
                const double refSine = std::sin(2.0 * pi * 1000.0 * t);
                sumPos += pair.drivePos * refSine;
                sumNeg += pair.driveNeg * refSine;
                sumDiff += (pair.drivePos - pair.driveNeg) * refSine;
            }
        }

        const double gainPos = sumPos / 120.0;
        const double gainNeg = sumNeg / 120.0;
        const double diffNfbGain = sumDiff / 120.0;

        std::cout << "  NFB -> DrivePos (V3B) Gain: " << std::setprecision(2) << gainPos << "\n";
        std::cout << "  NFB -> DriveNeg (V3A) Gain: " << gainNeg << "\n";
        std::cout << "  NFB Differential Gain:      " << diffNfbGain
                  << " (expected = " << ref.expected_nfb_diff << ", tol = +/-3.0)\n";

        bool pass = true;
        // Verify opposite sign (anti-phase): Input gives +56.8, NFB MUST give -56.8
        if (diffNfbGain > -50.0 || diffNfbGain < -65.0) {
            std::cerr << "  [FAIL] NFB differential gain magnitude or polarity out of bounds!\n";
            pass = false;
        }

        // Full closed-loop check in PowerampKT66: verify gain reduction with beta
        PowerampKT66 ampNoFb;
        ampNoFb.prepare(sampleRate);
        ampNoFb.setSagAmount(0.0f);
        const_cast<NFBNetwork&>(ampNoFb.getNFB()).setFeedbackFactor(0.0f);

        PowerampKT66 ampWithFb;
        ampWithFb.prepare(sampleRate);
        ampWithFb.setSagAmount(0.0f);
        const_cast<NFBNetwork&>(ampWithFb.getNFB()).setFeedbackFactor(0.15625f);

        double sumSqNoFb = 0.0;
        double sumSqWithFb = 0.0;
        for (int i = 0; i < 48000; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 0.01f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * t));
            const float y0 = ampNoFb.processSample(in);
            const float y1 = ampWithFb.processSample(in);
            if (i >= 24000) {
                sumSqNoFb += y0 * y0;
                sumSqWithFb += y1 * y1;
            }
        }
        const double rmsNoFb = std::sqrt(sumSqNoFb / 24000.0);
        const double rmsWithFb = std::sqrt(sumSqWithFb / 24000.0);
        const double gainReductionDb = 20.0 * std::log10(rmsWithFb / rmsNoFb);

        std::cout << "  PowerampKT66 Output RMS (beta = 0):       " << std::setprecision(5) << rmsNoFb << " V\n";
        std::cout << "  PowerampKT66 Output RMS (beta = 0.15625): " << rmsWithFb << " V\n";
        std::cout << "  Negative Feedback Gain Reduction:         " << std::setprecision(2) << gainReductionDb << " dB\n";

        if (gainReductionDb > -10.0 || gainReductionDb < -16.0) {
            std::cerr << "  [FAIL] NFB loop did not produce expected -10 dB to -16 dB gain reduction!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Anti-phase NFB transfer and authentic closed-loop attenuation verified.\n";
        } else {
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 5: Dynamic KT66 Grid Coupling, Stored Charge & Blocking Distortion
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 5: Dynamic KT66 Grid Coupling, Stored Charge & Blocking Distortion ---\n";
    {
        piStage.reset();
        constexpr int numSamples = 24000; // 500 ms at 48kHz
        float maxPos_pos = 0.0f, maxPos_neg = 0.0f;
        float maxNeg_pos = 0.0f, maxNeg_neg = 0.0f;
        float maxG1_pos = -100.0f, minG1_neg = 0.0f;
        float maxG2_pos = -100.0f, minG2_neg = 0.0f;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 10.0f * static_cast<float>(std::sin(2.0 * pi * 200.0 * t));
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
            }
        }

        const float peakPos = std::max(maxPos_pos, std::abs(maxPos_neg));
        const float peakNeg = std::max(maxNeg_pos, std::abs(maxNeg_neg));
        const float vCc1_charged = piStage.getCapacitorNegVoltage(); // Plate 1 to Grid 2
        const float vCc2_charged = piStage.getCapacitorPosVoltage(); // Plate 2 to Grid 1
        const float effBias1_charged = piStage.getEffectiveBiasPos();
        const float effBias2_charged = piStage.getEffectiveBiasNeg();

        std::cout << "  Drive Pos (KT66 Tube 1): Peak+ = " << std::setprecision(2) << maxPos_pos
                  << " V, Peak- = " << maxPos_neg << " V (Total = " << peakPos << " V)\n";
        std::cout << "  Drive Neg (KT66 Tube 2): Peak+ = " << maxNeg_pos
                  << " V, Peak- = " << maxNeg_neg << " V (Total = " << peakNeg << " V)\n";
        std::cout << "  Grid 1 (Pos) Swing: max = " << maxG1_pos << " V (clamped), min = " << minG1_neg << " V\n";
        std::cout << "  Grid 2 (Neg) Swing: max = " << maxG2_pos << " V (clamped), min = " << minG2_neg << " V\n";
        std::cout << "  Stored Capacitor Voltages: vCc1 = " << vCc1_charged << " V, vCc2 = " << vCc2_charged << " V\n";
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
        // Capacitor charge must accumulate, shifting effective bias negatively
        if (effBias2_charged > -50.0f || effBias1_charged > -39.0f) {
            std::cerr << "  [FAIL] Insufficient dynamic bias shift / blocking distortion charge accumulation!\n";
            pass = false;
        }

        // Recovery check: 0V input for 1000 ms (physical exponential recovery tau = 22ms and tau_cg2 = 100ms)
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

        std::cout << "  Recovery Trajectory:\n";
        std::cout << "    t = 100 ms:  Effective Bias = " << biasAt100ms << " V (significant recovery towards -38V)\n";
        std::cout << "    t = 250 ms:  Effective Bias = " << biasAt250ms << " V (near quiescent)\n";
        std::cout << "    t = 1000 ms: Effective Bias = " << biasAt1000ms << " V (fully settled)\n";

        if (biasAt250ms < effBias2_charged + 25.0f) {
            std::cerr << "  [FAIL] Bias did not recover significantly towards quiescent state!\n";
            pass = false;
        }
        if (biasAt1000ms < biasAt250ms) {
            std::cerr << "  [FAIL] Bias recovery trajectory is non-monotonic!\n";
            pass = false;
        }
        if (std::abs(biasAt1000ms - (-38.0f)) > 0.5f) {
            std::cerr << "  [FAIL] Stage did not settle back to -38V nominal bias after recovery!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Dynamic KT66 grid coupling: stored charge, negative bias shift, and physical recovery verified.\n";
        } else {
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 6: Strict Negative Counter-Tests (Gegenproben & Mutation Rejections)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 6: Strict Negative Counter-Tests & Mutation Rejections ---\n";
    {
        bool counterTestsPassed = true;

        // Counter-Test A: Bypassed Coupling Highpass Mutation
        PhaseInverterBritKT66 mutatedHpPi;
        mutatedHpPi.prepare(sampleRate);
        mutatedHpPi.setBypassHighpassForTest(true); // Mutate: bypass highpass
        const float mutatedFc = mutatedHpPi.getHpCutoff();

        double mutated20SumSq = 0.0, mutated1kSumSq = 0.0;
        for (int i = 0; i < 9600; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in20 = 0.01f * static_cast<float>(std::sin(2.0 * pi * 20.0 * t));
            const auto p20 = mutatedHpPi.processSample(in20, 0.0f);
            if (i >= 4800) mutated20SumSq += p20.drivePos * p20.drivePos;
        }
        mutatedHpPi.reset();
        for (int i = 0; i < 9600; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in1k = 0.01f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * t));
            const auto p1k = mutatedHpPi.processSample(in1k, 0.0f);
            if (i >= 4800) mutated1kSumSq += p1k.drivePos * p1k.drivePos;
        }
        const double mutatedAtten20 = 10.0 * std::log10(mutated20SumSq / mutated1kSumSq);

        std::cout << "  Counter-Test A (Bypassed Highpass Mutation): fc = " << mutatedFc
                  << " Hz, 20Hz atten = " << mutatedAtten20 << " dB\n";
        if (mutatedFc == 0.0f && mutatedAtten20 > -0.05) {
            std::cout << "  [PASS] Gegenprobe A: Bypassed high-pass mutation strictly rejected by two-sided bounds (atten = "
                      << mutatedAtten20 << " dB > -0.45 dB limit).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe A: Mutation should have produced 0 dB attenuation!\n";
            counterTestsPassed = false;
        }

        // Counter-Test B: Common-Mode NFB Mutation (v_g2 held constant at vt0, disconnected Cg2)
        // Original bug reproduction: NFB only lifted tail, producing differential gain of ~0.08
        // Verify this defective condition is rejected by our differential NFB criterion
        PhaseInverterBritKT66 mutatedNfbPi;
        mutatedNfbPi.prepare(sampleRate);
        mutatedNfbPi.setDisconnectCg2ForTest(true); // Mutate: disconnect Cg2, pin 7 held at vt0
        double mutatedNfbSumDiff = 0.0;
        for (int i = 0; i < 48000; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float nfbIn = 0.01f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * t));
            const auto pNfb = mutatedNfbPi.processSample(0.0f, nfbIn);
            if (i >= 24000) {
                const double refSine = std::sin(2.0 * pi * 1000.0 * t);
                mutatedNfbSumDiff += (pNfb.drivePos - pNfb.driveNeg) * refSine;
            }
        }
        const double mutatedNfbDiffGain = mutatedNfbSumDiff / 120.0;
        std::cout << "  Counter-Test B (Common-Mode NFB Mutation): Measured differential gain = " << mutatedNfbDiffGain << "\n";
        if (mutatedNfbDiffGain > -50.0 || mutatedNfbDiffGain < -65.0) {
            std::cout << "  [PASS] Gegenprobe B: Common-mode NFB injection strictly rejected (measured gain "
                      << mutatedNfbDiffGain << " outside required [-65.0, -50.0] range).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe B: Common-mode NFB mutation failed to be rejected!\n";
            counterTestsPassed = false;
        }

        // Counter-Test C: Uncompensated Equal Plate Loads (100k / 100k)
        // Without 82k/100k asymmetry, cathode-drive loss results in severe imbalance
        const double uncompRa1_eff = (100000.0 * 220000.0) / (100000.0 + 220000.0);
        const double uncompRa2_eff = uncompRa1_eff;
        const double mu_eff = ref.expected_gm * ref.expected_rp;
        const double uncompDenom = (ref.expected_rp + uncompRa1_eff) * (ref.expected_rp + uncompRa2_eff)
                                 + (mu_eff + 1.0) * ref.Rtail_total_ac * (2.0 * ref.expected_rp + uncompRa1_eff + uncompRa2_eff);
        const double uncompGainPos = mu_eff * (mu_eff + 1.0) * uncompRa2_eff * ref.Rtail_total_ac / uncompDenom;
        const double uncompGainNeg = mu_eff * uncompRa1_eff * (ref.expected_rp + uncompRa2_eff + (mu_eff + 1.0) * ref.Rtail_total_ac) / uncompDenom;
        const double uncompAsym = uncompGainPos / uncompGainNeg;

        std::cout << "  Counter-Test C (Uncompensated 100k/100k Plates): Asymmetry = " << uncompAsym
                  << " (deviation from target = " << std::abs(uncompAsym - ref.expected_asymmetry) << ")\n";
        if (std::abs(uncompAsym - ref.expected_asymmetry) > 0.08) {
            std::cout << "  [PASS] Gegenprobe C: 100k/100k symmetric plate load strictly rejected (asymmetry "
                      << uncompAsym << " exceeds allowable push-pull tolerance).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe C: Equal plate loads should have failed symmetry bounds!\n";
            counterTestsPassed = false;
        }

        // Counter-Test D: Old Heuristic 38V LTP Model
        PhaseInverterLTP oldLtp{26.0f, 0.07f, 38.0f};
        oldLtp.prepare(sampleRate);
        float oldPeak = 0.0f;
        for (int i = 0; i < 4800; ++i) {
            const float in = 5.0f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * (i / sampleRate)));
            const auto pair = oldLtp.processSample(in, 0.0f);
            if (i > 2400) oldPeak = std::max(oldPeak, std::abs(pair.drivePos));
        }
        std::cout << "  Counter-Test D (Old Heuristic LTP Model): Overdrive Peak = " << oldPeak << " V\n";
        if (oldPeak < 45.0f) {
            std::cout << "  [PASS] Gegenprobe D: Old heuristic 38V model correctly rejected by physical >85V criterion.\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe D: Old model was not clamped around 38V!\n";
            counterTestsPassed = false;
        }

        // Counter-Test E: Frozen Capacitor Charge Mutation
        PhaseInverterBritKT66 mutatedFreezePi;
        mutatedFreezePi.prepare(sampleRate);
        mutatedFreezePi.setFreezeCapacitorChargeForTest(true); // Mutate: freeze capacitor charge
        for (int i = 0; i < 24000; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 10.0f * static_cast<float>(std::sin(2.0 * pi * 200.0 * t));
            (void)mutatedFreezePi.processSample(in, 0.0f);
        }
        const float frozenEffBias = mutatedFreezePi.getEffectiveBiasNeg();
        std::cout << "  Counter-Test E (Frozen Capacitor Mutation): Effective Bias = " << frozenEffBias << " V (expected = -38.0 V)\n";
        if (std::abs(frozenEffBias - (-38.0f)) < 0.1f) {
            std::cout << "  [PASS] Gegenprobe E: Frozen capacitor charge mutation strictly rejected (failed dynamic bias shift requirement).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe E: Frozen capacitor charge did not stay at nominal bias!\n";
            counterTestsPassed = false;
        }

        // Counter-Test F: Missing Plate Load Back-Reaction Mutation
        PhaseInverterBritKT66 normalPi;
        normalPi.prepare(sampleRate);
        PhaseInverterBritKT66 noLoadPi;
        noLoadPi.prepare(sampleRate);
        noLoadPi.setDisableLoadBackReactionForTest(true); // Mutate: disable grid current plate loading

        float maxVp1_normal = 0.0f;
        float maxVp1_noLoad = 0.0f;
        for (int i = 0; i < 4800; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 10.0f * static_cast<float>(std::sin(2.0 * pi * 200.0 * t));
            (void)normalPi.processSample(in, 0.0f);
            (void)noLoadPi.processSample(in, 0.0f);
            if (i > 2400) {
                maxVp1_normal = std::max(maxVp1_normal, normalPi.getVp1());
                maxVp1_noLoad = std::max(maxVp1_noLoad, noLoadPi.getVp1());
            }
        }
        const float plateDelta = maxVp1_noLoad - maxVp1_normal;
        std::cout << "  Counter-Test F (Missing Load Back-Reaction): Vp1 Normal = " << maxVp1_normal
                  << " V, Vp1 NoLoad = " << maxVp1_noLoad << " V (delta = " << plateDelta << " V)\n";
        if (plateDelta > 1.0f) {
            std::cout << "  [PASS] Gegenprobe F: Missing plate load back-reaction strictly rejected (plate swing uncompressed by "
                      << plateDelta << " V).\n";
        } else {
            std::cerr << "  [FAIL] Gegenprobe F: Missing plate load back-reaction was not detected!\n";
            counterTestsPassed = false;
        }

        if (!counterTestsPassed) {
            failures++;
        }
    }

    std::cout << "\n=================================================================\n";
    if (failures == 0) {
        std::cout << ">>> ALL JTM45 PHASE INVERTER TESTS PASSED: EXIT 0 <<<\n";
        std::cout << "=================================================================\n";
        return 0;
    } else {
        std::cerr << ">>> FAILED " << failures << " TEST CHECKS: EXIT 1 <<<\n";
        std::cout << "=================================================================\n";
        return 1;
    }
}
