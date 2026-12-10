#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFLinear.h"
#include "dsp/wdf/WDFAdaptors.h"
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

// Measure steady-state peak gain of a circuit using single-frequency sinusoidal excitation
template <typename ProcessFunc>
double measureSineGainDb(double freq, double sampleRate, int settlePeriods, int measurePeriods, ProcessFunc&& processSample) {
    const double dt = 1.0 / sampleRate;
    const double period = 1.0 / freq;
    const int settleSamples = static_cast<int>(std::ceil(settlePeriods * period * sampleRate));
    const int measureSamples = static_cast<int>(std::ceil(measurePeriods * period * sampleRate));
    const double inputAmplitude = 1.0;

    // Settle phase
    for (int n = 0; n < settleSamples; ++n) {
        const double t = n * dt;
        const float inVal = static_cast<float>(inputAmplitude * std::sin(2.0 * std::numbers::pi * freq * t));
        processSample(inVal);
    }

    // Measurement phase: calculate RMS of output
    double sumSq = 0.0;
    for (int n = 0; n < measureSamples; ++n) {
        const double t = (settleSamples + n) * dt;
        const float inVal = static_cast<float>(inputAmplitude * std::sin(2.0 * std::numbers::pi * freq * t));
        const float outVal = processSample(inVal);
        sumSq += static_cast<double>(outVal) * static_cast<double>(outVal);
    }

    const double rmsOut = std::sqrt(sumSq / measureSamples);
    const double rmsIn = inputAmplitude / std::numbers::sqrt2;
    const double measuredGain = (rmsIn > 1.0e-12) ? (rmsOut / rmsIn) : 0.0;
    return 20.0 * std::log10(std::max(measuredGain, 1.0e-12));
}

