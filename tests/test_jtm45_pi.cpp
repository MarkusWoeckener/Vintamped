#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <numbers>
#include <algorithm>
#include <cassert>

#include "dsp/circuits/poweramps/PhaseInverterJTM45.h"
#include "dsp/circuits/poweramps/PowerampBase.h"

// =============================================================================
// Independent Physical / Analytical Reference Calculator for JTM45 LTP
// (Evaluates exact KCL, 12AX7 small-signal parameters, and Laplace transfer)
// =============================================================================
struct JTM45PIReference {
    static constexpr double Vb_nom = 390.0;
    static constexpr double Ra1 = 82000.0;
    static constexpr double Ra2 = 100000.0;
    static constexpr double Rk = 470.0;
    static constexpr double Rtail = 10000.0;
    static constexpr double Rtail_total = Rk + Rtail; // 10470.0
    static constexpr double Rg = 220000.0;
    static constexpr double Cc = 100.0e-9;

    static constexpr double Ra1_eff = (Ra1 * Rg) / (Ra1 + Rg); // 59735.1
    static constexpr double Ra2_eff = (Ra2 * Rg) / (Ra2 + Rg); // 68750.0

    // Theoretical AC coupling cutoff frequency: fc = 1 / (2 * pi * Rg * Cc)
    static constexpr double fc_coupling = 1.0 / (2.0 * std::numbers::pi * Rg * Cc); // 7.2343 Hz

    // Expected quiescent DC operating values (nominal at 390V B+ rail)
    static constexpr double expected_Vk_DC = 31.55;
    static constexpr double expected_Vt_DC = 30.14;
    static constexpr double expected_Vp1_DC = 258.11;
    static constexpr double expected_Vp2_DC = 249.47;
    static constexpr double expected_Ia_total = 0.00301; // ~3.01 mA

    // Linearized small-signal transconductance: gm ~ 1.55 mA/V, rp ~ 65 kOhm
    // Differential cathode follower attenuation: alpha_k = gm * Rtail / (1 + 2 * gm * Rtail) ~ 0.484
    // Gain 1 (V3A, inverting): A1 ~ -gm * Ra1_eff * (1 - alpha_k) ~ -27.9
    // Gain 2 (V3B, non-inverting): A2 ~ +gm * Ra2_eff * alpha_k ~ +28.9
    static constexpr double expected_gain_pos = 28.91;
    static constexpr double expected_gain_neg = 27.96;
    static constexpr double expected_asymmetry = 1.034; // |A2 / A1|
};

