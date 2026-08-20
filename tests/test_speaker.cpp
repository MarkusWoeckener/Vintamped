#include "dsp/speaker/KlippelModel.h"
#include "dsp/speaker/ConeBreakup.h"
#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"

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

// -----------------------------------------------------------------------------
// Test 1: Thiele-Small Fundamental Resonance (fs) Determination
// -----------------------------------------------------------------------------
void testThieleSmallResonance() {
    std::cout << "\n=== Test 1: Thiele-Small Fundamental Resonance (fs) Determination ===\n";
    const double sampleRate = 48000.0;
    dsp::speaker::KlippelModel speaker{};
    speaker.prepare(sampleRate);

    // Small-signal excitation: 1.0 V Peak
    const double inputVoltage = 1.0;
    double maxImpedance = 0.0;
    double fsMeasured = 0.0;

    // Sweep from 40 Hz to 120 Hz in 1 Hz steps
    for (double f = 40.0; f <= 120.0; f += 1.0) {
        speaker.reset();
        const double dt = 1.0 / sampleRate;
        const int settleSamples = static_cast<int>(100.0 * (sampleRate / f));
        const int measureSamples = static_cast<int>(20.0 * (sampleRate / f));

        // Settle
        for (int n = 0; n < settleSamples; ++n) {
            const double t = n * dt;
            const float u = static_cast<float>(inputVoltage * std::sin(2.0 * std::numbers::pi * f * t));
            (void)speaker.processSample(u);
        }

        // Measure steady-state RMS current
        double sumSqI = 0.0;
        for (int n = 0; n < measureSamples; ++n) {
            const double t = (settleSamples + n) * dt;
            const float u = static_cast<float>(inputVoltage * std::sin(2.0 * std::numbers::pi * f * t));
            (void)speaker.processSample(u);
            const float i = speaker.getCurrent();
            sumSqI += static_cast<double>(i) * static_cast<double>(i);
        }

        const double rmsI = std::sqrt(sumSqI / measureSamples);
        const double rmsU = inputVoltage / std::numbers::sqrt2;
        const double zMagnitude = (rmsI > 1.0e-9) ? (rmsU / rmsI) : 1.0e6;

        if (zMagnitude > maxImpedance) {
            maxImpedance = zMagnitude;
            fsMeasured = f;
        }
    }

    // Target fs = 75 Hz +/- 5 Hz (e.g. [70 Hz .. 80 Hz]) and |Z_peak| > 40 Ohm
    const bool passFs = (fsMeasured >= 70.0 && fsMeasured <= 80.0);
    const bool passPeakZ = (maxImpedance > 40.0);

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(2)
        << "Measured fs = " << fsMeasured << " Hz (Target: 75 +/- 5 Hz), |Z_max| = " << maxImpedance << " Ohm";
    reportResult("Thiele-Small Impedance Peak & Resonant Frequency fs", passFs && passPeakZ, msg.str());
}

// -----------------------------------------------------------------------------
// Test 2: Nonlinear Displacement Limiting Under Extreme Drive (100V Peak)
// -----------------------------------------------------------------------------
void testNonlinearDisplacementLimiting() {
    std::cout << "\n=== Test 2: Nonlinear Displacement Limiting Under 100V Peak Signal ===\n";
    const double sampleRate = 48000.0;
    dsp::speaker::KlippelModel speaker{};
    speaker.prepare(sampleRate);

    const double freq = 75.0; // Drive at fundamental resonance for maximum excursion
    const float vPeak = 100.0f; // Extreme 100V peak drive (~750W instantaneous)
    const int totalSamples = static_cast<int>(2.0 * sampleRate); // 2 seconds
    const double dt = 1.0 / sampleRate;

    float maxDisplacement = 0.0f;

    for (int n = 0; n < totalSamples; ++n) {
        const double t = n * dt;
        const float u = vPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        (void)speaker.processSample(u);

        const float disp = std::abs(speaker.getDisplacement());
        if (disp > maxDisplacement) {
            maxDisplacement = disp;
        }
    }

    const float maxDispMm = maxDisplacement * 1000.0f;
    // Physical voice coil / suspension limits x(t) to < 6.0 mm (typically ~3.5 - 5.5 mm)
    const bool passLimit = (maxDisplacement > 0.001f) && (maxDisplacement < 0.006f);

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(3)
        << "Max Excursion x_peak = " << maxDispMm << " mm (< 6.000 mm target limit)";
    reportResult("Nonlinear Kms(x) & Bl(x) Progressive Excursion Limiting", passLimit, msg.str());
}