// -----------------------------------------------------------------------------
// Test 1: WDF Adaptor Baum Energieerhaltung & Streumatrix-Verifikation
// -----------------------------------------------------------------------------
void testWDFAdaptorsAndEnergyConservation() {
    std::cout << "\n=== Test 1: WDF Adaptor Scattering & Energy Conservation ===\n";
    const double sr = 48000.0;

    // 1.1 Series Adaptor: Reflection-free Port 3 scattering & power conservation
    {
        const float R1 = 300.0f;
        const float R2 = 700.0f;
        const float a1 = 2.0f;
        const float a2 = -1.5f;
        const float a3 = 0.5f;

        dsp::wdf::ResistiveVoltageSource src1{a1, R1};
        dsp::wdf::ResistiveVoltageSource src2{a2, R2};
        dsp::wdf::SeriesAdaptor ser{src1, src2};
        ser.prepare(sr);

        const float expectedR3 = 1000.0f;
        const bool passR3 = std::abs(ser.getR() - expectedR3) < 1.0e-3f;

        // Reflection from port 3: b3 = -(a1 + a2)
        const float b3 = ser.reflected();
        const bool passB3 = std::abs(b3 - (-(a1 + a2))) < 1.0e-5f;

        // Incident wave a3 into port 3 -> distributes b1 and b2
        ser.incident(a3);
        const float b1 = src1.getIncidentWave();
        const float b2 = src2.getIncidentWave();

        // Scattering equations check:
        // b1 = a1 - gamma1 * (a1 + a2 + a3)
        // b2 = a2 - gamma2 * (a1 + a2 + a3)
        const float gamma1 = R1 / (R1 + R2);
        const float gamma2 = R2 / (R1 + R2);
        const float aSum = a1 + a2 + a3;
        const float expectedB1 = a1 - gamma1 * aSum;
        const float expectedB2 = a2 - gamma2 * aSum;

        const bool passB1 = std::abs(b1 - expectedB1) < 1.0e-5f;
        const bool passB2 = std::abs(b2 - expectedB2) < 1.0e-5f;

        // Power balance: sum(G_k * a_k^2) == sum(G_k * b_k^2)
        const double G1 = 1.0 / R1;
        const double G2 = 1.0 / R2;
        const double G3 = 1.0 / expectedR3;

        const double powerIn = G1 * a1 * a1 + G2 * a2 * a2 + G3 * a3 * a3;
        const double powerOut = G1 * b1 * b1 + G2 * b2 * b2 + G3 * b3 * b3;
        const double powerDiff = std::abs(powerIn - powerOut);

        const bool passEnergy = powerDiff < 1.0e-5;
        std::ostringstream msg;
        msg << "R3 = " << ser.getR() << " Ohm, b3 = " << b3 << ", Pin = " << powerIn << ", Pout = " << powerOut << ", diff = " << powerDiff;
        reportResult("SeriesAdaptor 3-Port Scattering & Power Conservation",
                     passR3 && passB3 && passB1 && passB2 && passEnergy, msg.str());
    }

    // 1.2 Parallel Adaptor: Reflection-free Port 3 scattering & power conservation
    {
        const float R1 = 100.0f;
        const float R2 = 400.0f;
        const float a1 = 1.2f;
        const float a2 = -0.8f;
        const float a3 = 0.4f;

        dsp::wdf::ResistiveVoltageSource src1{a1, R1};
        dsp::wdf::ResistiveVoltageSource src2{a2, R2};
        dsp::wdf::ParallelAdaptor par{src1, src2};
        par.prepare(sr);

        // Req = (100 * 400) / 500 = 80 Ohm
        const float expectedR3 = 80.0f;
        const bool passR3 = std::abs(par.getR() - expectedR3) < 1.0e-3f;

        const float b3 = par.reflected();
        par.incident(a3);

        const float b1 = src1.getIncidentWave();
        const float b2 = src2.getIncidentWave();

        const float G1 = 1.0f / R1;
        const float G2 = 1.0f / R2;
        const float G3 = 1.0f / expectedR3;

        const float gamma1 = G1 / G3;
        const float gamma2 = G2 / G3;
        const float expectedB3 = gamma1 * a1 + gamma2 * a2;
        const float expectedB1 = expectedB3 + (a3 - a1);
        const float expectedB2 = expectedB3 + (a3 - a2);

        const bool passScattering = (std::abs(b3 - expectedB3) < 1.0e-5f) &&
                                   (std::abs(b1 - expectedB1) < 1.0e-5f) &&
                                   (std::abs(b2 - expectedB2) < 1.0e-5f);

        const double powerIn = G1 * a1 * a1 + G2 * a2 * a2 + G3 * a3 * a3;
        const double powerOut = G1 * b1 * b1 + G2 * b2 * b2 + G3 * b3 * b3;
        const double powerDiff = std::abs(powerIn - powerOut);

        const bool passEnergy = powerDiff < 1.0e-5;
        std::ostringstream msg;
        msg << "R3 = " << par.getR() << " Ohm, b3 = " << b3 << ", Pin = " << powerIn << ", Pout = " << powerOut << ", diff = " << powerDiff;
        reportResult("ParallelAdaptor 3-Port Scattering & Power Conservation", passR3 && passScattering && passEnergy, msg.str());
    }

    // 1.3 Cascaded Multi-Adaptor Tree (Series-of-Parallel Tree)
    {
        dsp::wdf::ResistiveVoltageSource src1{3.0f, 200.0f};
        dsp::wdf::ResistiveVoltageSource src2{-2.0f, 200.0f}; // 200 || 200 = 100 Ohm
        dsp::wdf::ResistiveVoltageSource src3{1.0f, 150.0f};  // 100 + 150 = 250 Ohm

        dsp::wdf::ParallelAdaptor par{src1, src2};
        dsp::wdf::SeriesAdaptor cascade{par, src3};
        cascade.prepare(sr);

        const float totalR = cascade.getR();
        const bool passR = std::abs(totalR - 250.0f) < 1.0e-3f;

        const float a1 = 3.0f;
        const float a2 = -2.0f;
        const float a3 = 1.0f;
        const float a_root = 0.5f;

        const float b_root = cascade.reflected();
        cascade.incident(a_root);

        const float b1 = src1.getIncidentWave();
        const float b2 = src2.getIncidentWave();
        const float b3 = src3.getIncidentWave();

        const double G1 = 1.0 / 200.0;
        const double G2 = 1.0 / 200.0;
        const double G3 = 1.0 / 150.0;
        const double G_root = 1.0 / 250.0;

        const double pin = G1 * a1 * a1 + G2 * a2 * a2 + G3 * a3 * a3 + G_root * a_root * a_root;
        const double pout = G1 * b1 * b1 + G2 * b2 * b2 + G3 * b3 * b3 + G_root * b_root * b_root;
        const double diff = std::abs(pin - pout);

        const bool passCascade = (diff < 1.0e-5);
        reportResult("Cascaded Series-Parallel Tree Instantaneous Power Conservation", passR && passCascade);
    }

    // 1.4 Polarity Inverter
    {
        dsp::wdf::ResistiveVoltageSource src{4.2f, 500.0f};
        dsp::wdf::PolarityInverter inv{src};
        inv.prepare(sr);

        const float b = inv.reflected();
        inv.incident(1.5f);
        const float b1 = src.getIncidentWave();

        const bool passInv = (std::abs(b - (-4.2f)) < 1.0e-6f) && (std::abs(b1 - (-1.5f)) < 1.0e-6f);
        reportResult("PolarityInverter Wave Sign Inversion & Port Adaptation", passInv);
    }
}

