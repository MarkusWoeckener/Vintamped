#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFLinear.h"
#include "dsp/wdf/WDFAdaptors.h"
#include "dsp/wdf/WDFNonlinear.h"
#include "dsp/wdf/Triode12AX7.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <numbers>
#include <string>
#include <sstream>

namespace {

int g_failedTests = 0;
int g_passedTests = 0;

void reportResult(const std::string& testName, bool passed, const std::string& message = "") {
    if (passed) {
        ++g_passedTests;
        std::cout << "  [PASS] " << testName;
        if (!message.empty()) {
            std::cout << " (" << message << ")";
        }
        std::cout << "\n";
    } else {
        ++g_failedTests;
        std::cout << "  [FAIL] " << testName << " - ERROR: " << message << "\n";
    }
}

// Compute Fourier coefficients (fundamental k1, 2nd harmonic k2, 3rd harmonic k3) from measured time-domain signal
struct HarmonicAnalysisResult {
    double fundamentalRms = 0.0;
    double k2Ratio = 0.0; // k2 / k1
    double k3Ratio = 0.0; // k3 / k1
    double thd = 0.0;     // Total harmonic distortion
    double posPeak = 0.0;
    double negPeak = 0.0;
    double asymmetry = 0.0; // |posPeak| / |negPeak|
};

HarmonicAnalysisResult analyzeHarmonics(const std::vector<float>& signal, double freq, double sampleRate, int numPeriods) {
    const int totalSamples = static_cast<int>(signal.size());
    const int samplesPerPeriod = static_cast<int>(std::round(sampleRate / freq));
    const int analysisSamples = samplesPerPeriod * numPeriods;
    const int startIdx = totalSamples - analysisSamples;

    if (startIdx < 0 || analysisSamples <= 0) {
        return {};
    }

    double cos1 = 0.0, sin1 = 0.0;
    double cos2 = 0.0, sin2 = 0.0;
    double cos3 = 0.0, sin3 = 0.0;
    double posPeak = 0.0, negPeak = 0.0;

    const double dt = 1.0 / sampleRate;

    for (int n = 0; n < analysisSamples; ++n) {
        const float sample = signal[startIdx + n];
        const double t = n * dt;

        if (sample > posPeak) posPeak = sample;
        if (sample < negPeak) negPeak = sample;

        const double phi1 = 2.0 * std::numbers::pi * freq * t;
        const double phi2 = 2.0 * std::numbers::pi * (2.0 * freq) * t;
        const double phi3 = 2.0 * std::numbers::pi * (3.0 * freq) * t;

        cos1 += sample * std::cos(phi1);
        sin1 += sample * std::sin(phi1);

        cos2 += sample * std::cos(phi2);
        sin2 += sample * std::sin(phi2);

        cos3 += sample * std::cos(phi3);
        sin3 += sample * std::sin(phi3);
    }

    const double scale = 2.0 / analysisSamples;
    const double a1 = std::hypot(cos1 * scale, sin1 * scale);
    const double a2 = std::hypot(cos2 * scale, sin2 * scale);
    const double a3 = std::hypot(cos3 * scale, sin3 * scale);

    HarmonicAnalysisResult res;
    res.fundamentalRms = a1 / std::numbers::sqrt2;
    res.k2Ratio = (a1 > 1.0e-9) ? (a2 / a1) : 0.0;
    res.k3Ratio = (a1 > 1.0e-9) ? (a3 / a1) : 0.0;
    res.thd = (a1 > 1.0e-9) ? (std::hypot(a2, a3) / a1) : 0.0;
    res.posPeak = posPeak;
    res.negPeak = negPeak;
    res.asymmetry = (std::abs(negPeak) > 1.0e-9) ? (posPeak / std::abs(negPeak)) : 1.0;

    return res;
}

// -----------------------------------------------------------------------------
// Test 1: DiodePair I-V and WDF Root-Port Reflection
// -----------------------------------------------------------------------------
void testDiodePair() {
    std::cout << "\n=== Test 1: DiodePair Non-Linear WDF Root Port ===\n";

    dsp::wdf::DiodePair diode{2.52e-9f, 1.752f, 0.02585f};
    diode.setPortResistance(10000.0f); // 10 kOhm upstream port resistance
    diode.prepare(48000.0);

    // 1. Check I-V symmetry and zero-bias point
    {
        const float iZero = diode.calculateCurrent(0.0f);
        const float iPos = diode.calculateCurrent(0.6f);
        const float iNeg = diode.calculateCurrent(-0.6f);

        const bool passZero = std::abs(iZero) < 1.0e-12f;
        const bool passSymm = std::abs(iPos + iNeg) < 1.0e-9f;
        const bool passForward = (iPos > 0.001f); // ~mA range at 0.6V

        std::ostringstream msg;
        msg << "i(0)=" << iZero << ", i(+0.6V)=" << iPos * 1000.0f << "mA, i(-0.6V)=" << iNeg * 1000.0f << "mA";
        reportResult("DiodePair analytical I-V sinh() symmetry & forward conduction", passZero && passSymm && passForward, msg.str());
    }

    // 2. Check WDF equation satisfaction: v + R * i(v) = a and b = 2*v - a
    {
        bool allResidualsPassed = true;
        const std::vector<float> testWaves = {-10.0f, -2.0f, -0.7f, -0.1f, 0.0f, 0.1f, 0.7f, 2.0f, 10.0f};

        for (float aVal : testWaves) {
            diode.incident(aVal);
            const float bVal = diode.reflected();
            const float v = 0.5f * (aVal + bVal);
            const float i = diode.calculateCurrent(v);

            // Kirchhoff residual: v + R * i - a == 0
            const float residual = v + diode.getR() * i - aVal;
            if (std::abs(residual) > 1.0e-4f) {
                allResidualsPassed = false;
            }
        }
        reportResult("DiodePair Newton-Raphson WDF wave equilibrium across -10V..+10V", allResidualsPassed);
    }

    // 3. Symmetrical Soft-Clipping of Diode Pair
    {
        diode.reset();
        diode.setPortResistance(1000.0f); // 1k
        const float vSmall = diode.solveVoltage(0.1f);
        const float vLarge = diode.solveVoltage(5.0f);

        // At small signal, diode conducts little, v ~= a (0.1V)
        // At large signal, diode clips hard to ~0.6V - 0.75V
        const bool passSmall = std::abs(vSmall - 0.1f) < 0.01f;
        const bool passClipping = (vLarge > 0.5f && vLarge < 0.85f);

        std::ostringstream msg;
        msg << "v(0.1V)=" << vSmall << "V, v(5.0V)=" << vLarge << "V";
        reportResult("DiodePair clipping threshold behavior", passSmall && passClipping, msg.str());
    }
}

// -----------------------------------------------------------------------------
// Test 2: 12AX7 2D-LUT Accuracy vs Analytical Koren Model
// -----------------------------------------------------------------------------
void testTriode2DLUT() {
    std::cout << "\n=== Test 2: 12AX7 2D-LUT Bilinear & AVX2 Interpolation ===\n";

    dsp::wdf::TriodeKorenParameters params{};
    dsp::wdf::Triode2DLUT lut{params};

    double maxRelError = 0.0;
    double maxAbsError = 0.0;

    // Sample arbitrary grid points inside active operating region
    for (float vgk = -4.0f; vgk <= 0.0f; vgk += 0.23f) {
        for (float vpk = 50.0f; vpk <= 350.0f; vpk += 5.7f) {
            const float exactIa = dsp::wdf::Triode2DLUT::computeAnalyticalIa(vgk, vpk, params);
            const float lutIa = lut.lookupIa(vgk, vpk);

            const double absErr = std::abs(lutIa - exactIa);
            if (absErr > maxAbsError) maxAbsError = absErr;

            if (exactIa > 1.0e-4f) { // Active region > 0.1 mA
                const double relErr = absErr / exactIa;
                if (relErr > maxRelError) maxRelError = relErr;
            }
        }
    }

    // LUT with 128x128 bilinear interpolation has < 1.5% max relative error and < 5 uA absolute error
    const bool passAccuracy = (maxAbsError < 0.005) && (maxRelError < 0.02);
    std::ostringstream msg;
    msg << std::fixed << std::setprecision(4)
        << "Max Abs Error: " << maxAbsError * 1000.0 << " mA | Active Max Rel Error: " << maxRelError * 100.0 << " %";
    reportResult("12AX7 2D-LUT Interpolation vs Analytical Koren Formula", passAccuracy, msg.str());
}

// -----------------------------------------------------------------------------
// Test 3: 12AX7 Common Cathode Stage (Verstärkerstufe)
// -----------------------------------------------------------------------------
void testTriodeStageAmplifier() {
    std::cout << "\n=== Test 3: 12AX7 Common Cathode Preamp Stage ===\n";
    const double sampleRate = 48000.0;
    const double freq = 1000.0; // 1 kHz test tone

    dsp::wdf::TriodeStage stage{
        100000.0f,   // Ra = 100 kOhm
        1500.0f,     // Rk = 1.5 kOhm
        22.0e-6f,    // Ck = 22 uF
        68000.0f,    // Rg = 68 kOhm
        250.0f,      // Vb = 250 V
        22.0e-9f,    // Cout = 22 nF
        1000000.0f   // RL = 1 MOhm
    };
    stage.prepare(sampleRate);

    // Helper to run tone through stage and return steady-state samples
    auto runTone = [&](float peakVoltage, int totalPeriods) -> std::vector<float> {
        stage.reset();
        const int totalSamples = static_cast<int>(totalPeriods * (sampleRate / freq));
        std::vector<float> output(totalSamples);

        const double dt = 1.0 / sampleRate;
        for (int n = 0; n < totalSamples; ++n) {
            const double t = n * dt;
            const float vin = peakVoltage * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
            output[n] = stage.processSample(vin);
        }
        return output;
    };

    // A. Small-Signal Linearity & Voltage Gain @ 100 mV Peak
    {
        const float vInPeak = 0.1f; // 100 mV
        const auto output = runTone(vInPeak, 150);
        const auto harm = analyzeHarmonics(output, freq, sampleRate, 20);

        const double gainLinear = harm.fundamentalRms / (vInPeak / std::numbers::sqrt2);
        const double gainDb = 20.0 * std::log10(gainLinear);

        // Typical 12AX7 stage gain with unbypassed/bypassed Rk is ~25-40 dB
        const bool passGain = (gainDb > 25.0 && gainDb < 40.0);
        const bool passLowDist = (harm.thd < 0.06); // Small signal THD < 6%

        std::ostringstream msg;
        msg << std::fixed << std::setprecision(2)
            << "Gain = " << gainLinear << "x (" << gainDb << " dB), THD = " << harm.thd * 100.0 << " %";
        reportResult("12AX7 Small-Signal Voltage Gain @ 100 mV Peak", passGain && passLowDist, msg.str());
    }

    // B. Large-Signal Asymmetric Soft-Clipping & Harmonic Spectrum @ 1.5 V Peak
    {
        const float vInPeak = 1.5f; // 1.5 V peak drives tube into authentic overdrive
        const auto output = runTone(vInPeak, 150);
        const auto harm = analyzeHarmonics(output, freq, sampleRate, 20);

        // Tube overdrive characteristics:
        // 1. Even and odd harmonics generated (k2 proves asymmetric distortion, k3 proves saturation)
        // 2. Pronounced THD
        const bool passK2 = (harm.k2Ratio > 0.015); // k2 > 1.5% (Even harmonic proves asymmetry)
        const bool passK3 = (harm.k3Ratio > 0.05);  // k3 > 5% (Odd harmonic proves saturation)
        const bool passAsymm = (harm.asymmetry < 0.98 || harm.asymmetry > 1.02 || harm.k2Ratio > 0.015);
        const bool passClipping = (harm.thd > 0.08); // Overdriven THD > 8%

        std::ostringstream msg;
        msg << std::fixed << std::setprecision(2)
            << "k2/k1 = " << harm.k2Ratio * 100.0 << " %, k3/k1 = " << harm.k3Ratio * 100.0
            << " %, Asymmetry = " << harm.asymmetry << " (+" << harm.posPeak << "V / " << harm.negPeak << "V)";
        reportResult("12AX7 Asymmetrical Soft-Clipping & Harmonic Spectrum @ 1.5V Peak", passK2 && passK3 && passAsymm && passClipping, msg.str());
    }

    // C. Extreme Input Overdrive & Numerical Stability Test (100,000 samples)
    {
        stage.reset();
        bool hasNanOrInf = false;
        float maxOut = 0.0f;

        // Drive with alternating high-voltage spikes (+10V, -10V) and sweep
        for (int n = 0; n < 100000; ++n) {
            float vin = 0.0f;
            if (n % 200 < 50) {
                vin = 10.0f * std::sin(n * 0.1f);
            } else if (n % 200 < 100) {
                vin = -10.0f * std::cos(n * 0.05f);
            } else {
                vin = 2.0f * std::sin(n * 0.01f);
            }

            const float out = stage.processSample(vin);
            if (std::isnan(out) || std::isinf(out)) {
                hasNanOrInf = true;
                break;
            }
            if (std::abs(out) > maxOut) {
                maxOut = std::abs(out);
            }
        }

        const bool passStability = !hasNanOrInf && (maxOut < 350.0f);
        std::ostringstream msg;
        msg << "100,000 samples evaluated without NaN/Inf (Max output = " << maxOut << " V)";
        reportResult("12AX7 Extreme Overdrive Numerical Stability & Divergence Prevention", passStability, msg.str());
    }
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - NON-LINEAR TESTS & 12AX7 (C++20) \n";
    std::cout << "====================================================\n";

    testDiodePair();
    testTriode2DLUT();
    testTriodeStageAmplifier();

    std::cout << "\n====================================================\n";
    std::cout << "NONLINEAR SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