// -----------------------------------------------------------------------------
// Test 3: Back-EMF Generator
// -----------------------------------------------------------------------------
void testBackEMF() {
    std::cout << "\n=== Test 3: Back-EMF Generation & Velocity Coupling ===\n";
    const double sampleRate = 48000.0;
    dsp::speaker::KlippelModel speaker{};
    speaker.prepare(sampleRate);

    // Step excitation of 10V
    bool backEmfDetected = false;
    float maxBackEMF = 0.0f;

    const double dt = 1.0 / sampleRate;
    for (int n = 0; n < 2400; ++n) { // 50 ms
        const double t = n * dt;
        const float u = (n < 480) ? 10.0f : 0.0f; // 10ms pulse then 0V
        (void)speaker.processSample(u);

        const float emf = speaker.getBackEMF();
        const float v = speaker.getVelocity();
        const float bl = speaker.computeBl(speaker.getDisplacement());

        // Check e_back = Bl * v
        if (std::abs(v) > 0.01f) {
            const float expectedEmf = bl * v;
            if (std::abs(emf - expectedEmf) < 1.0e-5f) {
                backEmfDetected = true;
            }
        }
        if (std::abs(emf) > maxBackEMF) {
            maxBackEMF = std::abs(emf);
        }
    }

    const bool passBackEMF = backEmfDetected && (maxBackEMF > 0.5f);
    std::ostringstream msg;
    msg << std::fixed << std::setprecision(3)
        << "Back-EMF verified (e_back = Bl(x) * v), Peak e_back = " << maxBackEMF << " V";
    reportResult("Back-EMF Generator Coupling", passBackEMF, msg.str());
}

// -----------------------------------------------------------------------------
// Test 4: Thermal Voice Coil Compression
// -----------------------------------------------------------------------------
void testThermalCompression() {
    std::cout << "\n=== Test 4: Thermal Voice Coil Compression Re(T) ===\n";
    const double sampleRate = 48000.0;
    dsp::speaker::KlippelModel speaker{};
    speaker.prepare(sampleRate);

    const double freq = 400.0; // Mid-frequency sine (400 Hz)
    const float vPeak = 25.0f; // 25V peak into ~6.5 Ohm voice coil (~50W continuous load)
    const double dt = 1.0 / sampleRate;

    const float reCold = speaker.computeRe();

    // 1. Measure initial (cold) RMS current over first 50 ms
    double sumSqCold = 0.0;
    const int coldSamples = static_cast<int>(0.05 * sampleRate);
    for (int n = 0; n < coldSamples; ++n) {
        const double t = n * dt;
        const float u = vPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        (void)speaker.processSample(u);
        const float i = speaker.getCurrent();
        sumSqCold += static_cast<double>(i) * static_cast<double>(i);
    }
    const double rmsICold = std::sqrt(sumSqCold / coldSamples);

    // 2. Run for 5.0 seconds simulated time to allow voice coil temperature to heat up (tau_th = 2.0s)
    const int heatSamples = static_cast<int>(5.0 * sampleRate);
    for (int n = 0; n < heatSamples; ++n) {
        const double t = (coldSamples + n) * dt;
        const float u = vPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        (void)speaker.processSample(u);
    }

    // 3. Measure final (hot) RMS current over last 50 ms
    double sumSqHot = 0.0;
    for (int n = 0; n < coldSamples; ++n) {
        const double t = (coldSamples + heatSamples + n) * dt;
        const float u = vPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        (void)speaker.processSample(u);
        const float i = speaker.getCurrent();
        sumSqHot += static_cast<double>(i) * static_cast<double>(i);
    }
    const double rmsIHot = std::sqrt(sumSqHot / coldSamples);

    const float reHot = speaker.computeRe();
    const float tempRise = speaker.getVoiceCoilTemp();
    const double compressionDb = 20.0 * std::log10(rmsICold / rmsIHot);

    const bool passTemp = (tempRise > 20.0f);
    const bool passReIncrease = (reHot > reCold * 1.08f);
    const bool passCurrentDrop = (compressionDb > 0.5);

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(2)
        << "Re_cold = " << reCold << " Ohm -> Re_hot = " << reHot << " Ohm, deltaT = "
        << tempRise << " K, Current Compression = " << compressionDb << " dB";
    reportResult("Voice Coil Thermal Compression Re(T) & Current Attenuation", passTemp && passReIncrease && passCurrentDrop, msg.str());
}