// -----------------------------------------------------------------------------
// Test 2: Tone Stack Frequenzgang-Tests (FMV: Marshall / Fender / Vox)
// -----------------------------------------------------------------------------
void testToneStackFrequencyResponse() {
    std::cout << "\n=== Test 2: Tone Stack Frequency Response & 3-Band EQ Controls ===\n";
    const double sampleRate = 48000.0;

    // 2.1 Mid-Scoop Notch verification (~500 - 800 Hz) for Marshall & Fender
    {
        dsp::circuits::ToneStack ts{dsp::circuits::ToneStackType::Brit};
        ts.prepare(sampleRate);
        ts.setTreble(0.5f);
        ts.setMiddle(0.5f);
        ts.setBass(0.5f);

        // Measure gain at Bass (100 Hz), Mid Notch (650 Hz), and Treble (10 kHz)
        const double g100 = measureSineGainDb(100.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });
        const double g650 = measureSineGainDb(650.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });
        const double g10k = measureSineGainDb(10000.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });

        // Characteristic FMV mid-scoop: Mid gain is lower than Bass and Treble peaks
        const double bassToMidDiff = g100 - g650;
        const double trebleToMidDiff = g10k - g650;
        const bool passScoop = (bassToMidDiff > 5.0) && (trebleToMidDiff > 5.0);

        std::ostringstream msg;
        msg << std::fixed << std::setprecision(2)
            << "100Hz: " << g100 << " dB, 650Hz (Notch): " << g650 << " dB, 10kHz: " << g10k
            << " dB | Scoop Depth: Bass-Mid=" << bassToMidDiff << " dB, Treble-Mid=" << trebleToMidDiff << " dB";
        reportResult("Marshall FMV Nominal Mid-Scoop Characteristic Notch", passScoop, msg.str());
    }

    // 2.2 Treble Cut vs. Treble Boost @ 5 kHz (> 10 dB difference)
    {
        dsp::circuits::ToneStack ts{dsp::circuits::ToneStackType::Brit};
        ts.prepare(sampleRate);
        ts.setBass(0.5f);
        ts.setMiddle(0.5f);

        // Treble Cut (0.01)
        ts.setTreble(0.01f);
        ts.reset();
        const double gCut = measureSineGainDb(5000.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });

        // Treble Boost (0.99)
        ts.setTreble(0.99f);
        ts.reset();
        const double gBoost = measureSineGainDb(5000.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });

        const double diffDb = gBoost - gCut;
        const bool passTreble = (diffDb > 10.0);

        std::ostringstream msg;
        msg << std::fixed << std::setprecision(2)
            << "Cut: " << gCut << " dB, Boost: " << gBoost << " dB, Delta: " << diffDb << " dB (Target: > 10 dB)";
        reportResult("Treble Control Cut vs Boost @ 5 kHz", passTreble, msg.str());
    }

    // 2.3 Bass Cut vs. Bass Boost @ 100 Hz (> 10 dB difference)
    {
        dsp::circuits::ToneStack ts{dsp::circuits::ToneStackType::Brit};
        ts.prepare(sampleRate);
        ts.setTreble(0.5f);
        ts.setMiddle(0.5f);

        // Bass Cut (0.01)
        ts.setBass(0.01f);
        ts.reset();
        const double gCut = measureSineGainDb(100.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });

        // Bass Boost (0.99)
        ts.setBass(0.99f);
        ts.reset();
        const double gBoost = measureSineGainDb(100.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });

        const double diffDb = gBoost - gCut;
        const bool passBass = (diffDb > 10.0);

        std::ostringstream msg;
        msg << std::fixed << std::setprecision(2)
            << "Cut: " << gCut << " dB, Boost: " << gBoost << " dB, Delta: " << diffDb << " dB (Target: > 10 dB)";
        reportResult("Bass Control Cut vs Boost @ 100 Hz", passBass, msg.str());
    }

    // 2.4 Mid Cut vs. Mid Boost @ 600 Hz
    {
        dsp::circuits::ToneStack ts{dsp::circuits::ToneStackType::Brit};
        ts.prepare(sampleRate);
        ts.setTreble(0.5f);
        ts.setBass(0.5f);

        // Mid Cut (0.05)
        ts.setMiddle(0.05f);
        ts.reset();
        const double gCut = measureSineGainDb(600.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });

        // Mid Boost (0.95)
        ts.setMiddle(0.95f);
        ts.reset();
        const double gBoost = measureSineGainDb(600.0, sampleRate, 100, 50, [&](float x) { return ts.processSample(x); });

        const double diffDb = gBoost - gCut;
        const bool passMid = (diffDb > 4.0);

        std::ostringstream msg;
        msg << std::fixed << std::setprecision(2)
            << "Cut: " << gCut << " dB, Boost: " << gBoost << " dB, Delta: " << diffDb << " dB";
        reportResult("Mid Control Cut vs Boost @ 600 Hz", passMid, msg.str());
    }

    // 2.5 Multi-Model Type Verification: Fender 5F6-A & Vox AC30
    {
        dsp::circuits::ToneStack tsTweed{dsp::circuits::ToneStackType::Tweed};
        tsTweed.prepare(sampleRate);
        tsTweed.setTreble(0.5f);
        tsTweed.setMiddle(0.5f);
        tsTweed.setBass(0.5f);

        const double tweedScoopGain = measureSineGainDb(500.0, sampleRate, 100, 50, [&](float x) { return tsTweed.processSample(x); });
        const double tweedHighGain = measureSineGainDb(5000.0, sampleRate, 100, 50, [&](float x) { return tsTweed.processSample(x); });

        dsp::circuits::ToneStack tsClassA30{dsp::circuits::ToneStackType::ClassA30};
        tsClassA30.prepare(sampleRate);
        tsClassA30.setTreble(0.5f);
        tsClassA30.setMiddle(0.5f);
        tsClassA30.setBass(0.5f);

        const double classA30ScoopGain = measureSineGainDb(800.0, sampleRate, 100, 50, [&](float x) { return tsClassA30.processSample(x); });
        const double classA30HighGain = measureSineGainDb(5000.0, sampleRate, 100, 50, [&](float x) { return tsClassA30.processSample(x); });

        const bool passModels = (tweedHighGain > tweedScoopGain) && (classA30HighGain > classA30ScoopGain);
        std::ostringstream msg;
        msg << "Fender (500Hz: " << tweedScoopGain << " dB, 5kHz: " << tweedHighGain << " dB) | Vox (800Hz: "
            << classA30ScoopGain << " dB, 5kHz: " << classA30HighGain << " dB)";
        reportResult("Fender 5F6-A & Vox AC30 Preset Frequency Shaping", passModels, msg.str());
    }
}