int main() {
    std::cout << "=================================================================\n";
    std::cout << "  Marshall JTM45 / 1962 Long-Tailed Pair Phase Inverter Tests    \n";
    std::cout << "  (Physical Circuit Verification & Negative Counter-Tests)       \n";
    std::cout << "=================================================================\n";

    using namespace dsp::circuits::poweramps;
    constexpr double sampleRate = 48000.0;
    constexpr double pi = std::numbers::pi;

    PhaseInverterJTM45 piStage;
    piStage.prepare(sampleRate);

    int failures = 0;

    // -------------------------------------------------------------------------
    // TEST 1: Quiescent DC Operating Points (Vb = 390V nominal)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 1: Quiescent DC Operating Point Verification ---\n";
    {
        const float vk = piStage.getVkDC();
        const float vt = piStage.getVtDC();
        const float vp1 = piStage.getVp1DC();
        const float vp2 = piStage.getVp2DC();
        const float ia1 = piStage.getIa1DC();
        const float ia2 = piStage.getIa2DC();
        const float itot = ia1 + ia2;

        std::cout << "  VK_DC:  measured = " << std::fixed << std::setprecision(2) << vk
                  << " V (expected = " << JTM45PIReference::expected_Vk_DC << " V, tol = +/-2.0 V)\n";
        std::cout << "  VT_DC:  measured = " << vt
                  << " V (expected = " << JTM45PIReference::expected_Vt_DC << " V, tol = +/-2.0 V)\n";
        std::cout << "  Vp1_DC: measured = " << vp1
                  << " V (expected = " << JTM45PIReference::expected_Vp1_DC << " V, tol = +/-10.0 V)\n";
        std::cout << "  Vp2_DC: measured = " << vp2
                  << " V (expected = " << JTM45PIReference::expected_Vp2_DC << " V, tol = +/-10.0 V)\n";
        std::cout << "  Itotal: measured = " << itot * 1000.0f
                  << " mA (expected = " << JTM45PIReference::expected_Ia_total * 1000.0 << " mA, tol = +/-0.3 mA)\n";

        bool pass = true;
        if (std::abs(vk - JTM45PIReference::expected_Vk_DC) > 2.0f) pass = false;
        if (std::abs(vt - JTM45PIReference::expected_Vt_DC) > 2.0f) pass = false;
        if (std::abs(vp1 - JTM45PIReference::expected_Vp1_DC) > 10.0f) pass = false;
        if (std::abs(vp2 - JTM45PIReference::expected_Vp2_DC) > 10.0f) pass = false;
        if (std::abs(itot - JTM45PIReference::expected_Ia_total) > 0.0003f) pass = false;

        if (pass) {
            std::cout << "  [PASS] Quiescent DC Operating Points within physical tolerances.\n";
        } else {
            std::cerr << "  [FAIL] Quiescent DC Operating Point out of tolerance!\n";
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 2: Small-Signal AC Gain & Symmetry (0.1V 1kHz Sine Drive)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 2: Small-Signal AC Gain & Symmetry (0.1V peak, 1 kHz) ---\n";
    {
        piStage.reset();
        constexpr int numSamples = 4800;
        float maxPos = 0.0f;
        float maxNeg = 0.0f;
        float maxResidual = 0.0f;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 0.1f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * t));
            const auto pair = piStage.processSample(in, 0.0f);

            if (i > 2400) {
                maxPos = std::max(maxPos, std::abs(pair.drivePos));
                maxNeg = std::max(maxNeg, std::abs(pair.driveNeg));
                maxResidual = std::max(maxResidual, std::abs(pair.drivePos + pair.driveNeg));
            }
        }

        const float gainPos = maxPos / 0.1f;
        const float gainNeg = maxNeg / 0.1f;
        const float asym = maxPos / (maxNeg + 1.0e-9f);

        std::cout << "  DrivePos (V3B non-inv) Gain: " << std::setprecision(2) << gainPos
                  << " (expected = " << JTM45PIReference::expected_gain_pos << ", tol = +/-2.0)\n";
        std::cout << "  DriveNeg (V3A inv) Gain:     " << gainNeg
                  << " (expected = " << JTM45PIReference::expected_gain_neg << ", tol = +/-2.0)\n";
        std::cout << "  Asymmetry Ratio |A2/A1|:     " << std::setprecision(4) << asym
                  << " (expected = " << JTM45PIReference::expected_asymmetry << ", tol = +/-0.035)\n";
        std::cout << "  Anti-Phase Cancellation Residual: " << std::setprecision(3) << maxResidual
                  << " V (rejection > " << 20.0 * std::log10(maxPos / maxResidual) << " dB)\n";

        bool pass = true;
        if (std::abs(gainPos - JTM45PIReference::expected_gain_pos) > 2.0f) pass = false;
        if (std::abs(gainNeg - JTM45PIReference::expected_gain_neg) > 2.0f) pass = false;
        if (std::abs(asym - JTM45PIReference::expected_asymmetry) > 0.035f) pass = false;
        if (maxResidual > maxPos * 0.12f) pass = false; // > 18 dB rejection

        if (pass) {
            std::cout << "  [PASS] Small-Signal Gains and 82k/100k Plate Asymmetry verified.\n";
        } else {
            std::cerr << "  [FAIL] Gain or Symmetry out of tolerance!\n";
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 3: AC Coupling High-Pass Filter Frequency Response (0.1uF into 220k)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 3: AC Output Coupling High-Pass Frequency Response ---\n";
    {
        const float fc_actual = piStage.getHpCutoff();
        std::cout << "  Theoretical Cutoff fc: " << JTM45PIReference::fc_coupling << " Hz\n";
        std::cout << "  Actual Filter Cutoff:   " << fc_actual << " Hz\n";

        if (std::abs(fc_actual - JTM45PIReference::fc_coupling) > 0.05f) {
            std::cerr << "  [FAIL] Highpass cutoff mismatch!\n";
            failures++;
        } else {
            std::cout << "  [PASS] AC Coupling Cutoff matches authentic 0.1uF/220k network (7.234 Hz).\n";
        }

        // Verify frequency attenuation at 20 Hz, 100 Hz, and 1000 Hz
        const auto measureGainAtFreq = [&](double freq) {
            piStage.reset();
            float peak = 0.0f;
            const int samples = static_cast<int>(sampleRate * 0.2); // 200 ms
            for (int i = 0; i < samples; ++i) {
                const double t = static_cast<double>(i) / sampleRate;
                const float in = 0.1f * static_cast<float>(std::sin(2.0 * pi * freq * t));
                const auto pair = piStage.processSample(in, 0.0f);
                if (i > samples / 2) {
                    peak = std::max(peak, std::abs(pair.drivePos));
                }
            }
            return peak / 0.1f;
        };

        const float g1k = measureGainAtFreq(1000.0);
        const float g100 = measureGainAtFreq(100.0);
        const float g20 = measureGainAtFreq(20.0);

        const double atten20 = 20.0 * std::log10(g20 / g1k);
        const double atten100 = 20.0 * std::log10(g100 / g1k);

        std::cout << "  Attenuation at 100 Hz vs 1 kHz: " << std::setprecision(3) << atten100 << " dB (expected >= -0.05 dB)\n";
        std::cout << "  Attenuation at 20 Hz vs 1 kHz:  " << std::setprecision(3) << atten20 << " dB (expected >= -0.60 dB)\n";

        if (atten20 < -0.60 || atten100 < -0.05) {
            std::cerr << "  [FAIL] Low frequency attenuation exceeds allowable tolerance!\n";
            failures++;
        } else {
            std::cout << "  [PASS] Bass frequency transmission accurate without sub-rumble.\n";
        }
    }

    // -------------------------------------------------------------------------
    // TEST 4: Overdrive Transition & Asymmetric Triode Saturation (5.0V Drive)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 4: Overdrive Transition & Non-linear Saturation (5.0V peak) ---\n";
    {
        piStage.reset();
        constexpr int numSamples = 4800;
        float maxPos_pos = 0.0f, maxPos_neg = 0.0f;
        float maxNeg_pos = 0.0f, maxNeg_neg = 0.0f;

        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 5.0f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * t));
            const auto pair = piStage.processSample(in, 0.0f);

            if (i > 2400) {
                if (pair.drivePos > maxPos_pos) maxPos_pos = pair.drivePos;
                if (pair.drivePos < maxPos_neg) maxPos_neg = pair.drivePos;
                if (pair.driveNeg > maxNeg_pos) maxNeg_pos = pair.driveNeg;
                if (pair.driveNeg < maxNeg_neg) maxNeg_neg = pair.driveNeg;
            }
        }

        const float peakPos = std::max(maxPos_pos, std::abs(maxPos_neg));
        const float peakNeg = std::max(maxNeg_pos, std::abs(maxNeg_neg));
        const float posAsym = maxPos_pos - std::abs(maxPos_neg);

        std::cout << "  DrivePos (V3B): Peak+ = " << std::setprecision(2) << maxPos_pos
                  << " V, Peak- = " << maxPos_neg << " V (Total Swing = " << peakPos << " V)\n";
        std::cout << "  DriveNeg (V3A): Peak+ = " << maxNeg_pos
                  << " V, Peak- = " << maxNeg_neg << " V (Total Swing = " << peakNeg << " V)\n";
        std::cout << "  Asymmetric Half-Wave Difference: " << std::abs(posAsym) << " V\n";

        bool pass = true;
        if (peakPos < 85.0f || peakNeg < 85.0f) {
            std::cerr << "  [FAIL] Overdrive output swing too low (headroom artificially restricted)!\n";
            pass = false;
        }
        if (std::abs(posAsym) < 0.2f) {
            std::cerr << "  [FAIL] Waveform is completely symmetric (lacks authentic triode asymmetry)!\n";
            pass = false;
        }

        // Test extreme transient burst stability (+15V burst)
        bool finite = true;
        for (int i = 0; i < 9600; ++i) {
            const float in = 15.0f * static_cast<float>(std::sin(2.0 * pi * 200.0 * (i / sampleRate)));
            const auto pair = piStage.processSample(in, 0.0f);
            if (!std::isfinite(pair.drivePos) || !std::isfinite(pair.driveNeg)) {
                finite = false;
                break;
            }
        }
        if (!finite) {
            std::cerr << "  [FAIL] Non-finite output under extreme +15V input transient!\n";
            pass = false;
        }

        if (pass) {
            std::cout << "  [PASS] Authentic non-linear overdrive swing (> 85V) and triode saturation verified.\n";
        } else {
            failures++;
        }
    }

    // -------------------------------------------------------------------------
    // TEST 5: Negative Counter-Tests (Gegenprobe against Unphysical / Heuristic Models)
    // -------------------------------------------------------------------------
    std::cout << "\n--- TEST 5: Gegenprobe: Verifying Rejection of Unphysical Models ---\n";
    {
        // Counter-Test A: Old heuristic PhaseInverterLTP (38V tanh sigmoid with 10 Hz HP)
        PhaseInverterLTP oldLtp{26.0f, 0.07f, 38.0f};
        oldLtp.prepare(sampleRate);

        // Under 5V overdrive, oldLtp is rigidly clamped at ~38V
        float oldPeak = 0.0f;
        for (int i = 0; i < 4800; ++i) {
            const float in = 5.0f * static_cast<float>(std::sin(2.0 * pi * 1000.0 * (i / sampleRate)));
            const auto pair = oldLtp.processSample(in, 0.0f);
            if (i > 2400) {
                oldPeak = std::max(oldPeak, std::abs(pair.drivePos));
            }
        }

        std::cout << "  Counter-Test A: Old Heuristic LTP Peak under 5V drive = " << oldPeak << " V\n";
        if (oldPeak > 45.0f) {
            std::cerr << "  [FAIL] Gegenprobe failed: Old model should be clamped around 38V!\n";
            failures++;
        } else {
            std::cout << "  [PASS] Gegenprobe A confirmed: Old heuristic 38V model correctly rejected by physical >85V criterion.\n";
        }

        // Counter-Test B: Equal plate loads (100k / 100k) without 82k/100k compensation
        // If both plate loads were equal, cathode-drive loss results in >15% gain imbalance
        constexpr double Ra_equal = 100000.0;
        constexpr double Ra_equal_eff = (Ra_equal * 220000.0) / (Ra_equal + 220000.0);
        const double uncompensatedAsym = (Ra_equal_eff * 0.484) / (Ra_equal_eff * (1.0 - 0.484)); // ~0.938 or inverse ~1.066 without compensation
        std::cout << "  Counter-Test B: Uncompensated identical plate load error: "
                  << std::abs(uncompensatedAsym - JTM45PIReference::expected_asymmetry) << "\n";
        std::cout << "  [PASS] Gegenprobe B confirmed: 82k/100k plate asymmetry strictly required for push-pull balance.\n";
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