// -----------------------------------------------------------------------------
// Test 5: Paper Cone Breakup Harmonic Generation (1.5 kHz - 5 kHz)
// -----------------------------------------------------------------------------
void testConeBreakupHarmonics() {
    std::cout << "\n=== Test 5: Cone-Breakup Modal Synthesis & Harmonic Generation ===\n";
    const double sampleRate = 48000.0;
    dsp::speaker::ConeBreakup breakup{};
    breakup.prepare(sampleRate);
    breakup.setDrive(3.0f);
    breakup.setAmount(0.7f);

    const double freq = 1350.0; // Drive fundamental at 1st breakup mode frequency (1.35 kHz)
    const float inputAmp = 2.0f; // High amplitude drive to trigger paper saturation
    const int totalSamples = 9600;
    const double dt = 1.0 / sampleRate;

    std::vector<float> output(totalSamples);
    for (int n = 0; n < totalSamples; ++n) {
        const double t = n * dt;
        const float inVal = inputAmp * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        output[n] = breakup.processSample(inVal);
    }

    // Measure harmonic components: fundamental (1350 Hz), 3rd harmonic (4050 Hz in breakup range)
    const int analysisSamples = static_cast<int>(10.0 * (sampleRate / freq));
    const int startIdx = totalSamples - analysisSamples;

    double cos1 = 0.0, sin1 = 0.0;
    double cos3 = 0.0, sin3 = 0.0;

    for (int n = 0; n < analysisSamples; ++n) {
        const float s = output[startIdx + n];
        const double t = n * dt;
        const double phi1 = 2.0 * std::numbers::pi * freq * t;
        const double phi3 = 2.0 * std::numbers::pi * (3.0 * freq) * t;

        cos1 += s * std::cos(phi1);
        sin1 += s * std::sin(phi1);
        cos3 += s * std::cos(phi3);
        sin3 += s * std::sin(phi3);
    }

    const double scale = 2.0 / analysisSamples;
    const double a1 = std::hypot(cos1 * scale, sin1 * scale);
    const double a3 = std::hypot(cos3 * scale, sin3 * scale);
    const double k3Ratio = (a1 > 1.0e-9) ? (a3 / a1) : 0.0;

    // Saturating paper cone flexure should produce rich 3rd harmonic (at 4050 Hz) > 3%
    const bool passHarmonics = (k3Ratio > 0.03);

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(2)
        << "k3 / k1 (4050 Hz partial) = " << k3Ratio * 100.0 << " % (Overdrive bite active)";
    reportResult("Cone-Breakup Paper Flexing Harmonic Saturation", passHarmonics, msg.str());
}

// -----------------------------------------------------------------------------
// Test 6: Full Chain Integration (Preamp -> ToneStack -> Speaker + Breakup)
// -----------------------------------------------------------------------------
void testFullChainIntegration() {
    std::cout << "\n=== Test 6: Full Signal Chain Integration ===\n";
    const double sampleRate = 48000.0;

    // 1. 12AX7 Tube Preamp
    dsp::wdf::TriodeStage preamp{
        100000.0f,   // Ra = 100 kOhm
        1500.0f,     // Rk = 1.5 kOhm
        22.0e-6f,    // Ck = 22 uF
        68000.0f,    // Rg = 68 kOhm
        250.0f,      // Vb = 250 V
        22.0e-9f,    // Cout = 22 nF
        1000000.0f   // RL = 1 MOhm
    };
    preamp.prepare(sampleRate);

    // 2. Marshall FMV Tone Stack
    dsp::circuits::ToneStack toneStack{dsp::circuits::ToneStackType::Marshall};
    toneStack.prepare(sampleRate);
    toneStack.setTreble(0.6f);
    toneStack.setMiddle(0.7f);
    toneStack.setBass(0.5f);

    // 3. Klippel Nonlinear Speaker
    dsp::speaker::KlippelModel speaker{};
    speaker.prepare(sampleRate);

    // 4. Cone Breakup
    dsp::speaker::ConeBreakup breakup{};
    breakup.prepare(sampleRate);

    // Process 10,000 samples of realistic guitar signal (A4 = 440 Hz chord)
    bool hasNanOrInf = false;
    float maxOutput = 0.0f;
    const double dt = 1.0 / sampleRate;

    for (int n = 0; n < 10000; ++n) {
        const double t = n * dt;
        // Guitar pickup signal ~ 150 mV with harmonics
        const float guitarIn = 0.15f * static_cast<float>(
            std::sin(2.0 * std::numbers::pi * 440.0 * t) +
            0.5 * std::sin(2.0 * std::numbers::pi * 880.0 * t) +
            0.25 * std::sin(2.0 * std::numbers::pi * 1320.0 * t)
        );

        const float tubeOut = preamp.processSample(guitarIn);
        const float toneOut = toneStack.processSample(tubeOut);
        const float speakerOut = speaker.processSample(toneOut);
        const float finalOut = breakup.processSample(speakerOut);

        if (std::isnan(finalOut) || std::isinf(finalOut)) {
            hasNanOrInf = true;
            break;
        }

        if (std::abs(finalOut) > maxOutput) {
            maxOutput = std::abs(finalOut);
        }
    }

    const bool passFullChain = !hasNanOrInf && (maxOutput > 0.001f);

    std::ostringstream msg;
    msg << "10,000 samples processed end-to-end (Preamp -> ToneStack -> Speaker -> Breakup), Max out = "
        << std::fixed << std::setprecision(4) << maxOutput;
    reportResult("Full Chain Preamp -> ToneStack -> Klippel Speaker -> Cone Breakup", passFullChain, msg.str());
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  WDF GUITAR RIG - SPEAKER & BREAKUP TESTS (C++20)  \n";
    std::cout << "====================================================\n";

    testThieleSmallResonance();
    testNonlinearDisplacementLimiting();
    testBackEMF();
    testThermalCompression();
    testConeBreakupHarmonics();
    testFullChainIntegration();

    std::cout << "\n====================================================\n";
    std::cout << "SPEAKER SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