// -----------------------------------------------------------------------------
// Test 3: Integrationstest Preamp (12AX7) + Tone Stack
// -----------------------------------------------------------------------------
void testPreampToneStackIntegration() {
    std::cout << "\n=== Test 3: Preamp (12AX7 Triode) + FMV Tone Stack Integration ===\n";
    const double sampleRate = 48000.0;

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

    dsp::circuits::ToneStack toneStack{dsp::circuits::ToneStackType::Brit};
    toneStack.prepare(sampleRate);

    // 3.1 Direct Cascaded Processing: Small-Signal (100 mV) & High Overdrive (1.0 V)
    const std::vector<float> inputLevels = {0.1f, 0.5f, 1.0f};
    const double testFreq = 440.0; // A4 tone
    const int totalSamples = 20000;
    const double dt = 1.0 / sampleRate;

    for (float inPeak : inputLevels) {
        preamp.reset();
        toneStack.reset();

        bool hasNanOrInf = false;
        double dcSum = 0.0;
        int measureCount = 0;
        float maxOut = 0.0f;

        for (int n = 0; n < totalSamples; ++n) {
            const double t = n * dt;
            const float vin = inPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * testFreq * t));

            const float vPreamp = preamp.processSample(vin);
            const float vOut = toneStack.processSample(vPreamp);

            if (std::isnan(vOut) || std::isinf(vOut)) {
                hasNanOrInf = true;
                break;
            }

            if (std::abs(vOut) > maxOut) {
                maxOut = std::abs(vOut);
            }

            // Measure steady-state DC offset after 12000 samples (~250 ms settling)
            if (n >= 12000) {
                dcSum += vOut;
                ++measureCount;
            }
        }

        const double dcOffset = (measureCount > 0) ? std::abs(dcSum / measureCount) : 0.0;
        const bool passStability = !hasNanOrInf && (maxOut < 150.0f) && (maxOut > 0.001f);
        const bool passDcFree = (dcOffset < 0.15); // DC offset < 150 mV

        std::ostringstream msg;
        msg << std::fixed << std::setprecision(3)
            << "Peak Out = " << maxOut << " V | DC Offset = " << dcOffset * 1000.0 << " mV";
        reportResult("Preamp -> ToneStack Cascade @ " + std::to_string(static_cast<int>(inPeak * 1000.0f)) + " mV Input",
                     passStability && passDcFree, msg.str());
    }

    // 3.2 Dynamic Tone Stack Shaping on Saturated Tube Preamp Signal
    {
        // Compare Treble Boost (Bright) vs Treble Cut (Dark) on overdriven 5 kHz tone
        const double highTestFreq = 5000.0;
        const float vInPeak = 0.8f; // Strong overdrive

        // Bright setting: Treble = 0.99, Bass = 0.1
        preamp.reset();
        toneStack.reset();
        toneStack.setBass(0.1f);
        toneStack.setTreble(0.99f);

        double sumBright = 0.0;
        for (int n = 0; n < 8000; ++n) {
            const double t = n * dt;
            const float vin = vInPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * highTestFreq * t));
            const float vPre = preamp.processSample(vin);
            const float vOut = toneStack.processSample(vPre);
            if (n >= 4000) {
                sumBright += vOut * vOut;
            }
        }

        // Dark setting: Treble = 0.01, Bass = 0.9
        preamp.reset();
        toneStack.reset();
        toneStack.setBass(0.9f);
        toneStack.setTreble(0.01f);

        double sumDark = 0.0;
        for (int n = 0; n < 8000; ++n) {
            const double t = n * dt;
            const float vin = vInPeak * static_cast<float>(std::sin(2.0 * std::numbers::pi * highTestFreq * t));
            const float vPre = preamp.processSample(vin);
            const float vOut = toneStack.processSample(vPre);
            if (n >= 4000) {
                sumDark += vOut * vOut;
            }
        }

        const double rmsBright = std::sqrt(sumBright / 4000.0);
        const double rmsDark = std::sqrt(sumDark / 4000.0);
        const double diffDb = 20.0 * std::log10(rmsBright / std::max(rmsDark, 1.0e-12));

        const bool passFilter = (diffDb > 5.0);
        std::ostringstream msg;
        msg << std::fixed << std::setprecision(2)
            << "Bright RMS = " << rmsBright << " V, Dark RMS = " << rmsDark << " V, Difference = " << diffDb << " dB";
        reportResult("Dynamic EQ Tone Stack Shaping on Saturated Tube Preamp Signal", passFilter, msg.str());
    }
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "  VINTAMPED - ADAPTORS & TONE STACK TESTS      \n";
    std::cout << "====================================================\n";

    testWDFAdaptorsAndEnergyConservation();
    testToneStackFrequencyResponse();
    testPreampToneStackIntegration();

    std::cout << "\n====================================================\n";
    std::cout << "SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
